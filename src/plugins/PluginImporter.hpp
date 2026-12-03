#pragma once

#include "plugins/PluginIntegrity.hpp"
#include "plugins/PluginManifest.hpp"

#include <string>
#include <vector>

struct ImportResult {
    bool ok = false;
    // Why nothing was installed, in words fit to show the user
    std::string error;
    std::string folder; // the plugin's new folder, when ok
    PluginManifest manifest;
    std::vector<std::string> warnings;
};

/*
 * Installs a downloaded plugin into pluginsFolder (UTF-8), so the next
 * PluginRuntime::LoadFolder finds it. Either the whole plugin is
 * installed or nothing is: a download that fails VerifyDownloadedPlugin,
 * can't be written, or is for a plugin that's already installed leaves
 * the plugins folder exactly as it was.
 *
 * The files are written to a staging folder next to the plugins folder
 * (named like it, plus ".incoming", so the runtime never reads half a
 * plugin) and then moved into place in one step.
 * Doesn't load the plugin: App::ImportDownloadedPlugin does that
 */
ImportResult
ImportDownloadedPlugin(const DownloadedPlugin& download,
                       const std::string& pluginsFolder,
                       const PluginUnpacker& unpack = UnpackPluginArchive);

/*
 * True when a folder in pluginsFolder is the plugin with this id, or is
 * named after it. A plugin whose plugin.json can't be read still counts
 * by its folder name, since importing over it would replace it
 */
bool IsPluginInstalled(const std::string& pluginsFolder, const std::string& id);
