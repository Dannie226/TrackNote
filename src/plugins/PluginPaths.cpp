#include "plugins/PluginPaths.hpp"

#include "settings/AppPaths.hpp"

#include <filesystem>

namespace fs = std::filesystem;

std::string DefaultPluginsFolder() {
    std::string chosen = EnvironmentPath("TRACKNOTE_PLUGINS");
    if (!chosen.empty()) {
        return chosen;
    }
    std::string base = AppDataFolder();
    if (base.empty()) {
        return "";
    }
    return (fs::u8path(base) / "plugins").u8string();
}
