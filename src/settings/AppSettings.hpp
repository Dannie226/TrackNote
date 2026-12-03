#pragma once

#include <cstdint>

// The built-in themes, from ui/Theme.hpp
enum class ThemeKind : uint8_t { Light, Dark, HighContrast };

// Which side of the window the sidebar is on
enum class SidebarSide : uint8_t { Left, Right };

// Where the editor's drawing tools go: in the bar above the canvas, or
// down a strip beside it
enum class ToolbarPlace : uint8_t { Top, Side };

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
    // How the app looks, from the Appearance tab
    ThemeKind theme = ThemeKind::Light;
    uint32_t accent = 0xFFED3A7C; // kAccents[0], as an ImU32
    float uiScale = 1.0f;
    // Where things go, from the Appearance tab's Layout section
    SidebarSide sidebarSide = SidebarSide::Left;
    bool sidebarCollapsed = false; // icons only
    ToolbarPlace toolbar = ToolbarPlace::Side;
    // The editor's dropdown menus, as the arrow before them was left
    bool editorMenus = false;
};
