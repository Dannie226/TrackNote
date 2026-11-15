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
    kShortcutTrackpadArea,
    kShortcutText,
    kShortcutPreviousPage,
    kShortcutNextPage,
    kShortcutZoomIn,
    kShortcutZoomOut,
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
 * opens the trackpad settings, the arrows turn the page, and = and -
 * zoom in and out
 */
abstrack::HotkeyEditor MakeShortcuts();

// The key's name for tooltips, like "Space", or "no key" when unbound
std::string ShortcutName(const abstrack::HotkeyEditor& shortcuts, int id);

// Off, hold or toggle for the draw key, with a line on what it's for
void DrawKeyOptions(DrawKeyMode& drawKey);

// The table from the absolute tracking app's settings for the editor's
// keys. Shown in the Shortcuts tab of the Settings screen and window
void DrawShortcutTable(abstrack::HotkeyEditor& shortcuts);
