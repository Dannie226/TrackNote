#include "./Shortcuts.hpp"

#include "imgui.h"

abstrack::HotkeyEditor MakeShortcuts() {
    abstrack::HotkeyEditor shortcuts;
    // Same order as ShortcutId
    shortcuts.map.Add("Switch relative / absolute mode", ImGuiKey_Space);
    shortcuts.map.Add("Show cue", ImGuiKey_C);
    shortcuts.map.Add("Draw (relative mode)", ImGuiKey_D);
    shortcuts.map.Add("Pen", ImGuiKey_P);
    shortcuts.map.Add("Eraser", ImGuiKey_E);
    shortcuts.map.Add("Trackpad area settings", ImGuiKey_A);
    shortcuts.map.Add("Text", ImGuiKey_T);
    shortcuts.map.Add("Previous Page", ImGuiKey_LeftArrow);
    shortcuts.map.Add("Next Page", ImGuiKey_RightArrow);
    // = is the + key without Shift
    shortcuts.map.Add("Zoom in", ImGuiKey_Equal);
    shortcuts.map.Add("Zoom out", ImGuiKey_Minus);
    // Alt+Left, like Back in a browser. Left alone turns the page
    shortcuts.map.Add("Previous view", ImGuiMod_Alt | ImGuiKey_LeftArrow);
    shortcuts.map.Add("Draw on screen (in any app)",
                      ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_D);
    return shortcuts;
}

std::string ShortcutName(const abstrack::HotkeyEditor& shortcuts, int id) {
    int chord = shortcuts.map.Get(id).chord;
    return chord != 0 ? abstrack::ChordName(chord) : "no key";
}

void DrawKeyOptions(DrawKeyMode& drawKey) {
    static const char* const kNames[] = {"Off", "Draw while key pressed",
                                         "Draw key toggle"};
    ImGui::TextUnformatted("Draw key in relative mode");
    int mode = static_cast<int>(drawKey);
    for (int i = 0; i < IM_ARRAYSIZE(kNames); i++) {
        if (i > 0) {
            ImGui::SameLine();
        }
        ImGui::RadioButton(kNames[i], &mode, i);
    }
    drawKey = static_cast<DrawKeyMode>(mode);
    ImGui::TextDisabled("For the absolute tracking app: the key draws where "
                        "the cursor is, so the trackpad doesn't need a click");
}

void DrawShortcutTable(abstrack::HotkeyEditor& shortcuts) {
    ImGui::TextDisabled("Keys work in the editor while no text box is "
                        "being typed in, except \"Draw on screen\"");
    abstrack::DrawHotkeyEditor(shortcuts);
}

GlobalKey ToGlobalKey(int chord) {
    GlobalKey global;
    int key = chord & ~ImGuiMod_Mask_;
    global.ctrl = (chord & ImGuiMod_Ctrl) != 0;
    global.shift = (chord & ImGuiMod_Shift) != 0;
    global.alt = (chord & ImGuiMod_Alt) != 0;
    global.super = (chord & ImGuiMod_Super) != 0;
    if (key >= ImGuiKey_A && key <= ImGuiKey_Z) {
        global.kind = GlobalKey::Letter;
        global.index = key - ImGuiKey_A;
    } else if (key >= ImGuiKey_0 && key <= ImGuiKey_9) {
        global.kind = GlobalKey::Digit;
        global.index = key - ImGuiKey_0;
    } else if (key >= ImGuiKey_F1 && key <= ImGuiKey_F12) {
        global.kind = GlobalKey::Function;
        global.index = key - ImGuiKey_F1;
    }
    // F keys are rarely typed, so they can go alone
    bool held = global.ctrl || global.alt || global.super;
    if (global.kind != GlobalKey::Function && !held) {
        global.kind = GlobalKey::Unusable;
    }
    return global;
}

std::string GlobalKeyProblem(int chord) {
    if (chord == 0) {
        return "It has no key, so the overlay only opens from the sidebar";
    }
    if (ToGlobalKey(chord).kind != GlobalKey::Unusable) {
        return "";
    }
    int key = chord & ~ImGuiMod_Mask_;
    bool known = (key >= ImGuiKey_A && key <= ImGuiKey_Z) ||
                 (key >= ImGuiKey_0 && key <= ImGuiKey_9);
    if (known) {
        return ImGui::GetIO().ConfigMacOSXBehaviors
                   ? "Add Cmd, Option or Ctrl, or the key would stop typing "
                     "in other apps. Until then it works in TrackNote only"
                   : "Add Ctrl, Alt or Super, or the key would stop typing "
                     "in other apps. Until then it works in TrackNote only";
    }
    return "Only letters, digits and F1 to F12 work in other apps. Until "
           "then it works in TrackNote only";
}
