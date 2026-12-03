#include "settings/SettingsFile.hpp"

#include "abstrack/ui/Hotkeys.hpp"
#include "settings/AppPaths.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <climits>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

// Bumped if the layout changes in a way older readers would misread
constexpr int kVersion = 1;

const char* const kDrawKeyNames[] = {"off", "hold", "toggle"};
constexpr int kDrawKeyCount = 3;

// By name, so the file reads well and reordering the enums is safe
const char* const kThemeNames[] = {"light", "dark", "highContrast"};
const char* const kSideNames[] = {"left", "right"};
const char* const kToolbarNames[] = {"top", "side"};

// The UI scales the Appearance tab offers
constexpr float kMinUiScale = 0.9f;
constexpr float kMaxUiScale = 1.25f;

// Each reader sets value only when the key is there with the right type

void Read(const json& object, const char* key, bool& value) {
    auto it = object.find(key);
    if (it != object.end() && it->is_boolean()) {
        value = it->get<bool>();
    }
}

void Read(const json& object, const char* key, std::string& value) {
    auto it = object.find(key);
    if (it != object.end() && it->is_string()) {
        value = it->get<std::string>();
    }
}

void Read(const json& object, const char* key, float& value) {
    auto it = object.find(key);
    if (it != object.end() && it->is_number()) {
        value = it->get<float>();
    }
}

// A whole number from low to high. Out of range is pulled in, and a
// fraction or another type keeps the value
void Read(const json& object, const char* key, int& value, int low, int high) {
    auto it = object.find(key);
    if (it != object.end() && it->is_number_integer()) {
        long long read = it->get<long long>();
        value = static_cast<int>(std::clamp<long long>(read, low, high));
    }
}

void Read(const json& object, const char* key, Area& area) {
    auto it = object.find(key);
    if (it == object.end() || !it->is_object()) {
        return;
    }
    Read(*it, "centerX", area.centerX);
    Read(*it, "centerY", area.centerY);
    Read(*it, "width", area.width);
    Read(*it, "height", area.height);
}

void Read(const json& object, const char* key, SavedChords& chords) {
    auto it = object.find(key);
    if (it == object.end() || !it->is_object()) {
        return;
    }
    for (auto entry = it->begin(); entry != it->end(); ++entry) {
        if (entry->is_number_integer() && entry->get<long long>() >= 0 &&
            entry->get<long long>() <= INT_MAX) {
            chords[entry.key()] = entry->get<int>();
        }
    }
}

// Sets value to the index of the name the key holds, if it's one of names
template <typename Enum, int Count>
void ReadName(const json& object, const char* key,
              const char* const (&names)[Count], Enum& value) {
    auto it = object.find(key);
    if (it == object.end() || !it->is_string()) {
        return;
    }
    for (int i = 0; i < Count; i++) {
        if (it->get<std::string>() == names[i]) {
            value = static_cast<Enum>(i);
        }
    }
}

// The accent is an ImU32 (alpha, blue, green, red from the top byte),
// written as "#RRGGBB" like the color pickers show it
std::string AccentText(uint32_t accent) {
    char text[8];
    std::snprintf(text, sizeof(text), "#%02X%02X%02X", accent & 0xFF,
                  (accent >> 8) & 0xFF, (accent >> 16) & 0xFF);
    return text;
}

void ReadAccent(const json& object, const char* key, uint32_t& accent) {
    auto it = object.find(key);
    if (it == object.end() || !it->is_string()) {
        return;
    }
    std::string text = it->get<std::string>();
    if (text.size() != 7 || text[0] != '#' ||
        text.find_first_not_of("0123456789abcdefABCDEF", 1) !=
            std::string::npos) {
        return;
    }
    unsigned long rgb = std::stoul(text.substr(1), nullptr, 16);
    accent =
        0xFF000000u | (rgb & 0xFF) << 16 | (rgb & 0xFF00) | (rgb >> 16 & 0xFF);
}

json AreaJson(const Area& area) {
    return {{"centerX", area.centerX},
            {"centerY", area.centerY},
            {"width", area.width},
            {"height", area.height}};
}

json ChordsJson(const SavedChords& chords) {
    json object = json::object();
    for (const auto& [name, chord] : chords) {
        object[name] = chord;
    }
    return object;
}

// An object parsed from text, or null when text isn't one
json ParseObject(const std::string& text) {
    json parsed = json::parse(text, nullptr, false);
    return parsed.is_object() ? parsed : json();
}

} // namespace

bool operator==(const SavedSettings& a, const SavedSettings& b) {
    return a.app.autosaveLocal == b.app.autosaveLocal &&
           a.app.autosaveCloud == b.app.autosaveCloud &&
           a.app.autosaveDelay == b.app.autosaveDelay &&
           a.app.promptOnExitToLibrary == b.app.promptOnExitToLibrary &&
           a.app.crashRecovery == b.app.crashRecovery &&
           a.drawKey == b.drawKey && a.trackpadArea == b.trackpadArea &&
           a.trackpadRotation == b.trackpadRotation &&
           a.trackpadAreaLocked == b.trackpadAreaLocked &&
           a.shortcuts == b.shortcuts && a.app.theme == b.app.theme &&
           a.app.accent == b.app.accent && a.app.uiScale == b.app.uiScale &&
           a.app.sidebarSide == b.app.sidebarSide &&
           a.app.sidebarCollapsed == b.app.sidebarCollapsed &&
           a.app.toolbar == b.app.toolbar &&
           a.app.editorMenus == b.app.editorMenus &&
           a.notesFolder == b.notesFolder;
}

std::string SettingsToJson(const SavedSettings& settings) {
    int drawKey = settings.drawKey >= 0 && settings.drawKey < kDrawKeyCount
                      ? settings.drawKey
                      : 0;
    json root = {
        {"version", kVersion},
        {"saving",
         {{"autosaveLocal", settings.app.autosaveLocal},
          {"autosaveCloud", settings.app.autosaveCloud},
          {"autosaveDelay", settings.app.autosaveDelay},
          {"promptOnExitToLibrary", settings.app.promptOnExitToLibrary},
          {"crashRecovery", settings.app.crashRecovery}}},
        {"trackpad",
         {{"drawKey", kDrawKeyNames[drawKey]},
          {"area", AreaJson(settings.trackpadArea)},
          {"rotation", settings.trackpadRotation},
          {"lockAspectRatio", settings.trackpadAreaLocked}}},
        {"shortcuts", ChordsJson(settings.shortcuts)},
        {"appearance",
         {{"theme", kThemeNames[static_cast<int>(settings.app.theme) % 3]},
          {"accent", AccentText(settings.app.accent)},
          {"uiScale", settings.app.uiScale}}},
        {"layout",
         {{"sidebar",
           kSideNames[static_cast<int>(settings.app.sidebarSide) % 2]},
          {"sidebarCollapsed", settings.app.sidebarCollapsed},
          {"editorTools",
           kToolbarNames[static_cast<int>(settings.app.toolbar) % 2]},
          {"editorMenus", settings.app.editorMenus}}},
        {"library", {{"notesFolder", settings.notesFolder}}},
    };
    return root.dump(2);
}

bool SettingsFromJson(const std::string& text, SavedSettings& settings) {
    json root = ParseObject(text);
    if (root.is_null()) {
        return false;
    }
    auto saving = root.find("saving");
    if (saving != root.end() && saving->is_object()) {
        Read(*saving, "autosaveLocal", settings.app.autosaveLocal);
        Read(*saving, "autosaveCloud", settings.app.autosaveCloud);
        Read(*saving, "autosaveDelay", settings.app.autosaveDelay,
             kMinAutosaveDelay, kMaxAutosaveDelay);
        Read(*saving, "promptOnExitToLibrary",
             settings.app.promptOnExitToLibrary);
        Read(*saving, "crashRecovery", settings.app.crashRecovery);
    }
    auto trackpad = root.find("trackpad");
    if (trackpad != root.end() && trackpad->is_object()) {
        auto drawKey = trackpad->find("drawKey");
        if (drawKey != trackpad->end() && drawKey->is_string()) {
            for (int i = 0; i < kDrawKeyCount; i++) {
                if (drawKey->get<std::string>() == kDrawKeyNames[i]) {
                    settings.drawKey = i;
                }
            }
        }
        Read(*trackpad, "area", settings.trackpadArea);
        Read(*trackpad, "rotation", settings.trackpadRotation);
        Read(*trackpad, "lockAspectRatio", settings.trackpadAreaLocked);
    }
    Read(root, "shortcuts", settings.shortcuts);
    auto appearance = root.find("appearance");
    if (appearance != root.end() && appearance->is_object()) {
        ReadName(*appearance, "theme", kThemeNames, settings.app.theme);
        ReadAccent(*appearance, "accent", settings.app.accent);
        // A scale the tab doesn't offer could make the app unusable
        float scale = settings.app.uiScale;
        Read(*appearance, "uiScale", scale);
        if (scale >= kMinUiScale && scale <= kMaxUiScale) {
            settings.app.uiScale = scale;
        }
    }
    auto layout = root.find("layout");
    if (layout != root.end() && layout->is_object()) {
        ReadName(*layout, "sidebar", kSideNames, settings.app.sidebarSide);
        Read(*layout, "sidebarCollapsed", settings.app.sidebarCollapsed);
        ReadName(*layout, "editorTools", kToolbarNames, settings.app.toolbar);
        Read(*layout, "editorMenus", settings.app.editorMenus);
    }
    auto library = root.find("library");
    if (library != root.end() && library->is_object()) {
        Read(*library, "notesFolder", settings.notesFolder);
    }
    return true;
}

std::string TrackingToJson(const SavedTracking& tracking) {
    json root = {
        {"version", kVersion},
        {"screenArea", AreaJson(tracking.screenArea)},
        {"trackpadArea", AreaJson(tracking.trackpadArea)},
        {"rotation", tracking.rotation},
        {"lockAspectRatio", tracking.lockAspectRatio},
        {"hotkeys", ChordsJson(tracking.hotkeys)},
    };
    return root.dump(2);
}

bool TrackingFromJson(const std::string& text, SavedTracking& tracking) {
    json root = ParseObject(text);
    if (root.is_null()) {
        return false;
    }
    Read(root, "screenArea", tracking.screenArea);
    Read(root, "trackpadArea", tracking.trackpadArea);
    Read(root, "rotation", tracking.rotation);
    Read(root, "lockAspectRatio", tracking.lockAspectRatio);
    Read(root, "hotkeys", tracking.hotkeys);
    return true;
}

SavedChords ChordsByName(const HotkeyMap& map) {
    SavedChords chords;
    for (const Hotkey& hotkey : map.All()) {
        chords[hotkey.name] = hotkey.chord;
    }
    return chords;
}

void ApplyChords(const SavedChords& chords, HotkeyMap& map) {
    // Unbinding first, so a saved key moved from one action to another
    // isn't refused as taken by the action that's about to lose it
    for (size_t i = 0; i < map.All().size(); i++) {
        if (chords.count(map.All()[i].name)) {
            map.Unbind(static_cast<int>(i));
        }
    }
    for (size_t i = 0; i < map.All().size(); i++) {
        auto saved = chords.find(map.All()[i].name);
        if (saved != chords.end() && saved->second != 0) {
            map.Bind(static_cast<int>(i), saved->second);
        }
    }
}

std::string SettingsFilePath(const char* fileName) {
    std::string folder = AppDataFolder();
    if (folder.empty()) {
        return "";
    }
    return (fs::u8path(folder) / fileName).u8string();
}

bool ReadTextFile(const std::string& path, std::string& text) {
    std::ifstream file(fs::u8path(path), std::ios::binary);
    if (!file) {
        return false;
    }
    std::ostringstream contents;
    contents << file.rdbuf();
    text = contents.str();
    return true;
}

bool WriteTextFile(const std::string& path, const std::string& text) {
    fs::path target = fs::u8path(path);
    std::error_code error;
    if (target.has_parent_path()) {
        fs::create_directories(target.parent_path(), error);
    }
    fs::path temporary = target;
    temporary += ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        if (!file) {
            return false;
        }
        file << text;
        file.flush();
        if (!file) {
            return false;
        }
    }
    fs::rename(temporary, target, error);
    if (error) {
        // Some platforms won't rename over an existing file
        fs::remove(target, error);
        fs::rename(temporary, target, error);
    }
    if (error) {
        fs::remove(temporary, error);
        return false;
    }
    return true;
}
