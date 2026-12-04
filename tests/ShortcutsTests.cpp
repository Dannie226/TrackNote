// The editor's shortcuts and the app settings start the way the Settings
// screen expects, and the zoom keys zoom about the canvas center

#include "./Check.hpp"
#include "Camera.hpp"
#include "editor/ViewZoom.hpp"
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
        "Settings",
        "Lasso",
        "Text",
        "Previous Page",
        "Next Page",
        "Zoom in",
        "Zoom out",
        "Zoom to selection",
        "Previous view",
        "Draw on screen (in any app)",
    };
    constexpr int kCount = static_cast<int>(sizeof(kNames) / sizeof(kNames[0]));
    CHECK(static_cast<int>(shortcuts.map.All().size()) == kCount);
    CHECK(kShortcutOverlay == kCount - 1);
    for (int id = 0;
         id < kCount && id < static_cast<int>(shortcuts.map.All().size());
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

// The overlay's key works in every app: Ctrl+Shift+D (Cmd+Shift+D on
// macOS) by default
static void TestOverlayKeyDefault() {
    abstrack::HotkeyEditor shortcuts = MakeShortcuts();
    int chord = shortcuts.map.Get(kShortcutOverlay).chord;
    GlobalKey key = ToGlobalKey(chord);
    CHECK(key.kind == GlobalKey::Letter && key.index == 3);
    CHECK(key.ctrl && key.shift && !key.alt && !key.super);
    CHECK(GlobalKeyProblem(chord).empty());
}

// A key that would stop typing in other apps, or that the OS can't
// watch, stays in TrackNote and says why
static void TestGlobalKeyRules() {
    CHECK(ToGlobalKey(ImGuiKey_D).kind == GlobalKey::Unusable);
    CHECK(ToGlobalKey(ImGuiMod_Shift | ImGuiKey_D).kind == GlobalKey::Unusable);
    CHECK(!GlobalKeyProblem(ImGuiKey_D).empty());

    GlobalKey digit = ToGlobalKey(ImGuiMod_Alt | ImGuiKey_7);
    CHECK(digit.kind == GlobalKey::Digit && digit.index == 7 && digit.alt);

    // F keys are rarely typed, so they can go alone
    GlobalKey function = ToGlobalKey(ImGuiKey_F5);
    CHECK(function.kind == GlobalKey::Function && function.index == 4);
    CHECK(ToGlobalKey(ImGuiKey_F13).kind == GlobalKey::Unusable);

    CHECK(ToGlobalKey(ImGuiMod_Ctrl | ImGuiKey_Space).kind ==
          GlobalKey::Unusable);
    CHECK(!GlobalKeyProblem(ImGuiMod_Ctrl | ImGuiKey_Space).empty());
    // Unbound: only the sidebar opens it
    CHECK(!GlobalKeyProblem(0).empty());
}

// Everything is off until the user turns it on in Settings, except crash
// recovery, which only protects unsaved work
static void TestSettingsStartOff() {
    AppSettings settings;
    CHECK(!settings.autosaveLocal);
    CHECK(!settings.autosaveCloud);
    CHECK(!settings.promptOnExitToLibrary);
    CHECK(settings.crashRecovery);
    CHECK(settings.autosaveDelay == 3);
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

// The pointer's pixel in the canvas, in the camera's -1 to 1 space
static void TestPixelToLocal() {
    Vector2 canvas(800, 600);
    Vector2 corner = CanvasPixelToLocal(Vector2(0, 0), canvas);
    CHECK(Near(corner.x, -1) && Near(corner.y, -1));
    Vector2 middle = CanvasPixelToLocal(Vector2(400, 300), canvas);
    CHECK(Near(middle.x, 0) && Near(middle.y, 0));
    Vector2 far = CanvasPixelToLocal(Vector2(800, 600), canvas);
    CHECK(Near(far.x, 1) && Near(far.y, 1));
    Vector2 quarter = CanvasPixelToLocal(Vector2(200, 450), canvas);
    CHECK(Near(quarter.x, -0.5) && Near(quarter.y, 0.5));
}

// A notch in zooms in by the step, a notch out undoes it, and a turn split
// into parts zooms the same as all at once
static void TestWheelZoomFactor() {
    CHECK(Near(WheelZoomFactor(0), 1));
    CHECK(Near(WheelZoomFactor(1), kWheelZoomStep));
    CHECK(Near(WheelZoomFactor(-1), 1 / kWheelZoomStep));
    CHECK(Near(WheelZoomFactor(1) * WheelZoomFactor(-1), 1));
    CHECK(Near(WheelZoomFactor(0.25) * WheelZoomFactor(0.75),
               WheelZoomFactor(1)));
    CHECK(WheelZoomFactor(2) > WheelZoomFactor(1));
}

static void TestClampZoomFactor() {
    // Room to zoom: the factor is used as it is
    CHECK(Near(ClampZoomFactor(1.2, 1, 10), 1.2));
    CHECK(Near(ClampZoomFactor(1 / 1.2, 1, 10), 1 / 1.2));
    // Cut back to land on the limit
    CHECK(Near(ClampZoomFactor(100, 1, 10), 10));
    CHECK(Near(ClampZoomFactor(0.001, 1, 10), 0.1));
    // At the limit, zooming further does nothing, but back is fine
    CHECK(Near(ClampZoomFactor(1.2, 10, 10), 1));
    CHECK(Near(ClampZoomFactor(1 / 1.2, 10, 10), 1 / 1.2));
}

/*
 * Zooming about the pointer keeps the part of the note under it there,
 * wherever the pointer is and however the view is turned, and a notch out
 * after a notch in puts the view back
 */
static void TestWheelZoomAboutPointer() {
    Vector2 canvas(800, 600);
    const Vector2 pixels[] = {Vector2(0, 0), Vector2(800, 600),
                              Vector2(120, 470), Vector2(650, 90),
                              Vector2(400, 300)};
    for (double rotation : {0.0, 0.7, -2.1}) {
        for (Vector2 pixel : pixels) {
            Camera camera(Vector2(400, 300), canvas);
            camera.SetRotation(rotation);
            Vector2 local = CanvasPixelToLocal(pixel, canvas);
            Vector2 before = camera.LocalToWorldSpace(local);

            camera.ZoomAbout(local, WheelZoomFactor(1));
            Vector2 zoomed = camera.LocalToWorldSpace(local);
            CHECK(Near(zoomed.x, before.x) && Near(zoomed.y, before.y));
            CHECK(Near(camera.GetSize().x, 800 / kWheelZoomStep));

            camera.ZoomAbout(local, WheelZoomFactor(-1));
            CHECK(Near(camera.GetSize().x, 800) &&
                  Near(camera.GetSize().y, 600));
            CHECK(Near(camera.GetPosition().x, 400) &&
                  Near(camera.GetPosition().y, 300));
        }
    }
}

int main() {
    // Key names come from ImGui, which needs a context but no window
    ImGui::CreateContext();
    TestIdsKeepTheirOrder();
    TestZoomKeys();
    TestDefaultsDontClash();
    TestRebindAndReset();
    TestOverlayKeyDefault();
    TestGlobalKeyRules();
    TestSettingsStartOff();
    TestZoomAboutCenter();
    TestPixelToLocal();
    TestWheelZoomFactor();
    TestClampZoomFactor();
    TestWheelZoomAboutPointer();
    ImGui::DestroyContext();
    return CheckResult("ShortcutsTests");
}
