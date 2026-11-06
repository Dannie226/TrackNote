// Installing a downloaded plugin: all of it or none of it, and that what
// gets installed is what the runtime then loads

#include "./Check.hpp"
#include "./PluginPackageHelpers.hpp"
#include "./PluginTestHelpers.hpp"
#include "plugins/PluginImporter.hpp"
#include "plugins/PluginRuntime.hpp"

#include <algorithm>
#include <set>
#include <string>

namespace fs = std::filesystem;

static bool Contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

static std::string ReadAll(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}

// Every file and folder under root, as relative paths, to compare before
// and after an import
static std::set<std::string> Tree(const fs::path& root) {
    std::set<std::string> paths;
    std::error_code error;
    for (fs::recursive_directory_iterator it(root, error), end;
         !error && it != end; it.increment(error)) {
        paths.insert(it->path().lexically_relative(root).generic_string());
    }
    return paths;
}

// A temp folder holding "plugins", like the app's, so the staging folder
// beside it stays inside the temp folder too
struct Sandbox {
    TempFolder temp;
    std::string plugins = temp.Path("plugins");
    fs::path root = fs::u8path(temp.Path());
};

static void TestInstallsPlugin() {
    Sandbox box;
    ImportResult result = ImportDownloadedPlugin(Download(GoodFiles()),
                                                 box.plugins);
    CHECK(result.ok);
    CHECK(result.error.empty());
    CHECK(result.manifest.id == "stamp-kit");
    CHECK(result.manifest.version == "1.0.0");
    CHECK(fs::u8path(result.folder) == fs::u8path(box.plugins) / "stamp-kit");

    fs::path folder = fs::u8path(box.plugins) / "stamp-kit";
    CHECK(ReadAll(folder / "plugin.json") == ManifestText("stamp-kit"));
    CHECK(ReadAll(folder / "main.lua") == "-- stamp-kit\n");
    CHECK(ReadAll(folder / "lib" / "helpers.lua") == "return {}\n");
    CHECK(IsPluginInstalled(box.plugins, "stamp-kit"));
    CHECK(!IsPluginInstalled(box.plugins, "other-plugin"));

    // The staging folder is gone, so only the plugins folder is left
    CHECK(Tree(box.root) ==
          (std::set<std::string>{"plugins", "plugins/stamp-kit",
                                 "plugins/stamp-kit/plugin.json",
                                 "plugins/stamp-kit/main.lua",
                                 "plugins/stamp-kit/lib",
                                 "plugins/stamp-kit/lib/helpers.lua"}));
}

static void TestBinaryFilesSurvive() {
    Sandbox box;
    std::vector<PluginFile> files = GoodFiles();
    std::vector<uint8_t> bytes;
    for (int i = 0; i < 600; i++) {
        bytes.push_back(static_cast<uint8_t>(i * 7)); // all values, 0 and \r\n
    }
    files.push_back({"data.bin", bytes});
    CHECK(ImportDownloadedPlugin(Download(files), box.plugins).ok);

    std::string back = ReadAll(fs::u8path(box.plugins) / "stamp-kit/data.bin");
    CHECK(std::vector<uint8_t>(back.begin(), back.end()) == bytes);
}

static void TestMakesPluginsFolderAndAcceptsTrailingSlash() {
    Sandbox box;
    CHECK(!fs::exists(box.plugins));
    CHECK(ImportDownloadedPlugin(Download(GoodFiles()), box.plugins + "/").ok);
    CHECK(fs::exists(fs::u8path(box.plugins) / "stamp-kit/main.lua"));
    CHECK(!fs::exists(box.root / "plugins.incoming"));
}

// What was imported is what the runtime loads, with no further steps
static void TestImportedPluginRuns() {
    Sandbox box;
    std::vector<PluginFile> files = {
        TextFile("plugin.json", ManifestText("hello-kit")),
        TextFile("main.lua",
                 "local greet = require(\"greet\")\n"
                 "tracknote.commands.register(\"Say hello\", function()\n"
                 "    tracknote.log(greet())\n"
                 "end)\n"),
        TextFile("greet.lua", "return function() return \"hello from kit\" end\n")};
    CHECK(ImportDownloadedPlugin(Download(files, "hello-kit"), box.plugins).ok);

    FakeHost host;
    PluginRuntime runtime(host);
    runtime.LoadFolder(box.plugins);

    std::vector<PluginInfo> plugins = runtime.Plugins();
    CHECK(plugins.size() == 1);
    if (plugins.size() == 1) {
        CHECK(plugins[0].running);
        CHECK(plugins[0].problems.empty());
        CHECK(plugins[0].manifest.id == "hello-kit");
    }
    CHECK(runtime.Commands().size() == 1);
    CHECK(runtime.RunCommand("hello-kit", "Say hello"));
    CHECK(host.Logged("hello from kit"));
}

// Importing doesn't disturb plugins that are already there
static void TestLeavesOtherPluginsAlone() {
    Sandbox box;
    box.temp.Write("plugins/old-one/plugin.json", ManifestText("old-one"));
    box.temp.Write("plugins/old-one/main.lua", "tracknote.log(\"old\")");
    fs::path old = fs::u8path(box.plugins) / "old-one";
    std::string before = ReadAll(old / "main.lua");

    CHECK(ImportDownloadedPlugin(Download(GoodFiles()), box.plugins).ok);
    CHECK(ReadAll(old / "main.lua") == before);
    CHECK(IsPluginInstalled(box.plugins, "old-one"));
    CHECK(IsPluginInstalled(box.plugins, "stamp-kit"));
}

// Downloading again is refused, and the installed copy stays as it was
static void TestAlreadyInstalled() {
    Sandbox box;
    CHECK(ImportDownloadedPlugin(Download(GoodFiles()), box.plugins).ok);
    std::set<std::string> before = Tree(box.root);
    std::string main = ReadAll(fs::u8path(box.plugins) / "stamp-kit/main.lua");

    std::vector<PluginFile> changed = GoodFiles();
    changed[1] = TextFile("main.lua", "-- changed\n");
    ImportResult again = ImportDownloadedPlugin(Download(changed), box.plugins);
    CHECK(!again.ok);
    CHECK(Contains(again.error, "already installed"));
    CHECK(Tree(box.root) == before);
    CHECK(ReadAll(fs::u8path(box.plugins) / "stamp-kit/main.lua") == main);
}

static void TestAlreadyInstalledUnderAnotherFolderName() {
    Sandbox box;
    // Someone dragged the plugin in under a different folder name
    box.temp.Write("plugins/my-copy/plugin.json", ManifestText("stamp-kit"));
    box.temp.Write("plugins/my-copy/main.lua", "");
    CHECK(IsPluginInstalled(box.plugins, "stamp-kit"));
    ImportResult result = ImportDownloadedPlugin(Download(GoodFiles()),
                                                 box.plugins);
    CHECK(!result.ok);
    CHECK(Contains(result.error, "already installed"));
    CHECK(!fs::exists(fs::u8path(box.plugins) / "stamp-kit"));
}

// A broken folder with the plugin's name is still in the way
static void TestFolderWithPluginNameBlocksImport() {
    Sandbox box;
    box.temp.Write("plugins/stamp-kit/notes.txt", "mine");
    ImportResult result = ImportDownloadedPlugin(Download(GoodFiles()),
                                                 box.plugins);
    CHECK(!result.ok);
    CHECK(ReadAll(fs::u8path(box.plugins) / "stamp-kit/notes.txt") == "mine");
    CHECK(!fs::exists(fs::u8path(box.plugins) / "stamp-kit/main.lua"));
}

// Corrupted, tampered or invalid downloads install nothing, leave nothing
static void ExpectNothingInstalled(const DownloadedPlugin& download,
                                   const std::string& reason) {
    Sandbox box;
    box.temp.Write("plugins/old-one/plugin.json", ManifestText("old-one"));
    box.temp.Write("plugins/old-one/main.lua", "");
    std::set<std::string> before = Tree(box.root);

    ImportResult result = ImportDownloadedPlugin(download, box.plugins);
    if (result.ok || !Contains(result.error, reason) ||
        Tree(box.root) != before) {
        std::fprintf(stderr, "  wanted \"%s\", got ok=%d error=\"%s\"\n",
                     reason.c_str(), result.ok, result.error.c_str());
        CHECK(false);
    }
    CHECK(result.folder.empty());
}

static void TestBadDownloadsInstallNothing() {
    DownloadedPlugin flipped = Download(GoodFiles());
    flipped.data[flipped.data.size() / 2] ^= 1;
    ExpectNothingInstalled(flipped, "corrupted");

    DownloadedPlugin cut = Download(GoodFiles());
    cut.data.resize(cut.data.size() / 2);
    ExpectNothingInstalled(cut, "corrupted");

    DownloadedPlugin noChecksum = Download(GoodFiles());
    noChecksum.sha256.clear();
    ExpectNothingInstalled(noChecksum, "checksum");

    // Right checksum, wrong plugin
    ExpectNothingInstalled(Download(GoodFiles("other-plugin"), "stamp-kit"),
                           "not the \"stamp-kit\"");

    ExpectNothingInstalled(
        Download({TextFile("plugin.json", "{oops"), TextFile("main.lua", "")}),
        "isn't valid");

    ExpectNothingInstalled(DownloadOfBytes({'n', 'o', 'p', 'e'}),
                           "isn't a TrackNote plugin package");
}

// A package that tries to write outside its folder writes nothing at all
static void TestPathTraversalWritesNothing() {
    Sandbox box;
    std::vector<PluginFile> files = GoodFiles();
    files.push_back(TextFile("../../evil.lua", "evil"));
    std::set<std::string> before = Tree(box.root);

    ImportResult result = ImportDownloadedPlugin(Download(files), box.plugins);
    CHECK(!result.ok);
    CHECK(Contains(result.error, "unsafe path"));
    CHECK(Tree(box.root) == before);
    CHECK(!fs::exists(box.root.parent_path() / "evil.lua"));
}

// A failure while writing, halfway through, removes what was written
static void TestWriteFailureLeavesNothing() {
    Sandbox box;
    // "lib" is a file, so "lib/helpers.lua" can't be written
    std::vector<PluginFile> files = {
        TextFile("plugin.json", ManifestText("stamp-kit")),
        TextFile("main.lua", ""), TextFile("lib", "a file"),
        TextFile("lib/helpers.lua", "under it")};
    std::set<std::string> before = Tree(box.root);

    ImportResult result = ImportDownloadedPlugin(Download(files), box.plugins);
    CHECK(!result.ok);
    CHECK(!result.error.empty());
    CHECK(result.folder.empty());
    // The plugins folder was made, and nothing is in it
    std::set<std::string> after = Tree(box.root);
    CHECK(after == (std::set<std::string>{"plugins"}));
    CHECK(!IsPluginInstalled(box.plugins, "stamp-kit"));
}

static void TestUnusableFolders() {
    ImportResult none = ImportDownloadedPlugin(Download(GoodFiles()), "");
    CHECK(!none.ok);
    CHECK(Contains(none.error, "no plugins folder"));

    // Can't make a folder under a regular file
    TempFolder temp;
    temp.Write("blocker", "i am a file");
    ImportResult blocked = ImportDownloadedPlugin(
        Download(GoodFiles()), temp.Path("blocker/plugins"));
    CHECK(!blocked.ok);
    CHECK(!blocked.error.empty());
}

static void TestCustomUnpackerImports() {
    Sandbox box;
    PluginUnpacker unpack = [](const std::vector<uint8_t>&,
                               std::vector<PluginFile>& files, std::string&) {
        files = GoodFiles();
        return true;
    };
    DownloadedPlugin zipLike = DownloadOfBytes({'P', 'K', 3, 4});
    CHECK(ImportDownloadedPlugin(zipLike, box.plugins, unpack).ok);
    CHECK(fs::exists(fs::u8path(box.plugins) / "stamp-kit/main.lua"));
}

static void TestTwoPluginsInARow() {
    Sandbox box;
    CHECK(ImportDownloadedPlugin(Download(GoodFiles("first-kit"), "first-kit"),
                                 box.plugins).ok);
    CHECK(ImportDownloadedPlugin(
              Download(GoodFiles("second-kit"), "second-kit"), box.plugins).ok);
    CHECK(IsPluginInstalled(box.plugins, "first-kit"));
    CHECK(IsPluginInstalled(box.plugins, "second-kit"));
    CHECK(!fs::exists(box.root / "plugins.incoming"));
}

int main() {
    TestInstallsPlugin();
    TestBinaryFilesSurvive();
    TestMakesPluginsFolderAndAcceptsTrailingSlash();
    TestImportedPluginRuns();
    TestLeavesOtherPluginsAlone();
    TestAlreadyInstalled();
    TestAlreadyInstalledUnderAnotherFolderName();
    TestFolderWithPluginNameBlocksImport();
    TestBadDownloadsInstallNothing();
    TestPathTraversalWritesNothing();
    TestWriteFailureLeavesNothing();
    TestUnusableFolders();
    TestCustomUnpackerImports();
    TestTwoPluginsInARow();
    return CheckResult("PluginImporterTests");
}
