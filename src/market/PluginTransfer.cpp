#include "market/PluginTransfer.hpp"

#include "account/CloudNotes.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

namespace fs = std::filesystem;

std::string ChecksumHex(const std::string& base64url) {
    static const std::string kAlphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::vector<uint8_t> bytes;
    uint32_t bits = 0;
    int count = 0;
    for (char c : base64url) {
        if (c == '=') {
            break;
        }
        size_t value = kAlphabet.find(c);
        if (value == std::string::npos) {
            return "";
        }
        bits = (bits << 6) | static_cast<uint32_t>(value);
        count += 6;
        if (count >= 8) {
            count -= 8;
            bytes.push_back(static_cast<uint8_t>(bits >> count));
        }
    }
    if (bytes.size() != 32) {
        return "";
    }
    static const char* kHex = "0123456789abcdef";
    std::string hex;
    for (uint8_t b : bytes) {
        hex += kHex[b >> 4];
        hex += kHex[b & 15];
    }
    return hex;
}

// The version in the package's plugin.json, or empty if it can't be read.
// Then the importer's own checks say what's wrong with it
static std::string PackageVersion(const std::vector<uint8_t>& data) {
    std::vector<PluginFile> files;
    std::string error;
    if (!UnpackPluginArchive(data, files, error)) {
        return "";
    }
    for (const PluginFile& file : files) {
        if (file.path == "plugin.json") {
            PluginManifest manifest;
            ManifestProblems problems;
            std::string text(file.bytes.begin(), file.bytes.end());
            ParseManifest(text, manifest, problems);
            return manifest.version;
        }
    }
    return "";
}

std::string DownloadPlugin(const ServerClient& server,
                           const PluginListing& listing,
                           DownloadedPlugin& download) {
    if (listing.author.empty() || listing.id.empty()) {
        return "That plugin isn't on the market";
    }
    ServerResponse response;
    std::string error = RequestError(
        server.get("/plugins/get/" + EscapePathPart(listing.author) + "/" +
                       EscapePathPart(listing.id),
                   response),
        response);
    if (!error.empty()) {
        return error;
    }
    auto checksum = response.headers.find("x-track-note-plugin-checksum");
    std::string hex = checksum == response.headers.end()
                          ? ""
                          : ChecksumHex(checksum->second);
    // Without it the download can't be checked, so it isn't used
    if (hex.empty()) {
        return "The server didn't say what the download should be, so it "
               "wasn't installed";
    }
    if (response.body.size() > kMaxPluginDownloadBytes) {
        return "The download is too big to be a plugin";
    }
    DownloadedPlugin out;
    out.id = listing.id;
    out.sha256 = hex;
    out.data.assign(response.body.begin(), response.body.end());
    out.version = PackageVersion(out.data);
    download = std::move(out);
    return "";
}

// Any folder or file name starting with a dot, like .DS_Store or .git
static bool IsHidden(const fs::path& relative) {
    for (const fs::path& part : relative) {
        std::string name = part.u8string();
        if (!name.empty() && name[0] == '.') {
            return true;
        }
    }
    return false;
}

std::string ReadPluginFolder(const std::string& folder,
                             std::vector<PluginFile>& files) {
    std::error_code error;
    fs::path root = fs::u8path(folder);
    std::vector<PluginFile> read;
    size_t total = 0;
    fs::recursive_directory_iterator it(root, error), end;
    if (error) {
        return "Couldn't open the plugin's folder";
    }
    for (; it != end; it.increment(error)) {
        if (error) {
            return "Couldn't read the plugin's folder";
        }
        fs::path relative = it->path().lexically_relative(root);
        if (IsHidden(relative)) {
            if (it->is_directory(error)) {
                it.disable_recursion_pending();
            }
            continue;
        }
        // Links could point outside the plugin, so they aren't sent
        if (it->is_symlink(error) || !it->is_regular_file(error)) {
            continue;
        }
        PluginFile file;
        file.path = relative.generic_u8string();
        if (!IsSafePluginPath(file.path)) {
            return "\"" + file.path + "\" can't be in a plugin";
        }
        uintmax_t size = it->file_size(error);
        if (error || size > kMaxPluginFileBytes) {
            return "\"" + file.path + "\" is too big";
        }
        total += static_cast<size_t>(size);
        if (read.size() >= kMaxPluginFiles ||
            total > kMaxPluginDownloadBytes) {
            return "The plugin has too many files, or they're too big";
        }
        std::ifstream in(it->path(), std::ios::binary);
        file.bytes.assign(std::istreambuf_iterator<char>(in),
                          std::istreambuf_iterator<char>());
        if (in.bad()) {
            return "Couldn't read \"" + file.path + "\"";
        }
        read.push_back(std::move(file));
    }
    files = std::move(read);
    return "";
}

std::string UploadPlugin(const ServerClient& server,
                         const PluginManifest& manifest,
                         const std::vector<uint8_t>& package) {
    if (!server.postWithHeaders) {
        return "Sign in to share plugins on the market";
    }
    if (manifest.id.empty() ||
        manifest.id.find_first_of("\r\n") != std::string::npos) {
        return "The plugin needs an id to go on the market";
    }
    if (package.size() > kMaxPluginDownloadBytes) {
        return "The plugin is too big for the market";
    }
    // A header ends at a line break, so the description is one line
    std::string description = manifest.description;
    for (char& c : description) {
        if (c == '\r' || c == '\n') {
            c = ' ';
        }
    }
    std::string token;
    std::string error = FetchUploadToken(server, token);
    if (!error.empty()) {
        return error;
    }
    std::vector<std::string> headers = {
        "x-track-note-upload-token: " + token,
        "x-track-note-plugin-name: " + manifest.id,
        "x-track-note-plugin-description: " + description,
    };
    ServerResponse response;
    return RequestError(
        server.postWithHeaders("/plugins/upload",
                               std::string(package.begin(), package.end()),
                               headers, response),
        response);
}
