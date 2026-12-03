#include "./OpenFolder.hpp"

#include <filesystem>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

// After windows.h, whose types and macros it uses. The blank line keeps
// clang-format's include sorting from moving it first
#include <shellapi.h>
#else
#include <spawn.h>
#include <sys/wait.h>
#include <thread>
extern char** environ;
#endif

bool OpenInFileManager(const std::string& folder) {
    std::filesystem::path path = std::filesystem::u8path(folder);
#ifdef _WIN32
    // Above 32 means it worked
    HINSTANCE result = ShellExecuteW(nullptr, L"open", path.c_str(), nullptr,
                                     nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(result) > 32;
#else
#ifdef __APPLE__
    const char* opener = "open";
#else
    const char* opener = "xdg-open";
#endif
    // Run directly, not through a shell, so the path can't be read as
    // shell syntax
    std::string program = opener;
    std::string argument = path.string();
    char* argv[] = {program.data(), argument.data(), nullptr};
    pid_t child = 0;
    if (posix_spawnp(&child, opener, nullptr, nullptr, argv, environ) != 0) {
        return false;
    }
    // Waited for off to the side, so it doesn't linger as a zombie
    // process. xdg-open can take a while to hand off to the file manager
    std::thread([child] { waitpid(child, nullptr, 0); }).detach();
    return true;
#endif
}
