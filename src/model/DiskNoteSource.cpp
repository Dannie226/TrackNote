#include "./DiskNoteSource.hpp"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

// Magic numbers from NoteFileFormat.md, stored little endian
static constexpr uint32_t kNoteMagic = 0x54524B4E;      // TRKN
static constexpr uint32_t kDirectoryMagic = 0x54524B44; // TRKD

static void WriteU32(std::ostream& out, uint32_t v) {
    for (int i = 0; i < 4; i++) {
        out.put(static_cast<char>((v >> (8 * i)) & 0xFF));
    }
}

static void WriteU64(std::ostream& out, uint64_t v) {
    for (int i = 0; i < 8; i++) {
        out.put(static_cast<char>((v >> (8 * i)) & 0xFF));
    }
}

static int64_t ModifiedTime(const fs::path& path) {
    std::error_code error;
    auto time = fs::last_write_time(path, error);
    if (error) {
        return 0;
    }
    // C++17 has no file_clock to system_clock cast, so shift by "now"
    auto system =
        std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            time - fs::file_time_type::clock::now() +
            std::chrono::system_clock::now());
    return std::chrono::system_clock::to_time_t(system);
}

static std::string Relative(const fs::path& path, const fs::path& root) {
    std::string out = path.lexically_relative(root).generic_string();
    return out == "." ? "" : out;
}

DiskNoteSource::DiskNoteSource(fs::path root) : root(std::move(root)) {
    const char* name = std::getenv("USER");
    if (!name) {
        name = std::getenv("USERNAME");
    }
    user.name = name ? name : "Me";
    user.id = "local:" + user.name;
    ReadIndex();
}

Person DiskNoteSource::GetCurrentUser() const { return user; }

bool DiskNoteSource::IsNoteFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    unsigned char bytes[4] = {};
    if (!in.read(reinterpret_cast<char*>(bytes), 4)) {
        return false;
    }
    uint32_t magic = bytes[0] | bytes[1] << 8 | bytes[2] << 16 |
                     static_cast<uint32_t>(bytes[3]) << 24;
    return magic == kNoteMagic;
}

std::vector<Folder> DiskNoteSource::LoadFolders() {
    std::vector<Folder> folders;
    std::error_code error;
    for (fs::recursive_directory_iterator it(root, error), end;
         !error && it != end; it.increment(error)) {
        const fs::path& path = it->path();
        if (path.filename().string()[0] == '.') {
            it.disable_recursion_pending();
        } else if (it->is_directory()) {
            folders.push_back({Relative(path, root), path.filename().string(),
                               Relative(path.parent_path(), root)});
        }
    }
    return folders;
}

std::vector<NoteSummary> DiskNoteSource::LoadNotes() {
    std::vector<NoteSummary> notes;
    std::map<std::string, NoteSummary> found;
    std::error_code error;
    for (fs::recursive_directory_iterator it(root, error), end;
         !error && it != end; it.increment(error)) {
        const fs::path& path = it->path();
        if (path.filename().string()[0] == '.') {
            it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file() || path.extension() != kExtension ||
            !IsNoteFile(path)) {
            continue;
        }

        NoteSummary note;
        note.id = Relative(path, root);
        note.title = path.stem().string();
        note.folderId = Relative(path.parent_path(), root);
        note.editedAt = ModifiedTime(path);
        note.createdAt = note.editedAt;
        note.owner = user;
        // TODO: read tags from the TRKI segment once the parser exists

        auto saved = index.find(note.id);
        if (saved != index.end()) {
            note.createdAt = saved->second.createdAt;
            note.openedAt = saved->second.openedAt;
            note.favorite = saved->second.favorite;
            note.owner = saved->second.owner;
        }
        found[note.id] = note;
        notes.push_back(note);
    }

    // Drops deleted notes and records the first time each note was seen
    // as its creation date
    index = std::move(found);
    WriteIndex();
    return notes;
}

Folder DiskNoteSource::CreateFolder(const std::string& name,
                                    const std::string& parentId) {
    fs::path path = root / parentId / name;
    std::error_code error;
    if (fs::exists(path) || !fs::create_directory(path, error)) {
        return {};
    }
    return {Relative(path, root), name, parentId};
}

NoteSummary DiskNoteSource::CreateNote(const std::string& folderId,
                                       int64_t now) {
    fs::path folder = root / folderId;
    std::string title = "Untitled Note";
    for (int i = 2; fs::exists(folder / (title + kExtension)); i++) {
        title = "Untitled Note " + std::to_string(i);
    }
    fs::path path = folder / (title + kExtension);

    // Smallest valid note: the magic and an empty directory segment.
    // TODO: use the note writer once it exists
    std::ofstream out(path, std::ios::binary);
    WriteU32(out, kNoteMagic);
    WriteU32(out, kDirectoryMagic);
    WriteU64(out, 0);
    if (!out) {
        return {};
    }

    NoteSummary note;
    note.id = Relative(path, root);
    note.title = title;
    note.folderId = folderId;
    note.createdAt = note.editedAt = note.openedAt = now;
    note.owner = user;
    SaveNote(note);
    return note;
}

void DiskNoteSource::SaveNote(const NoteSummary& note) {
    index[note.id] = note;
    WriteIndex();
}

// One note per line: id, created, opened, favorite, owner id, owner name
void DiskNoteSource::ReadIndex() {
    std::ifstream in(root / kIndexName);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream fields(line);
        NoteSummary note;
        std::string created, opened, favorite;
        if (std::getline(fields, note.id, '\t') &&
            std::getline(fields, created, '\t') &&
            std::getline(fields, opened, '\t') &&
            std::getline(fields, favorite, '\t') &&
            std::getline(fields, note.owner.id, '\t') &&
            std::getline(fields, note.owner.name)) {
            note.createdAt = std::atoll(created.c_str());
            note.openedAt = std::atoll(opened.c_str());
            note.favorite = favorite == "1";
            index[note.id] = note;
        }
    }
}

void DiskNoteSource::WriteIndex() const {
    std::ofstream out(root / kIndexName);
    for (const auto& [id, note] : index) {
        out << id << '\t' << note.createdAt << '\t' << note.openedAt << '\t'
            << (note.favorite ? 1 : 0) << '\t' << note.owner.id << '\t'
            << note.owner.name << '\n';
    }
}
