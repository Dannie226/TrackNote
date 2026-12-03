//
// Created by mt917 on 12/3/2026.
//

#ifndef TRACKNOTE_RECORDING_H
#define TRACKNOTE_RECORDING_H

#include "ml/TextIndex.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

namespace recording {

    namespace fs = std::filesystem;

    inline fs::path Wav(const std::string& noteId) {

        return textindex::DirFor(noteId) / "recording.wav";

    }

    inline fs::path NewWav(const std::string& noteId) {

        return textindex::DirFor(noteId) / "recording-new.wav";

    }

    inline fs::path Timeline(const std::string& noteId) {

        return textindex::DirFor(noteId) / "timeline.txt";

    }

    inline bool Exists(const std::string& noteId) {

        std::error_code ec;
        return fs::exists(Wav(noteId), ec) && fs::file_size(Wav(noteId), ec) > 44;

    }

    inline bool MakeFolder(const std::string& noteId) {

        std::error_code ec;
        fs::create_directories(textindex::DirFor(noteId), ec);
        return !ec;

    }

    inline bool SaveTimes(const std::string& noteId, const std::map<uint64_t, int64_t>& times) {

        if (!MakeFolder(noteId)) {

            return false;

        }

        std::ofstream out(Timeline(noteId), std::ios::binary | std::ios::trunc);

        for (const auto& [id, ms] : times) {

            out << id << ' ' << ms << '\n';

        }

        return static_cast<bool>(out);

    }

    inline std::map<uint64_t, int64_t> LoadTimes(const std::string& noteId) {

        std::map<uint64_t, int64_t> times;
        std::ifstream in(Timeline(noteId), std::ios::binary);
        std::string line;

        while (std::getline(in, line)) {

            std::istringstream fields(line);
            uint64_t id = 0;
            int64_t ms = 0;

            if (fields >> id >> ms) {

                times[id] = ms;

            }

        }

        return times;

    }

    inline bool Finish(const std::string& noteId) {

        std::error_code ec;
        fs::remove(Wav(noteId), ec);
        fs::rename(NewWav(noteId), Wav(noteId), ec);
        return !ec;

    }

    inline void Remove(const std::string& noteId) {

        std::error_code ec;
        fs::remove(Wav(noteId), ec);
        fs::remove(Timeline(noteId), ec);
        fs::remove(NewWav(noteId), ec);

    }

}

#endif //TRACKNOTE_RECORDING_H