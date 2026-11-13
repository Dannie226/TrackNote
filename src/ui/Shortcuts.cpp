#include "./Shortcuts.hpp"

#include "imgui.h"

#include <cfloat>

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

void DrawShortcutsWindow(abstrack::HotkeyEditor& shortcuts,
                         DrawKeyMode& drawKey, bool& open) {
    if (!open) {
        shortcuts.rebinding = -1;
        return;
    }
    // Fixed width so the table has room, height fits the contents
    ImGui::SetNextWindowSizeConstraints(ImVec2(480, 0), ImVec2(480, FLT_MAX));
    if (!ImGui::Begin("Shortcuts", &open, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }
    DrawKeyOptions(drawKey);
    ImGui::Separator();
    DrawShortcutTable(shortcuts);
    ImGui::End();
}

void DrawShortcutTable(abstrack::HotkeyEditor& shortcuts) {
    ImGui::TextDisabled("Keys work in the editor while no text box is "
                        "being typed in");
    abstrack::DrawHotkeyEditor(shortcuts);
}
