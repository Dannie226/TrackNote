#include "./CanvasCue.hpp"
#include "tools/Cue.hpp"

#include <algorithm>
#include <vector>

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
        std::vector<ImVec2> points;
        for (const InputPoint& p : ShapeCue(ui.shape, {at.x, at.y})) {
            points.push_back(ImVec2(p.x, p.y));
        }
        // Faded so the preview doesn't read as a placed shape
        const Color& border = ui.shape.borderColor;
        draw->AddPolyline(points.data(), static_cast<int>(points.size()),
                          IM_COL32(border.r, border.g, border.b, 110),
                          ImDrawFlags_Closed,
                          std::max(ui.shape.borderWidth, 1.0f));
        draw->AddLine(ImVec2(at.x - 6, at.y), ImVec2(at.x + 7, at.y), outline);
        draw->AddLine(ImVec2(at.x, at.y - 6), ImVec2(at.x, at.y + 7), outline);
    } else {
        // Same size as the ink, filled at half its opacity, with an
        // outline so light colors still show on white
        ToolCue cue = GetToolCue(ui.tool, ui.color, ui.width);
        float half = std::max(cue.size / 2, 2.0f);
        ImU32 ink = IM_COL32(ui.color.r, ui.color.g, ui.color.b, cue.alpha / 2);
        if (cue.round) {
            draw->AddCircleFilled(at, half, ink);
            draw->AddCircle(at, half + 0.5f, outline);
        } else {
            ImVec2 lo(at.x - half, at.y - half);
            ImVec2 hi(at.x + half, at.y + half);
            draw->AddRectFilled(lo, hi, ink);
            draw->AddRect(lo, hi, outline);
        }
    }
    draw->PopClipRect();
}

static float CheckboxWidth(const char* label) {
    return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x +
           ImGui::CalcTextSize(label).x;
}

void DrawCueToggle(EditorUi& ui) {
    if (!ImGui::GetIO().WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
            ui.showCue = !ui.showCue;
        }
        // A key, since touching the pad to reach the checkbox would draw
        if (ImGui::IsKeyPressed(ImGuiKey_T, false)) {
            ui.trackpad = !ui.trackpad;
        }
    }

    float width = CheckboxWidth("Trackpad") +
                  ImGui::GetStyle().ItemSpacing.x + CheckboxWidth("Cue");
    ImGui::SameLine();
    float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), right - width));
    ImGui::Checkbox("Trackpad", &ui.trackpad);
    ImGui::SetItemTooltip("Draw where your finger touches the trackpad (T)");
    ImGui::SameLine();
    ImGui::Checkbox("Cue", &ui.showCue);
    ImGui::SetItemTooltip("Show where the tool is before drawing (Space)");
}
