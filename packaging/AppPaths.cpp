//
// Created by mt917 on 10/16/2026.
//

#include "AppPaths.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <shlobj.h>
#include <windows.h>
#endif

namespace {
#ifdef _WIN32
std::filesystem::path KnownFolder(const KNOWNFOLDERID& id) {
    std::filesystem::path result;
    PWSTR raw = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &raw))) {
        result = raw;
    }
    CoTaskMemFree(raw);
    return result;
}
#endif

std::filesystem::path MakeDir(std::filesystem::path dir) {
    if (dir.empty()) {
        dir = std::filesystem::current_path();
    }
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}
} // namespace

namespace AppPaths {

std::filesystem::path ExeDir() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH];
    DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        return std::filesystem::path(buf).parent_path();
    }
#endif
    return std::filesystem::current_path();
}

std::filesystem::path DataDir() {
#ifdef _WIN32
    return MakeDir(KnownFolder(FOLDERID_RoamingAppData) / "TrackNote");
#elif TRACK_LINUX
    return MakeDir(TRACK_LOCAL_DIR);
#else
    return MakeDir({}); // teammates: pick the right folder for your platform

#endif
}

std::filesystem::path NotesDir() {
#ifdef _WIN32
    return MakeDir(KnownFolder(FOLDERID_Documents) / "TrackNote");
#else
    return MakeDir({});
#endif
}

} // namespace AppPaths
