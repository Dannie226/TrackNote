#pragma once

#include <map>
#include <string>
#include <vector>

/*
 * What a plugin's plugin.json says about it.
 * PluginFormat.md is the spec plugin authors follow
 */
struct PluginManifest {
    std::string id;
    std::string name;
    std::string version;
    int apiVersion = 0;
    std::string main = "main.lua"; // relative to the plugin's folder
    std::string author;
    std::string description;
    std::string homepage;
    // Plugin id to the versions that work, like ">=1.2.0"
    std::map<std::string, std::string> dependencies;
};

struct ManifestProblems {
    std::vector<std::string> errors;   // the plugin can't load
    std::vector<std::string> warnings; // it loads, but something looks off
};

/*
 * Reads plugin.json text into the manifest.
 * Checks that the text is JSON and that each field has the right type.
 * Returns false when a required field is missing or any field has the
 * wrong type, with every reason in problems.errors so an author can fix
 * them all at once. Unknown fields only add a warning, since a typo like
 * "dependancies" would otherwise be silently ignored.
 * The values themselves (id characters, version numbers) are checked
 * separately, once all plugins are read
 */
bool ParseManifest(const std::string& text, PluginManifest& manifest,
                   ManifestProblems& problems);

/*
 * ParseManifest on the file at path, which is UTF-8.
 * Files over kMaxManifestBytes aren't read
 */
bool ReadManifestFile(const std::string& path, PluginManifest& manifest,
                      ManifestProblems& problems);

// Far bigger than any real manifest, so a huge file isn't read in full
constexpr unsigned kMaxManifestBytes = 64 * 1024;
