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
 * D is the draw key, P picks the pen, E the eraser and T text boxes, and
 * A opens the trackpad area window
 */
abstrack::HotkeyEditor MakeShortcuts();

// The key's name for tooltips, like "Space", or "no key" when unbound
std::string ShortcutName(const abstrack::HotkeyEditor& shortcuts, int id);

// Off, hold or toggle for the draw key, with a line on what it's for
void DrawKeyOptions(DrawKeyMode& drawKey);

// The table from the absolute tracking app's settings for the editor's keys
void DrawShortcutTable(abstrack::HotkeyEditor& shortcuts);

/*
 * How the draw key works, then the table of the editor's keys. Opened
 * with the editor's Shortcuts button
 */
void DrawShortcutsWindow(abstrack::HotkeyEditor& shortcuts,
                         DrawKeyMode& drawKey, bool& open);
