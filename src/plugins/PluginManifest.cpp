#include "plugins/PluginManifest.hpp"
#include "plugins/Version.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>

using json = nlohmann::json;

namespace {

const char* const kKnownFields[] = {"id",          "name",     "version",
                                    "apiVersion",  "main",     "author",
                                    "description", "homepage", "dependencies"};

std::string Quoted(const std::string& key) { return "\"" + key + "\""; }

constexpr size_t kMaxNameLength = 64;
constexpr size_t kMaxAuthorLength = 64;
constexpr size_t kMaxDescriptionLength = 280;

/*
 * Characters in UTF-8 text, so "Café" is 4 and not 5.
 * Counts every byte that doesn't continue a character
 */
size_t CharacterCount(const std::string& text) {
    size_t count = 0;
    for (unsigned char c : text) {
        count += (c & 0xC0) != 0x80;
    }
    return count;
}

void CheckLength(const char* key, const std::string& value, size_t max,
                 ManifestProblems& problems) {
    if (CharacterCount(value) > max) {
        problems.errors.push_back(Quoted(key) + " is over " +
                                  std::to_string(max) + " characters");
    }
}

/*
 * Why main can't be used, or empty when it's fine. Only looks at the
 * text: the loader still checks the real path, since a link inside the
 * plugin's folder could point outside it
 */
std::string MainPathProblem(const std::string& main) {
    if (main.size() < 5 || main.compare(main.size() - 4, 4, ".lua") != 0) {
        return "must name a .lua file";
    }
    if (main.find('\\') != std::string::npos) {
        return "must use / between folders, not \\";
    }
    if (main[0] == '/') {
        return "must be relative to the plugin's folder, not start with /";
    }
    // A drive letter (C:) on Windows. ':' has no use in a plugin's paths
    if (main.find(':') != std::string::npos) {
        return "can't contain ':'";
    }
    size_t start = 0;
    while (start <= main.size()) {
        size_t end = main.find('/', start);
        if (end == std::string::npos) {
            end = main.size();
        }
        std::string part = main.substr(start, end - start);
        if (part.empty()) {
            return "can't contain an empty folder name (//)";
        }
        if (part == "..") {
            return "can't contain .., it must stay inside the plugin's "
                   "folder";
        }
        start = end + 1;
    }
    return "";
}

/*
 * Reads a string field into out. An empty required string counts as
 * missing. Leaves out unchanged when the field is absent
 */
void ReadString(const json& root, const char* key, bool required,
                std::string& out, ManifestProblems& problems) {
    auto it = root.find(key);
    if (it == root.end()) {
        if (required) {
            problems.errors.push_back("Missing " + Quoted(key));
        }
        return;
    }
    if (!it->is_string()) {
        problems.errors.push_back(Quoted(key) + " must be a string, not " +
                                  it->type_name());
        return;
    }
    if (required && it->get_ref<const std::string&>().empty()) {
        problems.errors.push_back(Quoted(key) + " can't be empty");
        return;
    }
    out = it->get<std::string>();
}

void ReadApiVersion(const json& root, PluginManifest& manifest,
                    ManifestProblems& problems) {
    auto it = root.find("apiVersion");
    if (it == root.end()) {
        problems.errors.push_back("Missing \"apiVersion\"");
        return;
    }
    // 1.0 is a float in JSON, so it's refused along with "1". A number
    // shows its value, since "not number" wouldn't say what's wrong
    if (!it->is_number_integer()) {
        problems.errors.push_back(
            "\"apiVersion\" must be a whole number like 1, not " +
            (it->is_number() ? it->dump() : std::string(it->type_name())));
        return;
    }
    // Out of int range can't be a real API version, so call it 0
    long long value = it->get<long long>();
    manifest.apiVersion = value > 0 && value < 1000000 ? int(value) : 0;
}

void ReadDependencies(const json& root, PluginManifest& manifest,
                      ManifestProblems& problems) {
    auto it = root.find("dependencies");
    if (it == root.end()) {
        return;
    }
    if (!it->is_object()) {
        problems.errors.push_back("\"dependencies\" must be an object like "
                                  "{ \"other-plugin\": \">=1.0.0\" }, not " +
                                  std::string(it->type_name()));
        return;
    }
    for (auto dep = it->begin(); dep != it->end(); ++dep) {
        if (!dep.value().is_string()) {
            problems.errors.push_back("Dependency " + Quoted(dep.key()) +
                                      " must be a version string like "
                                      "\">=1.0.0\", not " +
                                      dep.value().type_name());
            continue;
        }
        manifest.dependencies[dep.key()] = dep.value().get<std::string>();
    }
}

} // namespace

bool ParseManifest(const std::string& text, PluginManifest& manifest,
                   ManifestProblems& problems) {
    manifest = PluginManifest();
    size_t errorsBefore = problems.errors.size();

    json root;
    try {
        root = json::parse(text);
    } catch (const json::parse_error& e) {
        // what() starts with "[json.exception.parse_error.101] ", which
        // means nothing to a plugin author
        std::string message = e.what();
        size_t end = message.find("] ");
        if (end != std::string::npos) {
            message.erase(0, end + 2);
        }
        problems.errors.push_back("Invalid JSON: " + message);
        return false;
    }
    if (!root.is_object()) {
        problems.errors.push_back(
            "plugin.json must hold an object, { ... }, not " +
            std::string(root.type_name()));
        return false;
    }

    ReadString(root, "id", true, manifest.id, problems);
    ReadString(root, "name", true, manifest.name, problems);
    ReadString(root, "version", true, manifest.version, problems);
    ReadApiVersion(root, manifest, problems);
    ReadString(root, "main", false, manifest.main, problems);
    ReadString(root, "author", false, manifest.author, problems);
    ReadString(root, "description", false, manifest.description, problems);
    ReadString(root, "homepage", false, manifest.homepage, problems);
    ReadDependencies(root, manifest, problems);

    for (auto field = root.begin(); field != root.end(); ++field) {
        bool known = false;
        for (const char* name : kKnownFields) {
            known = known || field.key() == name;
        }
        if (!known) {
            problems.warnings.push_back("Unknown field " + Quoted(field.key()) +
                                        " is ignored");
        }
    }

    return problems.errors.size() == errorsBefore;
}

bool IsValidPluginId(const std::string& id) {
    if (id.size() < 3 || id.size() > 64) {
        return false;
    }
    if (id.front() < 'a' || id.front() > 'z' || id.back() == '-') {
        return false;
    }
    for (char c : id) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

bool ValidateManifest(const PluginManifest& manifest,
                      ManifestProblems& problems) {
    size_t errorsBefore = problems.errors.size();

    if (!IsValidPluginId(manifest.id)) {
        problems.errors.push_back(
            "\"id\" " + Quoted(manifest.id) +
            " must be 3 to 64 lowercase letters, digits and '-', starting "
            "with a letter and not ending with '-'");
    }
    CheckLength("name", manifest.name, kMaxNameLength, problems);
    CheckLength("author", manifest.author, kMaxAuthorLength, problems);
    CheckLength("description", manifest.description, kMaxDescriptionLength,
                problems);

    Version version;
    if (!ParseVersion(manifest.version, version)) {
        problems.errors.push_back("\"version\" " + Quoted(manifest.version) +
                                  " must be three whole numbers like 1.0.0");
    }

    if (manifest.apiVersion < 1) {
        problems.errors.push_back("\"apiVersion\" must be 1 or more");
    } else if (manifest.apiVersion > kPluginApiVersion) {
        problems.errors.push_back(
            "Needs plugin API " + std::to_string(manifest.apiVersion) +
            ", but this TrackNote supports up to " +
            std::to_string(kPluginApiVersion) + ". Update TrackNote to use it");
    }

    std::string mainProblem = MainPathProblem(manifest.main);
    if (!mainProblem.empty()) {
        problems.errors.push_back("\"main\" " + Quoted(manifest.main) + " " +
                                  mainProblem);
    }

    // Opened from the plugin list, so only web links
    const std::string& link = manifest.homepage;
    if (!link.empty() && link.rfind("https://", 0) != 0 &&
        link.rfind("http://", 0) != 0) {
        problems.errors.push_back("\"homepage\" must start with https:// "
                                  "or http://");
    }

    for (const auto& [id, rangeText] : manifest.dependencies) {
        if (id == manifest.id) {
            problems.errors.push_back("A plugin can't depend on itself");
            continue;
        }
        if (!IsValidPluginId(id)) {
            problems.errors.push_back("Dependency " + Quoted(id) +
                                      " isn't a valid plugin id");
        }
        VersionRange range;
        if (!ParseVersionRange(rangeText, range)) {
            problems.errors.push_back(
                "Dependency " + Quoted(id) + " has range " + Quoted(rangeText) +
                ", which must be *, 1.2.0, >=1.2.0 or ^1.2.0");
        }
    }

    return problems.errors.size() == errorsBefore;
}

bool ReadManifestFile(const std::string& path, PluginManifest& manifest,
                      ManifestProblems& problems) {
    manifest = PluginManifest();
    const std::filesystem::path file = std::filesystem::u8path(path);

    std::error_code error;
    std::uintmax_t size = std::filesystem::file_size(file, error);
    if (error) {
        problems.errors.push_back("Can't read " + path + ": " +
                                  error.message());
        return false;
    }
    if (size > kMaxManifestBytes) {
        problems.errors.push_back(path + " is over " +
                                  std::to_string(kMaxManifestBytes / 1024) +
                                  " KB");
        return false;
    }

    std::ifstream in(file, std::ios::binary);
    if (!in) {
        problems.errors.push_back("Can't open " + path);
        return false;
    }
    std::ostringstream text;
    text << in.rdbuf();
    return ParseManifest(text.str(), manifest, problems);
}
