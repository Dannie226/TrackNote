#include "./CanvasCue.hpp"

#include <algorithm>

// Absolute tracking moves the system pointer, so the mouse position is
// also where the finger is on the trackpad
void DrawCanvasCue(const EditorUi& ui, ImVec2 min, ImVec2 max) {
    // With the cue off the system cursor stays and nothing is drawn
    if (!ui.showCue || (!ImGui::IsItemHovered() && !ImGui::IsItemActive())) {
        return;
    }
    ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    // The eraser already shows its reach as a circle
    if (!ui.shapeTool && ui.tool == Tool::Eraser) {
        return;
    }

    ImVec2 at = ImGui::GetIO().MousePos;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(min, max, true);
    ImU32 outline = IM_COL32(90, 90, 90, 255);
    if (ui.shapeTool) {
        draw->AddLine(ImVec2(at.x - 8, at.y), ImVec2(at.x + 9, at.y), outline);
        draw->AddLine(ImVec2(at.x, at.y - 8), ImVec2(at.x, at.y + 9), outline);
    } else {
        draw->AddCircleFilled(at, 3.0f,
                              IM_COL32(ui.color.r, ui.color.g, ui.color.b, 255));
        draw->AddCircle(at, 4.0f, outline);
    }
    draw->PopClipRect();
}

void DrawCueToggle(EditorUi& ui) {
    if (!ImGui::GetIO().WantTextInput &&
        ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
        ui.showCue = !ui.showCue;
    }

    const char* label = "Cue";
    float width = ImGui::GetFrameHeight() +
                  ImGui::GetStyle().ItemInnerSpacing.x +
                  ImGui::CalcTextSize(label).x;
    ImGui::SameLine();
    float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), right - width));
    ImGui::Checkbox(label, &ui.showCue);
    ImGui::SetItemTooltip("Show where the tool is before drawing (Space)");
}
