#pragma once

#include "plugins/LuaPlugin.hpp"
#include "plugins/PluginHost.hpp"
#include "plugins/PluginManifest.hpp"

#include <memory>
#include <string>
#include <vector>

struct PluginInfo {
    std::string folder;
    // As much as could be read. Empty fields when plugin.json was unreadable
    PluginManifest manifest;
    bool running = false;
    std::vector<std::string> problems; // why it isn't running
    std::vector<std::string> warnings;
};

struct PluginCommand {
    std::string pluginId;
    std::string name;
};

/*
 * Every installed plugin: finds them, works out which can load and in
 * what order, and runs their commands
 */
class PluginRuntime {
public:
    // At most this many plugin folders are read, in name order
    static constexpr size_t kMaxPlugins = 200;

    /*
     * The host must outlive the runtime
     */
    explicit PluginRuntime(PluginHost& host, PluginLimits limits = {});
    ~PluginRuntime();

    PluginRuntime(const PluginRuntime&) = delete;
    PluginRuntime& operator=(const PluginRuntime&) = delete;

    /*
     * Unloads every plugin, then loads each folder directly inside path
     * that it can, dependencies first. A missing path means no plugins
     */
    void LoadFolder(const std::string& path);
    void Unload();

    /*
     * Every plugin folder found, running or not, in folder name order.
     * A plugin turned off since loading shows its problem here
     */
    std::vector<PluginInfo> Plugins() const;

    // Commands of the plugins that are running, in load order
    std::vector<PluginCommand> Commands() const;

    /*
     * Runs a command between the host's BeginEdit and EndEdit. Errors
     * are logged to the host
     */
    bool RunCommand(const std::string& pluginId, const std::string& name);

private:
    LuaPlugin* Find(const std::string& id) const;

    PluginHost& host;
    PluginLimits limits;
    std::vector<PluginInfo> found;
    std::vector<LuaPlugin*> pluginFor; // for each of found, null if none
    std::vector<std::unique_ptr<LuaPlugin>> loaded; // in load order
};
