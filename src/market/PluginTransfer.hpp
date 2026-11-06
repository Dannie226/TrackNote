#pragma once

#include "market/PluginListing.hpp"
#include "plugins/PluginIntegrity.hpp"
#include "plugins/PluginManifest.hpp"
#include "server/Server.hpp"

#include <cstdint>
#include <string>
#include <vector>

/*
 * Downloads a market plugin from its owner's account. Fills download
 * with the bytes, the listing's id and the SHA-256 the server keeps for
 * it, so App::ImportPlugin checks the bytes against it before installing.
 * The market doesn't list versions, so the version is the one in the
 * package's plugin.json. Returns why it failed, or empty if it worked
 */
std::string DownloadPlugin(const ServerClient& server,
                           const PluginListing& listing,
                           DownloadedPlugin& download);

/*
 * An installed plugin's folder as the files of a package, in the same
 * limits a download is checked against. Hidden files like .DS_Store are
 * left out. Returns why it can't, or empty if it worked
 */
std::string ReadPluginFolder(const std::string& folder,
                             std::vector<PluginFile>& files);

/*
 * Uploads a package (PackPluginArchive) to the market under the
 * manifest's id, which is what the market lists and what the importer
 * checks. Uploading the same id again replaces it. Returns why it
 * failed, or empty if it worked
 */
std::string UploadPlugin(const ServerClient& server,
                         const PluginManifest& manifest,
                         const std::vector<uint8_t>& package);

/*
 * The server sends a plugin's SHA-256 as base64url, the importer wants
 * 64 hex characters. Empty if it isn't a SHA-256
 */
std::string ChecksumHex(const std::string& base64url);
