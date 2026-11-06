#include "plugins/PluginImporter.hpp"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {

// Deletes the staging folder unless told to keep it, so every way out of
// the import leaves nothing behind
class StagingFolder {
public:
    explicit StagingFolder(fs::path path) : path(std::move(path)) {}
    ~StagingFolder() {
        if (!keep) {
            std::error_code ignored;
            fs::remove_all(path, ignored);
            // The shared folder goes too once the last import is done
            fs::remove(path.parent_path(), ignored);
        }
    }
    StagingFolder(const StagingFolder&) = delete;
    StagingFolder& operator=(const StagingFolder&) = delete;

    const fs::path& Path() const { return path; }
    void Keep() { keep = true; }

private:
    fs::path path;
    bool keep = false;
};

bool WriteFile(const fs::path& target, const std::vector<uint8_t>& bytes) {
    std::ofstream out(target, std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    out.close();
    return !out.fail();
}

ImportResult Fail(const std::string& error) {
    ImportResult result;
    result.error = error;
    return result;
}

} // namespace

bool IsPluginInstalled(const std::string& pluginsFolder,
                       const std::string& id) {
    std::error_code error;
    for (fs::directory_iterator it(fs::u8path(pluginsFolder), error), end;
         !error && it != end; it.increment(error)) {
        if (!it->is_directory(error)) {
            continue;
        }
        if (it->path().filename().u8string() == id) {
            return true;
        }
        PluginManifest manifest;
        ManifestProblems problems;
        if (ReadManifestFile((it->path() / "plugin.json").u8string(), manifest,
                             problems) &&
            manifest.id == id) {
            return true;
        }
    }
    return false;
}

ImportResult ImportDownloadedPlugin(const DownloadedPlugin& download,
                                    const std::string& pluginsFolder,
                                    const PluginUnpacker& unpack) {
    if (pluginsFolder.empty()) {
        return Fail("TrackNote has no plugins folder to install into");
    }

    // Nothing is written until the download is known to be good
    VerifiedPlugin verified;
    std::string error;
    if (!VerifyDownloadedPlugin(download, unpack, verified, error)) {
        return Fail(error);
    }
    const std::string& id = verified.manifest.id;

    std::error_code code;
    fs::path root = fs::u8path(pluginsFolder).lexically_normal();
    if (!root.has_filename()) {
        root = root.parent_path(); // "plugins/" is the folder "plugins"
    }
    if (root.filename().empty() || root.parent_path().empty()) {
        return Fail("TrackNote can't install into the folder " +
                    pluginsFolder);
    }
    fs::create_directories(root, code);
    if (code) {
        return Fail("Couldn't make the plugins folder: " + code.message());
    }

    if (IsPluginInstalled(root.u8string(), id)) {
        return Fail("\"" + verified.manifest.name + "\" is already installed");
    }

    // Staging goes beside the plugins folder, never inside it, since the
    // runtime reads every folder in there. Same disk, so the move at the
    // end is a rename and can't stop halfway
    fs::path stagingRoot =
        root.parent_path() / (root.filename().u8string() + ".incoming");
    fs::create_directories(stagingRoot, code);
    if (code) {
        return Fail("Couldn't make a place to unpack the plugin: " +
                    code.message());
    }
    fs::path staged;
    for (int attempt = 0; attempt < 1000; attempt++) {
        fs::path candidate = stagingRoot / (id + "-" + std::to_string(attempt));
        if (fs::create_directory(candidate, code)) {
            staged = candidate;
            break;
        }
        if (code) {
            break;
        }
    }
    if (staged.empty()) {
        return Fail("Couldn't make a place to unpack the plugin");
    }
    StagingFolder staging(staged);

    for (const PluginFile& file : verified.files) {
        fs::path target = staged / fs::u8path(file.path);
        // The paths were already checked. This is a second lock on the door
        fs::path relative = target.lexically_relative(staged);
        if (relative.empty() || *relative.begin() == "..") {
            return Fail("The plugin package has an unsafe path");
        }
        fs::create_directories(target.parent_path(), code);
        if (code || !WriteFile(target, file.bytes)) {
            return Fail("Couldn't write \"" + file.path +
                        "\" to disk. Is the disk full?");
        }
    }

    fs::path destination = root / id;
    fs::rename(staged, destination, code);
    if (code) {
        return Fail("Couldn't move the plugin into the plugins folder: " +
                    code.message());
    }
    staging.Keep(); // the folder it guarded is the plugin now
    {
        std::error_code ignored;
        fs::remove(stagingRoot, ignored); // only goes if it's empty
    }

    ImportResult result;
    result.ok = true;
    result.folder = destination.u8string();
    result.manifest = std::move(verified.manifest);
    result.warnings = std::move(verified.warnings);
    return result;
}
