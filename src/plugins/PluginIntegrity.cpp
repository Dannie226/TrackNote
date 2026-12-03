#include "plugins/PluginIntegrity.hpp"
#include "plugins/Sha256.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>

namespace {

// Reads little-endian numbers and byte runs without going past the end
class Reader {
public:
    Reader(const uint8_t* data, size_t size) : at(data), left(size) {}

    size_t Left() const { return left; }

    bool U16(uint32_t& value) {
        if (left < 2) {
            return false;
        }
        value = uint32_t(at[0]) | (uint32_t(at[1]) << 8);
        Skip(2);
        return true;
    }

    bool U32(uint32_t& value) {
        if (left < 4) {
            return false;
        }
        value = uint32_t(at[0]) | (uint32_t(at[1]) << 8) |
                (uint32_t(at[2]) << 16) | (uint32_t(at[3]) << 24);
        Skip(4);
        return true;
    }

    // The next count bytes, or null when fewer are left
    const uint8_t* Bytes(size_t count) {
        if (left < count) {
            return nullptr;
        }
        const uint8_t* start = at;
        Skip(count);
        return start;
    }

private:
    void Skip(size_t count) {
        at += count;
        left -= count;
    }

    const uint8_t* at;
    size_t left;
};

void Put16(std::vector<uint8_t>& out, uint32_t value) {
    out.push_back(uint8_t(value));
    out.push_back(uint8_t(value >> 8));
}

void Put32(std::vector<uint8_t>& out, uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
        out.push_back(uint8_t(value >> shift));
    }
}

std::string Lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return text;
}

bool IsSha256Hex(const std::string& text) {
    return text.size() == 64 &&
           std::all_of(text.begin(), text.end(),
                       [](unsigned char c) { return std::isxdigit(c) != 0; });
}

// Checks every file's path and size, and that no two paths are one file
bool CheckFiles(const std::vector<PluginFile>& files, std::string& error) {
    if (files.empty()) {
        error = "The plugin package has no files in it";
        return false;
    }
    if (files.size() > kMaxPluginFiles) {
        error = "The plugin package has too many files (more than " +
                std::to_string(kMaxPluginFiles) + ")";
        return false;
    }
    std::set<std::string> seen;
    for (const PluginFile& file : files) {
        if (!IsSafePluginPath(file.path)) {
            error = "The plugin package has a file with an unsafe path: \"" +
                    file.path.substr(0, 60) + "\"";
            return false;
        }
        if (file.bytes.size() > kMaxPluginFileBytes) {
            error = "\"" + file.path + "\" in the plugin package is too big";
            return false;
        }
        if (!seen.insert(Lower(file.path)).second) {
            error = "The plugin package has \"" + file.path + "\" twice";
            return false;
        }
    }
    return true;
}

} // namespace

bool IsSafePluginPath(const std::string& path) {
    if (path.empty() || path.size() > kMaxPluginPathBytes) {
        return false;
    }
    size_t start = 0;
    while (start <= path.size()) {
        size_t end = path.find('/', start);
        if (end == std::string::npos) {
            end = path.size();
        }
        std::string name = path.substr(start, end - start);
        if (name.empty() || name == "." || name == ".." || name.back() == '.' ||
            name.back() == ' ') {
            return false;
        }
        start = end + 1;
    }
    for (unsigned char c : path) {
        if (c < 0x20 || c == 0x7F || c == '\\' || c == ':') {
            return false;
        }
    }
    return true;
}

bool UnpackPluginArchive(const std::vector<uint8_t>& data,
                         std::vector<PluginFile>& files, std::string& error) {
    files.clear();
    Reader reader(data.data(), data.size());

    const uint8_t* magic = reader.Bytes(4);
    if (!magic || std::memcmp(magic, "TNPK", 4) != 0) {
        error = "The download isn't a TrackNote plugin package";
        return false;
    }
    uint32_t version = 0;
    uint32_t count = 0;
    if (!reader.U32(version) || !reader.U32(count)) {
        error = "The plugin package is cut short";
        return false;
    }
    if (version != 1) {
        error = "The plugin package uses a newer format (" +
                std::to_string(version) + "). Update TrackNote";
        return false;
    }
    if (count == 0 || count > kMaxPluginFiles) {
        error = "The plugin package lists a bad number of files";
        return false;
    }

    for (uint32_t i = 0; i < count; i++) {
        uint32_t pathSize = 0;
        uint32_t dataSize = 0;
        const uint8_t* path = nullptr;
        bool ok = reader.U16(pathSize) && pathSize <= kMaxPluginPathBytes &&
                  (path = reader.Bytes(pathSize)) && reader.U32(dataSize);
        if (!ok) {
            error = "The plugin package is damaged";
            return false;
        }
        // Checked against the limit and what's left before anything is
        // allocated
        if (dataSize > kMaxPluginFileBytes) {
            error = "A file in the plugin package is too big";
            return false;
        }
        if (dataSize > reader.Left()) {
            error = "The plugin package is damaged or cut short";
            return false;
        }
        const uint8_t* bytes = reader.Bytes(dataSize);
        PluginFile file;
        file.path.assign(reinterpret_cast<const char*>(path), pathSize);
        file.bytes.assign(bytes, bytes + dataSize);
        files.push_back(std::move(file));
    }
    if (reader.Left() != 0) {
        error = "The plugin package has extra data after its last file";
        files.clear();
        return false;
    }
    return true;
}

std::vector<uint8_t> PackPluginArchive(const std::vector<PluginFile>& files) {
    std::vector<uint8_t> out = {'T', 'N', 'P', 'K'};
    Put32(out, 1);
    Put32(out, static_cast<uint32_t>(files.size()));
    for (const PluginFile& file : files) {
        Put16(out, static_cast<uint32_t>(file.path.size()));
        out.insert(out.end(), file.path.begin(), file.path.end());
        Put32(out, static_cast<uint32_t>(file.bytes.size()));
        out.insert(out.end(), file.bytes.begin(), file.bytes.end());
    }
    return out;
}

bool VerifyChecksum(const DownloadedPlugin& download, std::string& error) {
    if (!IsSha256Hex(download.sha256)) {
        error = "The marketplace didn't give a valid checksum for this "
                "plugin, so it can't be checked";
        return false;
    }
    if (Lower(download.sha256) != Sha256Hex(download.data)) {
        error = "The download is corrupted: its checksum doesn't match";
        return false;
    }
    return true;
}

bool VerifyDownloadedPlugin(const DownloadedPlugin& download,
                            const PluginUnpacker& unpack, VerifiedPlugin& out,
                            std::string& error) {
    out = VerifiedPlugin();

    if (download.data.empty()) {
        error = "The download is empty";
        return false;
    }
    if (download.data.size() > kMaxPluginDownloadBytes) {
        error = "The download is too big to be a plugin";
        return false;
    }
    if (!VerifyChecksum(download, error)) {
        return false;
    }

    std::vector<PluginFile> files;
    if (!unpack(download.data, files, error)) {
        if (error.empty()) {
            error = "The download couldn't be unpacked";
        }
        return false;
    }
    if (!CheckFiles(files, error)) {
        return false;
    }

    auto manifestFile =
        std::find_if(files.begin(), files.end(), [](const PluginFile& file) {
            return file.path == "plugin.json";
        });
    if (manifestFile == files.end()) {
        error = "The plugin has no plugin.json";
        return false;
    }
    if (manifestFile->bytes.size() > kMaxManifestBytes) {
        error = "The plugin's plugin.json is too big";
        return false;
    }

    PluginManifest manifest;
    ManifestProblems problems;
    std::string text(manifestFile->bytes.begin(), manifestFile->bytes.end());
    bool ok = ParseManifest(text, manifest, problems) &&
              ValidateManifest(manifest, problems);
    if (!ok) {
        error = "The plugin's plugin.json isn't valid";
        for (const std::string& problem : problems.errors) {
            error += "\n" + problem;
        }
        return false;
    }

    if (manifest.id != download.id) {
        error = "The plugin is \"" + manifest.id + "\", not the \"" +
                download.id + "\" that was listed";
        return false;
    }
    if (manifest.version != download.version) {
        error = "The plugin is version " + manifest.version + ", not the " +
                download.version + " that was listed";
        return false;
    }
    bool hasMain =
        std::any_of(files.begin(), files.end(), [&](const PluginFile& file) {
            return file.path == manifest.main;
        });
    if (!hasMain) {
        error = "The plugin's main file \"" + manifest.main +
                "\" isn't in the package";
        return false;
    }

    out.manifest = std::move(manifest);
    out.files = std::move(files);
    out.warnings = std::move(problems.warnings);
    return true;
}
