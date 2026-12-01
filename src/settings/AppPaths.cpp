#include "settings/AppPaths.hpp"

#include <cstdlib>
#include <filesystem>

namespace fs = std::filesystem;

std::string EnvironmentPath(const char* name) {
#ifdef _WIN32
    std::wstring wide(name, name + std::char_traits<char>::length(name));
    const wchar_t* value = _wgetenv(wide.c_str());
    return value && *value ? fs::path(value).u8string() : std::string();
#else
    const char* value = std::getenv(name);
    return value && *value ? std::string(value) : std::string();
#endif
}

std::string AppDataFolder() {
#if defined(_WIN32)
    fs::path base = fs::u8path(EnvironmentPath("APPDATA"));
#elif defined(__APPLE__)
    std::string home = EnvironmentPath("HOME");
    fs::path base = home.empty() ? fs::path()
                                 : fs::u8path(home) /
                                       "Library/Application Support";
#else
    fs::path base = fs::u8path(EnvironmentPath("XDG_DATA_HOME"));
    if (base.empty()) {
        std::string home = EnvironmentPath("HOME");
        base = home.empty() ? fs::path() : fs::u8path(home) / ".local/share";
    }
#endif
    if (base.empty()) {
        return "";
    }
    return (base / "TrackNote").u8string();
}
