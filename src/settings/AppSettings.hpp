#pragma once

// The autosave delays the Saving tab offers, in seconds
constexpr int kMinAutosaveDelay = 1;
constexpr int kMaxAutosaveDelay = 60;

/*
 * The user's app settings, changed on the Settings screen. Everything
 * starts off except crash recovery, which only protects unsaved work.
 * Asking to save before closing the app with unsaved changes is always
 * on, so it has no setting here
 */
struct AppSettings {
    // Save the open note to this device when the user stops editing
    bool autosaveLocal = false;
    // Upload the open note to the cloud when the user stops editing
    bool autosaveCloud = false;
    // How long the user has to stop editing before either autosave saves,
    // in whole seconds, from kMinAutosaveDelay to kMaxAutosaveDelay
    int autosaveDelay = 3;
    // Ask to save unsaved changes when going back to the library
    bool promptOnExitToLibrary = false;
    // Keep a recovery copy of the open note's unsaved changes, offered
    // back on the next launch if TrackNote closes without saving them
    bool crashRecovery = true;
};
