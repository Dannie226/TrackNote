#include "market/PluginTransfer.hpp"
#include "plugins/PluginImporter.hpp"
#include "plugins/Sha256.hpp"

#include "Check.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// The checksum the way the server sends it: SHA-256, as base64url
static std::string Base64Url(const std::string& hex) {
    static const char* kAlphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::vector<uint8_t> bytes;
    for (size_t i = 0; i + 1 < hex.size(); i += 2) {
        bytes.push_back(
            static_cast<uint8_t>(std::stoi(hex.substr(i, 2), nullptr, 16)));
    }
    std::string out;
    uint32_t bits = 0;
    int count = 0;
    for (uint8_t b : bytes) {
        bits = (bits << 8) | b;
        count += 8;
        while (count >= 6) {
            count -= 6;
            out += kAlphabet[(bits >> count) & 63];
        }
    }
    if (count > 0) {
        out += kAlphabet[(bits << (6 - count)) & 63];
    }
    return out;
}

/*
 * A market like Daniel's: an upload needs a token, is kept by owner and
 * name, and a download comes with its SHA-256 in a header
 */
struct FakeMarket {
    std::string user = "pedro@purdue.edu";
    std::map<std::string, std::string> stored; // "owner/name" to bytes
    std::vector<std::string> headers;          // of the last upload
    std::string lastGet;
    bool badChecksum = false;

    ServerClient Client() {
        ServerClient server;
        server.post = [](const std::string& path, const std::string&,
                         ServerResponse& out) {
            out = {path == "/upload/upload_token" ? 200L : 404L, "tok_123"};
            return true;
        };
        server.postWithHeaders = [this](const std::string& path,
                                        const std::string& body,
                                        const std::vector<std::string>& h,
                                        ServerResponse& out) {
            headers = h;
            std::string name;
            for (const std::string& line : h) {
                std::string prefix = "x-track-note-plugin-name: ";
                if (line.rfind(prefix, 0) == 0) {
                    name = line.substr(prefix.size());
                }
            }
            if (path != "/plugins/upload" || name.empty()) {
                out = {401, ""};
                return true;
            }
            stored[user + "/" + name] = body;
            out = {200, ""};
            return true;
        };
        server.get = [this](const std::string& path, ServerResponse& out) {
            lastGet = path;
            // The path's parts come escaped, like a browser sends them
            std::string prefix = "/plugins/get/";
            std::string rest = path.substr(prefix.size());
            size_t at;
            while ((at = rest.find("%40")) != std::string::npos) {
                rest.replace(at, 3, "@");
            }
            auto found = stored.find(rest);
            if (found == stored.end()) {
                out = {500, ""};
                return true;
            }
            std::vector<uint8_t> bytes(found->second.begin(),
                                       found->second.end());
            std::string sum = Base64Url(Sha256Hex(bytes));
            if (badChecksum) {
                sum[0] = sum[0] == 'A' ? 'B' : 'A';
            }
            out = {200, found->second, {{"x-track-note-plugin-checksum", sum}}};
            return true;
        };
        return server;
    }

    bool HasHeader(const std::string& line) const {
        for (const std::string& h : headers) {
            if (h == line) return true;
        }
        return false;
    }
};

struct TempFolder {
    fs::path path;
    TempFolder() {
        path = fs::temp_directory_path() /
               ("PluginTransferTests-" +
                std::to_string(std::random_device()()));
        fs::create_directories(path);
    }
    ~TempFolder() {
        std::error_code error;
        fs::remove_all(path, error);
    }
    void Write(const std::string& relative, const std::string& text) {
        fs::path file = path / relative;
        fs::create_directories(file.parent_path());
        std::ofstream(file, std::ios::binary) << text;
    }
};

static const char* kManifest =
    R"({"id": "stamp-kit", "name": "Stamp Kit", "version": "1.2.0",
        "apiVersion": 1, "description": "Stamps\nfor notes"})";

static void TestChecksumHex() {
    std::vector<uint8_t> data = {'h', 'i'};
    std::string hex = Sha256Hex(data);
    CHECK(ChecksumHex(Base64Url(hex)) == hex);
    CHECK(ChecksumHex("").empty());
    CHECK(ChecksumHex("not base64!").empty());
    CHECK(ChecksumHex(Base64Url(hex.substr(0, 62))).empty()); // too short
}

static void TestReadPluginFolder() {
    TempFolder folder;
    folder.Write("plugin.json", kManifest);
    folder.Write("main.lua", "-- stamps\n");
    folder.Write("lib/stars.lua", "return {}\n");
    folder.Write(".DS_Store", "junk");
    folder.Write(".git/config", "junk");
    std::vector<PluginFile> files;
    CHECK(ReadPluginFolder(folder.path.u8string(), files).empty());
    std::vector<std::string> paths;
    for (const PluginFile& file : files) {
        paths.push_back(file.path);
    }
    std::sort(paths.begin(), paths.end());
    // Hidden files stay home, and folders use /
    CHECK((paths == std::vector<std::string>{"lib/stars.lua", "main.lua",
                                             "plugin.json"}));
    CHECK(!ReadPluginFolder((folder.path / "missing").u8string(), files)
               .empty());
}

// Shared from one computer, installed on another, through the market
static void TestShareThenInstall() {
    TempFolder plugin;
    plugin.Write("plugin.json", kManifest);
    plugin.Write("main.lua", "-- stamps\n");
    plugin.Write("lib/stars.lua", "return {}\n");
    PluginManifest manifest;
    ManifestProblems problems;
    CHECK(ParseManifest(kManifest, manifest, problems));

    FakeMarket market;
    std::vector<PluginFile> files;
    CHECK(ReadPluginFolder(plugin.path.u8string(), files).empty());
    CHECK(UploadPlugin(market.Client(), manifest, PackPluginArchive(files))
              .empty());
    CHECK(market.HasHeader("x-track-note-upload-token: tok_123"));
    CHECK(market.HasHeader("x-track-note-plugin-name: stamp-kit"));
    // A header is one line, so the description's line break goes
    CHECK(market.HasHeader(
        "x-track-note-plugin-description: Stamps for notes"));

    PluginListing listing;
    listing.id = "stamp-kit";
    listing.author = "pedro@purdue.edu";
    DownloadedPlugin download;
    CHECK(DownloadPlugin(market.Client(), listing, download).empty());
    CHECK(market.lastGet == "/plugins/get/pedro%40purdue.edu/stamp-kit");
    CHECK(download.id == "stamp-kit" && download.version == "1.2.0");

    // The importer's own checks pass, and the plugin lands in the folder
    TempFolder installs;
    std::string pluginsFolder = (installs.path / "plugins").u8string();
    ImportResult result = ImportDownloadedPlugin(download, pluginsFolder);
    CHECK(result.ok);
    CHECK(result.error.empty());
    CHECK(IsPluginInstalled(pluginsFolder, "stamp-kit"));
    CHECK(fs::exists(fs::u8path(pluginsFolder) / "stamp-kit" / "lib" /
                     "stars.lua"));

    // A damaged download is caught by the checksum, and nothing installs
    market.badChecksum = true;
    CHECK(DownloadPlugin(market.Client(), listing, download).empty());
    TempFolder other;
    std::string otherFolder = (other.path / "plugins").u8string();
    CHECK(!ImportDownloadedPlugin(download, otherFolder).ok);
    CHECK(!IsPluginInstalled(otherFolder, "stamp-kit"));
}

static void TestDownloadFailures() {
    FakeMarket market;
    PluginListing listing;
    listing.id = "nothing-here";
    listing.author = "pedro@purdue.edu";
    DownloadedPlugin download;
    CHECK(!DownloadPlugin(market.Client(), listing, download).empty());

    // Without the checksum header the download isn't trusted
    ServerClient noSum;
    noSum.get = [](const std::string&, ServerResponse& out) {
        out = {200, "bytes"};
        return true;
    };
    market.stored["pedro@purdue.edu/nothing-here"] = "bytes";
    CHECK(!DownloadPlugin(noSum, listing, download).empty());

    listing.author.clear(); // a sample listing has no owner on the server
    CHECK(!DownloadPlugin(market.Client(), listing, download).empty());

    ServerClient offline;
    offline.get = [](const std::string&, ServerResponse&) { return false; };
    listing.author = "pedro@purdue.edu";
    CHECK(DownloadPlugin(offline, listing, download) ==
          "Couldn't reach the server");
}

static void TestUploadFailures() {
    PluginManifest manifest;
    CHECK(!UploadPlugin(FakeMarket().Client(), manifest, {}).empty()); // no id
    manifest.id = "stamp-kit";
    CHECK(!UploadPlugin(ServerClient(), manifest, {}).empty()); // signed out
    std::vector<uint8_t> huge(kMaxPluginDownloadBytes + 1);
    CHECK(!UploadPlugin(FakeMarket().Client(), manifest, huge).empty());
}

int main() {
    TestChecksumHex();
    TestReadPluginFolder();
    TestShareThenInstall();
    TestDownloadFailures();
    TestUploadFailures();
    return CheckResult("PluginTransferTests");
}
