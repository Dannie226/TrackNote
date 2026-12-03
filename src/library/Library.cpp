#include "./Library.hpp"

#include <algorithm>
#include <cctype>

static std::string Lower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

// Untagged notes sort after tagged ones
static std::string FirstTag(const NoteSummary& note) {
    return note.tags.empty() ? "\x7f" : Lower(note.tags.front());
}

static bool HasTag(const NoteSummary& note, const std::string& tag) {
    return std::find(note.tags.begin(), note.tags.end(), tag) !=
           note.tags.end();
}

static bool ContainsText(const std::string& haystack,
                         const std::string& needle) {
    return Lower(haystack).find(Lower(needle)) != std::string::npos;
}

// TODO: swap in fuzzy search once it exists
static bool MatchesSearch(const NoteSummary& note, const std::string& search) {
    if (search.empty() || ContainsText(note.title, search)) {
        return true;
    }
    for (const std::string& tag : note.tags) {
        if (ContainsText(tag, search)) {
            return true;
        }
    }
    return false;
}

void Library::Load(NoteSource& source) {
    this->source = &source;
    user = source.GetCurrentUser();
    folders = source.LoadFolders();
    notes = source.LoadNotes();
    onServer.clear();
    cloudFiles.clear();
    cloudCopySources.clear();
    cloudOnly.clear();
}

void Library::SetSharedNotes(std::vector<NoteSummary> shared) {
    // The cloud-only notes are the user's own, so they stay
    notes.erase(std::remove_if(notes.begin(), notes.end(),
                               [&](const NoteSummary& note) {
                                   return IsOnServer(note.id) &&
                                          !IsCloudOnly(note.id);
                               }),
                notes.end());
    onServer = cloudOnly;
    for (NoteSummary& note : shared) {
        onServer.insert(note.id);
        notes.push_back(std::move(note));
    }
}

// Prefixed so it can't match a note on disk or a shared one
static const std::string kCloudPrefix = "cloud:";

void Library::SetCloudNotes(std::vector<std::string> files,
                            NoteCopySources copySources) {
    cloudFiles = std::move(files);
    cloudCopySources = std::move(copySources);
    ListCloudOnly();
}

void Library::ListCloudOnly() {
    notes.erase(std::remove_if(notes.begin(), notes.end(),
                               [&](const NoteSummary& note) {
                                   return IsCloudOnly(note.id);
                               }),
                notes.end());
    for (const std::string& id : cloudOnly) {
        onServer.erase(id);
    }
    cloudOnly.clear();

    for (const std::string& file : cloudFiles) {
        if (FindNote(file)) {
            continue;
        }
        NoteSummary note;
        note.id = kCloudPrefix + file;
        size_t slash = file.rfind('/');
        std::string name =
            slash == std::string::npos ? file : file.substr(slash + 1);
        note.title = name.substr(0, name.rfind('.'));
        // In its folder when this device has one by that name, so it
        // shows where it was
        std::string folder =
            slash == std::string::npos ? "" : file.substr(0, slash);
        note.folderId = FindFolder(folder) ? folder : "";
        note.owner = user;
        cloudOnly.insert(note.id);
        onServer.insert(note.id);
        notes.push_back(std::move(note));
    }
}

bool Library::IsInCloud(const std::string& id) const {
    return !CloudFile(id).empty();
}

std::string Library::CloudFile(const std::string& id) const {
    if (IsCloudOnly(id)) {
        return id.substr(kCloudPrefix.size());
    }
    if (IsOnServer(id)) {
        return ""; // shared with the user, not theirs
    }
    bool listed =
        std::find(cloudFiles.begin(), cloudFiles.end(), id) != cloudFiles.end();
    return listed ? id : "";
}

const NoteCopyInfo* Library::CopySource(const std::string& id) const {
    if (IsOnServer(id) && !IsCloudOnly(id)) {
        return nullptr;
    }
    auto source = cloudCopySources.find(IsCloudOnly(id)
                                            ? id.substr(kCloudPrefix.size())
                                            : id);
    return source == cloudCopySources.end() ? nullptr : &source->second;
}

void Library::RemoveCloudFile(const std::string& file) {
    cloudCopySources.erase(file);
    cloudFiles.erase(std::remove(cloudFiles.begin(), cloudFiles.end(), file),
                     cloudFiles.end());
    ListCloudOnly();
}

bool Library::DeleteNote(const std::string& id) {
    NoteSummary* note = FindNote(id);
    if (!note || IsOnServer(id) || !source->DeleteNote(*note)) {
        return false;
    }
    notes.erase(notes.begin() + (note - notes.data()));
    ListCloudOnly();
    return true;
}

std::string Library::SaveCloudCopy(const std::string& id,
                                   const std::string& bytes) {
    if (!IsCloudOnly(id)) {
        return "";
    }
    return AddLocalNoteFile(CloudFile(id), bytes);
}

std::string Library::AddLocalNoteFile(const std::string& id,
                                      const std::string& bytes) {
    if (!source || FindNote(id)) {
        return "";
    }
    NoteSummary note = source->AddNoteFile(id, bytes);
    if (note.id.empty()) {
        return "";
    }
    // Its folders may be new on this device
    folders = source->LoadFolders();
    notes.push_back(note);
    ListCloudOnly();
    return note.id;
}

bool Library::IsShared(const NoteSummary& note) const {
    return note.owner.id != user.id;
}

bool Library::InView(const NoteSummary& note, const LibraryQuery& query) const {
    switch (query.view) {
    case LibraryView::All:
        return true;
    case LibraryView::Favorites:
        return note.favorite;
    case LibraryView::Recent:
        return query.now - note.editedAt <= kRecentWindow;
    case LibraryView::Shared:
        return IsShared(note);
    case LibraryView::Cloud:
        return IsInCloud(note.id);
    }
    return true;
}

bool Library::InFolder(const std::string& folderId,
                       const std::string& ancestorId) const {
    for (std::string id = folderId;; id = FindFolder(id)->parentId) {
        if (id == ancestorId) {
            return true;
        }
        if (id.empty() || !FindFolder(id)) {
            return false;
        }
    }
}

std::vector<const NoteSummary*>
Library::Query(const LibraryQuery& query) const {
    std::vector<const NoteSummary*> out;
    for (const NoteSummary& note : notes) {
        if (InFolder(note.folderId, query.folderId) && InView(note, query) &&
            (query.tag.empty() || HasTag(note, query.tag)) &&
            MatchesSearch(note, query.search)) {
            out.push_back(&note);
        }
    }

    auto before = [&](const NoteSummary* a, const NoteSummary* b) {
        switch (query.sortKey) {
        case SortKey::Edited:
            return a->editedAt > b->editedAt;
        case SortKey::Opened:
            return a->openedAt > b->openedAt;
        case SortKey::Created:
            return a->createdAt > b->createdAt;
        case SortKey::Name:
            return Lower(a->title) < Lower(b->title);
        case SortKey::Tag:
            return FirstTag(*a) < FirstTag(*b);
        }
        return false;
    };
    std::stable_sort(out.begin(), out.end(), before);

    if (query.reversed) {
        std::reverse(out.begin(), out.end());
    }
    return out;
}

NoteSummary* Library::FindNote(const std::string& id) {
    for (NoteSummary& note : notes) {
        if (note.id == id) {
            return &note;
        }
    }
    return nullptr;
}

const Folder* Library::FindFolder(const std::string& id) const {
    for (const Folder& folder : folders) {
        if (folder.id == id) {
            return &folder;
        }
    }
    return nullptr;
}

std::vector<const Folder*>
Library::ChildFolders(const std::string& parentId) const {
    std::vector<const Folder*> out;
    for (const Folder& folder : folders) {
        if (folder.parentId == parentId) {
            out.push_back(&folder);
        }
    }
    std::sort(out.begin(), out.end(), [](const Folder* a, const Folder* b) {
        return Lower(a->name) < Lower(b->name);
    });
    return out;
}

std::vector<const Folder*>
Library::FolderPath(const std::string& folderId) const {
    std::vector<const Folder*> path;
    for (const Folder* f = FindFolder(folderId); f;
         f = FindFolder(f->parentId)) {
        path.insert(path.begin(), f);
    }
    return path;
}

int Library::CountNotes(const std::string& folderId) const {
    return static_cast<int>(
        std::count_if(notes.begin(), notes.end(), [&](const NoteSummary& n) {
            return InFolder(n.folderId, folderId);
        }));
}

std::vector<std::string> Library::AllTags() const {
    std::vector<std::string> tags;
    for (const NoteSummary& note : notes) {
        for (const std::string& tag : note.tags) {
            if (std::find(tags.begin(), tags.end(), tag) == tags.end()) {
                tags.push_back(tag);
            }
        }
    }
    std::sort(tags.begin(), tags.end(),
              [](const std::string& a, const std::string& b) {
                  return Lower(a) < Lower(b);
              });
    return tags;
}

std::string Library::CreateFolder(const std::string& name,
                                  const std::string& parentId) {
    if (name.find_first_not_of(' ') == std::string::npos) {
        return "";
    }
    for (const Folder* sibling : ChildFolders(parentId)) {
        if (Lower(sibling->name) == Lower(name)) {
            return "";
        }
    }

    Folder folder = source->CreateFolder(name, parentId);
    if (!folder.id.empty()) {
        folders.push_back(folder);
    }
    return folder.id;
}

std::string Library::CreateNote(const std::string& folderId, int64_t now) {
    NoteSummary note = source->CreateNote(folderId, now);
    if (!note.id.empty()) {
        notes.push_back(note);
    }
    return note.id;
}

std::string Library::RenameNote(const std::string& id,
                                const std::string& title) {
    NoteSummary* note = FindNote(id);
    size_t first = title.find_first_not_of(' ');
    if (!note || first == std::string::npos || IsOnServer(id)) {
        return "";
    }
    size_t last = title.find_last_not_of(' ');
    std::string trimmed = title.substr(first, last + 1 - first);
    if (trimmed == note->title) {
        return id;
    }
    NoteSummary renamed = source->RenameNote(*note, trimmed);
    if (renamed.id.empty()) {
        return "";
    }
    *note = renamed;
    return note->id;
}

void Library::MarkOpened(const std::string& id, int64_t now) {
    if (NoteSummary* note = FindNote(id)) {
        note->openedAt = now;
        if (!IsOnServer(id)) {
            source->SaveNote(*note);
        }
    }
}

void Library::ToggleFavorite(const std::string& id) {
    if (NoteSummary* note = FindNote(id)) {
        note->favorite = !note->favorite;
        if (!IsOnServer(id)) {
            source->SaveNote(*note);
        }
    }
}

bool Library::AddTag(const std::string& id, const std::string& tag) {
    NoteSummary* note = FindNote(id);
    size_t first = tag.find_first_not_of(' ');
    if (!note || first == std::string::npos) {
        return false;
    }
    size_t last = tag.find_last_not_of(' ');
    std::string trimmed = tag.substr(first, last + 1 - first);
    for (const std::string& existing : note->tags) {
        if (Lower(existing) == Lower(trimmed)) {
            return false;
        }
    }
    note->tags.push_back(trimmed);
    if (!IsOnServer(id)) {
        source->SaveTags(*note);
    }
    return true;
}

void Library::RemoveTag(const std::string& id, const std::string& tag) {
    if (NoteSummary* note = FindNote(id)) {
        note->tags.erase(std::remove(note->tags.begin(), note->tags.end(), tag),
                         note->tags.end());
        if (!IsOnServer(id)) {
            source->SaveTags(*note);
        }
    }
}

void Library::SetBackground(const std::string& id, PageBackground background) {
    NoteSummary* note = FindNote(id);
    if (note && note->background != background) {
        note->background = background;
        if (!IsOnServer(id)) {
            source->SaveTags(*note);
        }
    }
}

bool Library::LoadContent(const std::string& id, UndoTree& tree,
                          std::vector<Comment>& comments) {
    NoteSummary* note = FindNote(id);
    return note && source->LoadContent(*note, tree, comments);
}

bool Library::SaveContent(const std::string& id, const UndoTree& tree,
                          const std::vector<Comment>& comments, int64_t now) {
    NoteSummary* note = FindNote(id);
    if (!note || IsOnServer(id) ||
        !source->SaveContent(*note, tree, comments)) {
        return false;
    }
    note->editedAt = now;
    return true;
}

std::string Library::CopyLocalNote(const std::string& id,
                                   const std::string& destination,
                                   int64_t now) {
    const NoteSummary* note = FindNote(id);
    if (!source || !note || IsOnServer(id) || FindNote(destination) ||
        IsInCloud(destination))
        return "";
    NoteSummary copied = source->CopyNote(*note, destination, now);
    if (copied.id.empty())
        return "";
    std::string result = copied.id;
    notes.push_back(std::move(copied));
    return result;
}
std::string Library::MoveNote(const std::string& id,
                              const std::string& folderId) {

    NoteSummary* note = FindNote(id);

    if (!source || !note || IsOnServer(id) ||
        (!folderId.empty() && !FindFolder(folderId))) {

        return "";
    }

    if (note->folderId == folderId) {

        return id;
    }

    size_t slash = id.rfind('/');
    std::string name = slash == std::string::npos ? "" : id.substr(slash + 1);
    std::string dest = folderId.empty() ? name : folderId + "/" + name;

    if (FindNote(dest) || IsInCloud(dest)) {

        return "";
    }

    NoteSummary moved = source->MoveNote(*note, folderId);

    if (moved.id.empty()) {

        return "";
    }

    *note = moved;

    ListCloudOnly();
    return dest;
}
