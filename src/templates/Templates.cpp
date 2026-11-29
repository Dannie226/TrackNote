#include "templates/Templates.hpp"

#include "file/NoteFile.hpp"
#include "settings/AppPaths.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace fs = std::filesystem;

static constexpr const char* kExtension = ".trkn";

std::string TemplatesFolder() {
    std::string base = AppDataFolder();
    if (base.empty()) {
        return "";
    }
    return (fs::u8path(base) / "templates").u8string();
}

static std::string Lower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

// The name without surrounding spaces, or empty if it can't be a file
// name. Same rules as a note's title
static std::string CleanName(const std::string& name) {
    size_t first = name.find_first_not_of(' ');
    if (first == std::string::npos) {
        return "";
    }
    std::string clean =
        name.substr(first, name.find_last_not_of(' ') + 1 - first);
    if (clean[0] == '.' || clean.find_first_of("/\\:") != std::string::npos) {
        return "";
    }
    return clean;
}

std::vector<Template> TemplateStore::List() const {
    std::vector<Template> list;
    std::error_code error;
    for (const auto& entry :
         fs::directory_iterator(fs::u8path(folder), error)) {
        const fs::path& path = entry.path();
        if (path.extension() == kExtension && entry.is_regular_file(error)) {
            list.push_back({path.filename().u8string(), path.stem().u8string(),
                            kMyTemplates});
        }
    }
    std::sort(list.begin(), list.end(),
              [](const Template& a, const Template& b) {
                  return Lower(a.name) < Lower(b.name);
              });
    return list;
}

bool TemplateStore::Load(const Template& t, NoteSummary& note,
                         Canvas& canvas) const {
    fs::path path = fs::u8path(folder) / fs::u8path(t.id);
    if (!ReadNoteFile(path.string(), note, &canvas.GetTree())) {
        return false;
    }
    canvas.Replay();
    return true;
}

Template TemplateStore::Save(const std::string& name, const NoteSummary& note,
                             const UndoTree& tree) {
    std::string clean = CleanName(name);
    if (clean.empty() || folder.empty()) {
        return {};
    }
    for (const Template& t : List()) {
        if (Lower(t.name) == Lower(clean)) {
            return {};
        }
    }
    std::error_code error;
    fs::create_directories(fs::u8path(folder), error);
    Template saved{clean + kExtension, clean, kMyTemplates};
    fs::path path = fs::u8path(folder) / fs::u8path(saved.id);
    // Comments are about the note, so the template doesn't keep them
    if (!WriteNoteFile(path.string(), note, tree)) {
        return {};
    }
    return saved;
}
