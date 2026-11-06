#include "plugins/PluginPaths.hpp"

#include <cstdlib>
#include <filesystem>

namespace fs = std::filesystem;

namespace {

/*
 * An environment variable as a path, empty when it isn't set. On Windows
 * it's read as UTF-16, since getenv mangles names outside the code page
 */
fs::path Environment(const char* name) {
#ifdef _WIN32
    std::wstring wide(name, name + std::char_traits<char>::length(name));
    const wchar_t* value = _wgetenv(wide.c_str());
    return value && *value ? fs::path(value) : fs::path();
#else
    const char* value = std::getenv(name);
    return value && *value ? fs::path(value) : fs::path();
#endif
}

} // namespace

std::string DefaultPluginsFolder() {
    fs::path chosen = Environment("TRACKNOTE_PLUGINS");
    if (!chosen.empty()) {
        return chosen.u8string();
    }

#if defined(_WIN32)
    fs::path base = Environment("APPDATA");
#elif defined(__APPLE__)
    fs::path home = Environment("HOME");
    fs::path base = home.empty() ? home : home / "Library/Application Support";
#else
    fs::path base = Environment("XDG_DATA_HOME");
    if (base.empty()) {
        fs::path home = Environment("HOME");
        base = home.empty() ? home : home / ".local/share";
    }
#endif
    if (base.empty()) {
        return "";
    }
    return (base / "TrackNote" / "plugins").u8string();
}
