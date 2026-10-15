#include "./App.hpp"
#include "./CanvasCue.hpp"
#include "./Icons.hpp"
#include "./Widgets.hpp"

#include "ui/ExportMenu.hpp"
#include "ui/ImageTexture.hpp"
#include "ui/ImportMenu.hpp"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <optional>

static ImU32 ToImColor(Color color, uint8_t alpha) {
    return IM_COL32(color.r, color.g, color.b, alpha);
}

// Toolbar icons by button label. Labels without one stay text buttons
static const char* ToolIcon(const char* label) {
    static const char* const kIcons[][2] = {
        {"Pen", Icon::Pen},       {"Pencil", Icon::Pencil},
        {"Brush", Icon::Brush},   {"Highlighter", Icon::Highlighter},
        {"Eraser", Icon::Eraser}, {"Shapes", Icon::Shapes},
        {"Select", Icon::Pointer}};
    for (const auto& entry : kIcons) {
        if (label == std::string(entry[0])) {
            return entry[1];
        }
    }
    return nullptr;
}

// Returns true when clicked. The active tool is raised in white
static bool ToolButton(const char* label, bool active) {
    const char* icon = ToolIcon(label);
    float size = ImGui::GetFrameHeight();
    bool clicked = icon ? ui::IconButton(label, ImGui::GetFont(), icon,
                                         ImVec2(size, size), active, label)
                        : ImGui::Button(label);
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
    ImGui::SliderFloat("##size", &ui.width, 1.0f, 30.0f, "%.0f px");
    ImGui::SameLine();
    ui::ToolbarLabel("Size");
    ImGui::SameLine();
    ImGui::Spacing();
    ImGui::SameLine();
}

// Returns true when clicked
static bool Swatch(const char* id, Color color, bool selected) {
    constexpr float kRadius = 11.0f;
    ImVec2 min = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(id, ImVec2(2 * kRadius, 2 * kRadius));
    ImVec2 center(min.x + kRadius, min.y + kRadius);
    ImDrawList* draw = ImGui::GetWindowDrawList();

    // Gray quarters under the color show through see-through colors
    draw->AddCircleFilled(center, kRadius, Palette::White);
    constexpr float kPi = 3.14159265f;
    for (float start : {kPi, 0.0f}) {
        draw->PathLineTo(center);
        draw->PathArcTo(center, kRadius, start, start + kPi / 2);
        draw->PathFillConvex(Palette::Rgb(0xC9C5BD));
    }
    draw->AddCircleFilled(center, kRadius,
                          IM_COL32(color.r, color.g, color.b, color.a));
    draw->AddCircle(center, kRadius, Palette::Rgb(0x000000, 40));
    if (selected) {
        draw->AddCircle(center, kRadius + 3, Palette::Accent, 0, 2.0f);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", id[0] == '#' ? "Pick this color" : id);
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
    static const Color kPalette[] = {Color(0x1F2937), Color(0x2563EB),
                                     Color(0xDC2626), Color(0x16A34A),
                                     Color(0xFACC15), Color(0x9333EA)};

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

    ui::ToolbarLabel("Current");
    ImGui::SameLine();
    if (Swatch("Current color, click for more", ui.color, false)) {
        ImGui::OpenPopup("color");
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("More colors")) {
        ImGui::OpenPopup("color");
    }
    DrawColorPopup(ui);
    DrawCueToggle(ui);
}

static void DrawStroke(ImDrawList* draw, ImVec2 origin, EditorUi& ui,
                       Vector2 canvasSize, const Stroke& stroke) {
    const std::vector<InkPoint>& ink = stroke.ink;
    ToolStyle style = GetToolStyle(stroke.tool);

    auto at = [&](const InkPoint& p) {
        Vector2 local_point = ui.camera.WorldSpaceToLocal(Vector2(p.x, p.y));
        local_point += Vector2(1, 1);
        local_point.x *= canvasSize.x / 2;
        local_point.y *= canvasSize.y / 2;

        return ImVec2(local_point.x + origin.x, local_point.y + origin.y);
    };

    if (stroke.shape) {
        std::vector<ImVec2> points;
        for (const InkPoint& p : ink) {
            points.push_back(at(p));
        }
        const ShapeParams& shape = *stroke.shape;
        // Fill first so the border sits on top
        if (shape.filled) {
            draw->AddConcavePolyFilled(
                points.data(), static_cast<int>(points.size()),
                ToImColor(shape.fillColor, shape.fillColor.a));
        }
        if (shape.borderWidth > 0.0f) {
            draw->AddPolyline(points.data(), static_cast<int>(points.size()),
                              ToImColor(stroke.color, ink[0].alpha),
                              ImDrawFlags_Closed, ink[0].width);
        }
    } else if (ink.size() == 1) {
        // A dot takes the shape of the tool's tip, like the cue
        ImU32 color = ToImColor(stroke.color, ink[0].alpha);
        float half = ink[0].width / 2;
        if (style.roundCaps) {
            draw->AddCircleFilled(at(ink[0]), half, color);
        } else {
            ImVec2 center = at(ink[0]);
            draw->AddRectFilled(ImVec2(center.x - half, center.y - half),
                                ImVec2(center.x + half, center.y + half),
                                color);
        }
    } else if (style.speedWidth || style.taper) {
        // Each point gets its own edge points, and neighboring quads share
        // them, so width changes leave a smooth edge instead of steps.
        // Circles round the joints. The brush is opaque, so overlaps
        // don't show
        ImU32 color = ToImColor(stroke.color, ink[0].alpha);
        std::vector<ImVec2> left, right;
        for (size_t i = 0; i < ink.size(); i++) {
            const InkPoint& prev = ink[i > 0 ? i - 1 : i];
            const InkPoint& next = ink[i + 1 < ink.size() ? i + 1 : i];
            float dx = next.x - prev.x;
            float dy = next.y - prev.y;
            float length = std::max(std::hypot(dx, dy), 0.001f);
            float half = ink[i].width / 2;
            ImVec2 p = at(ink[i]);
            left.push_back(
                ImVec2(p.x - dy / length * half, p.y + dx / length * half));
            right.push_back(
                ImVec2(p.x + dy / length * half, p.y - dx / length * half));
            draw->AddCircleFilled(p, half, color);
        }
        for (size_t i = 0; i + 1 < ink.size(); i++) {
            draw->AddQuadFilled(left[i], left[i + 1], right[i + 1], right[i],
                                color);
        }
    } else if (style.grain) {
        // A light continuous base keeps the tone even along the stroke,
        // then the grain on top gives it the texture of graphite
        std::vector<ImVec2> points;
        for (const InkPoint& p : ink) {
            points.push_back(at(p));
        }
        draw->AddPolyline(points.data(), static_cast<int>(points.size()),
                          ToImColor(stroke.color, ink[0].alpha / 2),
                          ImDrawFlags_None, ink[0].width * 0.8f);
        for (const InkPoint& g : stroke.grain) {
            ImVec2 c = at(g);
            float half = g.width / 2;
            draw->AddRectFilled(ImVec2(c.x - half, c.y - half),
                                ImVec2(c.x + half, c.y + half),
                                ToImColor(stroke.color, g.alpha));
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

// Mouse points are in window coordinates and touchpad points are
// already in canvas coordinates, so only the mouse is shifted
static InputPoint ToCanvas(const BrushEvent& event, ImVec2 min) {
    if (event.source == BrushSource::Mouse) {
        return {event.x - min.x, event.y - min.y};
    }
    return {event.x, event.y};
}

static void HandleBrush(EditorUi& ui, Canvas& note, BrushPhase phase,
                        InputPoint point, Vector2 canvasSize) {
    // Cue mode draws on its own canvas in red, so the note is untouched
    Canvas& canvas = ui.showCue ? ui.cueCanvas : note;
    float eraserRadius = ui.width * 2;
    if (phase == BrushPhase::Up) {
        // Both, in case cue mode changed in the middle of a stroke
        for (Canvas* c : {&note, &ui.cueCanvas}) {
            if (c->IsDrawing()) {
                c->EndStroke();
            } else if (c->IsShaping()) {
                c->EndShape();
            }
        }
    } else if (ui.shapeTool) {
        if (phase == BrushPhase::Down) {
            ShapeParams shape = ui.shape;
            if (ui.showCue) {
                shape.borderColor = kCueColor;
                shape.fillColor = Color(kCueColor.r, kCueColor.g, kCueColor.b,
                                        60);
            }
            canvas.BeginShape(shape, point);
        } else if (canvas.IsShaping()) {
            canvas.DragShape(point);
        }
    } else if (ui.tool == Tool::Eraser) {
        canvas.EraseAt(point, eraserRadius);
    } else if (phase == BrushPhase::Down) {
        if (ui.showCue) {
            canvas.BeginStroke(ui.tool, kCueColor, ui.width, point, ui.camera,
                               canvasSize);
        } else {
            canvas.BeginStroke(ui.tool, ui.color, ui.width, point, ui.camera,
                               canvasSize);
            ui.recentColors.Add(ui.color);
        }
    } else if (canvas.IsDrawing()) {
        canvas.AddPoint(point, ui.camera, canvasSize);
    }
}

static void DrawStrokes(ImDrawList* draw, ImVec2 min, EditorUi& ui,
                        Vector2 canvasSize, const Canvas& canvas) {
    // Highlighter goes first so it sits under the ink
    for (bool under : {true, false}) {
        for (const Stroke& stroke : canvas.GetStrokes()) {
            if (GetToolStyle(stroke.tool).underInk == under) {
                DrawStroke(draw, min, ui, canvasSize, stroke);
            }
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

static void DrawCanvas(EditorUi& ui, Canvas& canvas, const std::string& noteId,
                       InputManager& input) {
    ImVec2 min = ImGui::GetCursorScreenPos();
    ImVec2 size = ImGui::GetContentRegionAvail();
    ImVec2 max(min.x + size.x, min.y + size.y);
    ImGui::InvisibleButton("canvas", size);
    bool overCanvas = ImGui::IsItemHovered() || ImGui::IsItemActive();
    ui.canvasRect = {min.x, min.y, size.x, size.y};

    double time = ImGui::GetTime();

    Vector2 dSize(size.x, size.y);
    ui.camera.SetSize(dSize);
    ui.camera.SetPosition(dSize / 2 + Vector2(std::sin(time) * 400, 0));

    // Imported images are placed in canvas pixels, so they shift by how far
    // the camera has panned to move along with the strokes
    float panX = static_cast<float>(ui.camera.GetPosition().x - dSize.x / 2);
    float panY = static_cast<float>(ui.camera.GetPosition().y - dSize.y / 2);
    ImVec2 imageOrigin(min.x - panX, min.y - panY);

    // A mouse press that starts off the canvas belongs to the UI
    input.update({size.x, size.y}, !ImGui::IsItemHovered());
    for (const BrushEvent& event : input.events()) {
        InputPoint point = ToCanvas(event, min);
        if (event.source == BrushSource::Touchpad) {
            ui.lastTouch = point;
        }
        // The select tool moves images instead of drawing, but the end of
        // a stroke still gets through so none is left open
        if (!ui.selectTool || event.phase == BrushPhase::Up) {
            HandleBrush(ui, canvas, event.phase, point, dSize);
        }
    }

    if (ui.selectTool) {
        // Click picks the image under the pointer, drag moves it
        ImVec2 mouse = ImGui::GetIO().MousePos;
        float x = mouse.x - min.x + panX;
        float y = mouse.y - min.y + panY;
        if (ImGui::IsItemActivated()) {
            ui.importer.Select(noteId, x, y);
        } else if (ImGui::IsItemActive()) {
            ImVec2 delta = ImGui::GetIO().MouseDelta;
            ui.importer.MoveSelected(noteId, delta.x, delta.y);
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        } else if (ImGui::IsItemHovered() &&
                   ui.importer.HitTest(noteId, x, y) >= 0) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
    }

    // Overlays are left out of a PNG capture. Select works on images, so
    // it shows the normal cursor rather than a tool's
    bool capturing = ui.exporter.IsCapturing();

    // The tool's cursor goes where the next ink would: the last touch in
    // absolute mode, otherwise the mouse while it's over the canvas
    std::optional<ImVec2> at;
    if (!ui.selectTool && !capturing) {
        if (ui.trackpad && ui.lastTouch) {
            at = ImVec2(min.x + ui.lastTouch->x, min.y + ui.lastTouch->y);
        } else if (!ui.trackpad && overCanvas) {
            at = ImGui::GetIO().MousePos;
        }
        if (overCanvas) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        }
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(min, max, true);
    draw->AddRectFilled(min, max, IM_COL32_WHITE);
    DrawImages(draw, imageOrigin, ui.importer.Images(noteId),
               ui.importer.SelectedIndex(noteId),
               ui.selectTool && !capturing);

    if (ui.showCue && !capturing) {
        draw->AddRectFilled(
            min, max, IM_COL32(kCueColor.r, kCueColor.g, kCueColor.b, 16));
    }
    DrawStrokes(draw, min, ui, dSize, canvas);
    if (!capturing) {
        DrawStrokes(draw, min, ui, dSize, ui.cueCanvas);
    }

    if (!ui.shapeTool && ui.tool == Tool::Eraser && at) {
        ImU32 ring = ui.showCue ? IM_COL32(kCueColor.r, kCueColor.g,
                                           kCueColor.b, 255)
                                : IM_COL32(120, 120, 120, 255);
        draw->AddCircle(*at, ui.width * 2, ring);
    }
    draw->PopClipRect();
    if (at) {
        DrawToolCursor(ui, *at, min, max);
    }
}

// currently barebones ui, param shapes still works but needs the move/resizing
// feature to be useful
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
                   canvas.GetStrokes(), ui.canvasRect, ui.exportPath,
                   sizeof(ui.exportPath));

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
    DrawCanvas(ui, canvas, note->id, app.input);
    if (!ui.exporter.IsCapturing()) {
        DrawShapeWindow(ui, canvas);
    }
}
