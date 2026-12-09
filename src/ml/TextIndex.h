#pragma once
#include "../../packaging/AppPaths.hpp"
#include "editor/Canvas.hpp"
#include "ml/NoteIndex.h"
#include "ml/PythonRunner.h"
#include "ml/StrokeExport.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace textindex {

namespace fs = std::filesystem;

inline fs::path Root() { return AppPaths::DataDir() / "index"; }

// A folder name for a note id: a readable part plus a hash, so two ids never
// share a folder
inline std::string KeyFor(const std::string& noteId) {
    std::string readable;
    for (char c : noteId)
        if (readable.size() < 40)
            readable += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : noteId) {
        h ^= c;
        h *= 1099511628211ull;
    }
    char hex[17];
    std::snprintf(hex, sizeof(hex), "%016llx",
                  static_cast<unsigned long long>(h));
    return readable + "_" + hex;
}

inline fs::path DirFor(const std::string& noteId) {
    return Root() / KeyFor(noteId);
}

inline std::string ReadFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
}

// ---- words ----

inline bool IsStopWord(const std::string& w) {
    static const std::set<std::string> stop = {
        "the", "and", "for", "with", "that", "this", "are",  "was",  "you",
        "not", "but", "all", "can",  "has",  "have", "from", "will", "into"};
    return stop.count(w) > 0;
}

inline void AddWords(const std::string& text, std::set<std::string>& out) {
    std::string w;
    auto flush = [&]() {
        if (w.size() >= 3 && !IsStopWord(w))
            out.insert(w);
        w.clear();
    };
    for (char ch : text) {
        if (std::isalpha(static_cast<unsigned char>(ch)))
            w +=
                static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        else
            flush();
    }
    flush();
}

inline void TagWords(const std::vector<std::string>& tags,
                     std::set<std::string>& out) {
    for (const std::string& t : tags)
        AddWords(t, out);
}

// Words on lines that start with # are the page's topics. All other words are
// body words
inline void SplitText(const std::string& text, std::set<std::string>& topics,
                      std::set<std::string>& words) {
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        size_t i = line.find_first_not_of(" \t");
        bool header = i != std::string::npos && line[i] == '#';
        AddWords(line, header ? topics : words);
    }
}

// ---- what is stored, and a cache of it ----

struct NoteText {
    std::string noteId;
    std::vector<PageIndex>
        pages; // the model's guesses per character, for fuzzy search
    std::set<std::string> topics;
    std::set<std::string> words;
};

struct Cache {
    std::vector<NoteText> notes;
    bool loaded = false;
    int generation = 0;
};
inline Cache& TheCache() {
    static Cache c;
    return c;
}
inline void Invalidate() {
    Cache& c = TheCache();
    c.loaded = false;
    c.generation++;
}
inline int Generation() { return TheCache().generation; }

inline const std::vector<NoteText>& All() {
    Cache& c = TheCache();
    if (c.loaded)
        return c.notes;
    c.notes.clear();
    std::error_code ec;
    for (const auto& dir : fs::directory_iterator(Root(), ec)) {
        if (!dir.is_directory())
            continue;
        NoteText n;
        n.noteId = ReadFile(dir.path() / "note.txt");
        while (!n.noteId.empty() &&
               (n.noteId.back() == '\n' || n.noteId.back() == '\r'))
            n.noteId.pop_back();
        if (n.noteId.empty())
            continue;
        n.pages = LoadNoteIndex(dir.path());
        for (const PageIndex& p : n.pages)
            SplitText(ReadFile(dir.path() /
                               ("page" + std::to_string(p.page) + ".txt")),
                      n.topics, n.words);
        if (!n.pages.empty())
            c.notes.push_back(std::move(n));
    }
    c.loaded = true;
    return c.notes;
}

// Removes the stored text of every page from `first` on (pages that were
// deleted)
inline void ForgetPagesFrom(const std::string& noteId, int first) {
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(DirFor(noteId), ec)) {
        std::string name = e.path().filename().string();
        if (name.rfind("page", 0) == 0 && std::atoi(name.c_str() + 4) >= first)
            fs::remove(e.path(), ec);
    }
    Invalidate();
}

inline void MoveNote(const std::string& oldId, const std::string& newId) {

    std::error_code ec;
    fs::path from = DirFor(oldId);
    fs::path to = DirFor(newId);

    if (!fs::exists(from, ec) || fs::exists(to, ec)) {

        return;
    }

    fs::rename(from, to, ec);

    if (ec) {

        return;
    }

    std::ofstream(to / "note.txt", std::ios::binary | std::ios::trunc) << newId;
    Invalidate();
}

// Reads one page's handwriting and keeps the result in the note's index folder.
// A page with no handwriting keeps nothing and says nothing. Returns an error
// message, or ""
inline std::string IndexPage(Canvas& canvas, int page,
                             const std::string& noteId) {
    std::error_code ec;
    fs::path dir = DirFor(noteId);
    std::string base = (dir / ("page" + std::to_string(page))).string();
    auto forget = [&]() {
        fs::remove(base + ".txt", ec);
        fs::remove(base + ".tsv", ec);
        fs::remove(base + ".json", ec);
    };
    Invalidate();

    // Text boxes are typed Markdown, so their text goes into the page's text as
    // it is
    std::string typed;
    for (const TextBox& box : canvas.TextBoxes(page)) {
        if (box.text.find_first_not_of(" \t\r\n") == std::string::npos)
            continue;
        if (!typed.empty())
            typed += "\n";
        typed += box.text;
    }

    std::vector<const Stroke*> strokes = PageStrokes(canvas.page(page));
    if (strokes.empty() && typed.empty()) {
        forget();
        return "";
    } // blank page: nothing stored

    fs::create_directories(dir, ec);
    if (strokes.empty()) {
        // Only typed text: no handwriting to read, so no word boxes either
        forget();
        std::ofstream(base + ".txt", std::ios::binary) << typed;
    } else {
        // Scratch files live in the app's data folder, not the working
        // directory, so this works wherever the app is launched from
        fs::path strokesFile = AppPaths::DataDir() / "page_strokes.json";
        fs::path errorFile = AppPaths::DataDir() / "pipeline_error.txt";
        fs::create_directories(AppPaths::DataDir(), ec);
        if (!WriteStrokesJson(strokes, strokesFile.string()))
            return "Couldn't write " + strokesFile.string();
        int code = pyrun::Run("src/ml/pipeline.py",
                              {pyrun::Quoted(strokesFile),
                               pyrun::Quoted(base + ".txt")},
                              {}, errorFile);
        if (code != 0) {
            std::ifstream err(errorFile);
            std::string e((std::istreambuf_iterator<char>(err)),
                          std::istreambuf_iterator<char>());
            return "Failed (code " + std::to_string(code) +
                   "): " + (e.size() > 300 ? e.substr(e.size() - 300) : e);
        }
        bool read = fs::exists(base + ".tsv", ec) &&
                    fs::file_size(base + ".tsv", ec) > 0;
        if (!read && typed.empty()) {
            forget();
            return "";
        }
        if (!typed.empty()) {
            std::string hand = ReadFile(base + ".txt");
            std::ofstream(base + ".txt", std::ios::binary)
                << hand << (hand.empty() ? "" : "\n") << typed;
        }
    }
    std::ofstream(dir / "note.txt")
        << noteId; // so a search result can name its note
    return "";
}

// ---- search across notes ----

struct Hit {
    std::string noteId;
    int page = 0;
    float confidence = 0;
    std::string read; // what the model's first choices spell at the best match
    int count = 0;    // matches in this note
};

inline std::vector<Hit> Search(const std::string& query) {
    std::vector<Hit> hits;
    for (const NoteText& n : All()) {
        std::vector<Match> m = FindMatches(n.pages, query);
        if (m.empty())
            continue;
        const Match* best = &m[0];
        for (const Match& x : m)
            if (x.confidence > best->confidence)
                best = &x;
        hits.push_back({n.noteId, best->page, best->confidence, best->read,
                        static_cast<int>(m.size())});
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
        return a.count != b.count ? a.count > b.count
                                  : a.confidence > b.confidence;
    });
    return hits;
}

// ---- related notes ----

struct Related {
    std::string noteId;
    int score = 0;
    std::vector<std::string> shared;
};

using TagWordsFn = std::function<std::set<std::string>(const std::string&)>;

// Related means they share a topic (a header word or a tag), or at least two
// body words
inline std::vector<Related> RelatedTo(const std::string& noteId,
                                      const TagWordsFn& tagWords) {
    const std::vector<NoteText>& all = All();
    std::set<std::string> myTopics, myWords;
    for (const NoteText& n : all)
        if (n.noteId == noteId) {
            myTopics = n.topics;
            myWords = n.words;
            break;
        }
    std::set<std::string> myTags = tagWords(noteId);
    myTopics.insert(myTags.begin(), myTags.end());

    std::vector<Related> out;
    for (const NoteText& n : all) {
        if (n.noteId == noteId)
            continue;
        std::set<std::string> theirTopics = n.topics;
        std::set<std::string> theirTags = tagWords(n.noteId);
        theirTopics.insert(theirTags.begin(), theirTags.end());

        std::set<std::string> topicHits, bodyHits;
        for (const std::string& t : myTopics)
            if (theirTopics.count(t) || n.words.count(t))
                topicHits.insert(t);
        for (const std::string& t : theirTopics)
            if (myWords.count(t))
                topicHits.insert(t);
        for (const std::string& w : myWords)
            if (n.words.count(w) && !topicHits.count(w))
                bodyHits.insert(w);

        if (topicHits.empty() && bodyHits.size() < 2)
            continue;
        Related r;
        r.noteId = n.noteId;
        r.score = 3 * static_cast<int>(topicHits.size()) +
                  static_cast<int>(bodyHits.size());
        r.shared.assign(topicHits.begin(), topicHits.end());
        r.shared.insert(r.shared.end(), bodyHits.begin(), bodyHits.end());
        if (r.shared.size() > 5)
            r.shared.resize(5);
        out.push_back(std::move(r));
    }
    std::sort(out.begin(), out.end(), [](const Related& a, const Related& b) {
        return a.score > b.score;
    });
    if (out.size() > 8)
        out.resize(8);
    return out;
}

} // namespace textindex
