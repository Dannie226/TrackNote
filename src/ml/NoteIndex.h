//
// Created by mt917 on 11/4/2026.
//

#ifndef TRACKNOTE_NOTEINDEX_H
#define TRACKNOTE_NOTEINDEX_H

#pragma once
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

struct IndexedChar {
    int line = 0;
    int word = 0;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0; // world coordinates, like the strokes
    std::string guess[3];                 // the model's top guesses, best first
    float conf[3] = {0, 0, 0};
};

struct PageIndex {
    int page = 0;
    std::vector<IndexedChar> chars; // in reading order
};

struct MatchChar {
    char wanted = 0; // the letter that was typed
    float p = 0;     // how sure the model was of that letter here
    std::string guess[3];
    float conf[3] = {0, 0, 0};
};

struct Match {
    int page = 0;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    float confidence = 0; // average over the letters, 0 to 1
    std::string read;     // what the model's first choices spell here
    std::vector<MatchChar> chars;
};

// Reads the .tsv that pipeline.py writes: one line per character
inline PageIndex LoadPageIndex(const std::filesystem::path& file, int page) {
    PageIndex out;
    out.page = page;
    std::ifstream in(file);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        std::vector<std::string> col;
        std::stringstream ss(line);
        std::string field;
        while (std::getline(ss, field, '\t'))
            col.push_back(field);
        if (col.size() < 12)
            continue;

        IndexedChar c;
        c.line = std::atoi(col[0].c_str());
        c.word = std::atoi(col[1].c_str());
        c.x0 = static_cast<float>(std::atof(col[2].c_str()));
        c.y0 = static_cast<float>(std::atof(col[3].c_str()));
        c.x1 = static_cast<float>(std::atof(col[4].c_str()));
        c.y1 = static_cast<float>(std::atof(col[5].c_str()));
        for (int g = 0; g < 3; g++) {
            c.guess[g] = col[6 + 2 * g];
            c.conf[g] = static_cast<float>(std::atof(col[7 + 2 * g].c_str()));
        }
        out.chars.push_back(c);
    }
    return out;
}

// Every page*.tsv in a note's index folder, in page order. Empty if there is
// none
inline std::vector<PageIndex> LoadNoteIndex(const std::filesystem::path& dir) {
    std::vector<PageIndex> out;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        std::string name = entry.path().filename().string();
        if (name.rfind("page", 0) != 0 || entry.path().extension() != ".tsv")
            continue;
        PageIndex page =
            LoadPageIndex(entry.path(), std::atoi(name.c_str() + 4));
        if (!page.chars.empty())
            out.push_back(std::move(page));
    }
    std::sort(
        out.begin(), out.end(),
        [](const PageIndex& a, const PageIndex& b) { return a.page < b.page; });
    return out;
}

// All the places the typed word or phrase appears, in reading order. A letter
// matches when it is among the model's top three guesses there with at least
// minLetter confidence, and the match is kept when its letters average at least
// minAverage
inline std::vector<Match> FindMatches(const std::vector<PageIndex>& pages,
                                      const std::string& typed,
                                      float minLetter = 0.05f,
                                      float minAverage = 0.25f) {
    std::string q; // lowercase, one space between words, none at the ends
    for (char ch : typed) {
        char c =
            static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!q.empty() && q.back() != ' ')
                q += ' ';
        } else {
            q += c;
        }
    }
    while (!q.empty() && q.back() == ' ')
        q.pop_back();

    std::vector<Match> found;
    if (q.empty())
        return found;

    for (const PageIndex& pg : pages) {
        // The page as a row of slots: a character, or a space where a word or
        // line ends
        std::vector<int> slots; // index into pg.chars, or -1 for a space
        for (size_t i = 0; i < pg.chars.size(); i++) {
            if (i > 0 && (pg.chars[i].line != pg.chars[i - 1].line ||
                          pg.chars[i].word != pg.chars[i - 1].word))
                slots.push_back(-1);
            slots.push_back(static_cast<int>(i));
        }

        for (size_t s = 0; s + q.size() <= slots.size(); s++) {
            Match m;
            m.page = pg.page;
            bool ok = true, first = true;
            float sum = 0;
            for (size_t j = 0; j < q.size() && ok; j++) {
                int idx = slots[s + j];
                if (q[j] == ' ') {
                    ok = idx < 0;
                    continue;
                }
                if (idx < 0) {
                    ok = false;
                    break;
                }

                const IndexedChar& c = pg.chars[idx];
                float p = 0;
                for (int g = 0; g < 3; g++)
                    if (c.guess[g].size() == 1 &&
                        std::tolower(static_cast<unsigned char>(
                            c.guess[g][0])) == q[j]) {
                        p = c.conf[g];
                        break;
                    }
                if (p < minLetter) {
                    ok = false;
                    break;
                }

                MatchChar mc;
                mc.wanted = q[j];
                mc.p = p;
                for (int g = 0; g < 3; g++) {
                    mc.guess[g] = c.guess[g];
                    mc.conf[g] = c.conf[g];
                }
                m.chars.push_back(mc);
                m.read += c.guess[0];
                sum += p;
                if (first) {
                    m.x0 = c.x0;
                    m.y0 = c.y0;
                    m.x1 = c.x1;
                    m.y1 = c.y1;
                    first = false;
                } else {
                    m.x0 = std::min(m.x0, c.x0);
                    m.y0 = std::min(m.y0, c.y0);
                    m.x1 = std::max(m.x1, c.x1);
                    m.y1 = std::max(m.y1, c.y1);
                }
            }
            if (!ok || m.chars.empty())
                continue;
            m.confidence = sum / static_cast<float>(m.chars.size());
            if (m.confidence >= minAverage)
                found.push_back(std::move(m));
        }
    }
    return found;
}

#endif // TRACKNOTE_NOTEINDEX_H