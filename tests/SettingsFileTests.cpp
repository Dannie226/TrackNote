// Settings and shortcuts written to disk come back the same, and a file
// with missing, unknown or broken values keeps the defaults for those

#include "./Check.hpp"
#include "abstrack/ui/Hotkeys.hpp"
#include "settings/SettingsFile.hpp"

#include <filesystem>
#include <string>

namespace fs = std::filesystem;

static SavedSettings Changed() {
    SavedSettings settings;
    settings.app.autosaveLocal = true;
    settings.app.autosaveCloud = true;
    settings.app.autosaveDelay = 12;
    settings.app.promptOnExitToLibrary = true;
    settings.app.crashRecovery = false; // the one that starts on
    settings.drawKey = 2;
    settings.trackpadArea = {0.25f, 0.75f, 0.5f, 0.4f};
    settings.trackpadRotation = 90.0f;
    settings.trackpadAreaLocked = true;
    settings.shortcuts = {{"Pen", 80}, {"Zoom in", 0}};
    settings.notesFolder = "C:/Users/me/Documents/Notes été";
    settings.app.theme = ThemeKind::HighContrast;
    settings.app.accent = 0xFFEB6325; // #2563EB
    settings.app.uiScale = 1.25f;
    settings.app.sidebarSide = SidebarSide::Right;
    settings.app.sidebarCollapsed = true;
    settings.app.toolbar = ToolbarPlace::Top;
    return settings;
}

static void TestSettingsRoundTrip() {
    SavedSettings written = Changed();
    SavedSettings read;
    CHECK(SettingsFromJson(SettingsToJson(written), read));
    CHECK(read == written);
}

// A file from an older version, or edited by hand, only changes what it
// has. The rest stays as it was
static void TestMissingValuesKeepDefaults() {
    SavedSettings read;
    CHECK(SettingsFromJson(R"({"saving": {"autosaveLocal": true}})", read));
    CHECK(read.app.autosaveLocal);
    CHECK(!read.app.autosaveCloud);
    // A file from before crash recovery existed leaves it on
    CHECK(read.app.crashRecovery);
    CHECK(read.drawKey == 0);
    CHECK(read.trackpadArea == (Area{0.5f, 0.5f, 1.0f, 1.0f}));
    CHECK(read.shortcuts.empty());
}

// The interval starts at 3 seconds, and one out of range or not a whole
// number of seconds can't make autosave save every frame or never
static void TestAutosaveDelay() {
    SavedSettings read;
    CHECK(read.app.autosaveDelay == 3);
    CHECK(SettingsFromJson(R"({"saving": {}})", read));
    CHECK(read.app.autosaveDelay == 3);

    CHECK(SettingsFromJson(R"({"saving": {"autosaveDelay": 45}})", read));
    CHECK(read.app.autosaveDelay == 45);

    CHECK(SettingsFromJson(R"({"saving": {"autosaveDelay": 0}})", read));
    CHECK(read.app.autosaveDelay == kMinAutosaveDelay);
    CHECK(SettingsFromJson(R"({"saving": {"autosaveDelay": -20}})", read));
    CHECK(read.app.autosaveDelay == kMinAutosaveDelay);
    CHECK(SettingsFromJson(
        R"({"saving": {"autosaveDelay": 99999999999}})", read));
    CHECK(read.app.autosaveDelay == kMaxAutosaveDelay);

    read.app.autosaveDelay = 7;
    CHECK(SettingsFromJson(R"({"saving": {"autosaveDelay": 2.5}})", read));
    CHECK(read.app.autosaveDelay == 7);
    CHECK(SettingsFromJson(R"({"saving": {"autosaveDelay": "10"}})", read));
    CHECK(read.app.autosaveDelay == 7);

    // A change is a change, so it gets written
    SavedSettings a, b;
    b.app.autosaveDelay = 10;
    CHECK(!(a == b));
}

// The notes folder comes back for the next launch. A file from before
// it was kept, or a broken value, means the sample notes
static void TestNotesFolder() {
    SavedSettings read;
    CHECK(read.notesFolder.empty());
    CHECK(SettingsFromJson(R"({"saving": {}})", read));
    CHECK(read.notesFolder.empty());
    CHECK(SettingsFromJson(
        R"({"library": {"notesFolder": "D:\\School\\Notes"}})", read));
    CHECK(read.notesFolder == "D:\\School\\Notes");

    SavedSettings kept;
    kept.notesFolder = "D:/Notes";
    CHECK(SettingsFromJson(R"({"library": {"notesFolder": 5}})", kept));
    CHECK(kept.notesFolder == "D:/Notes");

    // Choosing another folder is a change, so it gets written
    SavedSettings a, b;
    b.notesFolder = "D:/Notes";
    CHECK(!(a == b));
}

static void TestCrashRecoveryTurnedOff() {
    SavedSettings read;
    CHECK(SettingsFromJson(R"({"saving": {"crashRecovery": false}})", read));
    CHECK(!read.app.crashRecovery);
}

static void TestBrokenValuesAreSkipped() {
    SavedSettings read;
    CHECK(SettingsFromJson(R"({
        "saving": {"autosaveLocal": "yes", "autosaveCloud": 1},
        "trackpad": {"drawKey": "sometimes", "rotation": "left",
                     "area": [1, 2, 3, 4]},
        "shortcuts": {"Pen": "P", "Eraser": -5, "Text": 84}
    })", read));
    CHECK(!read.app.autosaveLocal);
    CHECK(!read.app.autosaveCloud);
    CHECK(read.drawKey == 0);
    CHECK(read.trackpadRotation == 0.0f);
    CHECK(read.trackpadArea == (Area{0.5f, 0.5f, 1.0f, 1.0f}));
    CHECK(read.shortcuts.size() == 1);
    CHECK(read.shortcuts["Text"] == 84);
}

static void TestNotJsonIsRefused() {
    SavedSettings read = Changed();
    CHECK(!SettingsFromJson("not json {", read));
    CHECK(!SettingsFromJson("[1, 2]", read));
    CHECK(!SettingsFromJson("", read));
    CHECK(read == Changed()); // left alone
}

static void TestTrackingRoundTrip() {
    SavedTracking written;
    written.screenArea = {960.0f, 540.0f, 1920.0f, 1080.0f};
    written.trackpadArea = {0.4f, 0.6f, 0.8f, 0.45f};
    written.rotation = 180.0f;
    written.lockAspectRatio = true;
    written.hotkeys = {{"Toggle absolute tracking", 1234}};

    SavedTracking read;
    CHECK(TrackingFromJson(TrackingToJson(written), read));
    CHECK(read.screenArea == written.screenArea);
    CHECK(read.trackpadArea == written.trackpadArea);
    CHECK(read.rotation == written.rotation);
    CHECK(read.lockAspectRatio);
    CHECK(read.hotkeys == written.hotkeys);
}

// Plain ints for keys, like ImGuiKey values, so no ImGui is needed
static HotkeyMap MakeMap() {
    HotkeyMap map;
    map.Add("Pen", 1);
    map.Add("Eraser", 2);
    map.Add("Text", 3);
    return map;
}

static void TestChordsByNameRoundTrip() {
    HotkeyMap map = MakeMap();
    map.Bind(0, 10);
    map.Unbind(2);

    HotkeyMap loaded = MakeMap();
    ApplyChords(ChordsByName(map), loaded);
    CHECK(loaded.Get(0).chord == 10);
    CHECK(loaded.Get(1).chord == 2);
    CHECK(loaded.Get(2).chord == 0);
}

// An action the file doesn't name keeps its default, and a name the app
// no longer has is skipped
static void TestNewAndRemovedActions() {
    HotkeyMap loaded = MakeMap();
    ApplyChords({{"Pen", 20}, {"Old action", 30}}, loaded);
    CHECK(loaded.Get(0).chord == 20);
    CHECK(loaded.Get(1).chord == 2);
    CHECK(loaded.Get(2).chord == 3);
    CHECK(loaded.Find(30) == -1);
}

// Two actions that swapped keys load swapped, rather than one losing its
// key to the other's default
static void TestSwappedKeys() {
    HotkeyMap loaded = MakeMap();
    ApplyChords({{"Pen", 2}, {"Eraser", 1}}, loaded);
    CHECK(loaded.Get(0).chord == 2);
    CHECK(loaded.Get(1).chord == 1);
    CHECK(loaded.Get(2).chord == 3);
}

static void TestFiles() {
    fs::path folder = fs::temp_directory_path() / "TrackNoteSettingsTests";
    std::error_code error;
    fs::remove_all(folder, error);
    std::string path = (folder / "nested" / "settings.json").u8string();

    std::string text;
    CHECK(!ReadTextFile(path, text));

    // Makes the folders, then replaces the file the second time
    CHECK(WriteTextFile(path, "first"));
    CHECK(ReadTextFile(path, text) && text == "first");
    CHECK(WriteTextFile(path, "second"));
    CHECK(ReadTextFile(path, text) && text == "second");
    CHECK(!fs::exists(fs::u8path(path + ".tmp")));

    fs::remove_all(folder, error);
}

// The theme and layout are written by name, and the accent as the hex
// the color pickers show, so the file reads well by hand
static void TestAppearanceIsReadable() {
    std::string text = SettingsToJson(Changed());
    CHECK(text.find("\"highContrast\"") != std::string::npos);
    CHECK(text.find("\"#2563EB\"") != std::string::npos);
    CHECK(text.find("\"right\"") != std::string::npos);
    CHECK(text.find("\"top\"") != std::string::npos);

    SavedSettings read;
    CHECK(SettingsFromJson(R"({"appearance": {"accent": "#16a34a"}})", read));
    CHECK(read.app.accent == 0xFF4AA316);
}

// Changing only the theme or layout counts as a change, so it's written
static void TestAppearanceChangesAreSaved() {
    SavedSettings before;
    SavedSettings after;
    after.app.theme = ThemeKind::Dark;
    CHECK(before != after);
    after = before;
    after.app.toolbar = ToolbarPlace::Top;
    CHECK(before != after);
    after = before;
    after.app.uiScale = 1.1f;
    CHECK(before != after);
}

// Unknown names, scales the tab doesn't offer and broken colors keep the
// defaults, so a bad file can't make the app unusable
static void TestBadAppearanceKeepsDefaults() {
    SavedSettings read;
    CHECK(SettingsFromJson(R"({
        "appearance": {"theme": "neon", "accent": "blue", "uiScale": 40},
        "layout": {"sidebar": 7, "sidebarCollapsed": "yes",
                   "editorTools": "bottom"}
    })",
                           read));
    SavedSettings defaults;
    CHECK(read == defaults);

    CHECK(SettingsFromJson(R"({"appearance": {"accent": "#12345"}})", read));
    CHECK(read.app.accent == defaults.app.accent);
    CHECK(SettingsFromJson(R"({"appearance": {"uiScale": 0.2}})", read));
    CHECK(read.app.uiScale == 1.0f);

    // A file from before the Appearance tab keeps the defaults too
    CHECK(SettingsFromJson(R"({"saving": {"autosaveLocal": true}})", read));
    CHECK(read.app.theme == ThemeKind::Light);
    CHECK(read.app.sidebarSide == SidebarSide::Left);
    CHECK(read.app.toolbar == ToolbarPlace::Side);
}

int main() {
    TestSettingsRoundTrip();
    TestMissingValuesKeepDefaults();
    TestAutosaveDelay();
    TestNotesFolder();
    TestCrashRecoveryTurnedOff();
    TestBrokenValuesAreSkipped();
    TestNotJsonIsRefused();
    TestAppearanceIsReadable();
    TestAppearanceChangesAreSaved();
    TestBadAppearanceKeepsDefaults();
    TestTrackingRoundTrip();
    TestChordsByNameRoundTrip();
    TestNewAndRemovedActions();
    TestSwappedKeys();
    TestFiles();
    return CheckResult("SettingsFileTests");
}
