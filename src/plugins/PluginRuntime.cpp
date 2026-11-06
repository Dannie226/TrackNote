#include "plugins/PluginRuntime.hpp"
#include "plugins/DependencyResolver.hpp"

#include <algorithm>
#include <filesystem>
#include <map>

namespace fs = std::filesystem;

PluginRuntime::PluginRuntime(PluginHost& host, PluginLimits limits)
    : host(host), limits(limits) {}

PluginRuntime::~PluginRuntime() { Unload(); }

void PluginRuntime::Unload() {
    // Plugins that depend on others go first, so nothing calls into a
    // plugin that's already gone
    while (!loaded.empty()) {
        loaded.pop_back();
    }
    found.clear();
    pluginFor.clear();
}

void PluginRuntime::LoadFolder(const std::string& path) {
    Unload();

    std::error_code error;
    std::vector<fs::path> folders;
    for (fs::directory_iterator it(fs::u8path(path), error), end;
         !error && it != end; it.increment(error)) {
        if (it->is_directory(error)) {
            folders.push_back(it->path());
        }
    }
    std::sort(folders.begin(), folders.end());
    if (folders.size() > kMaxPlugins) {
        folders.resize(kMaxPlugins);
    }

    // Read and check every manifest. Valid ones go on to the resolver
    std::vector<PluginManifest> valid;
    std::vector<size_t> foundFor; // for each of valid, its index in found
    for (const fs::path& folder : folders) {
        PluginInfo info;
        info.folder = folder.u8string();
        ManifestProblems problems;
        fs::path manifestPath = folder / "plugin.json";
        if (!fs::exists(manifestPath, error)) {
            problems.errors.push_back("No plugin.json in the folder");
        } else if (ReadManifestFile(manifestPath.u8string(), info.manifest,
                                    problems)) {
            ValidateManifest(info.manifest, problems);
        }
        info.problems = problems.errors;
        info.warnings = problems.warnings;
        if (info.problems.empty()) {
            valid.push_back(info.manifest);
            foundFor.push_back(found.size());
        }
        found.push_back(std::move(info));
    }
    pluginFor.assign(found.size(), nullptr);

    LoadPlan plan = ResolveLoadOrder(valid);
    for (const auto& [index, reason] : plan.failed) {
        found[foundFor[index]].problems.push_back(reason);
    }

    std::map<std::string, LuaPlugin*> running;
    for (size_t index : plan.order) {
        PluginInfo& info = found[foundFor[index]];
        // The resolver only knows manifests. A dependency can still fail
        // when its Lua runs
        std::map<std::string, LuaPlugin*> dependencies;
        for (const auto& entry : info.manifest.dependencies) {
            auto dependency = running.find(entry.first);
            if (dependency == running.end()) {
                info.problems.push_back("Needs \"" + entry.first +
                                        "\", which failed to load");
                break;
            }
            dependencies[entry.first] = dependency->second;
        }
        if (!info.problems.empty()) {
            continue;
        }

        auto plugin = std::make_unique<LuaPlugin>(info.manifest, info.folder,
                                                  host, limits);
        if (!plugin->Load(dependencies)) {
            info.problems.push_back(plugin->Problem());
            continue;
        }
        info.running = true;
        running[info.manifest.id] = plugin.get();
        pluginFor[foundFor[index]] = plugin.get();
        loaded.push_back(std::move(plugin));
    }
}

std::vector<PluginInfo> PluginRuntime::Plugins() const {
    std::vector<PluginInfo> plugins = found;
    for (size_t i = 0; i < plugins.size(); i++) {
        if (pluginFor[i] && pluginFor[i]->IsDisabled()) {
            plugins[i].running = false;
            plugins[i].problems.push_back(pluginFor[i]->Problem());
        }
    }
    return plugins;
}

std::vector<PluginCommand> PluginRuntime::Commands() const {
    std::vector<PluginCommand> commands;
    for (const auto& plugin : loaded) {
        if (plugin->IsDisabled()) {
            continue;
        }
        for (const std::string& name : plugin->Commands()) {
            commands.push_back({plugin->Manifest().id, name});
        }
    }
    return commands;
}

LuaPlugin* PluginRuntime::Find(const std::string& id) const {
    for (const auto& plugin : loaded) {
        if (plugin->Manifest().id == id) {
            return plugin.get();
        }
    }
    return nullptr;
}

bool PluginRuntime::RunCommand(const std::string& pluginId,
                               const std::string& name) {
    LuaPlugin* plugin = Find(pluginId);
    if (!plugin) {
        host.Log(pluginId, PluginLogLevel::Error,
                 "No running plugin has the id \"" + pluginId + "\"");
        return false;
    }
    host.BeginEdit(pluginId);
    bool ok = plugin->RunCommand(name);
    host.EndEdit(pluginId);
    return ok;
}
