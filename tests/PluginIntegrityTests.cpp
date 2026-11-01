// Checking a downloaded plugin: its checksum, its package, and what's in it

#include "./Check.hpp"
#include "./PluginPackageHelpers.hpp"
#include "plugins/PluginIntegrity.hpp"
#include "plugins/Sha256.hpp"

#include <string>

static std::string Sha(const std::string& text) {
    return Sha256Hex(reinterpret_cast<const uint8_t*>(text.data()), text.size());
}

static bool Contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

// True when verifying fails with a message holding part
static bool Rejects(const DownloadedPlugin& download, const std::string& part) {
    VerifiedPlugin verified;
    std::string error;
    bool ok = VerifyDownloadedPlugin(download, UnpackPluginArchive, verified,
                                     error);
    if (ok || !Contains(error, part)) {
        std::fprintf(stderr, "  wanted \"%s\", got ok=%d error=\"%s\"\n",
                     part.c_str(), ok, error.c_str());
        return false;
    }
    return verified.files.empty(); // nothing handed over on failure
}

static void TestSha256() {
    CHECK(Sha("") ==
          "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(Sha("abc") ==
          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(Sha("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(Sha(std::string(1000000, 'a')) ==
          "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

static void TestSafePaths() {
    CHECK(IsSafePluginPath("main.lua"));
    CHECK(IsSafePluginPath("lib/stars.lua"));
    CHECK(IsSafePluginPath("a/b/c/d.lua"));
    CHECK(IsSafePluginPath(".hidden"));
    CHECK(IsSafePluginPath("v1.2/file"));

    CHECK(!IsSafePluginPath(""));
    CHECK(!IsSafePluginPath("/etc/passwd"));
    CHECK(!IsSafePluginPath("../evil.lua"));
    CHECK(!IsSafePluginPath("lib/../../evil.lua"));
    CHECK(!IsSafePluginPath("lib/.."));
    CHECK(!IsSafePluginPath("./main.lua"));
    CHECK(!IsSafePluginPath("lib//main.lua"));
    CHECK(!IsSafePluginPath("lib/"));
    CHECK(!IsSafePluginPath("lib\\main.lua"));
    CHECK(!IsSafePluginPath("C:/Windows/x"));
    CHECK(!IsSafePluginPath("C:x"));
    CHECK(!IsSafePluginPath("main.lua."));
    CHECK(!IsSafePluginPath("main.lua "));
    CHECK(!IsSafePluginPath(std::string("a\0b", 3)));
    CHECK(!IsSafePluginPath("a\nb"));
    CHECK(!IsSafePluginPath(std::string(kMaxPluginPathBytes + 1, 'a')));
    CHECK(IsSafePluginPath(std::string(kMaxPluginPathBytes, 'a')));
}

static void TestArchiveRoundTrip() {
    std::vector<PluginFile> files = GoodFiles();
    files.push_back({"data.bin", {0, 1, 2, 255, 0}});
    files.push_back({"empty.lua", {}});

    std::vector<PluginFile> back;
    std::string error;
    CHECK(UnpackPluginArchive(PackPluginArchive(files), back, error));
    CHECK(error.empty());
    CHECK(back.size() == files.size());
    for (size_t i = 0; i < back.size() && i < files.size(); i++) {
        CHECK(back[i].path == files[i].path);
        CHECK(back[i].bytes == files[i].bytes);
    }
}

// Every way of cutting a package short must fail cleanly
static void TestTruncatedArchives() {
    std::vector<uint8_t> whole = PackPluginArchive(GoodFiles());
    for (size_t size = 0; size < whole.size(); size++) {
        std::vector<uint8_t> cut(whole.begin(), whole.begin() + size);
        std::vector<PluginFile> files;
        std::string error;
        if (UnpackPluginArchive(cut, files, error)) {
            std::fprintf(stderr, "  %zu of %zu bytes unpacked\n", size,
                         whole.size());
            CHECK(false);
        }
        CHECK(!error.empty());
    }
}

static void TestBadArchives() {
    std::vector<PluginFile> files;
    std::string error;

    std::vector<uint8_t> wrongMagic = PackPluginArchive(GoodFiles());
    wrongMagic[0] = 'X';
    CHECK(!UnpackPluginArchive(wrongMagic, files, error));
    CHECK(Contains(error, "isn't a TrackNote plugin package"));

    std::vector<uint8_t> newer = PackPluginArchive(GoodFiles());
    newer[4] = 2;
    CHECK(!UnpackPluginArchive(newer, files, error));
    CHECK(Contains(error, "newer format"));

    std::vector<uint8_t> trailing = PackPluginArchive(GoodFiles());
    trailing.push_back(0);
    CHECK(!UnpackPluginArchive(trailing, files, error));
    CHECK(Contains(error, "extra data"));
    CHECK(files.empty());

    CHECK(!UnpackPluginArchive(PackPluginArchive({}), files, error));

    // A file claiming to be 4 GB must not allocate anything
    std::vector<uint8_t> huge = {'T', 'N', 'P', 'K', 1, 0, 0, 0, 1, 0, 0, 0,
                                 1,   0,   'a', 0xFF, 0xFF, 0xFF, 0xFF};
    CHECK(!UnpackPluginArchive(huge, files, error));
    CHECK(files.empty());

    // A file count far beyond what the package could hold
    std::vector<uint8_t> manyFiles = {'T', 'N', 'P', 'K', 1, 0, 0, 0,
                                      0xFF, 0xFF, 0xFF, 0x7F};
    CHECK(!UnpackPluginArchive(manyFiles, files, error));
}

static void TestAcceptsGoodDownload() {
    VerifiedPlugin verified;
    std::string error;
    CHECK(VerifyDownloadedPlugin(Download(GoodFiles()), UnpackPluginArchive,
                                 verified, error));
    CHECK(error.empty());
    CHECK(verified.manifest.id == "stamp-kit");
    CHECK(verified.manifest.version == "1.0.0");
    CHECK(verified.files.size() == 3);

    // The listing's checksum may be written in capitals
    DownloadedPlugin upper = Download(GoodFiles());
    for (char& c : upper.sha256) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    CHECK(VerifyDownloadedPlugin(upper, UnpackPluginArchive, verified, error));

    // A main file somewhere else in the package
    std::vector<PluginFile> files = {
        TextFile("plugin.json",
                 ManifestText("stamp-kit", "1.0.0", ", \"main\": \"src/init.lua\"")),
        TextFile("src/init.lua", "")};
    CHECK(VerifyDownloadedPlugin(Download(files), UnpackPluginArchive,
                                 verified, error));
}

static void TestChecksum() {
    // Any change to the download, even one bit, is caught
    DownloadedPlugin flipped = Download(GoodFiles());
    flipped.data[flipped.data.size() / 2] ^= 0x01;
    CHECK(Rejects(flipped, "corrupted"));

    // A download that stopped early
    DownloadedPlugin cut = Download(GoodFiles());
    cut.data.resize(cut.data.size() - 10);
    CHECK(Rejects(cut, "corrupted"));

    // Bytes added on the end
    DownloadedPlugin longer = Download(GoodFiles());
    longer.data.push_back(0);
    CHECK(Rejects(longer, "corrupted"));

    DownloadedPlugin wrong = Download(GoodFiles());
    wrong.sha256 = std::string(64, '0');
    CHECK(Rejects(wrong, "corrupted"));

    // No checksum, or a malformed one, can't be checked, so isn't trusted
    DownloadedPlugin none = Download(GoodFiles());
    none.sha256.clear();
    CHECK(Rejects(none, "valid checksum"));
    DownloadedPlugin shortHash = Download(GoodFiles());
    shortHash.sha256.resize(10);
    CHECK(Rejects(shortHash, "valid checksum"));
    DownloadedPlugin notHex = Download(GoodFiles());
    notHex.sha256 = std::string(64, 'z');
    CHECK(Rejects(notHex, "valid checksum"));

    DownloadedPlugin empty;
    empty.id = "stamp-kit";
    empty.version = "1.0.0";
    empty.sha256 = Sha("");
    CHECK(Rejects(empty, "empty"));
}

static void TestTooBig() {
    DownloadedPlugin big;
    big.id = "stamp-kit";
    big.version = "1.0.0";
    big.data.assign(kMaxPluginDownloadBytes + 1, 'x');
    big.sha256 = Sha256Hex(big.data);
    CHECK(Rejects(big, "too big"));

    std::vector<PluginFile> files = GoodFiles();
    files.push_back({"big.bin", std::vector<uint8_t>(kMaxPluginFileBytes + 1)});
    CHECK(Rejects(Download(files), "too big"));
}

static void TestUnsafePaths() {
    const char* bad[] = {"../evil.lua", "/abs.lua", "lib/../../evil.lua",
                         "C:/evil.lua", "lib\\evil.lua"};
    for (const char* path : bad) {
        std::vector<PluginFile> files = GoodFiles();
        files.push_back(TextFile(path, "evil"));
        if (!Rejects(Download(files), "unsafe path")) {
            std::fprintf(stderr, "  path was %s\n", path);
            CHECK(false);
        }
    }
}

static void TestDuplicatePaths() {
    std::vector<PluginFile> files = GoodFiles();
    files.push_back(TextFile("main.lua", "second"));
    CHECK(Rejects(Download(files), "twice"));

    // macOS and Windows would write both to one file
    std::vector<PluginFile> cased = GoodFiles();
    cased.push_back(TextFile("MAIN.LUA", "second"));
    CHECK(Rejects(Download(cased), "twice"));
}

static void TestManifestProblems() {
    CHECK(Rejects(Download({TextFile("main.lua", "")}), "no plugin.json"));

    CHECK(Rejects(Download({TextFile("plugin.json", "{not json"),
                            TextFile("main.lua", "")}),
                  "isn't valid"));

    // Valid JSON, invalid values: reports the manifest's own reasons
    CHECK(Rejects(Download({TextFile("plugin.json",
                                     "{\"id\":\"X\",\"name\":\"n\","
                                     "\"version\":\"1.0.0\",\"apiVersion\":1}"),
                            TextFile("main.lua", "")},
                           "X"),
                  "isn't valid"));

    // Needs a newer TrackNote
    CHECK(Rejects(Download({TextFile("plugin.json",
                                     "{\"id\":\"stamp-kit\",\"name\":\"n\","
                                     "\"version\":\"1.0.0\",\"apiVersion\":99}"),
                            TextFile("main.lua", "")}),
                  "isn't valid"));

    // main reaching outside the folder
    CHECK(Rejects(Download({TextFile("plugin.json",
                                     ManifestText("stamp-kit", "1.0.0",
                                                  ", \"main\": \"../x.lua\"")),
                            TextFile("main.lua", "")}),
                  "isn't valid"));

    // A manifest far bigger than any real one
    std::string padding(kMaxManifestBytes + 1, ' ');
    CHECK(Rejects(Download({TextFile("plugin.json",
                                     ManifestText("stamp-kit") + padding),
                            TextFile("main.lua", "")}),
                  "too big"));

    CHECK(Rejects(Download({TextFile("plugin.json", ManifestText("stamp-kit"))}),
                  "main file \"main.lua\" isn't in the package"));
}

// The listing says what the download should be. A different plugin, or
// another version, isn't what the person asked for
static void TestMatchesListing() {
    DownloadedPlugin other = Download(GoodFiles("other-plugin"), "stamp-kit");
    CHECK(Rejects(other, "\"other-plugin\", not the \"stamp-kit\""));

    DownloadedPlugin version = Download(GoodFiles("stamp-kit", "2.0.0"),
                                        "stamp-kit", "1.0.0");
    CHECK(Rejects(version, "version 2.0.0, not the 1.0.0"));
}

// A different package format plugs in, and its files are held to the same rules
static void TestCustomUnpacker() {
    PluginUnpacker good = [](const std::vector<uint8_t>&,
                             std::vector<PluginFile>& files, std::string&) {
        files = GoodFiles();
        return true;
    };
    DownloadedPlugin download = DownloadOfBytes({'z', 'i', 'p'});
    VerifiedPlugin verified;
    std::string error;
    CHECK(VerifyDownloadedPlugin(download, good, verified, error));
    CHECK(verified.manifest.id == "stamp-kit");

    PluginUnpacker sneaky = [](const std::vector<uint8_t>&,
                               std::vector<PluginFile>& files, std::string&) {
        files = GoodFiles();
        files.push_back(TextFile("../../.bashrc", "evil"));
        return true;
    };
    CHECK(!VerifyDownloadedPlugin(download, sneaky, verified, error));
    CHECK(Contains(error, "unsafe path"));
    CHECK(verified.files.empty());

    // An unpacker that fails without saying why still gives a reason
    PluginUnpacker silent = [](const std::vector<uint8_t>&,
                               std::vector<PluginFile>&, std::string&) {
        return false;
    };
    CHECK(!VerifyDownloadedPlugin(download, silent, verified, error));
    CHECK(!error.empty());

    // The checksum is checked before the unpacker sees the bytes
    bool called = false;
    PluginUnpacker spy = [&](const std::vector<uint8_t>&,
                             std::vector<PluginFile>& files, std::string&) {
        called = true;
        files = GoodFiles();
        return true;
    };
    DownloadedPlugin damaged = download;
    damaged.data[0] ^= 1;
    CHECK(!VerifyDownloadedPlugin(damaged, spy, verified, error));
    CHECK(!called);
}

int main() {
    TestSha256();
    TestSafePaths();
    TestArchiveRoundTrip();
    TestTruncatedArchives();
    TestBadArchives();
    TestAcceptsGoodDownload();
    TestChecksum();
    TestTooBig();
    TestUnsafePaths();
    TestDuplicatePaths();
    TestManifestProblems();
    TestMatchesListing();
    TestCustomUnpacker();
    return CheckResult("PluginIntegrityTests");
}
