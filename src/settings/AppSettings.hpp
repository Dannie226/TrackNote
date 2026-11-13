#pragma once

/*
 * The user's app settings, changed on the Settings screen. Everything
 * starts off. Asking to save before closing the app with unsaved changes
 * is always on, so it has no setting here
 */
struct AppSettings {
    // Save the open note to this device when the user stops editing
    bool autosaveLocal = false;
    // Upload the open note to the cloud when the user stops editing
    bool autosaveCloud = false;
    // Ask to save unsaved changes when going back to the library
    bool promptOnExitToLibrary = false;
};
