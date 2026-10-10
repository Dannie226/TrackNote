#pragma once

#include "model/Note.hpp"

#include <cstdint>
#include <string>
#include <vector>

/*
 * Where the library gets its notes and folders from, and where
 * changes made in the library are written back to
 */
class NoteSource {
  public:
    virtual ~NoteSource() = default;

    /*
     * Whoever is using the app. Notes owned by anyone else are
     * shared with them
     */
    virtual Person GetCurrentUser() const = 0;

    virtual std::vector<Folder> LoadFolders() = 0;
    virtual std::vector<NoteSummary> LoadNotes() = 0;

    /*
     * Returns the new folder, or one with an empty id on failure
     */
    virtual Folder CreateFolder(const std::string& name,
                                const std::string& parentId) = 0;
    virtual NoteSummary CreateNote(const std::string& folderId,
                                   int64_t now) = 0;

    /*
     * Called after the library changes a note's info
     */
    virtual void SaveNote(const NoteSummary& note) = 0;
};

/*
 * Fixed sample notes so the library works before any are on disk.
 * Changes only last until the app closes
 */
class MockNoteSource : public NoteSource {
  public:
    explicit MockNoteSource(int64_t now) : now(now) {}

    Person GetCurrentUser() const override;
    std::vector<Folder> LoadFolders() override;
    std::vector<NoteSummary> LoadNotes() override;
    Folder CreateFolder(const std::string& name,
                        const std::string& parentId) override;
    NoteSummary CreateNote(const std::string& folderId, int64_t now) override;
    void SaveNote(const NoteSummary&) override {}

  private:
    int64_t now;
    int nextId = 1;
};
