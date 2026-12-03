//
// Created by mt917 on 12/3/2026.
//

#ifndef TRACKNOTE_AUDIO_H
#define TRACKNOTE_AUDIO_H

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace audio {

    constexpr uint32_t kSampleRate = 16000;

    class Recorder {

        public:

            Recorder();
            ~Recorder();
            Recorder(const Recorder&) = delete;
            Recorder& operator=(const Recorder&) = delete;

            std::string Start(const std::filesystem::path& wav);


            void Stop();
            bool Active() const;

            int64_t ElapsedMs() const;

            struct Impl;

        private:

            std::unique_ptr<Impl> impl;

    };

    class Player {

        public:

            Player();
            ~Player();
            Player(const Player&) = delete;
            Player& operator=(const Player&) = delete;

            std::string Load(const std::filesystem::path& wav);
            void Unload();
            bool Loaded() const;

            void Play();
            void Pause();
            bool Playing() const;
            bool Finished() const;

            void SeekMs(int64_t ms);
            int64_t PositionMs() const;
            int64_t LengthMs() const;

            struct Impl;

        private:

            std::unique_ptr<Impl> impl;

    };

}

#endif //TRACKNOTE_AUDIO_H