#include "abstrack/ui/HotkeyEditor.hpp"

#include "imgui.h"

#include "abstrack/ui/AreaEditor.hpp"

namespace abstrack {

namespace {

constexpr float buttonWidth = 90.0f;

// The key pressed this frame plus the held modifiers, or 0. Modifiers alone
// don't count.
int PressedChord() {
    for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_GamepadStart;
         ++key) {
        if (key == ImGuiKey_Escape ||
            (key >= ImGuiKey_LeftCtrl && key <= ImGuiKey_RightSuper))
            continue;
        if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(key), false))
            return key | ImGui::GetIO().KeyMods;
    }
    return 0;
}

// Waits for a key combination for editor.rebinding. Opened by DrawHotkeyEditor.
void DrawRebindPopup(HotkeyEditor& editor) {
    if (!ImGui::BeginPopupModal("Set hotkey", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize |
                                    ImGuiWindowFlags_NoSavedSettings))
        return;

    const int id = editor.rebinding;
    bool done = id < 0;
    if (!done) {
        const Hotkey& hotkey = editor.map.Get(id);
        ImGui::Text("Press the new key for \"%s\"", hotkey.name.c_str());
        ImGui::TextDisabled(
            "Hold Ctrl, Shift or Alt for a combination. Esc cancels.");

        // Skip the frame it opened, the key that opened it (Enter/Space) would
        // be taken as the new hotkey
        const int chord = ImGui::IsWindowAppearing() ? 0 : PressedChord();
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            done = true;
        } else if (chord != 0) {
            const std::string name =
                hotkey.name; // Bind may move things around, copy first
            const int unbound = editor.map.Bind(id, chord);
            if (unbound >= 0)
                editor.notice = "\"" + name + "\" now uses " +
                                ChordName(chord) + ". It was taken from \"" +
                                editor.map.Get(unbound).name +
                                "\", which is now unbound.";
            else
                editor.notice =
                    "\"" + name + "\" now uses " + ChordName(chord) + ".";
            done = true;
        }

        // Kept out of keyboard navigation so Enter/Space can be bound
        ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
        if (ImGui::Button("Cancel", ImVec2(buttonWidth, 0)))
            done = true;
        ImGui::PopItemFlag();
    }

    if (done) {
        editor.rebinding = -1;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

} // namespace

std::string ChordName(int chord) {
    if (chord == 0)
        return "Unbound";
    const bool mac = ImGui::GetIO().ConfigMacOSXBehaviors;
    std::string name;
    if (chord & ImGuiMod_Ctrl)
        name += mac ? "Cmd+" : "Ctrl+";
    if (chord & ImGuiMod_Shift)
        name += "Shift+";
    if (chord & ImGuiMod_Alt)
        name += mac ? "Option+" : "Alt+";
    if (chord & ImGuiMod_Super)
        name += mac ? "Ctrl+" : "Super+";
    name += ImGui::GetKeyName(static_cast<ImGuiKey>(chord & ~ImGuiMod_Mask_));
    return name;
}

bool HotkeyPressed(const HotkeyEditor& editor, int id) {
    if (editor.rebinding >= 0 || ImGui::GetIO().WantTextInput)
        return false;
    const int chord = editor.map.Get(id).chord;
    return chord != 0 && ImGui::IsKeyChordPressed(chord);
}

bool HotkeyHeld(const HotkeyEditor& editor, int id) {
    if (editor.rebinding >= 0 || ImGui::GetIO().WantTextInput)
        return false;
    const int chord = editor.map.Get(id).chord;
    if (chord == 0)
        return false;
    // Extra modifiers are fine, so pressing Shift mid-stroke doesn't end it
    const int mods = chord & ImGuiMod_Mask_;
    return ImGui::IsKeyDown(static_cast<ImGuiKey>(chord & ~ImGuiMod_Mask_)) &&
           (ImGui::GetIO().KeyMods & mods) == mods;
}

void DrawHotkeyEditor(HotkeyEditor& editor) {
    bool openRebind = false;
    if (ImGui::BeginTable("hotkeys", 3,
                          ImGuiTableFlags_RowBg |
                              ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch,
                                2.0f);
        ImGui::TableSetupColumn("Hotkey", ImGuiTableColumnFlags_WidthStretch,
                                1.5f);
        ImGui::TableSetupColumn("##buttons", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableHeadersRow();

        const std::vector<Hotkey>& hotkeys = editor.map.All();
        for (size_t i = 0; i < hotkeys.size(); ++i) {
            const int id = static_cast<int>(i);
            ImGui::PushID(id);
            ImGui::TableNextRow();

            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(hotkeys[i].name.c_str());

            ImGui::TableNextColumn();
            if (hotkeys[i].chord != 0)
                ImGui::TextUnformatted(ChordName(hotkeys[i].chord).c_str());
            else
                ImGui::TextDisabled("Unbound");

            ImGui::TableNextColumn();
            if (ImGui::SmallButton("Change")) {
                editor.rebinding = id;
                openRebind = true;
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(hotkeys[i].chord == 0);
            if (ImGui::SmallButton("Clear")) {
                editor.map.Unbind(id);
                editor.notice = "\"" + hotkeys[i].name + "\" is now unbound.";
            }
            ImGui::EndDisabled();

            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    // Outside the table's ID scope so the popup's ID matches
    if (openRebind)
        ImGui::OpenPopup("Set hotkey");
    DrawRebindPopup(editor);

    if (!editor.notice.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, warningColor);
        ImGui::TextWrapped("%s", editor.notice.c_str());
        ImGui::PopStyleColor();
    }
    if (ImGui::Button("Reset hotkeys")) {
        editor.map.ResetToDefaults();
        editor.notice = "Hotkeys reset to their defaults.";
    }
}

} // namespace abstrack
