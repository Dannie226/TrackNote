#pragma once

#include <cstdint>
#include <string>
#include <vector>

/*
 * A recovery copy of one note's unsaved changes, kept apart from the note
 * itself so a crash or force close doesn't lose them. It's never the
 * saved note: TrackNote deletes it once the note is saved, the changes
 * are thrown away, or the app closes normally, so one that's still there
 * at launch means the app didn't close properly
 */
struct RecoveryCopy {
    std::string noteId;
    std::string title;       // shown when offering it back
    bool shared = false;     // someone else's note, shared with the user
    std::string ownerId;     // the shared note's owner
    std::string notesFolder; // the library's folder it was written from
    int64_t savedAt = 0;     // unix seconds
    std::string bytes;       // the whole note, as a note file
};

/*
 * The folder of recovery copies. Each copy is two files named for its
 * note: the note file, then a small description written after it, so a
 * copy cut off part way through is never offered
 */
class RecoveryStore {
public:
    // Empty: there's nowhere to keep copies, and every call does nothing
    explicit RecoveryStore(std::string folder = "");

    const std::string& Folder() const { return folder; }

    // Replaces the note's copy. False if it couldn't be written
    bool Write(const RecoveryCopy& copy);
    // Deletes the note's copy, if it has one
    void Remove(const std::string& noteId);
    // Every complete copy, oldest first. Half written ones are skipped
    std::vector<RecoveryCopy> List() const;
    bool Has(const std::string& noteId) const;

private:
    std::string folder;
};

std::string RecoveryFolder();
