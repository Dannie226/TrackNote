#include "./App.hpp"

#include "imgui.h"

static ImU32 ToImColor(Color color, uint8_t alpha) {
    return IM_COL32(color.r, color.g, color.b, alpha);
}

// One button per tool, the active one highlighted
static void DrawToolButtons(EditorUi& ui) {
    for (int i = 0; i < kToolCount; i++) {
        Tool tool = static_cast<Tool>(i);
        bool active = ui.tool == tool;
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button,
                                  ImGui::GetStyleColorVec4(
                                      ImGuiCol_ButtonActive));
        }
        if (ImGui::Button(ToolName(tool))) {
            ui.tool = tool;
        }
        if (active) {
            ImGui::PopStyleColor();
        }
        ImGui::SameLine();
    }

    ImGui::SetNextItemWidth(140.0f);
    ImGui::SliderFloat("Size", &ui.width, 1.0f, 30.0f, "%.0f px");
}

static void DrawStroke(ImDrawList* draw, ImVec2 origin, const Stroke& stroke) {
    const std::vector<InkPoint>& ink = stroke.ink;
    ToolStyle style = GetToolStyle(stroke.tool);
    auto at = [&](const InkPoint& p) {
        return ImVec2(origin.x + p.x, origin.y + p.y);
    };

    if (ink.size() == 1) {
        draw->AddCircleFilled(at(ink[0]), ink[0].width / 2,
                              ToImColor(stroke.color, ink[0].alpha));
    } else if (style.speedWidth || style.taper) {
        // Width changes per point, so each segment is its own quad with
        // round joints. The brush is opaque, so overlaps don't show
        for (size_t i = 0; i < ink.size(); i++) {
            ImU32 color = ToImColor(stroke.color, ink[i].alpha);
            draw->AddCircleFilled(at(ink[i]), ink[i].width / 2, color);
            if (i + 1 < ink.size()) {
                draw->AddLine(at(ink[i]), at(ink[i + 1]), color,
                              (ink[i].width + ink[i + 1].width) / 2);
            }
        }
    } else if (style.grain) {
        // Separate segments so each one keeps its own opacity
        for (size_t i = 0; i + 1 < ink.size(); i++) {
            draw->AddLine(at(ink[i]), at(ink[i + 1]),
                          ToImColor(stroke.color, ink[i].alpha),
                          ink[i].width);
        }
    } else {
        // One path, so see-through ink doesn't darken where segments meet
        std::vector<ImVec2> points;
        for (const InkPoint& p : ink) {
            points.push_back(at(p));
        }
        draw->AddPolyline(points.data(), static_cast<int>(points.size()),
                          ToImColor(stroke.color, ink[0].alpha),
                          ImDrawFlags_None, ink[0].width);
        if (style.roundCaps) {
            draw->AddCircleFilled(points.front(), ink[0].width / 2,
                                  ToImColor(stroke.color, ink[0].alpha));
            draw->AddCircleFilled(points.back(), ink.back().width / 2,
                                  ToImColor(stroke.color, ink[0].alpha));
        }
    }
}

// Mouse input for now. The trackpad mapping can call the same Canvas
// functions with mapped points
static void DrawCanvas(EditorUi& ui, Canvas& canvas) {
    ImVec2 min = ImGui::GetCursorScreenPos();
    ImVec2 size = ImGui::GetContentRegionAvail();
    ImVec2 max(min.x + size.x, min.y + size.y);
    ImGui::InvisibleButton("canvas", size);

    ImVec2 mouse = ImGui::GetIO().MousePos;
    InputPoint point{mouse.x - min.x, mouse.y - min.y};
    float eraserRadius = ui.width * 2;

    if (ImGui::IsItemActive()) {
        if (ui.tool == Tool::Eraser) {
            canvas.EraseAt(point, eraserRadius);
        } else if (!canvas.IsDrawing()) {
            canvas.BeginStroke(ui.tool, ui.color, ui.width, point);
        } else {
            canvas.AddPoint(point);
        }
    } else if (canvas.IsDrawing()) {
        canvas.EndStroke();
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(min, max, true);
    draw->AddRectFilled(min, max, IM_COL32_WHITE);

    // Highlighter goes first so it sits under the ink
    for (bool under : {true, false}) {
        for (const Stroke& stroke : canvas.GetStrokes()) {
            if (GetToolStyle(stroke.tool).underInk == under) {
                DrawStroke(draw, min, stroke);
            }
        }
    }

    if (ui.tool == Tool::Eraser && ImGui::IsItemHovered()) {
        draw->AddCircle(mouse, eraserRadius, IM_COL32(120, 120, 120, 255));
    }
    draw->PopClipRect();
}

void DrawEditorScreen(App& app) {
    const NoteSummary* note = app.library.FindNote(app.openNoteId);
    if (ImGui::Button("< Library") || !note) {
        app.screen = Screen::Library;
        return;
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(note->title.c_str());

    EditorUi& ui = app.editorUi;
    DrawToolButtons(ui);
    ImGui::Separator();

    // TODO: load and render strokes through StrokeDrawer and save them
    // in the note file
    DrawCanvas(ui, ui.canvases[note->id]);
}
