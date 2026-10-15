#include "./App.hpp"

#include "imgui.h"

#include <algorithm>
#include <cmath>

static ImU32 ToImColor(Color color, uint8_t alpha) {
    return IM_COL32(color.r, color.g, color.b, alpha);
}

// Returns true when clicked. The active tool is highlighted
static bool ToolButton(const char* label, bool active) {
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button,
                              ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    }
    bool clicked = ImGui::Button(label);
    if (active) {
        ImGui::PopStyleColor();
    }
    ImGui::SameLine();
    return clicked;
}

// One button per tool, then one that opens the shapes popout
static void DrawToolButtons(EditorUi& ui) {
    for (int i = 0; i < kToolCount; i++) {
        Tool tool = static_cast<Tool>(i);
        if (ToolButton(ToolName(tool), !ui.shapeTool && ui.tool == tool)) {
            ui.tool = tool;
            ui.shapeTool = false;
            ui.placingShape = false;
        }
    }
    if (ToolButton("Shapes", ui.shapeTool)) {
        ui.shapeTool = true;
        ui.showShapes = true;
    }

    ImGui::SetNextItemWidth(140.0f);
    ImGui::SliderFloat("Size", &ui.width, 1.0f, 30.0f, "%.0f px");
    ImGui::SameLine();
    ImGui::Spacing();
    ImGui::SameLine();
}

static ImVec4 ToImVec4(Color color) {
    return ImVec4(color.GetFloatR(), color.GetFloatG(), color.GetFloatB(),
                  color.GetFloatA());
}

// Returns true when clicked
static bool Swatch(const char* id, Color color, bool selected) {
    bool clicked = ImGui::ColorButton(id, ToImVec4(color),
                                      ImGuiColorEditFlags_AlphaPreviewHalf,
                                      ImVec2(22, 22));
    if (selected) {
        ImGui::GetWindowDrawList()->AddRect(
            ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
            IM_COL32(80, 100, 230, 255), 0.0f, 0, 2.0f);
    }
    return clicked;
}

// Hue comes from ImGui's picker, then shade and opacity go through
// ColorOptions so the result stays a Color
static void DrawColorPopup(EditorUi& ui) {
    if (!ImGui::BeginPopup("color")) {
        return;
    }
    float rgb[3] = {ui.color.GetFloatR(), ui.color.GetFloatG(),
                    ui.color.GetFloatB()};
    if (ImGui::ColorPicker3("##picker", rgb,
                            ImGuiColorEditFlags_NoSidePreview)) {
        ui.color = Color(static_cast<uint8_t>(rgb[0] * 255 + 0.5f),
                         static_cast<uint8_t>(rgb[1] * 255 + 0.5f),
                         static_cast<uint8_t>(rgb[2] * 255 + 0.5f), ui.color.a);
    }

    float shade = ColorToHsv(ui.color).v;
    ImGui::SetNextItemWidth(200.0f);
    if (ImGui::SliderFloat("Shade", &shade, 0.0f, 1.0f, "%.2f")) {
        ui.color = WithShade(ui.color, shade);
    }
    float opacity = GetOpacity(ui.color);
    ImGui::SetNextItemWidth(200.0f);
    if (ImGui::SliderFloat("Opacity", &opacity, 0.05f, 1.0f, "%.2f")) {
        ui.color = WithOpacity(ui.color, opacity);
    }

    const std::vector<Color>& recent = ui.recentColors.GetColors();
    ImGui::TextDisabled(recent.empty() ? "No recent colors" : "Recent");
    for (size_t i = 0; i < recent.size(); i++) {
        ImGui::PushID(static_cast<int>(i));
        if (i > 0) {
            ImGui::SameLine();
        }
        if (Swatch("##recent", recent[i], false)) {
            ui.color = recent[i];
        }
        ImGui::PopID();
    }
    ImGui::EndPopup();
}

static void EditColor(const char* label, Color& color) {
    float rgba[4] = {color.GetFloatR(), color.GetFloatG(), color.GetFloatB(),
                     color.GetFloatA()};
    if (ImGui::ColorEdit4(label, rgba, ImGuiColorEditFlags_AlphaBar)) {
        color = Color(static_cast<uint8_t>(rgba[0] * 255 + 0.5f),
                      static_cast<uint8_t>(rgba[1] * 255 + 0.5f),
                      static_cast<uint8_t>(rgba[2] * 255 + 0.5f),
                      static_cast<uint8_t>(rgba[3] * 255 + 0.5f));
    }
}

static void DrawColorButtons(EditorUi& ui) {
    static const Color kPalette[] = {
        Color(0x1F2937), Color(0x2563EB), Color(0xDC2626),
        Color(0x16A34A), Color(0xFACC15), Color(0x9333EA)};

    for (int i = 0; i < IM_ARRAYSIZE(kPalette); i++) {
        ImGui::PushID(i);
        // Keep the chosen opacity when picking a palette color
        Color color = WithOpacity(kPalette[i], GetOpacity(ui.color));
        if (Swatch("##palette", color, SameColor(color, ui.color))) {
            ui.color = color;
        }
        ImGui::PopID();
        ImGui::SameLine();
    }

    ImGui::TextDisabled("Current");
    ImGui::SameLine();
    if (Swatch("Current color, click for more", ui.color, false)) {
        ImGui::OpenPopup("color");
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("More colors")) {
        ImGui::OpenPopup("color");
    }
    DrawColorPopup(ui);
}

static void DrawStroke(ImDrawList* draw, ImVec2 origin, const Stroke& stroke) {
    const std::vector<InkPoint>& ink = stroke.ink;
    ToolStyle style = GetToolStyle(stroke.tool);
    auto at = [&](const InkPoint& p) {
        return ImVec2(origin.x + p.x, origin.y + p.y);
    };

    if (stroke.shape) {
        std::vector<ImVec2> points;
        for (const InkPoint& p : ink) {
            points.push_back(at(p));
        }
        const ShapeParams& shape = *stroke.shape;
        // Fill first so the border sits on top
        if (shape.filled) {
            draw->AddConcavePolyFilled(points.data(),
                                       static_cast<int>(points.size()),
                                       ToImColor(shape.fillColor,
                                                 shape.fillColor.a));
        }
        if (shape.borderWidth > 0.0f) {
            draw->AddPolyline(points.data(), static_cast<int>(points.size()),
                              ToImColor(stroke.color, ink[0].alpha),
                              ImDrawFlags_Closed, ink[0].width);
        }
    } else if (ink.size() == 1) {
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

// The shape as it will be drawn. Without its own color the border
// uses the ink color
static ShapeParams ActiveShape(const EditorUi& ui) {
    ShapeParams shape = ui.shape;
    if (!ui.shapeColor) {
        shape.borderColor = ui.color;
    }
    return shape;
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

    ShapeParams placed = ActiveShape(ui);
    placed.x = point.x;
    placed.y = point.y;

    if (ui.placingShape) {
        // Placed on release so the same click doesn't start a stroke
        if (ImGui::IsItemDeactivated() && ImGui::IsMouseHoveringRect(min, max)) {
            canvas.AddShape(placed);
            ui.placingShape = false;
        } else if (ImGui::IsKeyPressed(ImGuiKey_Escape) ||
                   ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            ui.placingShape = false;
        }
    } else if (ImGui::IsItemActive()) {
        if (ui.shapeTool) {
            if (!canvas.IsShaping()) {
                canvas.BeginShape(ActiveShape(ui), point);
            } else {
                canvas.DragShape(point);
            }
        } else if (ui.tool == Tool::Eraser) {
            canvas.EraseAt(point, eraserRadius);
        } else if (!canvas.IsDrawing()) {
            canvas.BeginStroke(ui.tool, ui.color, ui.width, point);
            ui.recentColors.Add(ui.color);
        } else {
            canvas.AddPoint(point);
        }
    } else if (canvas.IsDrawing()) {
        canvas.EndStroke();
    } else if (canvas.IsShaping()) {
        canvas.EndShape();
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

    bool hovered =
        ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    if (ui.placingShape && hovered) {
        // Faded so it reads as a preview
        placed.borderColor =
            WithOpacity(placed.borderColor, GetOpacity(placed.borderColor) / 2);
        placed.fillColor =
            WithOpacity(placed.fillColor, GetOpacity(placed.fillColor) / 2);
        DrawStroke(draw, min, MakeShapeStroke(placed));
    } else if (!ui.shapeTool && ui.tool == Tool::Eraser && hovered) {
        draw->AddCircle(mouse, eraserRadius, IM_COL32(120, 120, 120, 255));
    }
    draw->PopClipRect();
}

// Button background for the last item, highlighted while on
static void DrawButtonBackground(bool on) {
    ImGuiCol background = on || ImGui::IsItemActive() ? ImGuiCol_ButtonActive
                          : ImGui::IsItemHovered()    ? ImGuiCol_ButtonHovered
                                                      : ImGuiCol_Button;
    ImGui::GetWindowDrawList()->AddRectFilled(
        ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
        ImGui::GetColorU32(background), ImGui::GetStyle().FrameRounding);
}

// Square button with an icon drawn in it, highlighted while on
static bool IconButton(const char* id, bool on,
                       void (*drawIcon)(ImDrawList*, ImVec2, float, ImU32)) {
    float size = ImGui::GetFrameHeight();
    bool clicked = ImGui::InvisibleButton(id, ImVec2(size, size));
    DrawButtonBackground(on);
    drawIcon(ImGui::GetWindowDrawList(), ImGui::GetItemRectMin(), size,
             ImGui::GetColorU32(ImGuiCol_Text));
    return clicked;
}

// Icons are drawn in a size by size box, with points given as parts of it
static void DrawPenIcon(ImDrawList* draw, ImVec2 min, float size,
                        ImU32 color) {
    auto at = [&](float x, float y) {
        return ImVec2(min.x + x * size, min.y + y * size);
    };
    draw->AddQuadFilled(at(0.68f, 0.18f), at(0.82f, 0.32f), at(0.42f, 0.72f),
                        at(0.28f, 0.58f), color);
    draw->AddTriangleFilled(at(0.28f, 0.58f), at(0.42f, 0.72f),
                            at(0.2f, 0.8f), color);
}

static void DrawBucketIcon(ImDrawList* draw, ImVec2 min, float size,
                           ImU32 color) {
    auto at = [&](float x, float y) {
        return ImVec2(min.x + x * size, min.y + y * size);
    };
    draw->AddQuadFilled(at(0.22f, 0.42f), at(0.7f, 0.42f), at(0.63f, 0.84f),
                        at(0.29f, 0.84f), color);
    draw->AddBezierQuadratic(at(0.24f, 0.42f), at(0.46f, 0.02f),
                             at(0.68f, 0.42f), color, 1.5f);
    // Paint drop
    draw->AddTriangleFilled(at(0.84f, 0.56f), at(0.9f, 0.72f),
                            at(0.78f, 0.72f), color);
    draw->AddCircleFilled(at(0.84f, 0.74f), 0.065f * size, color);
}

// Thin, medium, and thick presets drawn at their real width, then a
// slider for any width. Widths are shown in screen pixels, which are
// smaller than canvas units on high DPI screens
static void DrawThickness(ShapeParams& shape) {
    static const float kPresets[] = {2.0f, 6.0f, 12.0f};
    float scale = ImGui::GetIO().DisplayFramebufferScale.x;
    float size = ImGui::GetFrameHeight();

    // No border is only allowed with a fill or the shape is invisible
    float minBorder = shape.filled ? 0.0f : 1.0f;
    shape.borderWidth = std::max(shape.borderWidth, minBorder);
    float pixels = shape.borderWidth * scale;

    for (int i = 0; i < IM_ARRAYSIZE(kPresets); i++) {
        ImGui::PushID(i);
        bool on = std::abs(pixels - kPresets[i]) < 0.5f;
        if (ImGui::InvisibleButton("##thickness", ImVec2(size * 2, size))) {
            shape.borderWidth = std::max(kPresets[i] / scale, minBorder);
        }
        ImGui::SetItemTooltip("%.0f px", kPresets[i]);
        DrawButtonBackground(on);
        ImVec2 min = ImGui::GetItemRectMin();
        ImVec2 max = ImGui::GetItemRectMax();
        float y = (min.y + max.y) / 2;
        ImGui::GetWindowDrawList()->AddLine(
            ImVec2(min.x + size * 0.3f, y), ImVec2(max.x - size * 0.3f, y),
            ImGui::GetColorU32(ImGuiCol_Text), kPresets[i] / scale);
        ImGui::PopID();
        ImGui::SameLine();
    }
    ImGui::NewLine();

    if (ImGui::SliderFloat("Thickness", &pixels, minBorder * scale,
                           30.0f * scale, "%.0f px")) {
        shape.borderWidth = pixels / scale;
    }
}

// Up, down, left, and right buttons with the chosen one highlighted
static void DrawArrowDirections(ArrowDirection& direction) {
    static const ImGuiDir kDirs[] = {ImGuiDir_Up, ImGuiDir_Down, ImGuiDir_Left,
                                     ImGuiDir_Right};
    for (int i = 0; i < IM_ARRAYSIZE(kDirs); i++) {
        ArrowDirection option = static_cast<ArrowDirection>(i);
        bool active = direction == option;
        ImGui::PushID(i);
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button,
                                  ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        }
        if (ImGui::ArrowButton("##direction", kDirs[i])) {
            direction = option;
        }
        if (active) {
            ImGui::PopStyleColor();
        }
        ImGui::PopID();
        ImGui::SameLine();
    }
    ImGui::TextUnformatted("Direction");
}

// currently barebones ui, param shapes still works but needs the move/resizing feature to be useful
static void DrawShapeWindow(EditorUi& ui) {
    if (!ui.showShapes) {
        return;
    }
    ImGui::SetNextWindowSize(ImVec2(260, 0), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Shapes", &ui.showShapes)) {
        ImGui::End();
        return;
    }

    ShapeParams& shape = ui.shape;
    int kind = static_cast<int>(shape.kind);
    for (int i = 0; i < kShapeKindCount; i++) {
        if (i % 2 == 1) {
            ImGui::SameLine(120.0f);
        }
        ImGui::RadioButton(ShapeName(static_cast<ShapeKind>(i)), &kind, i);
    }
    shape.kind = static_cast<ShapeKind>(kind);

    ImGui::Separator();
    if (LocksAspect(shape.kind)) {
        ImGui::DragFloat("Size", &shape.width, 1.0f, 1.0f, 5000.0f);
    } else {
        ImGui::DragFloat("Width", &shape.width, 1.0f, 1.0f, 5000.0f);
        ImGui::DragFloat("Height", &shape.height, 1.0f, 1.0f, 5000.0f);
    }
    ImGui::DragFloat("Rotation", &shape.rotation, 1.0f, -360.0f, 360.0f,
                     "%.0f deg");
    if (shape.kind == ShapeKind::Polygon) {
        ImGui::SliderInt("Sides", &shape.points, 3, 12);
    } else if (shape.kind == ShapeKind::Star) {
        ImGui::SliderInt("Points", &shape.points, 3, 12);
        ImGui::SliderFloat("Inner", &shape.innerRatio, 0.1f, 0.95f, "%.2f");
    } else if (shape.kind == ShapeKind::Arrow) {
        DrawArrowDirections(shape.direction);
    }

    ImGui::Separator();
    if (IconButton("##shapeColor", ui.shapeColor, DrawPenIcon)) {
        ui.shapeColor = !ui.shapeColor;
    }
    ImGui::SetItemTooltip(ui.shapeColor ? "Using a shape color"
                                        : "Using the ink color");
    ImGui::SameLine();
    if (ui.shapeColor) {
        EditColor("Border", shape.borderColor);
    } else {
        Swatch("Ink color", ui.color, false);
        ImGui::SameLine();
        ImGui::TextDisabled("Border uses the ink color");
    }
    DrawThickness(shape);
    if (IconButton("##fill", shape.filled, DrawBucketIcon)) {
        shape.filled = !shape.filled;
    }
    ImGui::SetItemTooltip(shape.filled ? "Fill on" : "Fill off");
    ImGui::SameLine();
    if (shape.filled) {
        EditColor("Fill", shape.fillColor);
    } else {
        ImGui::TextDisabled("No fill");
    }

    ImGui::Separator();
    // Clicking again while placing cancels
    if (ImGui::Button(ui.placingShape ? "Cancel###place" : "Place shape###place")) {
        ui.placingShape = !ui.placingShape;
    }
    ImGui::TextDisabled(ui.placingShape
                            ? "Click the canvas to place it, Esc to cancel"
                            : "Or drag on the canvas with Shapes on");
    ImGui::End();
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
    DrawColorButtons(ui);
    ImGui::Separator();

    // TODO: load and render strokes through StrokeDrawer and save them
    // in the note file
    Canvas& canvas = ui.canvases[note->id];
    DrawCanvas(ui, canvas);
    DrawShapeWindow(ui);
}
