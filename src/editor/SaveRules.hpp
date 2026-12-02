#pragma once

// What happens to unsaved changes when the user leaves a note for the
// library or closes the app: whether autosave takes care of them, or the
// save prompt asks. App::LeaveEditor and App::RequestQuit follow these

#include "editor/Autosave.hpp"
#include "settings/AppSettings.hpp"

#include <string>
#include <vector>

// A note's side of it
struct NoteSaveState {
    std::string id;
    bool unsaved = false;  // changes since the last save
    bool shared = false;   // someone else's note, shared with the user
    bool viewOnly = false; // shared to read, so there's nothing to save
};

// The app's side of it
struct SaveSetup {
    AppSettings settings;
    bool hasNotesFolder = false; // sample notes have nowhere to be saved
    bool signedIn = false;
};

// Whether the note has changes the user could save
bool CanSave(const NoteSaveState& note);

// Whether autosave saves this note, with its setting on. To this device:
// the user's own notes, with a folder to save in. To the cloud: once
// signed in, notes they can change (their own are saved to disk on the
// way, so they need the folder too)
bool LocalAutosaveApplies(const NoteSaveState& note, const SaveSetup& setup);
bool CloudAutosaveApplies(const NoteSaveState& note, const SaveSetup& setup);

enum class LeaveAction : unsigned char {
    Leave,         // go, with nothing to save or autosave sending it
    SaveThenLeave, // local autosave saves it now instead of in a moment
    Ask,           // the save prompt asks first
};

// Going back to the library from the editor
LeaveAction ActionOnLeave(const NoteSaveState& note, const SaveSetup& setup);
// When SaveThenLeave's save fails: asks if the setting is on
LeaveAction ActionAfterFailedSave(const SaveSetup& setup);

// The notes the save prompt asks about, in the order given. After Save,
// it's called again so the notes that saved drop off
std::vector<std::string> NotesToAsk(const std::vector<NoteSaveState>& notes);

/*
 * Whether a note needs its recovery copy written: it has unsaved changes,
 * its copy isn't a crash's waiting to be offered (held), and the note has
 * changed since its copy was last written (written is null if it hasn't
 * got one this run)
 */
bool NeedsRecoveryCopy(const NoteVersion& current, bool saved, bool held,
                       const NoteVersion* written);
