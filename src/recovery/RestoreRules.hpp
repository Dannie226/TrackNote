#pragma once

// What a recovery copy left by a crash can be restored into, offered by
// the prompt on the next launch (see App::RestoreCopy)

#include "recovery/RecoveryStore.hpp"

#include <string>

enum class RestoreKind : unsigned char {
    IntoNote,    // the note is here, so the changes go back into it
    AsNewNote,   // the note was deleted, so they become a new note
    SignInFirst, // a shared note, and shared notes need the account
    NotShared,   // signed in, but the note isn't shared with the user now
    ViewOnly,    // shared with the user to read now, so it can't change
    // From another notes folder than the one open, which is still there
    // (or the sample notes), so it's opened and then the copy restored
    SwitchFolder,
    OtherFolder, // from another notes folder that isn't there anymore
    NoFolder,    // a deleted sample note, with no folder to make it in
};

// The app as it is now, for the copy's note
struct RestoreContext {
    std::string notesFolder; // the library's, empty for sample notes
    bool signedIn = false;
    bool noteExists = false; // in the library, the same kind as the copy
    bool viewOnly = false;   // the note is shared to read
    // The folder the copy was written from is still there
    bool copyFolderExists = false;
};

RestoreKind HowToRestore(const RecoveryCopy& copy,
                         const RestoreContext& context);

bool CanRestore(RestoreKind kind);

// Why it can't be restored now, for the prompt. Empty when it can
const char* RestoreProblem(RestoreKind kind);

// The same folder, however the path was typed
bool SameFolder(const std::string& a, const std::string& b);
