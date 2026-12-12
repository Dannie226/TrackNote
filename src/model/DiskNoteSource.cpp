#include "./DiskNoteSource.hpp"

#include "file/NoteFile.hpp"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

// TRKN from NoteFileFormat.md, stored little endian
static constexpr uint32_t kNoteMagic = 0x54524B4E;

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

        auto saved = index.find(note.id);
        if (saved != index.end()) {
            note.createdAt = saved->second.createdAt;
            note.openedAt = saved->second.openedAt;
            note.favorite = saved->second.favorite;
            note.owner = saved->second.owner;
        }
        // What the note itself stores wins over the index
        ReadNoteFile(path.string(), note);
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

    NoteSummary note;
    note.id = Relative(path, root);
    note.title = title;
    note.folderId = folderId;
    note.createdAt = note.editedAt = note.openedAt = now;
    note.owner = user;
    if (!WriteNoteFile(path.string(), note, UndoTree())) {
        return {};
    }
    SaveNote(note);
    return note;
}

void DiskNoteSource::SaveNote(const NoteSummary& note) {
    index[note.id] = note;
    WriteIndex();
}

NoteSummary DiskNoteSource::RenameNote(const NoteSummary& note,
                                       const std::string& title) {
    // The title is the file name, so it can't leave the folder or hide
    // the file
    if (title.empty() || title[0] == '.' ||
        title.find_first_of("/\\:") != std::string::npos) {
        return {};
    }
    fs::path from = root / note.id;
    fs::path to = from.parent_path() / (title + kExtension);
    std::error_code error;
    // Only a change of case can point at the same file
    if (fs::exists(to, error) && !fs::equivalent(from, to, error)) {
        return {};
    }
    fs::rename(from, to, error);
    if (error) {
        return {};
    }

    NoteSummary renamed = note;
    renamed.id = Relative(to, root);
    renamed.title = title;
    index.erase(note.id);
    SaveNote(renamed);
    return renamed;
}

bool DiskNoteSource::LoadContent(const NoteSummary& note, UndoTree& tree,
                                 std::vector<Comment>& comments) {
    NoteSummary stored;
    return ReadNoteFile((root / note.id).string(), stored, &tree, &comments);
}

bool DiskNoteSource::SaveContent(const NoteSummary& note, const UndoTree& tree,
                                 const std::vector<Comment>& comments) {
    return WriteNoteFile((root / note.id).string(), note, tree, comments);
}

void DiskNoteSource::SaveTags(const NoteSummary& note) {
    // Rewrites the saved contents as they are, so unsaved edits in an
    // open note stay unsaved. Saved comments are kept too. A note that
    // can't be read isn't touched
    UndoTree tree;
    NoteSummary stored;
    std::vector<Comment> comments;
    std::string path = (root / note.id).string();
    if (ReadNoteFile(path, stored, &tree, &comments)) {
        WriteNoteFile(path, note, tree, comments);
    }
}

bool DiskNoteSource::DeleteNote(const NoteSummary& note) {
    std::error_code error;
    fs::remove(root / note.id, error);
    if (error) {
        return false;
    }
    index.erase(note.id);
    WriteIndex();
    return true;
}

bool DiskNoteSource::IsSafeNoteId(const std::string& id) {
    std::string ext = kExtension;
    if (id.size() <= ext.size() ||
        id.compare(id.size() - ext.size(), ext.size(), ext) != 0) {
        return false;
    }
    size_t start = 0;
    while (start <= id.size()) {
        size_t end = id.find('/', start);
        if (end == std::string::npos) {
            end = id.size();
        }
        std::string part = id.substr(start, end - start);
        // A leading dot covers . and .. and hidden files
        if (part.empty() || part[0] == '.') {
            return false;
        }
        for (unsigned char c : part) {
            if (c < 0x20 || c == '\\' || c == ':' || c == 0x7F) {
                return false;
            }
        }
        start = end + 1;
    }
    return true;
}

NoteSummary DiskNoteSource::AddNoteFile(const std::string& id,
                                        const std::string& bytes) {
    if (!IsSafeNoteId(id)) {
        return {};
    }
    fs::path path = root / id;
    std::error_code error;
    if (fs::exists(path, error)) {
        return {};
    }

    UndoTree tree;
    std::vector<Comment> comments;
    NoteSummary note;
    if (!ReadNoteBytes(bytes, note, &tree, &comments)) {
        return {};
    }
    // The file says who saved it, which can be this user under another
    // device's name, so it's written back as theirs
    note.id = Relative(path, root);
    note.title = path.stem().string();
    note.folderId = Relative(path.parent_path(), root);
    note.owner = user;
    note.favorite = false;
    note.openedAt = 0;

    fs::create_directories(path.parent_path(), error);
    if (error || !WriteNoteFile(path.string(), note, tree, comments)) {
        return {};
    }
    note.editedAt = ModifiedTime(path);
    if (note.createdAt == 0) {
        note.createdAt = note.editedAt;
    }
    SaveNote(note);
    return note;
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

NoteSummary DiskNoteSource::CopyNote(const NoteSummary& original,
                                     const std::string& destination,
                                     int64_t now) {
    if (!IsSafeNoteId(original.id) || !IsSafeNoteId(destination))
        return {};
    std::error_code error;
    fs::path path = root / destination;
    if (fs::exists(path, error) || error)
        return {};
    NoteSummary note;
    UndoTree tree;
    std::vector<Comment> comments;
    if (!ReadNoteFile((root / original.id).string(), note, &tree, &comments))
        return {};
    note.id = destination;
    note.title = path.stem().string();
    note.folderId = Relative(path.parent_path(), root);
    note.owner = user;
    note.createdAt = note.editedAt = now;
    note.openedAt = 0;
    note.favorite = false;
    if (!WriteNoteFile(path.string(), note, tree, comments)) {
        fs::remove(path, error);
        return {};
    }
    SaveNote(note);
    return note;
}

NoteSummary DiskNoteSource::MoveNote(const NoteSummary& note,
                                     const std::string& folderId) {

    std::string name = fs::path(note.id).filename().generic_string();
    std::string dest = (folderId.empty() ? "" : folderId + "/") + name;

    if (!IsSafeNoteId(note.id) || !IsSafeNoteId(dest)) {

        return {};
    }

    std::error_code error;

    fs::path from = root / note.id;
    fs::path to = root / dest;

    if (!fs::is_directory(to.parent_path(), error) || fs::exists(to, error) ||
        error) {

        return {};
    }

    fs::rename(from, to, error);

    if (error) {

        return {};
    }

    NoteSummary moved = note;
    moved.id = dest;
    moved.folderId = folderId;
    index.erase(note.id);
    SaveNote(moved);
    return moved;
}
