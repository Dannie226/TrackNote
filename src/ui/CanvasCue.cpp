#include "./CanvasCue.hpp"
#include "./Icons.hpp"
#include "./Widgets.hpp"
#include "ui/PageBackground.hpp"
#include "tools/Cue.hpp"
#include "./editor/Canvas.hpp"

#include <algorithm>
#include <vector>

void DrawToolCursor(const EditorUi& ui, ImVec2 at, ImVec2 min, ImVec2 max) {
    // The eraser already shows its reach as a circle
    if (!ui.shapeTool && ui.tool == Tool::Eraser) {
        return;
    }
    Color color = ui.showCue ? kCueColor : ShownInk(ui.color, DarkPages());

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(min, max, true);
    ImU32 outline =
        DarkPages() ? IM_COL32(170, 170, 170, 255) : IM_COL32(90, 90, 90, 255);
    if (ui.shapeTool) {
        std::vector<ImVec2> points;
        for (const InputPoint& p : ShapeCue(ui.shape, {at.x, at.y})) {
            points.push_back(ImVec2(p.x, p.y));
        }
        // Faded so the preview doesn't read as a placed shape
        Color border = ui.showCue ? kCueColor : ui.shape.borderColor;
        draw->AddPolyline(points.data(), static_cast<int>(points.size()),
                          IM_COL32(border.r, border.g, border.b, 110),
                          ImDrawFlags_Closed,
                          std::max(ui.shape.borderWidth, 1.0f));
        draw->AddLine(ImVec2(at.x - 6, at.y), ImVec2(at.x + 7, at.y), outline);
        draw->AddLine(ImVec2(at.x, at.y - 6), ImVec2(at.x, at.y + 7), outline);
    } else {
        // Same size as the ink, filled at half its opacity, with an
        // outline so light colors still show on white
        ToolCue cue = GetToolCue(ui.tool, color, ui.width);
        float half = std::max(cue.size / 2, 2.0f);
        ImU32 ink = IM_COL32(color.r, color.g, color.b, cue.alpha / 2);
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

void DrawCueToggle(EditorUi& ui, Canvas& note) {
    if (abstrack::HotkeyPressed(ui.shortcuts, kShortcutPreviousPage)) {
            note.prevPage();
    }
    if (abstrack::HotkeyPressed(ui.shortcuts, kShortcutNextPage)) {

        if (note.curPageIndex() + 1 < note.pageCount()) {
            note.nextPage();
        }
    }
    // A key, since touching the pad to reach the button would draw. The
    // keys are set in the Shortcuts window
    if (abstrack::HotkeyPressed(ui.shortcuts, kShortcutDrawingMode)) {
        ui.trackpad = !ui.trackpad;
    }
    if (abstrack::HotkeyPressed(ui.shortcuts, kShortcutCue)) {
        ui.showCue = !ui.showCue;
    }
    // Opens the Settings window on its Trackpad tab, expanded and in
    // front. Closes it only when it's already showing that tab, like the
    // button
    if (abstrack::HotkeyPressed(ui.shortcuts, kShortcutTrackpadArea)) {
        ToggleSettingsWindow(ui, SettingsTab::Trackpad);
    }
    // The draw key toggle only lasts while it's the chosen kind and the
    // mode is relative
    if (ui.drawKey == DrawKeyMode::Toggle && !ui.trackpad &&
        abstrack::HotkeyPressed(ui.shortcuts, kShortcutDraw)) {
        ui.drawKeyOn = !ui.drawKeyOn;
    }
    if (ui.drawKey != DrawKeyMode::Toggle || ui.trackpad) {
        ui.drawKeyOn = false;
    }
    std::string modeKey = ShortcutName(ui.shortcuts, kShortcutDrawingMode);
    std::string cueKey = ShortcutName(ui.shortcuts, kShortcutCue);
    std::string drawKey = ShortcutName(ui.shortcuts, kShortcutDraw);

    // Sized for the longer name so the row doesn't shift when it changes
    const ImGuiStyle& style = ImGui::GetStyle();
    float modeWidth =
        ImGui::CalcTextSize("Absolute").x + style.FramePadding.x * 2;
    float spacing = style.ItemSpacing.x;
    float iconSize = ImGui::GetFrameHeight();
    float width = ImGui::CalcTextSize("Drawing mode").x + spacing +
                  modeWidth + spacing + iconSize + spacing +
                  CheckboxWidth("Cue");
    ImGui::SameLine();
    float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), right - width));
    ImGui::AlignTextToFramePadding();
    ui::ToolbarLabel("Drawing mode");
    ImGui::SameLine();
    // ### keeps one id while the label changes
    const char* mode = ui.trackpad ? "Absolute###mode" : "Relative###mode";
    // Filled with the accent while the draw key toggle is drawing
    if (ui.drawKeyOn) {
        ImGui::PushStyleColor(ImGuiCol_Button, Palette::Accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Palette::AccentHover);
        ImGui::PushStyleColor(ImGuiCol_Text, Palette::White);
    }
    if (ImGui::Button(mode, ImVec2(modeWidth, 0))) {
        ui.trackpad = !ui.trackpad;
    }
    if (ui.drawKeyOn) {
        ImGui::PopStyleColor(3);
    }
    if (ui.drawKeyOn) {
        ImGui::SetItemTooltip("Relative, drawing over the canvas until %s "
                              "is pressed again. %s switches mode",
                              drawKey.c_str(), modeKey.c_str());
    } else if (ui.trackpad) {
        ImGui::SetItemTooltip("Absolute: the trackpad maps to the canvas "
                              "and touching draws. %s switches",
                              modeKey.c_str());
    } else if (ui.drawKey == DrawKeyMode::Off) {
        ImGui::SetItemTooltip("Relative: the trackpad moves the cursor and "
                              "clicking draws. %s switches",
                              modeKey.c_str());
    } else {
        ImGui::SetItemTooltip("Relative: the trackpad moves the cursor, and "
                              "clicking or %s draws. %s switches",
                              drawKey.c_str(), modeKey.c_str());
    }
    ImGui::SameLine();
    std::string areaTip = "Trackpad area: the part of the pad that maps onto "
                          "the canvas (" +
                          ShortcutName(ui.shortcuts, kShortcutTrackpadArea) +
                          ")";
    if (ui::IconButton("##trackpadArea", ImGui::GetFont(), Icon::Settings,
                       ImVec2(iconSize, iconSize),
                       SettingsWindowShows(ui, SettingsTab::Trackpad),
                       areaTip.c_str())) {
        ToggleSettingsWindow(ui, SettingsTab::Trackpad);
    }
    ImGui::SameLine();
    // Only the label uses the text color, the check mark keeps its own
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::BarText);
    ImGui::Checkbox("Cue", &ui.showCue);
    ImGui::PopStyleColor();
    ImGui::SetItemTooltip("Cue mode: try strokes in red without adding them "
                          "to the note. %s turns it on, and again clears "
                          "them",
                          cueKey.c_str());

    if (!ui.showCue) {
        ui.cueCanvas.Clear();
    }
}
