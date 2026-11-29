//
// Created by mt917 on 11/28/2026.
//

#ifndef TRACKNOTE_SPEECH_H
#define TRACKNOTE_SPEECH_H

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#if defined(_WIN32)
    #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
    #define NOMINMAX
    #endif
    #ifndef NOGDI
    #define NOGDI
    #endif
    #include <windows.h>
#else
    #include <csignal>
    #include <fcntl.h>
    #include <spawn.h>
    #include <sys/wait.h>
    #include <unistd.h>
    extern char** environ;
#endif

namespace speech {

    namespace fs = std::filesystem;

    struct SpeedOption {

        const char* label;
        float factor;

    };

    inline const std::vector<SpeedOption>& Speeds() {

        static const std::vector<SpeedOption> speeds = {
            {".75x", .75}, {"1x", 1.0}, {"1.5x", 1.5}, {"2x", 2.0}};
            return speeds;

    }

    inline void ReplaceAll(std::string& s, const std::string& from, const std::string& to) {

        for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size()) {

            s.replace(at, from.size(), to);

        }

    }

    inline std::string ForSpeech(const std::string& text) {

        std::string s = text;
        ReplaceAll(s, "\\frac{", " fraction ");
        ReplaceAll(s, "}{", " over ");
        ReplaceAll(s, "\\div", " divided by ");
        ReplaceAll(s, "\\times", " times ");
        ReplaceAll(s, "\\cdot", " times ");
        ReplaceAll(s, "^{", " to the power of ");
        ReplaceAll(s, "_{", " sub ");
        ReplaceAll(s, "=", " equals ");

        std::string out;
        bool lineStart = true;

        for (size_t i = 0; i < s.size(); i++) {

            char c = s[i];

            if (c == '\n') {

                out += ".\n";
                lineStart = true;
                continue;

            }

            if (lineStart && (c == '#' || c == '>' || c == ' ')) {

                continue;

            }

            lineStart = false;

            if (c == '*' || c == '`' || c == '\\' || c == '{' || c == '}' || c == '_' || c == '[' || c == ']' || c == '~') {

                out += ' ';

            } else {

                out += c;

            }

        }

        return out;

    }

    inline fs::path TempFile() {

        return fs::temp_directory_path() / "tracknote_speech.txt";

    }

    inline fs::path LogFile() {

        return fs::temp_directory_path() / "tracknote_speech_log.txt";

    }

    inline std::string& LastErrRef() {

        static std::string e;
        return e;

    }

    inline std::string LastError() {

        return LastErrRef();

    }

    inline std::string ReadLog() {

        std::ifstream in(LogFile(), std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

        if (text.size() > 300) {

            text = text.substr(0, 300);

        }

        return text;

    }

    #if defined(_WIN32)

        inline HANDLE& Child() {

            static HANDLE h = nullptr;
            return h;

        }

        inline int WinRate(float factor) {

            return std::clamp(static_cast<int>(factor >= 1.0 ? (factor - 1.0) * 7.0 + .5 : (factor - 1.0) * 8.0 - .5), -10, 10);

        }

        inline bool Available() {

            return true;

        }

        inline bool Start(const fs::path& file, float factor) {

            std::wstring path = file.wstring();
            std::wstring quoted;

            for (wchar_t c : path) {

                quoted += c;

                if (c == L'\'') {

                    quoted += L'\'';

                }

            }

            std::wstring command =
                L"powershell.exe -NoProfile -NonInteractive -Command \""
                L"Add-Type -AssemblyName System.Speech; "
                L"$s = New-Object System.Speech.Synthesis.SpeechSynthesizer; "
                L"$s.Rate = " + std::to_wstring(WinRate(factor)) +
                    L"; $s.Speak([IO.File]::ReadAllText('" + quoted + L"', [Text.Encoding]::UTF8))\"";

            SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
            HANDLE log = CreateFileW(LogFile().wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdInput = nul;
            si.hStdOutput = log;
            si.hStdError = log;
            PROCESS_INFORMATION pi{};

            BOOL ok = CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);

            if (log != INVALID_HANDLE_VALUE) {

                CloseHandle(log);

            }

            if (nul != INVALID_HANDLE_VALUE) {

                CloseHandle(nul);

            }

            if (!ok) {

                return false;

            }

            CloseHandle(pi.hThread);
            Child() = pi.hProcess;

            return true;

        }

        inline bool IsSpeaking() {

            if (!Child()) {

                return false;

            }

            if (WaitForSingleObject(Child(), 0) == WAIT_TIMEOUT) {

                return true;

            }

            DWORD code = 0;
            GetExitCodeProcess(Child(), &code);
            CloseHandle(Child());
            Child() = nullptr;

            std::string log = ReadLog();

            if (code != 0 || !log.empty()) {

                LastErrRef() = "The speech engine stopped (code " + std::to_string(code) + "): " + (log.empty() ? "no message" : log);

            }

            return false;

        }

        inline void Stop() {

            if (!Child()) {

                return;

            }

            TerminateProcess(Child(), 0);
            CloseHandle(Child());
            Child() = nullptr;

        }

    #else

        inline pid_t& Child() {

            static pid_t pid = 0;
            return pid;

        }

        inline std::string OnPath(const char* name) {

            const char* path = std::getenv("PATH");

            if (!path) {

                return "";

            }

            std::string all = path;
            size_t from = 0;

            while (from <= all.size()) {

                size_t to = all.find(':', from);

                if (to == std::string::npos) {

                    to = all.size();

                }

                fs::path candidate = fs::path(all.substr(from, to - from)) / name;
                std::error_code ec;

                if (fs::exists(candidate, ec) && access(candidate.c_str(), X_OK) == 0) {

                    return candidate.string();

                }

                from = to + 1;

            }

            return "";

        }

        inline bool Available() {

            #if defined(__APPLE__)

                return !OnPath("say").empty();

            #else

                return !OnPath("espeak-ng").empty() || !OnPath("espeak").empty();

            #endif


        }

        inline bool Start(const fs::path& file, float factor) {

            std::vector<std::string> args;
            int wpm = static_cast<int>(175 * factor + .5);

            #if defined(__APPLE__)

                args = {"say", "-r", std::to_string(wpm), "-f", file.string()};

            #else

                args = {OnPath("espeak-ng").empty() ? "espeak" : "espeak-ng", "-s", std::to_string(wpm), "-f", file.string()};

            #endif

                std::vector<char*> argv;

                for (std::string& arg : args) {

                    argv.push_back(arg.data());

                }

                argv.push_back(nullptr);
                posix_spawn_file_actions_t actions;
                posix_spawn_file_actions_init(&actions);
                posix_spawn_file_actions_addopen(&actions, 1, LogFile().c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
                posix_spawn_file_actions_adddup2(&actions, 1, 2);
                pid_t pid = 0;
                int rc = posix_spawnp(&pid, argv[0], &actions, nullptr, argv.data(), environ);
                posix_spawn_file_actions_destroy(&actions);

                if (rc != 0) {

                    return false;

                }

                Child() = pid;
                return true;

        }

        inline bool IsSpeaking() {

            if (Child() <= 0) {

                return false;

            }

            int status = 0;

            if (waitpid(Child(), &status, WNOHANG) == 0) {

                return true;

            }

            Child() = 0;

            std::string log = ReadLog();

            if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || !log.empty()) {

                speech::LastErrRef() = "The speech engine stopped: " + (log.empty() ? std::string("no message") : log);

            }

            return false;

        }

        inline void Stop() {

            if (Child() <= 0) {

                return;

            }

            kill(Child(), SIGTERM);

            int status = 0;

            waitpid(Child(), &status, 0);
            Child() = 0;

        }

    #endif

    inline std::string Speak(const std::string& text, float factor) {

        Stop();
        LastErrRef().clear();
        std::string spoken = ForSpeech(text);

        if (spoken.find_first_not_of(" \t\r\n.") == std::string::npos) {

            return "Nothing to read";

        }

        if (!Available()) {

            #if defined(__APPLE__) || defined(_WIN32)

                return "Speech isn't available on this computer";

            #else

                return "Install espeak-ng to have note read aloud (for example: sudo apt install espeak-ng)";

            #endif

        }
        {
            std::ofstream out(TempFile(), std::ios::binary | std::ios::trunc);

            if (!out) {
                return "Couldn't write the temporary file";
            }

            #if defined(_WIN32)

                out << "\xEF\xBB\xBF";

            #endif

            out << spoken;
            out.close();

        }

        return Start(TempFile(), factor) ? "" : "Couldn't start speaking engine";

    }

}

#endif //TRACKNOTE_SPEECH_H