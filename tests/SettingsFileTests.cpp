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

int main() {
    TestSettingsRoundTrip();
    TestMissingValuesKeepDefaults();
    TestAutosaveDelay();
    TestCrashRecoveryTurnedOff();
    TestBrokenValuesAreSkipped();
    TestNotJsonIsRefused();
    TestTrackingRoundTrip();
    TestChordsByNameRoundTrip();
    TestNewAndRemovedActions();
    TestSwappedKeys();
    TestFiles();
    return CheckResult("SettingsFileTests");
}
