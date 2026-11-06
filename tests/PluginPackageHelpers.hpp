#pragma once

// Builds downloaded plugin packages for the integrity and importer tests

#include "plugins/PluginIntegrity.hpp"
#include "plugins/Sha256.hpp"

#include <string>
#include <vector>

inline PluginFile TextFile(const std::string& path, const std::string& text) {
    return {path, std::vector<uint8_t>(text.begin(), text.end())};
}

inline std::string ManifestText(const std::string& id,
                                const std::string& version = "1.0.0",
                                const std::string& extra = "") {
    return "{\"id\": \"" + id + "\", \"name\": \"Plugin " + id +
           "\", \"version\": \"" + version + "\", \"apiVersion\": 1" + extra +
           "}";
}

// A good plugin: plugin.json, main.lua and one file in a folder
inline std::vector<PluginFile> GoodFiles(const std::string& id = "stamp-kit",
                                         const std::string& version = "1.0.0") {
    return {TextFile("plugin.json", ManifestText(id, version)),
            TextFile("main.lua", "-- " + id + "\n"),
            TextFile("lib/helpers.lua", "return {}\n")};
}

// A download of these files whose checksum is right, as the marketplace
// would list it
inline DownloadedPlugin Download(const std::vector<PluginFile>& files,
                                 const std::string& id = "stamp-kit",
                                 const std::string& version = "1.0.0") {
    DownloadedPlugin download;
    download.id = id;
    download.version = version;
    download.data = PackPluginArchive(files);
    download.sha256 = Sha256Hex(download.data);
    return download;
}

// A download of any bytes, whose checksum is right. For packages that
// PackPluginArchive wouldn't write
inline DownloadedPlugin DownloadOfBytes(const std::vector<uint8_t>& bytes,
                                        const std::string& id = "stamp-kit",
                                        const std::string& version = "1.0.0") {
    DownloadedPlugin download;
    download.id = id;
    download.version = version;
    download.data = bytes;
    download.sha256 = Sha256Hex(bytes);
    return download;
}
