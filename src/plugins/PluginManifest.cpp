#include "plugins/PluginManifest.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>

using json = nlohmann::json;

namespace {

const char* const kKnownFields[] = {
    "id",     "name",        "version",  "apiVersion",  "main",
    "author", "description", "homepage", "dependencies"};

std::string Quoted(const std::string& key) { return "\"" + key + "\""; }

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
        problems.errors.push_back(
            "\"dependencies\" must be an object like "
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
            problems.warnings.push_back("Unknown field " +
                                        Quoted(field.key()) + " is ignored");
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
