#pragma once

#include "model/NoteSource.hpp"

#include <cstdint>
#include <set>
#include <string>
#include <vector>

class UndoTree;

// Quick filters for the library sidebar
enum class LibraryView : uint8_t { All, Favorites, Recent, Shared, Cloud };

enum class SortKey : uint8_t { Edited, Opened, Created, Name, Tag };

struct LibraryQuery {
    std::string folderId; // this folder and everything under it
    LibraryView view = LibraryView::All;
    std::string tag;    // empty means any tag
    std::string search; // title or tag, ignoring case
    SortKey sortKey = SortKey::Edited;
    bool reversed = false;
    int64_t now = 0; // used by the Recent view
};

/*
 * The notes and folders the library screen shows.
 * Has no UI code so any NoteSource can feed it
 */
class Library {
public:
    // Notes edited within this window show in the Recent view
    static constexpr int64_t kRecentWindow = 7 * 24 * 60 * 60;

    /*
     * The source must outlive the library
     */
    void Load(NoteSource& source);

    const Person& GetCurrentUser() const { return user; }

    /*
     * True when someone else owns the note
     */
    bool IsShared(const NoteSummary& note) const;

    /*
     * Notes shared with the user on the server, shown with the source's.
     * They replace the last ones. Nothing about them is saved on this
     * device, so they can't be renamed or saved, and favorites, tags and
     * opening times only last until exit
     */
    void SetSharedNotes(std::vector<NoteSummary> shared);
    bool IsOnServer(const std::string& id) const {
        return onServer.count(id) > 0;
    }

    /*
     * The user's own notes in the cloud, by their name there, which is
     * the id of the note they were saved from. One with no note of that
     * id on this device is listed on its own, owned by the user, until
     * it's downloaded or deleted. They replace the last ones
     */
    void SetCloudNotes(std::vector<std::string> files,
                       NoteCopySources copySources = {});
    const NoteCopyInfo* CopySource(const std::string& id) const;

    /*
     * The user's note has a copy in the cloud, or is only there
     */
    bool IsInCloud(const std::string& id) const;
    bool IsCloudOnly(const std::string& id) const {
        return cloudOnly.count(id) > 0;
    }

    /*
     * The note's name in the cloud, or empty if it isn't there
     */
    std::string CloudFile(const std::string& id) const;

    /*
     * The cloud copy is gone, so the note isn't listed as in the cloud
     */
    void RemoveCloudFile(const std::string& file);

    /*
     * Removes the note from this device. A copy in the cloud is listed
     * on its own after. Notes from the server can't be removed here.
     * Returns false if the source couldn't
     */
    bool DeleteNote(const std::string& id);

    /*
     * Saves a cloud-only note's downloaded file on this device, where it
     * takes the listing's place. Returns the note's id there, or empty if
     * it couldn't be saved
     */
    std::string SaveCloudCopy(const std::string& id, const std::string& bytes);
    std::string AddLocalNoteFile(const std::string& id, const std::string& bytes);

    /*
     * Dates sort newest first, names and tags A to Z
     */
    std::vector<const NoteSummary*> Query(const LibraryQuery& query) const;

    NoteSummary* FindNote(const std::string& id);
    const Folder* FindFolder(const std::string& id) const;

    /*
     * Folders directly inside parentId, sorted by name
     */
    std::vector<const Folder*> ChildFolders(const std::string& parentId) const;

    /*
     * Root to folderId, for breadcrumbs. Empty for the root
     */
    std::vector<const Folder*> FolderPath(const std::string& folderId) const;

    int CountNotes(const std::string& folderId) const;

    /*
     * Every tag used by a note, once each, A to Z ignoring case
     */
    std::vector<std::string> AllTags() const;

    /*
     * Returns the new id, or empty if the name is blank or taken
     */
    std::string CreateFolder(const std::string& name,
                             const std::string& parentId);
    std::string CopyLocalNote(const std::string& id,
                              const std::string& destination, int64_t now);
    std::string MoveNote(const std::string& id, const std::string& folderId);
    std::string CreateNote(const std::string& folderId, int64_t now);

    /*
     * Returns the note's id after the rename, which changes with the
     * file name, or empty if the title is blank, taken or not allowed
     */
    std::string RenameNote(const std::string& id, const std::string& title);

    void MarkOpened(const std::string& id, int64_t now);
    void ToggleFavorite(const std::string& id);

    /*
     * Returns false if the tag is blank or the note already has it,
     * ignoring case. Surrounding spaces are dropped
     */
    bool AddTag(const std::string& id, const std::string& tag);
    void RemoveTag(const std::string& id, const std::string& tag);
    /*
     * Saved right away like tags, so unsaved edits stay unsaved
     */
    void SetBackground(const std::string& id, PageBackground background);

    /*
     * The note's strokes, history and comments, see NoteSource
     */
    bool LoadContent(const std::string& id, UndoTree& tree,
                     std::vector<Comment>& comments);
    bool SaveContent(const std::string& id, const UndoTree& tree,
                     const std::vector<Comment>& comments, int64_t now);

private:
    bool InView(const NoteSummary& note, const LibraryQuery& query) const;
    bool InFolder(const std::string& folderId,
                  const std::string& ancestorId) const;
    // Lists the cloud files with no note on this device again
    void ListCloudOnly();

    NoteSource* source = nullptr;
    Person user;
    std::vector<Folder> folders;
    std::vector<NoteSummary> notes;
    // Ids of the notes from the server: shared ones and cloud-only ones
    std::set<std::string> onServer;
    NoteCopySources cloudCopySources;
    std::vector<std::string> cloudFiles; // from SetCloudNotes
    std::set<std::string> cloudOnly;     // ids listed from cloudFiles
};
