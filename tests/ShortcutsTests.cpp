// The editor's shortcuts and the app settings start the way the Settings
// screen expects, and the zoom keys zoom about the canvas center

#include "./Check.hpp"
#include "Camera.hpp"
#include "settings/AppSettings.hpp"
#include "ui/Shortcuts.hpp"

#include "imgui.h"

#include <cmath>
#include <set>
#include <string>

// Each id's name, in ShortcutId's order. The editor looks keys up by id,
// and the settings file stores them by name, so both have to match here
static void TestIdsKeepTheirOrder() {
    abstrack::HotkeyEditor shortcuts = MakeShortcuts();
    const char* const kNames[] = {
        "Switch relative / absolute mode",
        "Show cue",
        "Draw (relative mode)",
        "Pen",
        "Eraser",
        "Trackpad area settings",
        "Text",
        "Previous Page",
        "Next Page",
        "Zoom in",
        "Zoom out",
        "Draw on screen (in any app)",
    };
    constexpr int kCount = static_cast<int>(sizeof(kNames) / sizeof(kNames[0]));
    CHECK(static_cast<int>(shortcuts.map.All().size()) == kCount);
    CHECK(kShortcutOverlay == kCount - 1);
    for (int id = 0; id < kCount && id < static_cast<int>(shortcuts.map.All().size());
         id++) {
        CHECK(shortcuts.map.Get(id).name == kNames[id]);
    }
}

static void TestZoomKeys() {
    abstrack::HotkeyEditor shortcuts = MakeShortcuts();
    CHECK(shortcuts.map.Get(kShortcutZoomIn).chord == ImGuiKey_Equal);
    CHECK(shortcuts.map.Get(kShortcutZoomOut).chord == ImGuiKey_Minus);
    CHECK(ShortcutName(shortcuts, kShortcutZoomIn) != "no key");

    shortcuts.map.Unbind(kShortcutZoomIn);
    CHECK(ShortcutName(shortcuts, kShortcutZoomIn) == "no key");
}

// No two defaults share a key, or one would have lost it when added
static void TestDefaultsDontClash() {
    abstrack::HotkeyEditor shortcuts = MakeShortcuts();
    std::set<int> chords;
    for (const Hotkey& hotkey : shortcuts.map.All()) {
        CHECK(hotkey.chord != 0);
        CHECK(hotkey.chord == hotkey.defaultChord);
        chords.insert(hotkey.chord);
    }
    CHECK(chords.size() == shortcuts.map.All().size());
}

// Giving zoom in the pen's key takes it from the pen, and Reset puts
// every key back
static void TestRebindAndReset() {
    abstrack::HotkeyEditor shortcuts = MakeShortcuts();
    CHECK(shortcuts.map.Bind(kShortcutZoomIn, ImGuiKey_P) == kShortcutPen);
    CHECK(shortcuts.map.Get(kShortcutZoomIn).chord == ImGuiKey_P);
    CHECK(shortcuts.map.Get(kShortcutPen).chord == 0);

    shortcuts.map.ResetToDefaults();
    CHECK(shortcuts.map.Get(kShortcutZoomIn).chord == ImGuiKey_Equal);
    CHECK(shortcuts.map.Get(kShortcutPen).chord == ImGuiKey_P);
}

// Everything is off until the user turns it on in Settings, except crash
// recovery, which only protects unsaved work
static void TestSettingsStartOff() {
    AppSettings settings;
    CHECK(!settings.autosaveLocal);
    CHECK(!settings.autosaveCloud);
    CHECK(!settings.promptOnExitToLibrary);
    CHECK(settings.crashRecovery);
}

static bool Near(double a, double b) { return std::fabs(a - b) < 1e-9; }

// One zoom key press in then one out puts the view back, and the point at
// the center of the canvas stays there throughout
static void TestZoomAboutCenter() {
    Camera camera(Vector2(400, 300), Vector2(800, 600));
    Vector2 center = camera.LocalToWorldSpace(Vector2(0, 0));

    camera.ZoomAbout(Vector2(0, 0), 1.25);
    CHECK(Near(camera.GetSize().x, 800 / 1.25));
    CHECK(Near(camera.GetSize().y, 600 / 1.25));
    Vector2 zoomed = camera.LocalToWorldSpace(Vector2(0, 0));
    CHECK(Near(zoomed.x, center.x) && Near(zoomed.y, center.y));

    camera.ZoomAbout(Vector2(0, 0), 1 / 1.25);
    CHECK(Near(camera.GetSize().x, 800) && Near(camera.GetSize().y, 600));
    CHECK(Near(camera.GetPosition().x, 400) &&
          Near(camera.GetPosition().y, 300));
}

int main() {
    // Key names come from ImGui, which needs a context but no window
    ImGui::CreateContext();
    TestIdsKeepTheirOrder();
    TestZoomKeys();
    TestDefaultsDontClash();
    TestRebindAndReset();
    TestSettingsStartOff();
    TestZoomAboutCenter();
    ImGui::DestroyContext();
    return CheckResult("ShortcutsTests");
}
