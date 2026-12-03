#pragma once

#include "abstrack/ui/HotkeyEditor.hpp"

#include <cstdint>
#include <string>

// Editor actions with a key that can be changed, in the order
// MakeShortcuts adds them
enum ShortcutId {
    kShortcutDrawingMode,
    kShortcutCue,
    kShortcutDraw,
    kShortcutPen,
    kShortcutEraser,
    kShortcutSettings,
    kShortcutLasso,
    kShortcutText,
    kShortcutPreviousPage,
    kShortcutNextPage,
    kShortcutZoomIn,
    kShortcutZoomOut,
    kShortcutZoomToSelection, // fits the view to the lasso selection
    kShortcutPreviousView,    // back from a jump, like a zoom to a selection
    kShortcutOverlay,         // works in every app, see GlobalHotkey
};

// How the draw key works in relative mode, where the absolute tracking
// app moves the cursor and the key stands in for the mouse button
enum class DrawKeyMode : uint8_t {
    Off,
    Hold,   // draws while the key is held
    Toggle, // one press starts drawing, the next stops it
};

/*
 * Space switches between relative and absolute mode, C shows the cue,
 * D is the draw key, P picks the pen, E the eraser and T text boxes, A
 * opens the trackpad settings, the arrows turn the page, = and - zoom
 * in and out, Z zooms to the selection, Alt+Left goes back to the
 * previous view, and Ctrl+Shift+D (Cmd+Shift+D on macOS) shows the
 * screen overlay from any app
 */
abstrack::HotkeyEditor MakeShortcuts();

// The key's name for tooltips, like "Space", or "no key" when unbound
std::string ShortcutName(const abstrack::HotkeyEditor& shortcuts, int id);

// Off, hold or toggle for the draw key, with a line on what it's for
void DrawKeyOptions(DrawKeyMode& drawKey);

// The table from the absolute tracking app's settings for the editor's
// keys. Shown in the Shortcuts tab of the Settings screen and window
void DrawShortcutTable(abstrack::HotkeyEditor& shortcuts);

// A chord as the OS sees it, for watching it in every app. ImGui's Ctrl
// is Cmd on macOS, and its Super is Ctrl there
struct GlobalKey {
    enum Kind : uint8_t { Unusable, Letter, Digit, Function };
    Kind kind = Unusable;
    int index = 0; // 0 for A, 0, or F1
    bool ctrl = false;
    bool shift = false;
    bool alt = false;
    bool super = false;
};

/*
 * The chord as a key the OS can watch in every app. Kind is Unusable when it
 * can't be: no key, a key other than a letter, digit or F1 to F12, or a
 * letter or digit without Ctrl, Alt or Cmd, which would take that key
 * away from typing in every other app
 */
GlobalKey ToGlobalKey(int chord);

// Why the chord can't work in every app, or empty when it can
std::string GlobalKeyProblem(int chord);
