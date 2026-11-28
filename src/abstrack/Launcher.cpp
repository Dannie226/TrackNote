#include "abstrack/Launcher.hpp"
#include "../../packaging/AppPaths.hpp"

#include <filesystem>
#include <cstdlib>

#ifdef __APPLE__
#include "MacBundle/BundlePaths.hpp"
#endif

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <spawn.h>
#include <sys/wait.h>
extern char** environ;
#endif

// CMake sets this to where AbsTrackGui is built
#ifndef TRACKNOTE_ABSTRACK_APP
#define TRACKNOTE_ABSTRACK_APP ""
#endif

namespace {

void BringToFront() {
#ifdef _WIN32
    // Same title as the window made in abstrack/main.cpp
    HWND window = FindWindowW(nullptr, L"Absolute Tracking");
    if (window != nullptr) {
        if (IsIconic(window)) {
            ShowWindow(window, SW_RESTORE);
        }
        SetForegroundWindow(window);
    }
#endif
}

} // namespace

TrackingAppLauncher::~TrackingAppLauncher() {
#ifdef _WIN32
    // Only lets go of the handle, the app keeps running
    if (process != nullptr) {
        CloseHandle(process);
    }
#endif
}

bool TrackingAppLauncher::IsRunning() {
#ifdef _WIN32
    if (process == nullptr) {
        return false;
    }
    if (WaitForSingleObject(process, 0) == WAIT_TIMEOUT) {
        return true;
    }
    CloseHandle(process);
    process = nullptr;
    return false;
#else
    if (pid <= 0) {
        return false;
    }
    // Also collects the exit status so the closed app doesn't linger
    if (waitpid(pid, nullptr, WNOHANG) == 0) {
        return true;
    }
    pid = 0;
    return false;
#endif
}

bool TrackingAppLauncher::Open() {
    message.clear();
    if (IsRunning()) {
        BringToFront();
        return true;
    }

#ifdef __APPLE__
    // CMake copies it into the app bundle, next to TrackNote
    const std::filesystem::path path =
        MacBundle::ExecutableDir() / "AbsTrackGui";
#else
    // Running from the build folder: where CMake built it
    std::filesystem::path path =
        std::filesystem::u8path(TRACKNOTE_ABSTRACK_APP);
#ifdef _WIN32
    // Installed: AbsTrackGui.exe sits next to TrackNote.exe
    std::error_code beside;
    std::filesystem::path installed = AppPaths::ExeDir() / "AbsTrackGui.exe";
    if (std::filesystem::exists(installed, beside)) {
        path = installed;
    }
#endif
    if (const char* appdir = std::getenv("APPDIR"))
        path = std::filesystem::path(appdir) / "usr/libexec/abstrack/AbsTrackGui";
#endif
    std::error_code error;
    if (path.empty() || !std::filesystem::exists(path, error)) {
        message = "The absolute tracking app isn't built. Build the "
                  "AbsTrackGui target";
        return false;
    }

#ifdef _WIN32
    std::wstring commandLine = L"\"" + path.wstring() + L"\"";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(path.c_str(), commandLine.data(), nullptr, nullptr,
                        FALSE, 0, nullptr, path.parent_path().c_str(),
                        &startup, &info)) {
        message = "Couldn't start the absolute tracking app";
        return false;
    }
    CloseHandle(info.hThread);
    process = info.hProcess;
#else
    std::string program = path.string();
    char* argv[] = {program.data(), nullptr};
    pid_t child = 0;
    if (posix_spawn(&child, program.c_str(), nullptr, nullptr, argv,
                    environ) != 0) {
        message = "Couldn't start the absolute tracking app";
        return false;
    }
    pid = child;
#endif
    return true;
}
