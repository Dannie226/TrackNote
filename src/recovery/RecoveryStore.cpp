#include "recovery/RecoveryStore.hpp"

#include "settings/AppPaths.hpp"
#include "settings/SettingsFile.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

constexpr int kVersion = 1;
constexpr const char* kNoteExtension = ".note";
constexpr const char* kInfoExtension = ".json";

// Note ids can be paths, so files are named for a hash of the id. The
// description holds the id itself, so a clash is never mixed up
std::string FileStem(const std::string& noteId) {
    uint64_t hash = 14695981039346656037ull; // FNV-1a
    for (unsigned char c : noteId) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    char text[17];
    std::snprintf(text, sizeof(text), "%016llx",
                  static_cast<unsigned long long>(hash));
    return text;
}

fs::path PathFor(const std::string& folder, const std::string& noteId,
                 const char* extension) {
    return fs::u8path(folder) / (FileStem(noteId) + extension);
}

std::string InfoJson(const RecoveryCopy& copy) {
    json info = {
        {"version", kVersion},       {"noteId", copy.noteId},
        {"title", copy.title},       {"shared", copy.shared},
        {"ownerId", copy.ownerId},   {"notesFolder", copy.notesFolder},
        {"savedAt", copy.savedAt},
    };
    return info.dump(2);
}

template <typename T>
void Read(const json& object, const char* key, T& out) {
    auto value = object.find(key);
    if (value == object.end()) {
        return;
    }
    try {
        out = value->get<T>();
    } catch (const json::exception&) {
        // A wrong type keeps the default
    }
}

// False when it isn't a description TrackNote wrote
bool InfoFromJson(const std::string& text, RecoveryCopy& copy) {
    json info = json::parse(text, nullptr, false);
    if (info.is_discarded() || !info.is_object()) {
        return false;
    }
    Read(info, "noteId", copy.noteId);
    Read(info, "title", copy.title);
    Read(info, "shared", copy.shared);
    Read(info, "ownerId", copy.ownerId);
    Read(info, "notesFolder", copy.notesFolder);
    Read(info, "savedAt", copy.savedAt);
    return !copy.noteId.empty();
}

} // namespace

RecoveryStore::RecoveryStore(std::string folder) : folder(std::move(folder)) {}

bool RecoveryStore::Write(const RecoveryCopy& copy) {
    if (folder.empty() || copy.noteId.empty()) {
        return false;
    }
    // The note first: until the description is there, nothing is offered
    fs::path note = PathFor(folder, copy.noteId, kNoteExtension);
    fs::path info = PathFor(folder, copy.noteId, kInfoExtension);
    return WriteTextFile(note.u8string(), copy.bytes) &&
           WriteTextFile(info.u8string(), InfoJson(copy));
}

void RecoveryStore::Remove(const std::string& noteId) {
    if (folder.empty()) {
        return;
    }
    // The description first, so a copy is never offered without its note
    std::error_code error;
    fs::remove(PathFor(folder, noteId, kInfoExtension), error);
    fs::remove(PathFor(folder, noteId, kNoteExtension), error);
}

std::vector<RecoveryCopy> RecoveryStore::List() const {
    std::vector<RecoveryCopy> copies;
    std::error_code error;
    fs::path dir = fs::u8path(folder);
    if (folder.empty() || !fs::is_directory(dir, error)) {
        return copies;
    }
    for (fs::directory_iterator it(dir, error), end; !error && it != end;
         it.increment(error)) {
        const fs::path& path = it->path();
        if (path.extension() != kInfoExtension) {
            continue;
        }
        std::string text;
        RecoveryCopy copy;
        if (!ReadTextFile(path.u8string(), text) ||
            !InfoFromJson(text, copy) ||
            path.stem().u8string() != FileStem(copy.noteId)) {
            continue;
        }
        fs::path note = path;
        note.replace_extension(kNoteExtension);
        if (!ReadTextFile(note.u8string(), copy.bytes) || copy.bytes.empty()) {
            continue;
        }
        copies.push_back(std::move(copy));
    }
    std::sort(copies.begin(), copies.end(),
              [](const RecoveryCopy& a, const RecoveryCopy& b) {
                  return a.savedAt != b.savedAt ? a.savedAt < b.savedAt
                                                : a.noteId < b.noteId;
              });
    return copies;
}

bool RecoveryStore::Has(const std::string& noteId) const {
    std::error_code error;
    return !folder.empty() &&
           fs::exists(PathFor(folder, noteId, kInfoExtension), error);
}

std::string RecoveryFolder() {
    std::string base = AppDataFolder();
    if (base.empty()) {
        return "";
    }
    return (fs::u8path(base) / "recovery").u8string();
}
