#pragma once

#include "abstrack/tracking/Tracking.hpp"
#include "settings/AppSettings.hpp"

#include <map>
#include <string>

class HotkeyMap;

/*
 * Settings kept between runs, as JSON in the user's TrackNote folder
 * (AppDataFolder). TrackNote and the absolute tracking app each have a
 * file. Reading a file only changes what it has, so a setting added later,
 * or a broken value, keeps its default. TrackNote's has the Settings
 * screen's tabs: saving, the trackpad, shortcuts, and appearance and
 * layout
 */

// Keys by action name, so reordering or adding actions keeps the others.
// A chord is ImGuiKey | ImGuiMod_*, 0 when the action has no key
using SavedChords = std::map<std::string, int>;

// What TrackNote keeps: the Settings screen's tabs
struct SavedSettings {
    AppSettings app;
    int drawKey = 0; // DrawKeyMode: 0 off, 1 hold, 2 toggle
    Area trackpadArea = {0.5f, 0.5f, 1.0f, 1.0f};
    float trackpadRotation = 0.0f;
    bool trackpadAreaLocked = false;
    SavedChords shortcuts;
    // The library's notes folder, opened again at launch. Empty for the
    // sample notes
    std::string notesFolder;
};

bool operator==(const SavedSettings& a, const SavedSettings& b);
inline bool operator!=(const SavedSettings& a, const SavedSettings& b) {
    return !(a == b);
}

// What the absolute tracking app keeps. Tracking itself always starts off
struct SavedTracking {
    Area screenArea; // from the desktop's top-left, like its GUI
    Area trackpadArea = {0.5f, 0.5f, 1.0f, 1.0f};
    float rotation = 0.0f;
    bool lockAspectRatio = false;
    SavedChords hotkeys;
};

std::string SettingsToJson(const SavedSettings& settings);
// False when text isn't a JSON object. Fills in what it can either way
bool SettingsFromJson(const std::string& text, SavedSettings& settings);

std::string TrackingToJson(const SavedTracking& tracking);
bool TrackingFromJson(const std::string& text, SavedTracking& tracking);

// Every action's chord by name
SavedChords ChordsByName(const HotkeyMap& map);

/*
 * Binds each saved chord to the action with that name. Names the map
 * doesn't have are skipped, and actions the file doesn't name keep their
 * keys, so a shortcut added in a later version gets its default
 */
void ApplyChords(const SavedChords& chords, HotkeyMap& map);

// fileName in the user's TrackNote folder, or empty if there isn't one
std::string SettingsFilePath(const char* fileName);

// The whole file, false if it couldn't be read
bool ReadTextFile(const std::string& path, std::string& text);

/*
 * Writes through a temporary file next to it, then swaps it in, so a crash
 * mid-write leaves the old file. Makes the folder if needed. False if it
 * couldn't be written
 */
bool WriteTextFile(const std::string& path, const std::string& text);
