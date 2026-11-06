#include "./App.hpp"
#include "./CanvasCue.hpp"
#include "./Icons.hpp"
#include "./UndoHistory.hpp"
#include "./Widgets.hpp"
#include "./editor/Canvas.hpp"

#include "ui/ExportMenu.hpp"
#include "ui/ImageTexture.hpp"
#include "ui/ImportMenu.hpp"
#include "ui/TrackpadAreaWindow.hpp"

#include "imgui.h"

#include <algorithm>
#include <functional>
#include <cmath>
#include <optional>

#include "ml/GlyphImage.hpp"
#include "ml/StrokeExport.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <iterator>
#include <sstream>

#include "../../packaging/AppPaths.hpp"
#include "ml/NoteIndex.h"
#include "ml/TextIndex.h"

// Draws the lassoed strokes into a 28 by 28 picture. False if nothing is lassoed
static bool BuildGlyph(Canvas& canvas, std::vector<unsigned char>& img) {
    std::vector<Polyline> strokes;
    const std::vector<Stroke>& all = canvas.GetStrokes();
    for (int i : canvas.selection()) {
        if (i < 0 || i >= static_cast<int>(all.size())) continue;
        Polyline line;
        for (const InputPoint& p : all[i].input) line.push_back({p.x, p.y});
        strokes.push_back(line);
    }
    if (strokes.empty()) return false;
    img = RenderGlyph(strokes);
    return true;
}

// Keeps the picture and its label. This is the training data for later
static void SaveSample(const std::vector<unsigned char>& img, char label) {
    std::filesystem::create_directories("ml/data/samples");
    auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
    std::string name = std::string("ml/data/samples/") +
                       static_cast<char>(std::tolower(static_cast<unsigned char>(label))) +
                       "_" + std::to_string(stamp) + ".raw";
    std::ofstream(name, std::ios::binary)
        .write(reinterpret_cast<const char*>(img.data()), img.size());
}

static void TestRecognize(Canvas& canvas, const char* expected, std::string& result) {
    std::vector<unsigned char> img;
    if (!BuildGlyph(canvas, img)) {
        result = "Lasso a letter first";
        return;
    }
    if (expected[0]) SaveSample(img, expected[0]);

    std::ofstream("glyph.raw", std::ios::binary)
        .write(reinterpret_cast<const char*>(img.data()), img.size());

    int code = std::system(
    ".venv\\Scripts\\python.exe src\\ml\\recognition.py assets\\models\\letters.tflite glyph.raw > result.txt 2> error.txt");

    std::ifstream in("result.txt");
    std::string text((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());

    std::istringstream parse(text);
    std::string letter;
    float confidence = 0;
    if (code != 0 || !(parse >> letter >> confidence)) {
        std::ifstream err("error.txt");
        std::string errText((std::istreambuf_iterator<char>(err)),
                            std::istreambuf_iterator<char>());
        std::string shown = errText.empty() ? text : errText;
        if (shown.size() > 300) shown = shown.substr(shown.size() - 300);
        result = "Failed (code " + std::to_string(code) + "): " + shown;
        return;
    }

    result = letter + "  (" + std::to_string(int(confidence * 100)) + "%)";
    if (expected[0]) {
        std::ofstream("results.csv", std::ios::app)
            << static_cast<char>(std::tolower(static_cast<unsigned char>(expected[0])))
            << "," << letter << "," << confidence << "\n";
    }
}

static void SaveWordSample(Canvas& canvas, const char* label, std::string& message) {
    std::string word;
    for (const char* c = label; *c; c++)
        if (std::isalpha(static_cast<unsigned char>(*c)))
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(*c)));
    if (word.empty()) { message = "Type the word first (letters only)"; return; }

    std::vector<Polyline> strokes;
    const std::vector<Stroke>& all = canvas.GetStrokes();
    for (int i : canvas.selection()) {
        if (i < 0 || i >= static_cast<int>(all.size())) continue;
        Polyline line;
        for (const InputPoint& p : all[i].input) line.push_back({p.x, p.y});
        strokes.push_back(line);
    }
    if (strokes.empty()) { message = "Lasso the word first"; return; }

    std::vector<unsigned char> img = RenderWord(strokes);
    std::filesystem::create_directories("ml/data/words");
    auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
    std::string name = "ml/data/words/" + word + "_" + std::to_string(stamp) + ".raw";
    std::ofstream(name, std::ios::binary)
        .write(reinterpret_cast<const char*>(img.data()), img.size());
    message = "Saved \"" + word + "\"";
}

// File names can't hold characters like * or ?, so symbols get a spelled-out name
static std::string LabelName(const std::string& text) {
    static const std::pair<char, const char*> names[] = {
        {'#', "hash"}, {'*', "star"}, {'(', "lparen"}, {')', "rparen"},
        {'[', "lbracket"}, {']', "rbracket"}, {'>', "gt"}, {'`', "backtick"},
        {'+', "plus"}, {'/', "slash"}, {'!', "bang"}, {'?', "question"},
        {'-', "dash"}, {'_', "underscore"}, {'.', "dot"}, {',', "comma"}, {'=', "equals"}};
    if (text.size() == 1 && !std::isalnum(static_cast<unsigned char>(text[0]))) {
        for (const auto& [c, name] : names)
            if (c == text[0]) return name;
        return "";
    }
    std::string out;
    for (char c : text)
        if (std::isalnum(static_cast<unsigned char>(c)))
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

static void SaveStrokeSample(Canvas& canvas, const char* label, std::string& message) {
    std::string name = LabelName(label);
    if (name.empty()) { message = "Type what you wrote first"; return; }
    std::vector<const Stroke*> strokes = LassoedStrokes(canvas);
    if (strokes.empty()) { message = "Lasso it first"; return; }

    std::filesystem::create_directories("ml/data/strokes");
    auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
    std::string path = "ml/data/strokes/" + name + "_" + std::to_string(stamp) + ".json";
    message = WriteStrokesJson(strokes, path) ? "Saved " + name : "Couldn't write the file";
}

struct FindState {
    bool open = false;
    bool focusBox = false;
    char query[96] = "";
    std::string loadedNote;            // which note's index is loaded; cleared to force a reload
    std::vector<PageIndex> pages;
    std::vector<Match> matches;
    int current = -1;
};
static FindState gFind;

// Where a note's recognized text lives: %APPDATA%\TrackNote\index\<note>\page0.tsv ...
static std::filesystem::path IndexDir(const std::string& noteId) {
    std::string key;
    for (char c : noteId) key += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    if (key.empty()) key = "note";
    return AppPaths::DataDir() / "index" / key;
}

// Reads one page's handwriting and keeps the result in the note's index folder.
// A page with no handwriting keeps nothing and says nothing. Returns an error message, or ""
static std::string IndexPage(Canvas& canvas, int page, const std::string& noteId) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path dir = IndexDir(noteId);
    fs::create_directories(dir, ec);
    std::string base = (dir / ("page" + std::to_string(page))).string();
    auto forget = [&]() {
        fs::remove(base + ".txt", ec);
        fs::remove(base + ".tsv", ec);
        fs::remove(base + ".json", ec);
    };

    std::vector<const Stroke*> strokes = PageStrokes(canvas.page(page));
    if (strokes.empty()) { forget(); return ""; }

    WriteStrokesJson(strokes, "page_strokes.json");
    std::string command = ".venv\\Scripts\\python.exe src\\ml\\pipeline.py page_strokes.json \"" +
                          base + ".txt\" 2> error.txt";
    int code = std::system(command.c_str());
    if (code != 0) {
        std::ifstream err("error.txt");
        std::string e((std::istreambuf_iterator<char>(err)), std::istreambuf_iterator<char>());
        return "Failed (code " + std::to_string(code) + "): " +
               (e.size() > 300 ? e.substr(e.size() - 300) : e);
    }
    if (!fs::exists(base + ".tsv", ec) || fs::file_size(base + ".tsv", ec) == 0) forget();
    return "";
}

static void ConvertPage(Canvas& canvas, const std::string& noteId, std::string& text) {
    text.clear();
    int page = canvas.curPageIndex();
    std::string error = textindex::IndexPage(canvas, page, noteId);
    if (!error.empty()) { text = error; return; }
    text = textindex::ReadFile(textindex::DirFor(noteId) / ("page" + std::to_string(page) + ".txt"));
}

static void DrawRecognitionTest(Canvas& canvas, const std::string& noteId) {

    static char expected[2] = "";
    static std::string result;
    ImGui::Begin("Recognition test");
    ImGui::TextUnformatted("Lasso one letter, type what it is, then press the button");
    ImGui::SetNextItemWidth(60);
    ImGui::InputText("Expected letter", expected, sizeof(expected));
    if (ImGui::Button("Test recognize")) TestRecognize(canvas, expected, result);
    ImGui::TextWrapped("Model says: %s", result.c_str());

    ImGui::Separator();
    static char sampleLabel[32] = "";
    static std::string sampleMessage, pageText;
    ImGui::TextUnformatted("Lasso a word, type what it is, then press the button");
    ImGui::SetNextItemWidth(160);
    ImGui::InputText("What you wrote", sampleLabel, sizeof(sampleLabel));
    if (ImGui::Button("Save stroke sample")) SaveStrokeSample(canvas, sampleLabel, sampleMessage);
    ImGui::TextWrapped("%s", sampleMessage.c_str());
    if (ImGui::Button("Convert page")) ConvertPage(canvas, noteId, pageText);
    ImGui::TextWrapped("%s", pageText.c_str());
    ImGui::End();
}

static ImU32 ToImColor(Color color, uint8_t alpha) {
    return IM_COL32(color.r, color.g, color.b, alpha);
}

// Toolbar icons by button label. Labels without one stay text buttons
static const char* ToolIcon(const char* label) {
    static const char* const kIcons[][2] = {
        {"Pen", Icon::Pen},       {"Pencil", Icon::Pencil},
        {"Brush", Icon::Brush},   {"Highlighter", Icon::Highlighter},
        {"Eraser", Icon::Eraser}, {"Shapes", Icon::Shapes},
        {"Lasso", Icon::Lasso}, {"Select", Icon::Pointer}};
    for (const auto& entry : kIcons) {
        if (label == std::string(entry[0])) {
            return entry[1];
        }
    }
    return nullptr;
}

// Returns true when clicked. The active tool is raised in white. The
// tooltip is the label, or tip when given
static bool ToolButton(const char* label, bool active,
                       const char* tip = nullptr) {
    const char* icon = ToolIcon(label);
    float size = ImGui::GetFrameHeight();
    bool clicked = icon ? ui::IconButton(label, ImGui::GetFont(), icon,
                                         ImVec2(size, size), active,
                                         tip ? tip : label)
                        : ImGui::Button(label);
    ImGui::SameLine();
    return clicked;
}

static void SelectTool(EditorUi& ui, Tool tool) {
    ui.tool = tool;
    ui.shapeTool = false;
    ui.selectTool = false;
    ui.placingShape = false;
}

// The tool's key from the Shortcuts window, or -1 if it has none
static int ToolShortcut(Tool tool) {
    switch (tool) {
    case Tool::Pen:
        return kShortcutPen;
    case Tool::Eraser:
        return kShortcutEraser;
    case Tool::Lasso:
        return kShortcutLasso;
    default:
        return -1;
    }
}

// One button per tool, then one that opens the shapes popout. Tools
// with a key can be picked with it too, but not mid stroke
static void DrawToolButtons(EditorUi& ui, bool idle) {
    for (int i = 0; i < kToolCount; i++) {
        Tool tool = static_cast<Tool>(i);
        if (tool == Tool::Lasso) {

            continue;

        }

        int shortcut = ToolShortcut(tool);
        std::string tip = ToolName(tool);
        if (shortcut >= 0) {
            tip += " (" + ShortcutName(ui.shortcuts, shortcut) + ")";
        }
        bool clicked = ToolButton(ToolName(tool),
                                  !ui.shapeTool && !ui.selectTool &&
                                      ui.tool == tool,
                                  tip.c_str());
        bool pressed = idle && shortcut >= 0 &&
                       abstrack::HotkeyPressed(ui.shortcuts, shortcut);
        if (clicked || pressed) {
            SelectTool(ui, tool);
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
    bool lassoPressed = idle &&
                    abstrack::HotkeyPressed(ui.shortcuts, kShortcutLasso);

    if (ToolButton("Lasso",
                   !ui.shapeTool && !ui.selectTool && ui.tool == Tool::Lasso) ||
        lassoPressed) {

        ui.tool = Tool::Lasso;
        ui.selectTool = false;
        ui.shapeTool = false;
        ui.placingShape = false;

        }

    if (ImGui::Button("Pages / Layers")) {

        ui.showLayers = !ui.showLayers;bool showLayers = true;       // the Pages and layers window
        double pageToastUntil = 0;    // show "Page N of M" until this time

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

    // Widths are in world units, so they grow and shrink with the zoom
    float k = canvasSize.x / static_cast<float>(ui.camera.GetSize().x);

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
                              ImDrawFlags_Closed, ink[0].width * k);
        }
    } else if (ink.size() == 1) {
        // A dot takes the shape of the tool's tip, like the cue
        ImU32 color = ToImColor(stroke.color, ink[0].alpha);
        float half = ink[0].width * k / 2;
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
            float half = ink[i].width * k / 2;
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
                          ImDrawFlags_None, ink[0].width * k * 0.8f);
        for (const InkPoint& g : stroke.grain) {
            ImVec2 c = at(g);
            float half = g.width * k / 2;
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
                          ImDrawFlags_None, ink[0].width * k);
        if (style.roundCaps) {
            draw->AddCircleFilled(points.front(), ink[0].width * k / 2,
                                  ToImColor(stroke.color, ink[0].alpha));
            draw->AddCircleFilled(points.back(), ink.back().width * k / 2,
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

// Mouse points are in window coordinates and touchpad points are
// already in canvas coordinates, so only the mouse is shifted
static InputPoint ToCanvas(const BrushEvent& event, ImVec2 min) {
    if (event.source == BrushSource::Mouse) {
        return {event.x - min.x, event.y - min.y};
    }
    return {event.x, event.y};
}

// A shape sized in screen pixels, made to look that size at the current zoom
static ShapeParams ToWorldShape(ShapeParams shape, float pxToWorld) {
    shape.width *= pxToWorld;
    shape.height *= pxToWorld;
    shape.borderWidth *= pxToWorld;
    return shape;
}

static void HandleBrush(EditorUi& ui, Canvas& note, BrushPhase phase,
                        InputPoint screenPoint, Vector2 canvasSize) {
    // Cue mode draws on its own canvas in red, so the note is untouched
    Canvas& canvas = ui.showCue ? ui.cueCanvas : note;

    // Pen strokes take canvas pixels and map them with the camera. Shapes
    // and the eraser work on the strokes themselves, so they need the point
    // in world coordinates, and sizes picked in pixels turned into world units
    float pxToWorld = static_cast<float>(ui.camera.GetSize().x / canvasSize.x);
    Vector2 world = ui.camera.LocalToWorldSpace(
        Vector2(screenPoint.x / (canvasSize.x / 2) - 1,
                screenPoint.y / (canvasSize.y / 2) - 1));
    InputPoint point = {static_cast<float>(world.x),
                        static_cast<float>(world.y)};
    float eraserRadius = ui.width * 2 * pxToWorld;
    if (phase == BrushPhase::Up) {
        // Both, in case cue mode changed in the middle of a stroke
        for (Canvas* c : {&note, &ui.cueCanvas}) {
            if (c->IsDrawing()) {
                c->EndStroke();
            } else if (c->IsShaping()) {
                c->EndShape();
            } else {

                c->endSelect();

            }
            c->EndErase();
        }
    } else if (ui.shapeTool) {
        if (phase == BrushPhase::Down) {
            ShapeParams shape = ToWorldShape(ActiveShape(ui), pxToWorld);
            if (ui.showCue) {
                shape.borderColor = kCueColor;
                shape.fillColor =
                    Color(kCueColor.r, kCueColor.g, kCueColor.b, 60);
            }
            canvas.BeginShape(shape, point);
        } else if (canvas.IsShaping()) {
            canvas.DragShape(point);
        }
    } else if (ui.tool == Tool::Eraser) {
        canvas.EraseAt(point, eraserRadius);
    } else if (ui.tool == Tool::Lasso) {

        if (phase == BrushPhase::Down) {

            canvas.beginSelect(point);

        } else {

            canvas.dragSelect(point);

        }

    } else if (phase == BrushPhase::Down) {
        if (ui.showCue) {
            canvas.BeginStroke(ui.tool, kCueColor, ui.width * pxToWorld,
                               screenPoint, ui.camera, canvasSize);
        } else {
            canvas.BeginStroke(ui.tool, ui.color, ui.width * pxToWorld,
                               screenPoint, ui.camera, canvasSize);
            ui.recentColors.Add(ui.color);
        }
    } else if (canvas.IsDrawing()) {
        canvas.AddPoint(screenPoint, ui.camera, canvasSize);
    }
}

static void DrawStrokes(ImDrawList* draw, ImVec2 min, EditorUi& ui,
                        Vector2 canvasSize, const Canvas& canvas) {
    // Bottom layer first. Highlighter goes first within a layer so it sits under the ink
    for (const Layer& layer : canvas.layers()) {
        if (!layer.visible) {
            continue;
        }
        for (bool under : {true, false}) {
            for (const Stroke& stroke : layer.strokes) {
                if (GetToolStyle(stroke.tool).underInk == under) {
                    DrawStroke(draw, min, ui, canvasSize, stroke);
                }
            }
        }
    }
}

// Imported images sit under the ink, lowest z level first. The texture
// is made the first time an image is drawn and again if its bitmap changed
static void DrawImages(ImDrawList* draw,
                       const std::function<ImVec2(float, float)>& project,
                       std::vector<PlacedImage>& images, int page, int selected,
                       bool showSelection) {
    std::vector<PlacedImage*> order;
    for (PlacedImage& image : images) {
        // Each page shows only its own images. A page not drawn yet, or
        // one that failed to draw, has no bitmap to show
        if (image.page == page && !image.pending && !image.failed) {
            order.push_back(&image);
        }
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

        // Corners turn around the middle of the image, in world coordinates,
        // then go through the camera like the strokes
        float cx = static_cast<float>(o.x + o.scaledWidth / 2);
        float cy = static_cast<float>(o.y + o.scaledHeight / 2);
        float hw = static_cast<float>(o.scaledWidth / 2);
        float hh = static_cast<float>(o.scaledHeight / 2);
        float radians = static_cast<float>(o.rotation * 3.14159265358979 / 180.0);
        float c = std::cos(radians), s = std::sin(radians);
        auto corner = [&](float dx, float dy) {
            return project(cx + dx * c - dy * s, cy + dx * s + dy * c);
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

// How far the view can zoom in or out, as a multiple of the fitted view
constexpr double kMaxZoom = std::numeric_limits<double>::max();
constexpr bool kSwipeAddsPage = false;
/*
 * Where a fast three finger swipe reaches the editor. direction is +1 for
 * the next page and -1 for the previous one. A flick past either end does
 * nothing, unless kSwipeAddsPage is set to add a page at the end
 */
static void OnPageSwipe(EditorUi& ui, Canvas& note, int direction) {
    if (note.IsDrawing() || note.IsShaping()) {
        return;
    }

    if (direction > 0) {
        if (note.curPageIndex() + 1 < note.pageCount()) {
            note.nextPage();
        } else if (kSwipeAddsPage) {
            note.newPage();
        }
    } else if (direction < 0) {
        note.prevPage();
    }

    // Swiping gives no other sign that it worked
    ui.pageToastUntil = ImGui::GetTime() + 1.2;
}

/*
 * Where a gesture reaches the editor. The delta is what the gesture changed
 * this frame, in canvas pixels, and is neutral when there is no gesture.
 * Pan, zoom and rotate move the camera about the fingers, so the part of
 * the note under them stays under them
 * the note under them stays under them
 */
static void OnViewDelta(EditorUi& ui, Canvas& note, const ViewDelta& delta, Vector2 canvas) {
    if (canvas.x <= 0 || canvas.y <= 0) {
        return;
    }

    if (delta.pageSwipe != 0) {
        OnPageSwipe(ui, note, delta.pageSwipe);
    }

    // Pixels from the canvas's top-left to the -1 to 1 space of the camera
    Vector2 half = canvas / 2;
    Vector2 pivot(delta.ax / half.x - 1, delta.ay / half.y - 1);

    if (delta.dx != 0.0 || delta.dy != 0.0) {
        ui.camera.PanLocal(Vector2(delta.dx / half.x, delta.dy / half.y));
    }
    if (delta.scale != 1.0) {
        // New zoom is zoom * factor, kept between 1/kMaxZoom and kMaxZoom
        double zoom = canvas.x / ui.camera.GetSize().x;
        double factor =
            std::clamp(delta.scale, 1.0 / (kMaxZoom * zoom), kMaxZoom / zoom);
        ui.camera.ZoomAbout(pivot, factor);
    }
    if (delta.rotation != 0.0) {
        ui.camera.RotateAbout(pivot, delta.rotation);
    }
}

// The camera starts showing the canvas as it is. It keeps its position,
// zoom and turn until another note is opened, and when the canvas is
// resized it keeps the zoom
static void FitCamera(EditorUi& ui, const std::string& noteId, Vector2 canvas) {
    if (ui.cameraNoteId != noteId || ui.cameraCanvas.x <= 0) {
        ui.camera.SetSize(canvas);
        ui.camera.SetPosition(canvas / 2);
        ui.camera.SetRotation(0.0);
    } else if (!(canvas == ui.cameraCanvas)) {
        double zoom = ui.camera.GetSize().x / ui.cameraCanvas.x;
        ui.camera.SetSize(canvas * zoom);
    }
    ui.cameraNoteId = noteId;
    ui.cameraCanvas = canvas;
}

static void DrawSelectionOverlay(ImDrawList* draw,
                                 const std::function<ImVec2(float, float)>& project,
                                 const Canvas& canvas, float k) {
    const ImU32 blue = IM_COL32(40, 100, 255, 255);
    const ImU32 glow = IM_COL32(40, 100, 255, 90);

    const std::vector<InputPoint>& path = canvas.lassoPath();
    if (path.size() > 1) {
        std::vector<ImVec2> pts;
        for (const InputPoint& p : path) {
            pts.push_back(project(p.x, p.y));
        }
        draw->AddPolyline(pts.data(), static_cast<int>(pts.size()), blue,
                          ImDrawFlags_None, 1.5f);
    }

    Rect box;
    if (canvas.selectionBounds(box)) {
        const std::vector<Stroke>& strokes = canvas.GetStrokes();
        for (int i : canvas.selection()) {
            if (i < 0 || i >= static_cast<int>(strokes.size()) ||
                strokes[i].ink.empty()) {
                continue;
            }
            std::vector<ImVec2> pts;
            for (const InkPoint& p : strokes[i].ink) {
                pts.push_back(project(p.x, p.y));
            }
            if (pts.size() == 1) {
                draw->AddCircleFilled(pts[0], strokes[i].ink[0].width * k / 2 + 3, glow);
            } else {
                draw->AddPolyline(pts.data(), static_cast<int>(pts.size()), glow,
                                  ImDrawFlags_None, strokes[i].ink[0].width * k + 6);
            }
        }
        ImVec2 corners[4] = {project(box.x0, box.y0), project(box.x1, box.y0),
                             project(box.x1, box.y1), project(box.x0, box.y1)};
        draw->AddPolyline(corners, 4, blue, ImDrawFlags_Closed, 1.5f);
    }

    if (canvas.hasPasteAnchor()) {
        ImVec2 a = project(canvas.pasteAnchor().x, canvas.pasteAnchor().y);
        const ImU32 red = IM_COL32(220, 50, 50, 255);
        draw->AddCircle(a, 8.0f, red, 0, 2.0f);
        draw->AddLine(ImVec2(a.x - 12, a.y), ImVec2(a.x + 12, a.y), red, 1.5f);
        draw->AddLine(ImVec2(a.x, a.y - 12), ImVec2(a.x, a.y + 12), red, 1.5f);
    }
}

// Centers the camera on a match and zooms so it's easy to read
static void SnapTo(EditorUi& ui, Canvas& canvas, const Match& m) {
    if (m.page != canvas.curPageIndex()) canvas.goToPage(m.page);
    Vector2 px = ui.cameraCanvas;                      // the canvas size in pixels
    if (px.x <= 0 || px.y <= 0) return;
    double aspect = px.x / px.y;
    double boxW = m.x1 - m.x0, boxH = m.y1 - m.y0;
    double visibleW = std::max(boxW * 4.0, boxH * 4.0 * aspect);
    visibleW = std::clamp(visibleW, px.x / 4.0, px.x * 4.0);   // at most 4x in or out
    ui.camera.SetRotation(0.0);
    ui.camera.SetSize(Vector2(visibleW, visibleW / aspect));
    ui.camera.SetPosition(Vector2((m.x0 + m.x1) / 2.0, (m.y0 + m.y1) / 2.0));
}

static void RunSearch(EditorUi& ui, Canvas& canvas, bool snap) {
    FindState& f = gFind;
    f.matches = FindMatches(f.pages, f.query);
    f.current = f.matches.empty() ? -1 : 0;
    if (snap && f.current >= 0) SnapTo(ui, canvas, f.matches[0]);
}

static void StepMatch(EditorUi& ui, Canvas& canvas, int direction) {
    FindState& f = gFind;
    if (f.matches.empty()) return;
    int n = static_cast<int>(f.matches.size());
    f.current = ((f.current + direction) % n + n) % n;
    SnapTo(ui, canvas, f.matches[f.current]);
}

// A yellow box over every match on this page, stronger on the current one
static void DrawFindHighlights(ImDrawList* draw,
                               const std::function<ImVec2(float, float)>& project, int page) {
    const FindState& f = gFind;
    if (!f.open) return;
    for (int i = 0; i < static_cast<int>(f.matches.size()); i++) {
        const Match& m = f.matches[i];
        if (m.page != page) continue;
        bool current = i == f.current;
        const float pad = 6.0f;   // world units
        ImVec2 p[4] = {project(m.x0 - pad, m.y0 - pad), project(m.x1 + pad, m.y0 - pad),
                       project(m.x1 + pad, m.y1 + pad), project(m.x0 - pad, m.y1 + pad)};
        draw->AddConvexPolyFilled(p, 4, current ? IM_COL32(255, 214, 0, 110) : IM_COL32(255, 214, 0, 55));
        draw->AddPolyline(p, 4, current ? IM_COL32(230, 150, 0, 255) : IM_COL32(230, 170, 0, 140),
                          ImDrawFlags_Closed, current ? 2.5f : 1.0f);
    }
}

static void DrawFindWindow(EditorUi& ui, Canvas& canvas, const std::string& noteId) {
    FindState& f = gFind;
    if (!f.open) return;

    if (f.loadedNote != noteId) {
        f.loadedNote = noteId;
        f.pages = LoadNoteIndex(IndexDir(noteId));
        RunSearch(ui, canvas, false);
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - 380, vp->WorkPos.y + 110),
                            ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(360, 0), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Find in note", &f.open)) {
        ImGui::End();
        return;
    }

    if (f.focusBox) { ImGui::SetKeyboardFocusHere(); f.focusBox = false; }
    ImGui::SetNextItemWidth(-1);
    bool edited = ImGui::InputTextWithHint("##find", "Word or phrase", f.query, sizeof(f.query));
    // Enter takes the focus off a one line box, so it's seen as the box being left
    bool enter = ImGui::IsItemDeactivated() &&
                 (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
    if (edited) RunSearch(ui, canvas, true);
    if (enter) { StepMatch(ui, canvas, +1); f.focusBox = true; }

    ImGui::Text("Indexed pages: %d", static_cast<int>(f.pages.size()));
    ImGui::SameLine();
    if (ImGui::SmallButton("Index this page")) {
        IndexPage(canvas, canvas.curPageIndex(), noteId);
        f.pages = LoadNoteIndex(IndexDir(noteId));
        RunSearch(ui, canvas, false);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Index all")) {
        for (int i = 0; i < canvas.pageCount(); i++) IndexPage(canvas, i, noteId);
        f.pages = LoadNoteIndex(IndexDir(noteId));
        RunSearch(ui, canvas, false);
    }
    ImGui::Separator();

    if (f.matches.empty()) {
        if (f.pages.empty()) ImGui::TextDisabled("Nothing indexed yet. Press \"Index this page\".");
        else if (!f.query[0]) ImGui::TextDisabled("Type a word to find it.");
        else ImGui::TextDisabled("No match.");
        ImGui::End();
        return;
    }

    const Match& m = f.matches[f.current];
    ImGui::Text("Match %d of %d, page %d", f.current + 1, static_cast<int>(f.matches.size()), m.page + 1);
    ImGui::SameLine();
    if (ImGui::SmallButton("<")) StepMatch(ui, canvas, -1);
    ImGui::SameLine();
    if (ImGui::SmallButton(">")) StepMatch(ui, canvas, +1);

    // Reading what's here again, since the match may not be the model's first choice
    const Match& shown = f.matches[f.current];
    ImGui::Text("Read as \"%s\"   confidence %d%%", shown.read.c_str(),
                static_cast<int>(std::lround(shown.confidence * 100)));

    // For each letter, what the model thought it might be. The typed letter is highlighted
    float rows = std::min(8.0f, static_cast<float>(shown.chars.size()));
    ImVec4 accent = ImGui::ColorConvertU32ToFloat4(Palette::Accent);
    if (ImGui::BeginChild("##confidence", ImVec2(0, rows * ImGui::GetTextLineHeightWithSpacing() + 8),
                          ImGuiChildFlags_None)) {
        for (const MatchChar& mc : shown.chars) {
            ImGui::Text("%c", mc.wanted);
            for (int g = 0; g < 3; g++) {
                if (mc.guess[g].empty()) continue;
                ImGui::SameLine(40.0f + g * 90.0f);
                bool wanted = mc.guess[g].size() == 1 &&
                              std::tolower(static_cast<unsigned char>(mc.guess[g][0])) == mc.wanted;
                ImGui::TextColored(wanted ? accent : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),
                                   "%s %d%%", mc.guess[g].c_str(),
                                   static_cast<int>(std::lround(mc.conf[g] * 100)));
            }
        }
    }
    ImGui::EndChild();
    ImGui::End();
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
    FitCamera(ui, noteId, dSize);

    // A point in the canvas, in pixels from its top-left, and the same
    // point in the note. Imported images are placed in world coordinates
    // too, so they move along with the strokes
    auto toWorld = [&](float x, float y) {
        return ui.camera.LocalToWorldSpace(
            Vector2(x / (dSize.x / 2) - 1, y / (dSize.y / 2) - 1));
    };
    auto toScreen = [&](float x, float y) {
        Vector2 local = ui.camera.WorldSpaceToLocal(Vector2(x, y));
        return ImVec2(min.x + static_cast<float>((local.x + 1) * dSize.x / 2),
                      min.y + static_cast<float>((local.y + 1) * dSize.y / 2));
    };

    // A mouse press that starts off the canvas belongs to the UI
    KeepTrackpadAreaShape(ui, input, size.x, size.y);
    // In relative mode the draw key can stand in for the mouse button, but
    // only over the canvas, so the pointer can still reach the toolbar.
    // With a touchpad it also needs a finger on the pad: lifting ends the
    // stroke, so touching elsewhere (where the tracking app jumps the
    // cursor) starts a new one instead of drawing a line there. The finger
    // is from the last update, which gives the tracking app a frame to
    // move the cursor before the new stroke starts
    float fingerX = 0, fingerY = 0;
    bool fingerOnPad =
        !input.trackpad().found || input.padFinger(fingerX, fingerY);
    bool keyDraws = !ui.trackpad && ImGui::IsItemHovered() && fingerOnPad &&
                    (ui.drawKey == DrawKeyMode::Toggle
                         ? ui.drawKeyOn
                         : ui.drawKey == DrawKeyMode::Hold &&
                               abstrack::HotkeyHeld(ui.shortcuts,
                                                    kShortcutDraw));
    input.update({size.x, size.y, ui.trackpad, keyDraws, ui.trackpadArea,
                  ui.trackpadRotation},
                 !ImGui::IsItemHovered());



    OnViewDelta(ui, canvas, input.viewDelta(), dSize);
    for (const BrushEvent& event : input.events()) {
        InputPoint point = ToCanvas(event, min);
        if (event.source == BrushSource::Touchpad) {
            ui.lastTouch = point;
        }
        // The select tool moves images and placing waits for a click
        // instead of drawing, but the end of a stroke still gets through
        // so none is left open
        if ((!ui.selectTool && !ui.placingShape) ||
            event.phase == BrushPhase::Up) {
            HandleBrush(ui, canvas, event.phase, point, dSize);
        }
    }

    ImVec2 mouse = ImGui::GetIO().MousePos;
    float pxToWorld = static_cast<float>(ui.camera.GetSize().x / dSize.x);
    ShapeParams placed = ToWorldShape(ActiveShape(ui), pxToWorld);
    Vector2 mouseWorld = toWorld(mouse.x - min.x, mouse.y - min.y);
    placed.x = static_cast<float>(mouseWorld.x);
    placed.y = static_cast<float>(mouseWorld.y);
    if (ui.placingShape) {
        // Placed on release so the same click doesn't start a stroke
        if (ImGui::IsItemDeactivated() && ImGui::IsMouseHoveringRect(min, max)) {
            canvas.AddShape(placed);
            ui.placingShape = false;
        } else if (ImGui::IsKeyPressed(ImGuiKey_Escape) ||
                   ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            ui.placingShape = false;
        }
    }

    if (ui.selectTool) {
        // Click picks the image under the pointer, drag moves it
        float x = static_cast<float>(mouseWorld.x);
        float y = static_cast<float>(mouseWorld.y);
        if (ImGui::IsItemActivated()) {
            ui.importer.Select(noteId, canvas.curPageIndex(), x, y);
        } else if (ImGui::IsItemActive()) {
            // The drag in the note, which isn't the pointer's if the view
            // is zoomed or turned
            ImVec2 delta = ImGui::GetIO().MouseDelta;
            Vector2 before = toWorld(mouse.x - min.x - delta.x,
                                     mouse.y - min.y - delta.y);
            ui.importer.MoveSelected(noteId, canvas.curPageIndex(),
                                     mouseWorld.x - before.x,
                                     mouseWorld.y - before.y);
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        } else if (ImGui::IsItemHovered() &&
                   ui.importer.HitTest(noteId, canvas.curPageIndex(), x, y) >= 0) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
    }

    // Overlays are left out of a PNG capture. Select works on images, so
    // it shows the normal cursor rather than a tool's
    bool capturing = ui.exporter.IsCapturing();

    // The tool's cursor goes where the next ink would: the last touch in
    // absolute mode, otherwise the mouse while it's over the canvas
    std::optional<ImVec2> at;
    if (!ui.selectTool && !ui.placingShape && !capturing) {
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
    // A PDF's later pages are only drawn once their page is shown
    ui.importer.RenderPage(noteId, canvas.curPageIndex());
    DrawImages(draw, toScreen, ui.importer.Images(noteId), canvas.curPageIndex(),
               ui.importer.SelectedIndex(noteId, canvas.curPageIndex()),
               ui.selectTool && !capturing);

    if (ui.showCue && !capturing) {
        draw->AddRectFilled(
            min, max, IM_COL32(kCueColor.r, kCueColor.g, kCueColor.b, 16));
    }
    DrawStrokes(draw, min, ui, dSize, canvas);
    if (!capturing) {
        DrawStrokes(draw, min, ui, dSize, ui.cueCanvas);
    }

    if (!capturing) {
        DrawFindHighlights(draw, toScreen, canvas.curPageIndex());
    }

    if (!capturing && !ui.shapeTool && ui.tool == Tool::Lasso) {
        float k = dSize.x / static_cast<float>(ui.camera.GetSize().x);
        DrawSelectionOverlay(draw, toScreen, ui.showCue ? ui.cueCanvas : canvas, k);
    }

    if (ui.placingShape && overCanvas && !capturing) {
        // Faded so it reads as a preview
        placed.borderColor =
            WithOpacity(placed.borderColor, GetOpacity(placed.borderColor) / 2);
        placed.fillColor =
            WithOpacity(placed.fillColor, GetOpacity(placed.fillColor) / 2);
        DrawStroke(draw, min, ui, dSize, MakeShapeStroke(placed));
    } else if (!ui.shapeTool && ui.tool == Tool::Eraser && at) {
        ImU32 ring = ui.showCue
                         ? IM_COL32(kCueColor.r, kCueColor.g, kCueColor.b, 255)
                         : IM_COL32(120, 120, 120, 255);
        draw->AddCircle(*at, ui.width * 2, ring);
    }
    draw->PopClipRect();
    if (ImGui::GetTime() < ui.pageToastUntil) {
    char text[32];
    snprintf(text, sizeof(text), "Page %d of %d", canvas.curPageIndex() + 1,
             canvas.pageCount());
    ImVec2 textSize = ImGui::CalcTextSize(text);
    ImVec2 p(max.x - textSize.x - 24, min.y + 12);
    draw->AddRectFilled(ImVec2(p.x - 8, p.y - 4),
                        ImVec2(p.x + textSize.x + 8, p.y + textSize.y + 4),
                        IM_COL32(0, 0, 0, 150), 6.0f);
    draw->AddText(p, IM_COL32_WHITE, text);
}
    if (at) {
        DrawToolCursor(ui, *at, min, max);
    }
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

// currently barebones ui, param shapes still works but needs the move/resizing
// feature to be useful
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

// Opens the absolute tracking app, which maps the trackpad onto the
// screen for every app rather than onto this canvas
#ifdef __APPLE__
static const char* kUndoTip = "Undo (Cmd+Z)";
static const char* kRedoTip = "Redo (Cmd+Shift+Z)";
static const char* kSaveTip = "Save to disk (Cmd+S)";
#else
static const char* kUndoTip = "Undo (Ctrl+Z)";
static const char* kRedoTip = "Redo (Ctrl+Shift+Z)";
static const char* kSaveTip = "Save to disk (Ctrl+S)";
#endif

// The buttons and their keys. ImGui's Ctrl is Cmd on macOS. Not mid
// stroke, since the stroke being drawn isn't in the tree yet. Faded
// when there is nothing to undo or redo
static void DrawUndoButtons(EditorUi& ui, Canvas& canvas) {
    bool idle = !canvas.IsDrawing() && !canvas.IsShaping();
    bool keys = idle && !ImGui::GetIO().WantTextInput;
    ImVec2 size(ImGui::GetFrameHeight(), ImGui::GetFrameHeight());

    bool undo = ui::IconButton("##undo", ImGui::GetFont(), Icon::Undo, size,
                               false, kUndoTip,
                               canvas.CanUndo() ? Palette::Text
                                                : Palette::TextFaint);
    undo |= keys && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z);
    ImGui::SameLine();
    bool redo = ui::IconButton("##redo", ImGui::GetFont(), Icon::Redo, size,
                               false, kRedoTip,
                               canvas.CanRedo() ? Palette::Text
                                                : Palette::TextFaint);
    redo |= keys && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift |
                                             ImGuiKey_Z);
    ImGui::SameLine();
    if (ui::IconButton("##history", ImGui::GetFont(), Icon::History, size,
                       ui.showHistory, "Undo history: every change, with "
                                       "branches, click one to go back")) {
        ui.showHistory = !ui.showHistory;
    }
    ImGui::SameLine();
    ImGui::Spacing();
    ImGui::SameLine();

    if (idle && undo) {
        canvas.Undo();
    } else if (idle && redo) {
        canvas.Redo();
    }
}

// Click the title to rename the note. Enter or clicking away keeps the
// new name, Escape drops it
static void DrawTitle(App& app, const NoteSummary& note) {
    EditorUi& ui = app.editorUi;
    if (!ui.renaming) {
        ImGui::AlignTextToFramePadding();
        if (ImGui::Selectable(note.title.c_str(), false, 0,
                              ImGui::CalcTextSize(note.title.c_str()))) {
            ui.renaming = true;
            ui.renameError.clear();
            snprintf(ui.titleEdit, sizeof(ui.titleEdit), "%s",
                     note.title.c_str());
        }
        ImGui::SetItemTooltip("Click to rename");
        return;
    }

    // Keeps the field focused while it's open, also after a failed name
    if (!ImGui::IsAnyItemActive()) {
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(220.0f);
    bool enter =
        ImGui::InputText("##title", ui.titleEdit, sizeof(ui.titleEdit),
                         ImGuiInputTextFlags_EnterReturnsTrue |
                             ImGuiInputTextFlags_AutoSelectAll);
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        ui.renaming = false;
        ui.renameError.clear();
    } else if ((enter || ImGui::IsItemDeactivated()) &&
               app.RenameOpenNote(ui.titleEdit)) {
        ui.renaming = false;
    }
    if (!ui.renameError.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error),
                           "%s", ui.renameError.c_str());
    }
}

// Each tag removes itself when clicked. New ones are typed in a popup
static void DrawNoteTags(Library& library, EditorUi& ui,
                         const NoteSummary& note) {
    std::string removed;
    for (const std::string& tag : note.tags) {
        ImGui::SameLine();
        ImGui::PushID(tag.c_str());
        std::string label = tag + "  " + Icon::Close;
        if (ImGui::Button(label.c_str())) {
            removed = tag;
        }
        ImGui::SetItemTooltip("Remove this tag");
        ImGui::PopID();
    }

    ImGui::SameLine();
    std::string add = std::string(Icon::Tag) + "  Add tag";
    if (ImGui::Button(add.c_str())) {
        ImGui::OpenPopup("##add-tag");
    }
    if (ImGui::BeginPopup("##add-tag")) {
        if (ImGui::IsWindowAppearing()) {
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(200.0f);
        // Stays open when the tag is blank or already on the note
        if (ImGui::InputTextWithHint("##tag", "Tag name, then Enter",
                                     ui.newTag, sizeof(ui.newTag),
                                     ImGuiInputTextFlags_EnterReturnsTrue) &&
            library.AddTag(note.id, ui.newTag)) {
            ui.newTag[0] = '\0';
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (!removed.empty()) {
        library.RemoveTag(note.id, removed);
    }
}

// The status says whether the note matches what's on disk. Undoing back
// to the saved change counts as saved
static void DrawSaveButton(App& app, const Canvas& canvas) {
    const EditorUi& ui = app.editorUi;
    ImGui::AlignTextToFramePadding();
    if (!ui.saveError.empty()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error),
                           "Not saved");
        ImGui::SetItemTooltip("%s", ui.saveError.c_str());
    } else if (canvas.IsSaved()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextMuted),
                           "%s  Saved", Icon::Check);
    } else {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Warning),
                           "Unsaved changes");
    }

    ImGui::SameLine();
    std::string label = std::string(Icon::Save) + "  Save";
    bool save = ImGui::Button(label.c_str());
    ImGui::SetItemTooltip("%s", kSaveTip);
    if (save || (!ImGui::GetIO().WantTextInput &&
                 ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S))) {
        app.SaveOpenNote();
    }
}

static void DrawTrackingAppButton(TrackingAppLauncher& trackingApp) {
    if (ImGui::Button("Absolute tracking")) {
        trackingApp.Open();
    }
    ImGui::SetItemTooltip("Opens the absolute tracking app, which maps the "
                          "trackpad onto the screen for every app");
    if (!trackingApp.Message().empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", trackingApp.Message().c_str());
    }
}



// Pages like sheets in a notebook, and layers stacked on the current page.
// Drawing, erasing and selecting only touch the active layer
// The part of the world a page preview shows: what the canvas shows
// before any pan or zoom, grown to fit ink that's outside it
static Rect PageFrame(const Page& page, Vector2 canvasSize) {
    Rect frame = {0, 0, static_cast<float>(canvasSize.x),
                  static_cast<float>(canvasSize.y)};
    for (const Layer& layer : page.layers) {
        if (!layer.visible) {
            continue;
        }
        for (const Stroke& stroke : layer.strokes) {
            for (const InkPoint& p : stroke.ink) {
                frame.x0 = std::min(frame.x0, p.x - p.width);
                frame.y0 = std::min(frame.y0, p.y - p.width);
                frame.x1 = std::max(frame.x1, p.x + p.width);
                frame.y1 = std::max(frame.y1, p.y + p.width);
            }
        }
    }
    return frame;
}

// A page's visible strokes as thin lines, fitted into min..max. Grain,
// taper and highlighter blending don't show at this size
static void DrawPagePreview(ImDrawList* draw, ImVec2 min, ImVec2 max,
                            const Page& page, Vector2 canvasSize) {
    Rect frame = PageFrame(page, canvasSize);
    float frameW = std::max(frame.x1 - frame.x0, 1.0f);
    float frameH = std::max(frame.y1 - frame.y0, 1.0f);
    float scale = std::min((max.x - min.x) / frameW, (max.y - min.y) / frameH);
    // Centered, so a frame of another shape leaves even margins
    ImVec2 offset(min.x + ((max.x - min.x) - frameW * scale) / 2,
                  min.y + ((max.y - min.y) - frameH * scale) / 2);
    auto at = [&](const InkPoint& p) {
        return ImVec2(offset.x + (p.x - frame.x0) * scale,
                      offset.y + (p.y - frame.y0) * scale);
    };

    draw->PushClipRect(min, max, true);
    std::vector<ImVec2> points;
    for (const Layer& layer : page.layers) {
        if (!layer.visible) {
            continue;
        }
        for (const Stroke& stroke : layer.strokes) {
            if (stroke.ink.empty()) {
                continue;
            }
            float width = std::max(stroke.ink[0].width * scale, 1.0f);
            ImU32 color = ToImColor(stroke.color, stroke.ink[0].alpha);
            if (stroke.ink.size() == 1) {
                draw->AddCircleFilled(at(stroke.ink[0]), width / 2, color);
                continue;
            }
            points.clear();
            for (const InkPoint& p : stroke.ink) {
                points.push_back(at(p));
            }
            draw->AddPolyline(points.data(), static_cast<int>(points.size()),
                              color,
                              stroke.shape ? ImDrawFlags_Closed
                                           : ImDrawFlags_None,
                              width);
        }
    }
    draw->PopClipRect();
}

// One preview per page in a row that scrolls sideways, then a box that
// adds a page. Clicking a preview goes to that page
static void DrawPageStrip(EditorUi& ui, Canvas& canvas) {
    constexpr float kThumbHeight = 48.0f;
    float aspect = ui.cameraCanvas.y > 0
                       ? static_cast<float>(ui.cameraCanvas.x /
                                            ui.cameraCanvas.y)
                       : 4.0f / 3.0f;
    ImVec2 thumb(std::clamp(kThumbHeight * aspect, 32.0f, 96.0f),
                 kThumbHeight);
    float labelHeight = ImGui::GetTextLineHeightWithSpacing();
    float stripHeight = thumb.y + labelHeight + 8 +
                        ImGui::GetStyle().ScrollbarSize;

    if (!ImGui::BeginChild("##pageStrip", ImVec2(0, stripHeight),
                           ImGuiChildFlags_None,
                           ImGuiWindowFlags_HorizontalScrollbar)) {
        ImGui::EndChild();
        return;
    }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    int count = canvas.pageCount();
    for (int i = 0; i <= count; i++) {
        bool add = i == count;
        bool current = i == canvas.curPageIndex();
        ImGui::PushID(i);
        ImGui::BeginGroup();
        ImVec2 min = ImGui::GetCursorScreenPos();
        ImVec2 max(min.x + thumb.x, min.y + thumb.y);
        bool clicked = ImGui::InvisibleButton("##page", thumb);
        bool hovered = ImGui::IsItemHovered();

        draw->AddRectFilled(min, max, add ? Palette::PreviewBg
                                          : Palette::CardBg, 3.0f);
        if (add) {
            ImVec2 center((min.x + max.x) / 2, (min.y + max.y) / 2);
            draw->AddLine(ImVec2(center.x - 8, center.y),
                          ImVec2(center.x + 8, center.y), Palette::TextMuted,
                          2.0f);
            draw->AddLine(ImVec2(center.x, center.y - 8),
                          ImVec2(center.x, center.y + 8), Palette::TextMuted,
                          2.0f);
        } else {
            DrawPagePreview(draw, min, max, canvas.page(i), ui.cameraCanvas);
        }
        if (current) {
            draw->AddRect(ImVec2(min.x - 2, min.y - 2),
                          ImVec2(max.x + 2, max.y + 2), Palette::Accent, 4.0f,
                          0, 2.0f);
        } else {
            draw->AddRect(min, max,
                          hovered ? Palette::TextFaint : Palette::CardBorder,
                          3.0f);
        }

        // Number centered under the box
        char label[16];
        snprintf(label, sizeof(label), add ? "New" : "%d", i + 1);
        float labelWidth = ImGui::CalcTextSize(label).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
                             (thumb.x - labelWidth) / 2);
        if (current) {
            ImGui::TextUnformatted(label);
        } else {
            ImGui::TextDisabled("%s", label);
        }
        ImGui::EndGroup();

        if (hovered) {
            if (add) {
                ImGui::SetTooltip("New page");
            } else {
                ImGui::SetTooltip("Page %d", i + 1);
            }
        }
        if (clicked) {
            if (add) {
                canvas.newPage();
            } else {
                canvas.goToPage(i);
            }
            ui.pageToastUntil = ImGui::GetTime() + 1.2;
        }
        // Keeps the current page in view when it changes some other way
        if (current && canvas.curPageIndex() != ui.stripPage) {
            ImGui::SetScrollHereX(0.5f);
        }
        ImGui::PopID();
        ImGui::SameLine(0, 10);
    }
    ui.stripPage = canvas.curPageIndex();
    ImGui::EndChild();
}

static void DrawPagesWindow(EditorUi& ui, Canvas& canvas,
                            const std::string& noteId) {
    if (!ui.showLayers) {
        return;
    }
    ImGui::SetNextWindowSize(ImVec2(320, 0), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Pages and layers", &ui.showLayers)) {
        ImGui::End();
        return;
    }

    ImGui::Text("Page %d of %d", canvas.curPageIndex() + 1, canvas.pageCount());
    DrawPageStrip(ui, canvas);
    if (ImGui::Button("Prev")) {
        canvas.prevPage();
    }
    ImGui::SameLine();
    if (ImGui::Button("Next")) {
        canvas.nextPage();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(canvas.pageCount() <= 1);
    if (ImGui::Button("Delete page")) {
        int deleted = canvas.curPageIndex();
        int before = canvas.pageCount();
        canvas.deletePage(deleted);
        if (canvas.pageCount() < before) {
            ui.importer.DeletePage(noteId, deleted);
        }
    }
    ImGui::EndDisabled();

    ImGui::Separator();
    ImGui::TextDisabled("Layers (top first)");

    std::vector<Layer>& layers = canvas.layers();
    for (int i = static_cast<int>(layers.size()) - 1; i >= 0; i--) {
        ImGui::PushID(i);
        ImGui::Checkbox("##visible", &layers[i].visible);
        ImGui::SameLine();
        if (ImGui::Selectable(layers[i].name.c_str(), i == canvas.activeLayer())) {
            canvas.setActiveLayer(i);
        }
        ImGui::PopID();
    }

    int active = canvas.activeLayer();
    if (ImGui::Button("Add")) {
        canvas.addLayer();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(layers.size() <= 1);
    if (ImGui::Button("Remove")) {
        canvas.deleteLayer(active);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Up")) {
        canvas.moveLayer(active, +1);
    }
    ImGui::SameLine();
    if (ImGui::Button("Down")) {
        canvas.moveLayer(active, -1);
    }

    ImGui::Separator();
    ImGui::BeginDisabled(!canvas.hasSelection());
    if (ImGui::Button("Copy")) {
        canvas.copySelection();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cut")) {
        canvas.cutSelection();
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete")) {
        canvas.deleteSelection();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!canvas.hasClipboard());
    if (ImGui::Button("Paste")) {
        canvas.pasteClipboard();
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled("Lasso: tap sets the paste spot");

    ImGui::End();
}

static bool gTextWindowOpen = true;

static void DrawTextWindow(App& app, Canvas& canvas, const NoteSummary& note) {
    if (!gTextWindowOpen) return;
    ImGui::SetNextWindowSize(ImVec2(340, 0), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Search and related notes", &gTextWindowOpen)) { ImGui::End(); return; }

    static char query[96] = "";
    static std::string message;
    std::string openId;
    int openPage = 0;

    if (ImGui::Button("Index this page"))
        message = textindex::IndexPage(canvas, canvas.curPageIndex(), note.id);
    ImGui::SameLine();
    if (ImGui::Button("Index all pages")) {
        message.clear();
        for (int i = 0; i < canvas.pageCount() && message.empty(); i++)
            message = textindex::IndexPage(canvas, i, note.id);
        if (message.empty()) textindex::ForgetPagesFrom(note.id, canvas.pageCount());
    }
    if (!message.empty()) ImGui::TextWrapped("%s", message.c_str());

    ImGui::Separator();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##notesearch", "Search the handwriting in all notes", query, sizeof(query));
    if (query[0]) {
        static std::string lastQuery;
        static int lastGeneration = -1;
        static std::vector<textindex::Hit> hits;
        if (lastQuery != query || lastGeneration != textindex::Generation()) {
            hits = textindex::Search(query);
            lastQuery = query;
            lastGeneration = textindex::Generation();
        }
        if (hits.empty()) ImGui::TextDisabled("No note has that text.");
        for (int i = 0; i < static_cast<int>(hits.size()); i++) {
            const NoteSummary* n = app.library.FindNote(hits[i].noteId);
            if (!n) continue;
            ImGui::PushID(i);
            std::string label = n->title + "  (page " + std::to_string(hits[i].page + 1) + ")";
            if (ImGui::Selectable(label.c_str())) { openId = hits[i].noteId; openPage = hits[i].page; }
            ImGui::TextDisabled("read as \"%s\"   %d%%   %d match%s", hits[i].read.c_str(),
                                static_cast<int>(hits[i].confidence * 100 + 0.5f), hits[i].count,
                                hits[i].count == 1 ? "" : "es");
            ImGui::PopID();
        }
    }

    ImGui::Separator();
    ImGui::TextUnformatted("Related notes");
    static std::string relatedFor;
    static int relatedGeneration = -1;
    static size_t relatedTags = 0;
    static std::vector<textindex::Related> related;
    if (relatedFor != note.id || relatedGeneration != textindex::Generation() || relatedTags != note.tags.size()) {
        related = textindex::RelatedTo(note.id, [&](const std::string& id) {
            std::set<std::string> out;
            if (const NoteSummary* n = app.library.FindNote(id)) textindex::TagWords(n->tags, out);
            return out;
        });
        relatedFor = note.id;
        relatedGeneration = textindex::Generation();
        relatedTags = note.tags.size();
    }
    if (related.empty()) ImGui::TextDisabled("None yet. Index this note and another one that shares a topic.");
    for (int i = 0; i < static_cast<int>(related.size()); i++) {
        const NoteSummary* n = app.library.FindNote(related[i].noteId);
        if (!n) continue;
        ImGui::PushID(1000 + i);
        if (ImGui::Selectable(n->title.c_str())) { openId = related[i].noteId; openPage = 0; }
        std::string shared;
        for (const std::string& w : related[i].shared) shared += (shared.empty() ? "" : ", ") + w;
        ImGui::TextDisabled("shares: %s", shared.c_str());
        ImGui::PopID();
    }
    ImGui::End();

    if (!openId.empty()) {
        app.OpenNote(openId);
        Canvas& other = app.editorUi.canvases[openId];
        if (openPage < other.pageCount()) other.goToPage(openPage);
    }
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
    DrawTitle(app, *note);
    // The rename can move the note, so it's looked up again
    note = app.library.FindNote(app.openNoteId);
    DrawNoteTags(app.library, ui, *note);

    Canvas& canvas = ui.canvases[note->id];

    // The canvas is drawn at framebuffer resolution, so PDFs and SVGs are
    // rendered at that scale to stay sharp
    ui.importer.SetCanvasScale(ImGui::GetIO().DisplayFramebufferScale.x);
    // A PDF's extra pages are added at the end of the note, and the page
    // being looked at stays put
    PageTarget pageTarget{canvas.curPageIndex(),
                          [&canvas]() { return canvas.appendPage(); }};
    ui.importer.ImportQueued(note->id, ui.canvasRect, pageTarget);
    for (uint32_t texture : ui.importer.TakeReleasedTextures()) {
        DeleteTexture(texture);
    }
    // The export menu closed when its item was clicked, so a PNG
    // requested last frame can be captured this one
    ui.exporter.BeginFrame();

    // Right-aligned with last frame's width, since a group's width is
    // only known once it's drawn
    ImGui::SameLine();
    float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorPosX(
        std::max(ImGui::GetCursorPosX(), right - ui.headerWidth));
    ImGui::BeginGroup();
    DrawSaveButton(app, canvas);
    ImGui::SameLine();
    DrawImportMenu(ui.importer, note->id, ui.canvasRect, pageTarget,
                   ui.importPath, sizeof(ui.importPath));
    ImGui::SameLine();
    DrawExportMenu(ui.exporter, note->title, app.libraryUi.notesFolder,
                   canvas.GetStrokes(), ui.canvasRect, ui.exportPath,
                   sizeof(ui.exportPath));
    ImGui::SameLine();
    DrawTrackingAppButton(app.trackingApp);
    ImGui::SameLine();
    if (ImGui::Button("Shortcuts")) {
        ui.showShortcuts = !ui.showShortcuts;
    }
    ImGui::SetItemTooltip("The draw key, and the keys for the drawing mode, "
                          "cue, pen, eraser and trackpad area");
    ImGui::SameLine();
    if (ImGui::Button("Find")) {
        gFind.open = !gFind.open;
        gFind.focusBox = gFind.open;
    }
    ImGui::SameLine();
    if (ImGui::Button("Text")) gTextWindowOpen = !gTextWindowOpen;
    ImGui::SetItemTooltip("Search the handwriting in every note, and see related notes");
    ImGui::EndGroup();
    ui.headerWidth = ImGui::GetItemRectSize().x;

    DrawUndoButtons(ui, canvas);
    DrawToolButtons(ui, !canvas.IsDrawing() && !canvas.IsShaping());
    DrawColorButtons(ui);
    ImGui::Separator();

    // TODO: load and render strokes through StrokeDrawer and save them
    // in the note file
    // Delete removes the selected image
    if (ui.tool == Tool::Lasso && !ui.shapeTool && !ui.selectTool &&
    !ImGui::GetIO().WantTextInput) {
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_C)) canvas.copySelection();
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_X)) canvas.cutSelection();
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_V)) canvas.pasteClipboard();
        if (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace))
            canvas.deleteSelection();

        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_F)) {
            gFind.open = true;
            gFind.focusBox = true;
        }
    }

    if (ui.selectTool && !ImGui::GetIO().WantTextInput &&
        (ImGui::IsKeyPressed(ImGuiKey_Delete) ||
         ImGui::IsKeyPressed(ImGuiKey_Backspace))) {
        ui.importer.RemoveSelected(note->id, canvas.curPageIndex());
    }
    DrawCanvas(ui, canvas, note->id, app.input);
    if (!ui.exporter.IsCapturing()) {
        DrawShapeWindow(ui);
        DrawPagesWindow(ui, canvas, note->id);
        DrawFindWindow(ui, canvas, note->id);
        DrawRecognitionTest(canvas, note->id);
        DrawTextWindow(app, canvas, *note);
        DrawTrackpadAreaWindow(ui, app.input);
        DrawShortcutsWindow(ui.shortcuts, ui.drawKey, ui.showShortcuts);
        DrawUndoHistory(canvas, ui.showHistory);
    }
}
