#pragma once

#include "plugins/PluginManifest.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

/*
 * Checks a downloaded plugin before anything of it touches the plugins
 * folder. Nothing here reads or writes files, so a bad download is just
 * dropped. PluginImporter installs what passes
 */

// One file of a plugin, as a path inside the plugin's folder and its bytes
struct PluginFile {
    std::string path; // like "main.lua" or "lib/stars.lua", always with '/'
    std::vector<uint8_t> bytes;
};

/*
 * What the download step hands over once every byte has arrived.
 * id, version and sha256 come from the marketplace listing, not from the
 * download, so a swapped or damaged file can't vouch for itself
 */
struct DownloadedPlugin {
    std::string id;
    std::string version;
    std::string sha256; // 64 hex characters, either case
    std::vector<uint8_t> data; // the package as downloaded
};

// Limits that keep a bad download from filling the disk or memory
constexpr size_t kMaxPluginDownloadBytes = 32u * 1024 * 1024;
constexpr size_t kMaxPluginFiles = 500;
constexpr size_t kMaxPluginFileBytes = 8u * 1024 * 1024;
constexpr size_t kMaxPluginPathBytes = 200;

/*
 * Turns a downloaded package into its files. Returns false with a reason
 * in error when the package can't be read. It only has to read the
 * format: VerifyDownloadedPlugin checks every path and size it returns,
 * so an unpacker can't sneak a file outside the plugin's folder
 */
using PluginUnpacker = std::function<bool(const std::vector<uint8_t>& data,
                                          std::vector<PluginFile>& files,
                                          std::string& error)>;

/*
 * The package format TrackNote reads unless another unpacker is given
 * (all numbers are little-endian):
 *   "TNPK"               4 bytes
 *   format version       u32, currently 1
 *   file count           u32
 *   for each file:
 *     path length        u16
 *     path               UTF-8, '/' between folders
 *     data length        u32
 *     data
 * and nothing after the last file. PackPluginArchive writes it, for the
 * upload side and for tests
 */
bool UnpackPluginArchive(const std::vector<uint8_t>& data,
                         std::vector<PluginFile>& files, std::string& error);
std::vector<uint8_t> PackPluginArchive(const std::vector<PluginFile>& files);

/*
 * True for a path that stays inside the plugin's folder: not empty, no
 * leading '/', no '\\' or ':', no ".", ".." or empty folder names, no
 * control characters, and no name ending in '.' or a space (Windows
 * drops those, so "a." would land on "a")
 */
bool IsSafePluginPath(const std::string& path);

/*
 * Checks the downloaded bytes against the listing's SHA-256. Fails when
 * the checksum is missing or malformed, since a download that can't be
 * checked isn't trusted
 */
bool VerifyChecksum(const DownloadedPlugin& download, std::string& error);

struct VerifiedPlugin {
    PluginManifest manifest;
    std::vector<PluginFile> files;
    std::vector<std::string> warnings;
};

/*
 * Everything that has to be true before installing, in order:
 *   1. the download isn't empty or over kMaxPluginDownloadBytes
 *   2. its SHA-256 matches the listing
 *   3. it unpacks, into at most kMaxPluginFiles files that each pass
 *      IsSafePluginPath, fit kMaxPluginFileBytes, and don't repeat a path
 *      (ignoring case, since macOS and Windows would overwrite)
 *   4. it has a plugin.json that passes ParseManifest and ValidateManifest
 *   5. that manifest's id and version are the listing's
 *   6. the manifest's main file is in the package
 * On false, error says the first thing wrong, in words fit to show the
 * user, and out is left empty
 */
bool VerifyDownloadedPlugin(const DownloadedPlugin& download,
                            const PluginUnpacker& unpack, VerifiedPlugin& out,
                            std::string& error);
