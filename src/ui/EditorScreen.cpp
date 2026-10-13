#include "./App.hpp"

#include "ui/ExportMenu.hpp"
#include "ui/ImageTexture.hpp"
#include "ui/ImportMenu.hpp"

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
        if (ToolButton(ToolName(tool),
                       !ui.shapeTool && !ui.selectTool && ui.tool == tool)) {
            ui.tool = tool;
            ui.shapeTool = false;
            ui.selectTool = false;
        }
    }
    if (ToolButton("Shapes", ui.shapeTool)) {
        ui.shapeTool = true;
        ui.selectTool = false;
        ui.showShapes = true;
    }
    if (ToolButton("Select", ui.selectTool)) {
        ui.selectTool = true;
        ui.shapeTool = false;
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

// Imported images sit under the ink, lowest z level first. The texture
// is made the first time an image is drawn and again if its bitmap changed
static void DrawImages(ImDrawList* draw, ImVec2 origin,
                       std::vector<PlacedImage>& images, int selected,
                       bool showSelection) {
    std::vector<PlacedImage*> order;
    for (PlacedImage& image : images) {
        order.push_back(&image);
    }
    std::stable_sort(order.begin(), order.end(),
                     [](const PlacedImage* a, const PlacedImage* b) {
                         return a->object.zLevel < b->object.zLevel;
                     });

    for (PlacedImage* image : order) {
        const FileImporter::Object& o = image->object;
        if (image->stale || image->texture == 0) {
            image->texture = UploadTexture(o.bitmap, image->texture);
            image->stale = false;
        }
        if (image->texture == 0) {
            continue;
        }

        // Corners turn around the middle of the image
        float cx = origin.x + static_cast<float>(o.x + o.scaledWidth / 2);
        float cy = origin.y + static_cast<float>(o.y + o.scaledHeight / 2);
        float hw = static_cast<float>(o.scaledWidth / 2);
        float hh = static_cast<float>(o.scaledHeight / 2);
        float radians = static_cast<float>(o.rotation * 3.14159265358979 / 180.0);
        float c = std::cos(radians), s = std::sin(radians);
        auto corner = [&](float dx, float dy) {
            return ImVec2(cx + dx * c - dy * s, cy + dx * s + dy * c);
        };
        ImVec2 corners[4] = {corner(-hw, -hh), corner(hw, -hh), corner(hw, hh),
                             corner(-hw, hh)};
        draw->AddImageQuad(
            static_cast<ImTextureID>(static_cast<intptr_t>(image->texture)),
            corners[0], corners[1], corners[2], corners[3]);

        if (showSelection && selected >= 0 && image == &images[selected]) {
            ImU32 blue = IM_COL32(80, 100, 230, 255);
            draw->AddPolyline(corners, 4, blue, ImDrawFlags_Closed, 2.0f);
            for (const ImVec2& p : corners) {
                draw->AddRectFilled(ImVec2(p.x - 4, p.y - 4),
                                    ImVec2(p.x + 4, p.y + 4), blue);
            }
        }
    }
}

// Mouse input for now. The trackpad mapping can call the same Canvas
// functions with mapped points
static void DrawCanvas(EditorUi& ui, Canvas& canvas, const std::string& noteId) {
    ImVec2 min = ImGui::GetCursorScreenPos();
    ImVec2 size = ImGui::GetContentRegionAvail();
    ImVec2 max(min.x + size.x, min.y + size.y);
    ImGui::InvisibleButton("canvas", size);
    ui.canvasRect = {min.x, min.y, size.x, size.y};

    ImVec2 mouse = ImGui::GetIO().MousePos;
    InputPoint point{mouse.x - min.x, mouse.y - min.y};
    float eraserRadius = ui.width * 2;

    if (ui.selectTool) {
        // Click picks the image under the pointer, drag moves it
        if (ImGui::IsItemActivated()) {
            ui.importer.Select(noteId, point.x, point.y);
        } else if (ImGui::IsItemActive()) {
            ImVec2 delta = ImGui::GetIO().MouseDelta;
            ui.importer.MoveSelected(noteId, delta.x, delta.y);
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        } else if (ImGui::IsItemHovered() &&
                   ui.importer.HitTest(noteId, point.x, point.y) >= 0) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
    } else if (ImGui::IsItemActive()) {
        if (ui.shapeTool) {
            if (!canvas.IsShaping()) {
                canvas.BeginShape(ui.shape, point);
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
    DrawImages(draw, min, ui.importer.Images(noteId),
               ui.importer.SelectedIndex(noteId),
               ui.selectTool && !ui.exporter.IsCapturing());

    // Highlighter goes first so it sits under the ink
    for (bool under : {true, false}) {
        for (const Stroke& stroke : canvas.GetStrokes()) {
            if (GetToolStyle(stroke.tool).underInk == under) {
                DrawStroke(draw, min, stroke);
            }
        }
    }

    if (!ui.shapeTool && !ui.selectTool && ui.tool == Tool::Eraser &&
        ImGui::IsItemHovered() &&
        !ui.exporter.IsCapturing()) {
        draw->AddCircle(mouse, eraserRadius, IM_COL32(120, 120, 120, 255));
    }
    draw->PopClipRect();
}

// currently barebones ui, param shapes still works but needs the move/resizing feature to be useful
static void DrawShapeWindow(EditorUi& ui, Canvas& canvas) {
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
    ImGui::DragFloat("X", &shape.x, 1.0f);
    ImGui::DragFloat("Y", &shape.y, 1.0f);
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
    }

    ImGui::Separator();
    EditColor("Border", shape.borderColor);
    // No border is only allowed with a fill or the shape is invisible
    float minBorder = shape.filled ? 0.0f : 1.0f;
    shape.borderWidth = std::max(shape.borderWidth, minBorder);
    ImGui::SliderFloat("Thickness", &shape.borderWidth, minBorder, 30.0f,
                       "%.0f px");
    ImGui::Checkbox("Fill", &shape.filled);
    if (shape.filled) {
        EditColor("Fill color", shape.fillColor);
    }

    if (ImGui::Button("Add shape")) {
        canvas.AddShape(shape);
    }
    ImGui::TextDisabled("Or drag on the canvas with Shapes on");
    ImGui::End();
}

void DrawEditorScreen(App& app) {
    EditorUi& ui = app.editorUi;
    const NoteSummary* note = app.library.FindNote(app.openNoteId);
    if (ImGui::Button("< Library") || !note) {
        ui.exporter.Cancel();
        ui.importer.Cancel();
        app.screen = Screen::Library;
        return;
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(note->title.c_str());

    // The export menu closed when its item was clicked, so a PNG
    // requested last frame can be captured this one
    ui.exporter.BeginFrame();
    Canvas& canvas = ui.canvases[note->id];
    ImGui::SameLine();
    DrawExportMenu(ui.exporter, note->title, app.libraryUi.notesFolder,
                   canvas.GetStrokes(), ui.canvasRect);

    // The canvas is drawn at framebuffer resolution, so PDFs and SVGs are
    // rendered at that scale to stay sharp
    ui.importer.SetCanvasScale(ImGui::GetIO().DisplayFramebufferScale.x);
    ui.importer.ImportQueued(note->id, ui.canvasRect);
    for (uint32_t texture : ui.importer.TakeReleasedTextures()) {
        DeleteTexture(texture);
    }
    ImGui::SameLine();
    DrawImportMenu(ui.importer, note->id, ui.canvasRect, ui.importPath,
                   sizeof(ui.importPath));

    DrawToolButtons(ui);
    DrawColorButtons(ui);
    ImGui::Separator();

    // TODO: load and render strokes through StrokeDrawer and save them
    // in the note file
    // Delete removes the selected image
    if (ui.selectTool && !ImGui::GetIO().WantTextInput &&
        (ImGui::IsKeyPressed(ImGuiKey_Delete) ||
         ImGui::IsKeyPressed(ImGuiKey_Backspace))) {
        ui.importer.RemoveSelected(note->id);
    }
    DrawCanvas(ui, canvas, note->id);
    if (!ui.exporter.IsCapturing()) {
        DrawShapeWindow(ui, canvas);
    }
}
