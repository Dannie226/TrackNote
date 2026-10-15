#pragma once
// Rebindable hotkeys with a table to change them. Shared by the absolute tracking app's
// settings window and TrackNote's shortcuts window.
#include <string>

#include "abstrack/ui/Hotkeys.hpp"

namespace abstrack {

struct HotkeyEditor {
    HotkeyMap   map;
    int         rebinding = -1; // action waiting for a new key, -1 if none
    std::string notice;         // e.g. which action lost its key to a conflict
};

// e.g. "Ctrl+Shift+T". ImGui already swaps Cmd and Ctrl on macOS, only the names differ.
std::string ChordName(int chord);

// True on the frame the action's key is pressed.
// Not while typing in a field or picking a new key.
bool HotkeyPressed(const HotkeyEditor& editor, int id);

// True while the action's key and its modifiers are held. Same exceptions as HotkeyPressed.
bool HotkeyHeld(const HotkeyEditor& editor, int id);

// One row per action with Change and Clear, what the last change did, and Reset.
// Change opens a popup that waits for the new key.
void DrawHotkeyEditor(HotkeyEditor& editor);

} // namespace abstrack
