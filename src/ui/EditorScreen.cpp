#include "./App.hpp"
#include "./CanvasCue.hpp"
#include "./CommentsUi.hpp"
#include "./Icons.hpp"
#include "./MarkdownView.hpp"
#include "./PluginCommandsWindow.hpp"
#include "./UndoHistory.hpp"
#include "./Widgets.hpp"
#include "./editor/Canvas.hpp"
#include "./editor/PageJump.hpp"
#include "editor/ViewZoom.hpp"

#include "ui/ExportMenu.hpp"
#include "ui/ImageTexture.hpp"
#include "ui/ImportMenu.hpp"
#include "ui/PageBackground.hpp"
#include "ui/TrackpadAreaWindow.hpp"

#include "imgui.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <limits.h>
#include <limits>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "../../packaging/AppPaths.hpp"
#include "audio/Audio.hpp"
#include "audio/Recording.h"
#include "ml/GlyphImage.hpp"
#include "ml/NoteIndex.h"
#include "ml/PythonRunner.h"
#include "ml/Speech.h"
#include "ml/StrokeExport.h"
#include "ml/TextIndex.h"

// ---------------------------------------------------------------------------
// Handwriting recognition: test window, sample recording, page conversion
// ---------------------------------------------------------------------------

// A stroke as plain points, the type the glyph renderer takes. Spelled out
// here so this file never uses the name Polyline, which Windows also uses
using GlyphStroke = std::vector<std::pair<float, float>>;

// The lassoed strokes as plain points
static std::vector<GlyphStroke> LassoedPoints(Canvas& canvas) {
    std::vector<GlyphStroke> out;
    const std::vector<Stroke>& all = canvas.GetStrokes();
    for (int i : canvas.selection()) {
        if (i < 0 || i >= static_cast<int>(all.size()))
            continue;
        GlyphStroke line;
        for (const InputPoint& p : all[i].input)
            line.push_back({p.x, p.y});
        out.push_back(line);
    }
    return out;
}

// Draws the lassoed strokes into a 28 by 28 picture. False if nothing is
// lassoed
static bool BuildGlyph(Canvas& canvas, std::vector<unsigned char>& img) {
    std::vector<GlyphStroke> strokes = LassoedPoints(canvas);
    if (strokes.empty())
        return false;
    img = RenderGlyph(strokes);
    return true;
}

// Keeps the picture and its label. This is the training data for later
static void SaveSample(const std::vector<unsigned char>& img, char label) {
    std::filesystem::create_directories("ml/data/samples");
    auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
    std::string name =
        std::string("ml/data/samples/") +
        static_cast<char>(std::tolower(static_cast<unsigned char>(label))) +
        "_" + std::to_string(stamp) + ".raw";
    std::ofstream(name, std::ios::binary)
        .write(reinterpret_cast<const char*>(img.data()), img.size());
}

static void TestRecognize(Canvas& canvas, const char* expected,
                          std::string& result) {
    std::vector<unsigned char> img;
    if (!BuildGlyph(canvas, img)) {
        result = "Lasso a letter first";
        return;
    }
    if (expected[0])
        SaveSample(img, expected[0]);

    std::ofstream("glyph.raw", std::ios::binary)
        .write(reinterpret_cast<const char*>(img.data()), img.size());

    int code =
        pyrun::Run(std::filesystem::path("src") / "ml" / "recognition.py",
                   {pyrun::Quoted(std::filesystem::path("assets") / "models" /
                                  "letters.tflite"),
                    "glyph.raw"},
                   "result.txt", "error.txt");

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
        if (shown.size() > 300)
            shown = shown.substr(shown.size() - 300);
        result = "Failed (code " + std::to_string(code) + "): " + shown;
        return;
    }

    result = letter + "  (" + std::to_string(int(confidence * 100)) + "%)";
    if (expected[0]) {
        std::ofstream("results.csv", std::ios::app)
            << static_cast<char>(
                   std::tolower(static_cast<unsigned char>(expected[0])))
            << "," << letter << "," << confidence << "\n";
    }
}

// Not used by a button right now. Keeps a lassoed word as a picture
static void SaveWordSample(Canvas& canvas, const char* label,
                           std::string& message) {
    std::string word;
    for (const char* c = label; *c; c++)
        if (std::isalpha(static_cast<unsigned char>(*c)))
            word +=
                static_cast<char>(std::tolower(static_cast<unsigned char>(*c)));
    if (word.empty()) {
        message = "Type the word first (letters only)";
        return;
    }

    std::vector<GlyphStroke> strokes = LassoedPoints(canvas);
    if (strokes.empty()) {
        message = "Lasso the word first";
        return;
    }

    std::vector<unsigned char> img = RenderWord(strokes);
    std::filesystem::create_directories("ml/data/words");
    auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
    std::string name =
        "ml/data/words/" + word + "_" + std::to_string(stamp) + ".raw";
    std::ofstream(name, std::ios::binary)
        .write(reinterpret_cast<const char*>(img.data()), img.size());
    message = "Saved \"" + word + "\"";
}

// File names can't hold characters like * or ?, so symbols get a spelled-out
// name
static std::string LabelName(const std::string& text) {
    static const std::pair<char, const char*> names[] = {
        {'#', "hash"},   {'*', "star"},       {'(', "lparen"},
        {')', "rparen"}, {'[', "lbracket"},   {']', "rbracket"},
        {'>', "gt"},     {'`', "backtick"},   {'+', "plus"},
        {'/', "slash"},  {'!', "bang"},       {'?', "question"},
        {'-', "dash"},   {'_', "underscore"}, {'.', "dot"},
        {',', "comma"},  {'=', "equals"}};
    if (text.size() == 1 &&
        !std::isalnum(static_cast<unsigned char>(text[0]))) {
        for (const auto& [c, name] : names)
            if (c == text[0])
                return name;
        return "";
    }
    std::string out;
    for (char c : text)
        if (std::isalnum(static_cast<unsigned char>(c)))
            out +=
                static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

static void SaveStrokeSample(Canvas& canvas, const char* label,
                             std::string& message) {
    std::string name = LabelName(label);
    if (name.empty()) {
        message = "Type what you wrote first";
        return;
    }
    std::vector<const Stroke*> strokes = LassoedStrokes(canvas);
    if (strokes.empty()) {
        message = "Lasso it first";
        return;
    }

    std::filesystem::create_directories("ml/data/strokes");
    auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
    std::string path =
        "ml/data/strokes/" + name + "_" + std::to_string(stamp) + ".json";
    message = WriteStrokesJson(strokes, path) ? "Saved " + name
                                              : "Couldn't write the file";
}

// The Find window's state. It reads the same stored text as the search window
struct FindState {
    bool open = false;
    bool focusBox = false;
    char query[96] = "";
    std::string loadedNote; // which note's text is loaded
    int loadedGeneration =
        -1; // and which version of it, so new indexing is picked up
    std::string message;
    std::vector<PageIndex> pages;
    std::vector<Match> matches;
    int current = -1;
};
static FindState gFind;

static void ConvertPage(Canvas& canvas, const std::string& noteId,
                        std::string& text) {
    text.clear();
    int page = canvas.curPageIndex();
    std::string error = textindex::IndexPage(canvas, page, noteId);
    if (!error.empty()) {
        text = error;
        return;
    }
    text = textindex::ReadFile(textindex::DirFor(noteId) /
                               ("page" + std::to_string(page) + ".txt"));
}

// ---------------------------------------------------------------------------
// Handwriting to LaTeX
// ---------------------------------------------------------------------------

// One converted expression. The result sits in a text box beside the
// handwriting
struct Conversion {
    Canvas* canvas;
    int page;
    std::string latex;
    std::string boxText; // how the text box finds itself again
    size_t strokeCount;  // strokes on the page then, to tell if more was drawn
                         // since
    Canvas::RemovedStrokes removed; // the handwriting that was replaced
};
static std::vector<Conversion> gConversions;
static std::string gLatexError;

static std::string ReadSmall(const char* path) {
    std::ifstream in(path, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
    while (!text.empty() &&
           (text.back() == '\n' || text.back() == '\r' || text.back() == ' '))
        text.pop_back();
    return text;
}

// Reads the lassoed handwriting as a math expression and swaps it for the
// LaTeX, as a Markdown text box where the handwriting was. On failure the page
// is left alone
static void ConvertToLatex(Canvas& canvas) {
    gLatexError.clear();
    std::vector<const Stroke*> strokes = LassoedStrokes(canvas);
    Rect area;
    if (strokes.empty() || !canvas.selectionBounds(area)) {
        gLatexError = "Lasso an expression first";
        return;
    }
    if (!WriteStrokesJson(strokes, "latex_strokes.json")) {
        gLatexError = "Couldn't write the strokes";
        return;
    }
    std::remove("latex_result.tex");
    int code = pyrun::Run(std::filesystem::path("src") / "ml" / "latex.py",
                          {"latex_strokes.json", "latex_result.tex"}, {},
                          "latex_error.txt");
    std::string latex = ReadSmall("latex_result.tex");
    if (code != 0 || latex.empty()) {
        std::string why = ReadSmall("latex_error.txt");
        if (why.size() > 200)
            why = why.substr(why.size() - 200);
        gLatexError =
            why.empty() ? "The handwriting could not be recognized" : why;
        return; // nothing was changed, so the handwriting is exactly as it was
    }

    int page = canvas.curPageIndex();
    float height = std::max(area.y1 - area.y0, 1.0f);
    float size = std::clamp(height * 0.6f, 12.0f, 60.0f);
    // In backticks so Markdown leaves the backslashes and underscores alone
    std::string text = "`" + latex + "`";
    float width = std::max(area.x1 - area.x0,
                           size * 0.6f * static_cast<float>(text.size()));

    // The handwriting is taken out and kept, and the text takes its place
    Canvas::RemovedStrokes removed = canvas.TakeSelection();
    std::vector<TextBox>& boxes = canvas.TextBoxes(page);
    boxes.push_back(
        {area.x0, area.y0 + (height - size) / 2, width, size, text});
    gConversions.push_back({&canvas, page, latex, text,
                            canvas.GetStrokes().size(), std::move(removed)});
}

// Undo takes back the newest conversion, if nothing was drawn after it: the
// text goes and the handwriting comes back. True when it did, so the normal
// undo is skipped
static bool UndoConversion(Canvas& canvas) {
    if (gConversions.empty() || gConversions.back().canvas != &canvas)
        return false;
    Conversion c = gConversions.back();
    if (c.page != canvas.curPageIndex() ||
        c.strokeCount != canvas.GetStrokes().size())
        return false;
    gConversions.pop_back();
    std::vector<TextBox>& boxes = canvas.TextBoxes(c.page);
    for (size_t i = boxes.size(); i-- > 0;) {
        if (boxes[i].text == c.boxText) {
            boxes.erase(boxes.begin() + i);
            break;
        }
    }
    canvas.PutBack(c.removed); // the handwriting comes back
    return true;
}

// The tool windows start closed and open from the Tools menu
static bool gLatexOpen = false;
static bool gReadOpen = false;
static bool gTestOpen = false;

static void DrawLatexWindow(Canvas& canvas) {
    if (!gLatexOpen)
        return;
    if (!ImGui::Begin("LaTeX", &gLatexOpen,
                      ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }
    ImGui::TextUnformatted(
        "Lasso an expression, then convert it. It is replaced by its LaTeX");
    if (ImGui::Button("Convert to LaTeX"))
        ConvertToLatex(canvas);
    if (!gLatexError.empty())
        ImGui::TextColored(ImVec4(0.86f, 0.2f, 0.2f, 1),
                           "%s. Your handwriting was kept.",
                           gLatexError.c_str());
    ImGui::Separator();
    bool any = false;
    for (size_t i = 0; i < gConversions.size(); i++) {
        const Conversion& c = gConversions[i];
        if (c.canvas != &canvas || c.page != canvas.curPageIndex())
            continue;
        any = true;
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextWrapped("%s", c.latex.c_str());
        if (ImGui::SmallButton("Copy LaTeX"))
            ImGui::SetClipboardText(c.latex.c_str());
        ImGui::PopID();
    }
    if (!any)
        ImGui::TextDisabled("No conversions on this page");
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Read aloud
// ---------------------------------------------------------------------------

// The text of one page as stored by the indexer: handwriting as read, plus
// typed text
static std::string PageSpeechText(Canvas& canvas, int page,
                                  const std::string& noteId,
                                  std::string& error) {
    error = textindex::IndexPage(canvas, page, noteId);
    if (!error.empty())
        return "";
    return textindex::ReadFile(textindex::DirFor(noteId) /
                               ("page" + std::to_string(page) + ".txt"));
}

static void DrawReadAloudWindow(Canvas& canvas, const std::string& noteId) {
    static int speed = 1; // index into speech::Speeds(), 1x to begin with
    static std::string message;
    const auto& speeds = speech::Speeds();

    // Closing the window stops the reading, since Stop goes with it
    if (!gReadOpen) {
        if (speech::IsSpeaking())
            speech::Stop();
        return;
    }
    if (!ImGui::Begin("Read aloud", &gReadOpen,
                      ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }
    bool speaking = speech::IsSpeaking();

    auto read = [&](bool wholeNote) {
        std::string text, error;
        int first = wholeNote ? 0 : canvas.curPageIndex();
        int last = wholeNote ? canvas.pageCount() - 1 : first;
        for (int p = first; p <= last && error.empty(); p++) {
            std::string page = PageSpeechText(canvas, p, noteId, error);
            if (!page.empty())
                text += page + "\n";
        }
        message =
            error.empty() ? speech::Speak(text, speeds[speed].factor) : error;
    };

    if (ImGui::Button(speaking ? "Restart page" : "Read page"))
        read(false);
    ImGui::SameLine();
    if (ImGui::Button("Read whole note"))
        read(true);
    ImGui::SameLine();
    if (ImGui::Button("Stop")) {
        speech::Stop();
        message.clear();
    }

    ImGui::TextUnformatted("Speed");
    for (int i = 0; i < static_cast<int>(speeds.size()); i++) {
        ImGui::SameLine();
        if (ImGui::RadioButton(speeds[i].label, speed == i)) {
            speed = i;
            // A new speed takes hold from the start of what is being read
            if (speaking)
                read(false);
        }
    }
    if (speaking)
        ImGui::TextDisabled("Reading...");
    if (!speaking && !speech::LastError().empty())
        ImGui::TextColored(ImVec4(0.86f, 0.2f, 0.2f, 1), "%s",
                           speech::LastError().c_str());
    if (!message.empty())
        ImGui::TextWrapped("%s", message.c_str());
    ImGui::End();
}

static void DrawRecognitionTest(Canvas& canvas, const std::string& noteId) {
    static char expected[2] = "";
    static std::string result;
    if (!gTestOpen)
        return;
    if (!ImGui::Begin("Recognition test", &gTestOpen,
                      ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }
    ImGui::TextUnformatted(
        "Lasso one letter, type what it is, then press the button");
    ImGui::SetNextItemWidth(60);
    ImGui::InputText("Expected letter", expected, sizeof(expected));
    if (ImGui::Button("Test recognize"))
        TestRecognize(canvas, expected, result);
    ImGui::TextWrapped("Model says: %s", result.c_str());

    ImGui::Separator();
    static char sampleLabel[32] = "";
    static std::string sampleMessage, pageText;
    ImGui::TextUnformatted(
        "Lasso a word, type what it is, then press the button");
    ImGui::SetNextItemWidth(160);
    ImGui::InputText("What you wrote", sampleLabel, sizeof(sampleLabel));
    if (ImGui::Button("Save stroke sample"))
        SaveStrokeSample(canvas, sampleLabel, sampleMessage);
    ImGui::TextWrapped("%s", sampleMessage.c_str());
    if (ImGui::Button("Convert page"))
        ConvertPage(canvas, noteId, pageText);
    ImGui::TextWrapped("%s", pageText.c_str());
    ImGui::End();
}

// ---------------------------------------------------------------------------
// The editor
// ---------------------------------------------------------------------------

static ImU32 ToImColor(Color color, uint8_t alpha) {
    return IM_COL32(color.r, color.g, color.b, alpha);
}

// Toolbar icons by button label. Labels without one stay text buttons
static const char* ToolIcon(const char* label) {
    static const char* const kIcons[][2] = {
        {"Pen", Icon::Pen},       {"Pencil", Icon::Pencil},
        {"Brush", Icon::Brush},   {"Highlighter", Icon::Highlighter},
        {"Eraser", Icon::Eraser}, {"Shapes", Icon::Shapes},
        {"Lasso", Icon::Lasso},   {"Select", Icon::Pointer},
        {"Text", Icon::Type}};
    for (const auto& entry : kIcons) {
        if (label == std::string(entry[0])) {
            return entry[1];
        }
    }
    return nullptr;
}

// Returns true when clicked. The active tool is raised in white. The
// tooltip is the label, or tip when given. The next button goes beside
// it, or under it in the side strip
static bool ToolButton(const char* label, bool active,
                       const char* tip = nullptr, bool stacked = false) {
    const char* icon = ToolIcon(label);
    float size = ImGui::GetFrameHeight();
    bool clicked =
        icon ? ui::IconButton(label, ImGui::GetFont(), icon, ImVec2(size, size),
                              active, tip ? tip : label)
             : ImGui::Button(label);
    if (!stacked) {
        ImGui::SameLine();
    }
    return clicked;
}

static void SelectTool(EditorUi& ui, Tool tool) {
    ui.tool = tool;
    ui.shapeTool = false;
    ui.selectTool = false;
    ui.placingShape = false;
    ui.comments.tool = false;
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
    case Tool::Text:
        return kShortcutText;
    default:
        return -1;
    }
}

// One button per tool, then one that opens the shapes popout. Tools
// with a key can be picked with it too, but not mid stroke
static void DrawCommentsButton(EditorUi& ui, const Canvas& canvas) {
    char label[48];
    snprintf(label, sizeof(label), "View Comments (%d)###commentsButton",
             static_cast<int>(canvas.Comments().Open().size()));
    if (ImGui::Button(label)) {
        ui.comments.showPanel = !ui.comments.showPanel;
    }
    ImGui::SetItemTooltip("List open and resolved comments");
}

// A faint line between tool groups, across the side strip or down the
// toolbar
static void ToolDivider(bool stacked) {
    if (stacked) {
        ImGui::Separator();
        return;
    }
    ImVec2 p = ImGui::GetCursorScreenPos();
    float height = ImGui::GetFrameHeight();
    ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y + 4),
                                        ImVec2(p.x, p.y + height - 4),
                                        Palette::BarDivider);
    ImGui::Dummy(ImVec2(1, height));
    ImGui::SameLine();
}

// The drawing tools, in a row on the toolbar or a column in the side
// strip, grouped as ink, then erasing and selecting, then adding things
static void DrawTools(EditorUi& ui, bool idle, bool stacked) {
    auto drawTool = [&](Tool tool) {
        int shortcut = ToolShortcut(tool);
        std::string tip = ToolName(tool);
        if (shortcut >= 0) {
            tip += " (" + ShortcutName(ui.shortcuts, shortcut) + ")";
        }
        if (tool == Tool::Text) {
            tip += ": click to add a text box, click one to edit it, or "
                   "drag one to move it";
        }
        bool clicked = ToolButton(ToolName(tool),
                                  !ui.shapeTool && !ui.selectTool &&
                                      !ui.comments.tool && ui.tool == tool,
                                  tip.c_str(), stacked);
        bool pressed = idle && shortcut >= 0 &&
                       abstrack::HotkeyPressed(ui.shortcuts, shortcut);
        if (clicked || pressed) {
            SelectTool(ui, tool);
        }
    };
    for (Tool tool :
         {Tool::Pen, Tool::Pencil, Tool::Brush, Tool::Highlighter}) {
        drawTool(tool);
    }
    ToolDivider(stacked);
    drawTool(Tool::Eraser);
    drawTool(Tool::Lasso);
    if (ToolButton("Select", ui.selectTool, nullptr, stacked)) {
        ui.selectTool = true;
        ui.shapeTool = false;
        ui.comments.tool = false;
    }
    ToolDivider(stacked);
    drawTool(Tool::Text);
    if (ToolButton("Shapes", ui.shapeTool, nullptr, stacked)) {
        ui.shapeTool = true;
        ui.selectTool = false;
        ui.comments.tool = false;
        ui.showShapes = true;
    }
}

/*
 * Puts back the view from before the last jump, like a zoom to a
 * selection. Earlier jumps stay to go back through after it
 */
static void GoToPreviousView(EditorUi& ui) {
    Camera previous = ui.camera;
    if (ui.viewHistory.Back(ui.cameraCanvas, previous)) {
        ui.camera = previous;
    }
}

/*
 * Fits the view to the lasso selection, so the part of the note it
 * covers fills the canvas. The view it left is remembered for Previous
 * view. Nothing selected, nothing happens
 */
static void ZoomToSelection(EditorUi& ui, const Canvas& canvas) {
    Rect box;
    if (!canvas.selectionBounds(box)) {
        return;
    }
    ui.camera =
        JumpToBox(ui.viewHistory, ui.camera,
                  WorldBox{box.x0, box.y0, box.x1, box.y1}, ui.cameraCanvas);
}

// The pages window, quick view, comments, zooming to the selection and
// going back to the previous view, which stay on the toolbar

// A slider on the toolbar, or a tall one in the side strip
static void DrawSizeSlider(EditorUi& ui, bool stacked) {
    if (stacked) {
        ImGui::VSliderFloat("##size", ImVec2(ImGui::GetFrameHeight(), 120),
                            &ui.width, 1.0f, 30.0f, "%.0f");
        ImGui::SetItemTooltip("Size");
        return;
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
    // As the ink will look on the page
    Color shown = ShownInk(color, DarkPages());
    draw->AddCircleFilled(center, kRadius,
                          IM_COL32(shown.r, shown.g, shown.b, shown.a));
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

// The ink colors, then the current one, which opens the color popup
static void DrawColorButtons(EditorUi& ui, bool stacked) {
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
        if (!stacked) {
            ImGui::SameLine();
        }
    }

    if (stacked) {
        ImGui::Separator();
    } else {
        ui::ToolbarLabel("Current");
        ImGui::SameLine();
    }
    if (Swatch("Current color, click for more", ui.color, false)) {
        ImGui::OpenPopup("color");
    }
    if (!stacked) {
        ImGui::SameLine();
        if (ImGui::SmallButton("More colors")) {
            ImGui::OpenPopup("color");
        }
    }
    DrawColorPopup(ui);
}

/*
 * The drawing tools, size and colors in a strip down the canvas's left,
 * when the Appearance tab puts the toolbar on the side. The canvas takes
 * the rest of the width. A short window gives it a scrollbar
 */
static void DrawSideStrip(EditorUi& ui, bool idle) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::BarBg);
    // Its width fits the tools, plus the scrollbar when it needs one
    ImGui::BeginChild("##side-tools", ImVec2(0, 0),
                      ImGuiChildFlags_AlwaysUseWindowPadding |
                          ImGuiChildFlags_AutoResizeX);
    ImGui::PushStyleColor(ImGuiCol_Separator, Palette::BarDivider);
    DrawTools(ui, idle, true);
    ImGui::Separator();
    DrawSizeSlider(ui, true);
    ImGui::Separator();
    DrawColorButtons(ui, true);
    ImGui::PopStyleColor();
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::SameLine();
}

static void DrawStroke(ImDrawList* draw, ImVec2 origin, const Camera& camera,
                       Vector2 canvasSize, const Stroke& stroke,
                       bool darkPage) {
    const std::vector<InkPoint>& ink = stroke.ink;
    Color shown = ShownInk(stroke.color, darkPage);
    ToolStyle style = GetToolStyle(stroke.tool);

    // Widths are in world units, so they grow and shrink with the zoom
    float k = canvasSize.x / static_cast<float>(camera.GetSize().x);

    auto at = [&](const InkPoint& p) {
        Vector2 local_point = camera.WorldSpaceToLocal(Vector2(p.x, p.y));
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
                ToImColor(ShownInk(shape.fillColor, darkPage),
                          shape.fillColor.a));
        }
        if (shape.borderWidth > 0.0f) {
            draw->AddPolyline(points.data(), static_cast<int>(points.size()),
                              ToImColor(shown, ink[0].alpha),
                              ImDrawFlags_Closed, ink[0].width * k);
        }
    } else if (ink.size() == 1) {
        // A dot takes the shape of the tool's tip, like the cue
        ImU32 color = ToImColor(shown, ink[0].alpha);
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
        ImU32 color = ToImColor(shown, ink[0].alpha);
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
                          ToImColor(shown, ink[0].alpha / 2), ImDrawFlags_None,
                          ink[0].width * k * 0.8f);
        for (const InkPoint& g : stroke.grain) {
            ImVec2 c = at(g);
            float half = g.width * k / 2;
            draw->AddRectFilled(ImVec2(c.x - half, c.y - half),
                                ImVec2(c.x + half, c.y + half),
                                ToImColor(shown, g.alpha));
        }
    } else {
        // One path, so see-through ink doesn't darken where segments meet
        std::vector<ImVec2> points;
        for (const InkPoint& p : ink) {
            points.push_back(at(p));
        }
        draw->AddPolyline(points.data(), static_cast<int>(points.size()),
                          ToImColor(shown, ink[0].alpha), ImDrawFlags_None,
                          ink[0].width * k);
        if (style.roundCaps) {
            draw->AddCircleFilled(points.front(), ink[0].width * k / 2,
                                  ToImColor(shown, ink[0].alpha));
            draw->AddCircleFilled(points.back(), ink.back().width * k / 2,
                                  ToImColor(shown, ink[0].alpha));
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

// While listening with "show writing as it was done" on, strokes started after
// this many ms into the recording aren't drawn. -1 draws everything
static int64_t gReplayLimitMs = -1;

void DrawStrokes(ImDrawList* draw, ImVec2 min, const Camera& camera,
                 Vector2 canvasSize, const Canvas& canvas, bool darkPage) {
    // Bottom layer first. Highlighter goes first within a layer so it sits
    // under the ink
    for (const Layer& layer : canvas.layers()) {
        if (!layer.visible) {
            continue;
        }
        for (bool under : {true, false}) {
            for (const Stroke& stroke : layer.strokes) {
                if (gReplayLimitMs >= 0) {
                    auto time = canvas.Times().find(stroke.id);
                    if (time != canvas.Times().end() &&
                        time->second > gReplayLimitMs) {
                        continue;
                    }
                }
                if (GetToolStyle(stroke.tool).underInk == under) {
                    DrawStroke(draw, min, camera, canvasSize, stroke, darkPage);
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
        float radians =
            static_cast<float>(o.rotation * 3.14159265358979 / 180.0);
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
 * Dragging with middle mouse button pans view.
 */
static void HandleMousePan(EditorUi& ui, Vector2 canvas, bool overCanvas) {
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) && overCanvas) {
        ui.mousePanning = true;
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
        ui.mousePanning = false;
        return;
    }
    if (!ui.mousePanning || canvas.x <= 0 || canvas.y <= 0) {
        return;
    }
    ImVec2 delta = ImGui::GetIO().MouseDelta;
    if (delta.x == 0 && delta.y == 0) {
        return;
    }

    Vector2 half = canvas / 2;
    ui.camera.PanLocal(Vector2(delta.x / half.x, delta.y / half.y));
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
}

/*
 * Where a gesture reaches the editor. The delta is what the gesture changed
 * this frame, in canvas pixels, and is neutral when there is no gesture.
 * Pan, zoom and rotate move the camera about the fingers, so the part of
 * the note under them stays under them
 * the note under them stays under them
 */
static void OnViewDelta(EditorUi& ui, Canvas& note, const ViewDelta& delta,
                        Vector2 canvas) {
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

// How much one press of a zoom key zooms in, or out when divided by
constexpr double kZoomStep = 1.25;

/*
 * Zooms in (direction +1) or out (-1) by one step about the center of
 * the canvas, kept within kMaxZoom like the pinch. The zoom keys and the
 * zoom buttons use it
 */
static void ZoomStep(EditorUi& ui, Vector2 canvas, int direction) {
    if (canvas.x <= 0 || direction == 0) {
        return;
    }
    double zoom = canvas.x / ui.camera.GetSize().x;
    double step = direction > 0 ? kZoomStep : 1.0 / kZoomStep;
    double factor = std::clamp(step, 1.0 / (kMaxZoom * zoom), kMaxZoom / zoom);
    ui.camera.ZoomAbout(Vector2(0, 0), factor);
}

/*
 * How long after a finger leaves the touchpad its wheel turns are still
 * ignored
 */
constexpr double kPadWheelQuiet = 1.0;

/*
 * The mouse wheel zooms about the pointer, so the part of the note under
 * it stays under it. Only over the canvas, and not while the touchpad is
 * in use: its gestures already pan and zoom the view
 */
static void HandleWheelZoom(EditorUi& ui, const InputManager& input, ImVec2 min,
                            Vector2 canvas, bool overCanvas) {
    float x, y;
    double time = ImGui::GetTime();
    if (input.padFinger(x, y)) {
        ui.padTouchedAt = time;
    }
    float notches = ImGui::GetIO().MouseWheel;
    if (notches == 0.0f || !overCanvas || canvas.x <= 0 || canvas.y <= 0 ||
        (ui.padTouchedAt >= 0 && time - ui.padTouchedAt < kPadWheelQuiet)) {
        return;
    }
    ImVec2 mouse = ImGui::GetMousePos();
    Vector2 pivot =
        CanvasPixelToLocal(Vector2(mouse.x - min.x, mouse.y - min.y), canvas);
    double zoom = canvas.x / ui.camera.GetSize().x;
    double factor = ClampZoomFactor(WheelZoomFactor(notches), zoom, kMaxZoom);
    ui.camera.ZoomAbout(pivot, factor);
}

// The zoom keys from the Shortcuts tab
static void HandleZoomKeys(EditorUi& ui, Vector2 canvas) {
    if (abstrack::HotkeyPressed(ui.shortcuts, kShortcutZoomIn)) {
        ZoomStep(ui, canvas, +1);
    }
    if (abstrack::HotkeyPressed(ui.shortcuts, kShortcutZoomOut)) {
        ZoomStep(ui, canvas, -1);
    }
    if (abstrack::HotkeyPressed(ui.shortcuts, kShortcutPreviousView)) {
        GoToPreviousView(ui);
    }
}

/*
 * Zoom out, the zoom level and zoom in, on the toolbar.
 */
static void DrawZoomButtons(EditorUi& ui) {
    Vector2 canvas = ui.cameraCanvas;
    float size = ImGui::GetFrameHeight();
    std::string outTip =
        "Zoom out (" + ShortcutName(ui.shortcuts, kShortcutZoomOut) + ")";
    if (ui::IconButton("##zoom-out", ImGui::GetFont(), Icon::ZoomOut,
                       ImVec2(size, size), false, outTip.c_str())) {
        ZoomStep(ui, canvas, -1);
    }
    ImGui::SameLine(0, 2);

    double zoom = canvas.x > 0 ? canvas.x / ui.camera.GetSize().x : 1.0;
    // A percent near 100%, then a factor like x40 or -40 (see ZoomLabel)
    std::string label = ZoomLabel(zoom) + "###zoom-level";
    // Wide enough for the longest it gets, so the buttons after it don't
    // move as the level changes
    float width = 0;
    for (const char* widest : {"1000%",
                               "-999k", "-1e300"}) {
        width = std::max(width, ImGui::CalcTextSize(widest).x);
    }
    width += 2 * ImGui::GetStyle().FramePadding.x;
    if (ImGui::Button(label.c_str(), ImVec2(width, 0)) && zoom > 0) {
        ui.camera.ZoomAbout(Vector2(0, 0), 1.0 / zoom);
    }
    ImGui::SetItemTooltip("Zoom level. Click to go back to 100%%");
    ImGui::SameLine(0, 2);

    std::string inTip =
        "Zoom in (" + ShortcutName(ui.shortcuts, kShortcutZoomIn) + ")";
    if (ui::IconButton("##zoom-in", ImGui::GetFont(), Icon::ZoomIn,
                       ImVec2(size, size), false, inTip.c_str())) {
        ZoomStep(ui, canvas, +1);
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
        // The views to go back to were of the note that was open before
        ui.viewHistory.Clear();
    } else if (!(canvas == ui.cameraCanvas)) {
        double zoom = ui.camera.GetSize().x / ui.cameraCanvas.x;
        ui.camera.SetSize(canvas * zoom);
    }
    ui.cameraNoteId = noteId;
    ui.cameraCanvas = canvas;
}

static void
DrawSelectionOverlay(ImDrawList* draw,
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
                draw->AddCircleFilled(
                    pts[0], strokes[i].ink[0].width * k / 2 + 3, glow);
            } else {
                draw->AddPolyline(pts.data(), static_cast<int>(pts.size()),
                                  glow, ImDrawFlags_None,
                                  strokes[i].ink[0].width * k + 6);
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

static bool TextToolOn(const EditorUi& ui) {
    return ui.tool == Tool::Text && !ui.shapeTool && !ui.selectTool;
}

// Leaves the text box being typed in, as one undo step. An empty one is
// removed
void StopEditingText(EditorUi& ui) {
    TextEdit& edit = ui.textEdit;
    if (edit.index < 0) {
        return;
    }
    Canvas& canvas = ui.canvases[edit.noteId];
    std::vector<TextBox>& boxes = canvas.TextBoxes(edit.page);
    if (edit.index < static_cast<int>(boxes.size())) {
        TextBox after = boxes[edit.index];
        if (after.text.find_first_not_of(" \t\n") == std::string::npos) {
            boxes.erase(boxes.begin() + edit.index);
            after.text.clear();
        }
        canvas.RecordTextBox(edit.page, edit.before, after);
    }
    edit.index = -1;
}

// Before undo, redo or a jump changes the boxes, the one being typed in
// is finished and none stays picked
static void LeaveTextBoxes(EditorUi& ui) {
    StopEditingText(ui);
    ui.textEdit.selected = -1;
    ui.textEdit.pressed = -1;
}

static void StartEditingText(EditorUi& ui, const std::string& noteId, int page,
                             int index, const std::string& text) {
    StopEditingText(ui);
    TextEdit& edit = ui.textEdit;
    edit.noteId = noteId;
    edit.page = page;
    edit.index = index;
    edit.before = ui.canvases[noteId].TextBoxes(page)[index];
    edit.serial++;
    snprintf(edit.buffer, sizeof(edit.buffer), "%s", text.c_str());
    edit.focus = true;
    edit.caretToEnd = true;
}

// Space between a text box's text and its outline, over its font size
constexpr float kTextPad = 0.4f;

// Where a text box is on screen with its Markdown rendered. It's as wide
// as its text, up to its width, until it's resized. Text is scaled with
// the zoom but isn't turned with the view
struct TextFrame {
    ImVec2 text; // the text's top left
    ImVec2 size; // of the text
    float pad;   // around the text, to the outline

    ImVec2 Min() const { return ImVec2(text.x - pad, text.y - pad); }
    ImVec2 Max() const {
        return ImVec2(text.x + size.x + pad, text.y + size.y + pad);
    }
    // The middle of the left (-1) or right (1) side, where it's resized
    ImVec2 Handle(int side) const {
        return ImVec2(side < 0 ? Min().x : Max().x, text.y + size.y / 2);
    }
};

static TextFrame FrameOf(const Fonts& fonts, const TextBox& box, ImVec2 pos,
                         float k) {
    float size = box.size * k;
    ImVec2 text = DrawMarkdown(nullptr, fonts, ImVec2(0, 0), box.width * k,
                               size, box.text);
    float width = box.fixedWidth ? box.width * k : std::max(text.x, size);
    return {pos, ImVec2(width, text.y), size * kTextPad};
}

// The box being typed in shows its Markdown as written, the others
// show it rendered
static void DrawTextBoxes(ImDrawList* draw, const Fonts& fonts,
                          const std::function<ImVec2(float, float)>& project,
                          float k, const std::vector<TextBox>& boxes,
                          int editing, int selected, bool outlines) {
    for (int i = 0; i < static_cast<int>(boxes.size()); i++) {
        if (i == editing) {
            continue;
        }
        const TextBox& box = boxes[i];
        TextFrame frame = FrameOf(fonts, box, project(box.x, box.y), k);
        // Wrapped a pixel wider, so rounding can't wrap the widest line
        DrawMarkdown(draw, fonts, frame.text, frame.size.x + 1, box.size * k,
                     box.text);
        // Selected like an image is, in blue, with a handle on each side
        bool picked = i == selected;
        ImU32 blue = IM_COL32(80, 100, 230, 255);
        if (outlines || picked) {
            draw->AddRect(frame.Min(), frame.Max(),
                          picked ? blue : Palette::ChipBorder, 4, 0,
                          picked ? 2.0f : 1.0f);
        }
        if (picked) {
            for (int side : {-1, 1}) {
                ImVec2 p = frame.Handle(side);
                draw->AddRectFilled(ImVec2(p.x - 4, p.y - 4),
                                    ImVec2(p.x + 4, p.y + 4), blue);
            }
        }
    }
}

// Moves the caret after the text once, when the field opens on a box
static int CaretToEnd(ImGuiInputTextCallbackData* data) {
    bool& toEnd = *static_cast<bool*>(data->UserData);
    if (toEnd) {
        data->CursorPos = data->BufTextLen;
        data->SelectionStart = data->SelectionEnd = data->BufTextLen;
        toEnd = false;
    }
    return 0;
}

// A field over the box, in its own window so it takes clicks before the
// canvas. It sits on the text with the box's padding and is as wide as
// the longest line as typed, up to the box's width. Escape and Enter
// finish, Shift+Enter starts a new line. Escape is checked before the
// field, which would otherwise undo the typing on it
static void DrawTextEditor(EditorUi& ui, TextBox& box, ImVec2 pos, float k) {
    TextEdit& edit = ui.textEdit;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        StopEditingText(ui);
        return;
    }
    float size = box.size * k;
    if (!(size > 0)) {
        return; // the canvas has no width, see DrawMarkdown
    }
    float pad = size * kTextPad;
    ImGui::SetNextWindowPos(ImVec2(pos.x - pad, pos.y - pad));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(pad, pad));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, Palette::Rgb(0xEFE7FD, 120));
    ImGui::Begin("##text-edit", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PushFont(nullptr, size);
    if (edit.focus) {
        ImGui::SetKeyboardFocusHere();
        edit.focus = false;
    }
    // Two pixels past the longest line leave room for the caret
    ImFont* font = ImGui::GetFont();
    float wrap = box.width * k;
    float longest = font->CalcTextSizeA(size, FLT_MAX, 0, box.text.c_str()).x;
    float width = box.fixedWidth ? wrap : std::clamp(longest + 2, size, wrap);
    float height = std::max(
        font->CalcTextSizeA(size, FLT_MAX, width, box.text.c_str()).y, size);
    // An empty last line isn't measured, but the caret is on it
    if (!box.text.empty() && box.text.back() == '\n') {
        height += size;
    }
    // A new id for each edit, since ImGui keeps an active field's text
    // and would carry it into the next box
    ImGui::PushID(edit.serial);
    bool done = ImGui::InputTextMultiline(
        "##text", edit.buffer, sizeof(edit.buffer),
        ImVec2(width + pad * 2, height + pad * 2),
        ImGuiInputTextFlags_WordWrap | ImGuiInputTextFlags_EnterReturnsTrue |
            ImGuiInputTextFlags_CtrlEnterForNewLine |
            ImGuiInputTextFlags_CallbackAlways,
        CaretToEnd, &edit.caretToEnd);
    ImGui::PopID();
    box.text = edit.buffer;
    if (done) {
        StopEditingText(ui);
    }
    ImGui::PopFont();
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(4);
}

// The topmost text box under a point on screen, or -1
static int TextBoxAt(const Fonts& fonts, const std::vector<TextBox>& boxes,
                     ImVec2 mouse,
                     const std::function<ImVec2(float, float)>& project,
                     float k) {
    for (int i = static_cast<int>(boxes.size()) - 1; i >= 0; i--) {
        TextFrame frame =
            FrameOf(fonts, boxes[i], project(boxes[i].x, boxes[i].y), k);
        if (mouse.x >= frame.Min().x && mouse.x <= frame.Max().x &&
            mouse.y >= frame.Min().y && mouse.y <= frame.Max().y) {
            return i;
        }
    }
    return -1;
}

// The side of the selected text box whose handle is under the mouse,
// -1 or 1, or 0 if none is
static int TextHandleAt(const Fonts& fonts, const std::vector<TextBox>& boxes,
                        int selected, ImVec2 mouse,
                        const std::function<ImVec2(float, float)>& project,
                        float k) {
    if (selected < 0 || selected >= static_cast<int>(boxes.size())) {
        return 0;
    }
    const TextBox& box = boxes[selected];
    TextFrame frame = FrameOf(fonts, box, project(box.x, box.y), k);
    for (int side : {-1, 1}) {
        ImVec2 p = frame.Handle(side);
        if (std::abs(mouse.x - p.x) <= 6 && std::abs(mouse.y - p.y) <= 6) {
            return side;
        }
    }
    return 0;
}

// The topmost box under a point on screen or with a handle there, other
// than the one being typed in, or -1
static int TextBoxNear(const Fonts& fonts, const std::vector<TextBox>& boxes,
                       int editing, ImVec2 mouse,
                       const std::function<ImVec2(float, float)>& project,
                       float k) {
    for (int i = static_cast<int>(boxes.size()) - 1; i >= 0; i--) {
        if (i == editing) {
            continue;
        }
        TextFrame frame =
            FrameOf(fonts, boxes[i], project(boxes[i].x, boxes[i].y), k);
        bool inside = mouse.x >= frame.Min().x && mouse.x <= frame.Max().x &&
                      mouse.y >= frame.Min().y && mouse.y <= frame.Max().y;
        if (inside || TextHandleAt(fonts, boxes, i, mouse, project, k) != 0) {
            return i;
        }
    }
    return -1;
}

// With the text tool, a press on a box picks it, to edit on release or
// move if it's dragged. A click anywhere else finishes the box being
// typed in, or starts a new one there if none is
static void HandleTextClick(EditorUi& ui, const Fonts& fonts, Canvas& canvas,
                            const std::string& noteId, InputPoint at,
                            ImVec2 mouse,
                            const std::function<ImVec2(float, float)>& project,
                            float k) {
    constexpr float kWidth = 280.0f; // on screen, when it's made
    constexpr float kSize = 18.0f;
    int page = canvas.curPageIndex();
    std::vector<TextBox>& boxes = canvas.TextBoxes(page);
    // Finished first, since an empty box is removed and the others move
    bool wasEditing = ui.textEdit.index >= 0;
    StopEditingText(ui);
    ui.textEdit.pressed = TextBoxAt(fonts, boxes, mouse, project, k);
    ui.textEdit.dragged = false;
    if (ui.textEdit.pressed >= 0) {
        ui.textEdit.before = boxes[ui.textEdit.pressed];
    }
    if (ui.textEdit.pressed >= 0 || wasEditing) {
        return;
    }
    // The text's first line is centered on the click
    boxes.push_back({at.x, at.y - kSize / 2 / k, kWidth / k, kSize / k, ""});
    boxes.back().id = canvas.NewTextBoxId();
    StartEditingText(ui, noteId, page, static_cast<int>(boxes.size()) - 1, "");
}

// ---------------------------------------------------------------------------
// Find in the open note: snap the camera to the handwriting that matches
// ---------------------------------------------------------------------------

// Centers the camera on a match and zooms so it's easy to read
static void SnapTo(EditorUi& ui, Canvas& canvas, const Match& m) {
    if (m.page != canvas.curPageIndex())
        canvas.goToPage(m.page);
    Vector2 px = ui.cameraCanvas; // the canvas size in pixels
    if (px.x <= 0 || px.y <= 0)
        return;
    double aspect = px.x / px.y;
    double boxW = m.x1 - m.x0, boxH = m.y1 - m.y0;
    double visibleW = std::max(boxW * 4.0, boxH * 4.0 * aspect);
    visibleW =
        std::clamp(visibleW, px.x / 4.0, px.x * 4.0); // at most 4x in or out
    ui.camera.SetRotation(0.0);
    ui.camera.SetSize(Vector2(visibleW, visibleW / aspect));
    ui.camera.SetPosition(Vector2((m.x0 + m.x1) / 2.0, (m.y0 + m.y1) / 2.0));
}

static void RunSearch(EditorUi& ui, Canvas& canvas, bool snap) {
    FindState& f = gFind;
    f.matches = FindMatches(f.pages, f.query);
    f.current = f.matches.empty() ? -1 : 0;
    if (snap && f.current >= 0)
        SnapTo(ui, canvas, f.matches[0]);
}

static void StepMatch(EditorUi& ui, Canvas& canvas, int direction) {
    FindState& f = gFind;
    if (f.matches.empty())
        return;
    int n = static_cast<int>(f.matches.size());
    f.current = ((f.current + direction) % n + n) % n;
    SnapTo(ui, canvas, f.matches[f.current]);
}

// A yellow box over every match on this page, stronger on the current one
static void
DrawFindHighlights(ImDrawList* draw,
                   const std::function<ImVec2(float, float)>& project,
                   int page) {
    const FindState& f = gFind;
    if (!f.open)
        return;
    for (int i = 0; i < static_cast<int>(f.matches.size()); i++) {
        const Match& m = f.matches[i];
        if (m.page != page)
            continue;
        bool current = i == f.current;
        const float pad = 6.0f; // world units
        ImVec2 p[4] = {
            project(m.x0 - pad, m.y0 - pad), project(m.x1 + pad, m.y0 - pad),
            project(m.x1 + pad, m.y1 + pad), project(m.x0 - pad, m.y1 + pad)};
        draw->AddConvexPolyFilled(p, 4,
                                  current ? IM_COL32(255, 214, 0, 110)
                                          : IM_COL32(255, 214, 0, 55));
        draw->AddPolyline(p, 4,
                          current ? IM_COL32(230, 150, 0, 255)
                                  : IM_COL32(230, 170, 0, 140),
                          ImDrawFlags_Closed, current ? 2.5f : 1.0f);
    }
}

static void DrawFindWindow(EditorUi& ui, Canvas& canvas,
                           const std::string& noteId) {
    FindState& f = gFind;
    if (!f.open)
        return;

    // Reads the stored text again when the note changes or anything was indexed
    if (f.loadedNote != noteId ||
        f.loadedGeneration != textindex::Generation()) {
        f.loadedNote = noteId;
        f.loadedGeneration = textindex::Generation();
        f.pages = LoadNoteIndex(textindex::DirFor(noteId));
        RunSearch(ui, canvas, false);
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(
        ImVec2(vp->WorkPos.x + vp->WorkSize.x - 380, vp->WorkPos.y + 110),
        ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(360, 0), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Find in note", &f.open)) {
        ImGui::End();
        return;
    }

    if (f.focusBox) {
        ImGui::SetKeyboardFocusHere();
        f.focusBox = false;
    }
    ImGui::SetNextItemWidth(-1);
    bool edited = ImGui::InputTextWithHint("##find", "Word or phrase", f.query,
                                           sizeof(f.query));
    // Enter takes the focus off a one line box, so it's seen as the box being
    // left
    bool enter = ImGui::IsItemDeactivated() &&
                 (ImGui::IsKeyPressed(ImGuiKey_Enter) ||
                  ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
    if (edited)
        RunSearch(ui, canvas, true);
    if (enter) {
        StepMatch(ui, canvas, +1);
        f.focusBox = true;
    }

    ImGui::Text("Indexed pages: %d", static_cast<int>(f.pages.size()));
    ImGui::SameLine();
    if (ImGui::SmallButton("Index this page")) {
        f.message = textindex::IndexPage(canvas, canvas.curPageIndex(), noteId);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Index all pages")) {
        f.message.clear();
        for (int i = 0; i < canvas.pageCount() && f.message.empty(); i++)
            f.message = textindex::IndexPage(canvas, i, noteId);
        if (f.message.empty())
            textindex::ForgetPagesFrom(noteId, canvas.pageCount());
    }
    if (!f.message.empty())
        ImGui::TextWrapped("%s", f.message.c_str());
    ImGui::Separator();

    if (f.matches.empty()) {
        if (f.pages.empty())
            ImGui::TextDisabled(
                "Nothing indexed yet. Press \"Index this page\".");
        else if (!f.query[0])
            ImGui::TextDisabled("Type a word to find it.");
        else
            ImGui::TextDisabled("No match.");
        ImGui::End();
        return;
    }

    const Match& m = f.matches[f.current];
    ImGui::Text("Match %d of %d, page %d", f.current + 1,
                static_cast<int>(f.matches.size()), m.page + 1);
    ImGui::SameLine();
    if (ImGui::SmallButton("<"))
        StepMatch(ui, canvas, -1);
    ImGui::SameLine();
    if (ImGui::SmallButton(">"))
        StepMatch(ui, canvas, +1);

    // What the model's first choices spell here, since a match may not be its
    // first choice
    ImGui::Text("Read as \"%s\"   confidence %d%%", m.read.c_str(),
                static_cast<int>(std::lround(m.confidence * 100)));

    // For each letter, what the model thought it might be. The typed letter is
    // highlighted
    float rows = std::min(8.0f, static_cast<float>(m.chars.size()));
    ImVec4 accent = ImGui::ColorConvertU32ToFloat4(Palette::Accent);
    if (ImGui::BeginChild(
            "##confidence",
            ImVec2(0, rows * ImGui::GetTextLineHeightWithSpacing() + 8),
            ImGuiChildFlags_None)) {
        for (const MatchChar& mc : m.chars) {
            ImGui::Text("%c", mc.wanted);
            for (int g = 0; g < 3; g++) {
                if (mc.guess[g].empty())
                    continue;
                ImGui::SameLine(40.0f + g * 90.0f);
                bool wanted =
                    mc.guess[g].size() == 1 &&
                    std::tolower(static_cast<unsigned char>(mc.guess[g][0])) ==
                        mc.wanted;
                ImGui::TextColored(
                    wanted ? accent
                           : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),
                    "%s %d%%", mc.guess[g].c_str(),
                    static_cast<int>(std::lround(mc.conf[g] * 100)));
            }
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

// ---------------------------------------------------------------------------
// The canvas
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Recording audio while writing, and listening back
// ---------------------------------------------------------------------------

// Everything about the note's recording. One note at a time: it's reset
// when another note opens
struct SyncState {
    audio::Recorder recorder;
    audio::Player player;
    std::string noteId;
    bool recording = false;
    bool open = false; // the Recording window
    bool triedLoad = false;
    bool pickMode = false; // the next tap on writing seeks to it
    bool replay = true;    // hide writing done after the playback position
    bool confirmReplace = false;
    bool confirmDelete = false;
    bool forceReveal = false; // move the view even if the writing is the same
    bool hasHighlight = false;
    uint64_t lastId = 0; // the writing the view last moved to
    Canvas::Written highlight;
    std::string error;
    std::string notice;
};
static SyncState gSync;

static std::string FormatMs(int64_t ms) {
    int64_t seconds = std::max<int64_t>(0, ms) / 1000;
    char text[32];
    snprintf(text, sizeof(text), "%d:%02d", static_cast<int>(seconds / 60),
             static_cast<int>(seconds % 60));
    return text;
}

// Listening, or about to tap writing: nothing new can be written, and
// the canvas is treated like a view only note
static bool SyncLocked() {
    return gSync.open && !gSync.recording && gSync.player.Loaded() &&
           (gSync.player.Playing() || gSync.pickMode);
}

static void SyncLoadPlayer() {
    gSync.triedLoad = true;
    if (gSync.player.Loaded() || !recording::Exists(gSync.noteId)) {
        return;
    }
    gSync.error = gSync.player.Load(recording::Wav(gSync.noteId));
}

static void SyncStopRecording(EditorUi& ui) {
    if (!gSync.recording) {
        return;
    }
    gSync.recorder.Stop();
    gSync.recording = false;
    recording::Finish(gSync.noteId);
    auto canvas = ui.canvases.find(gSync.noteId);
    if (canvas != ui.canvases.end()) {
        canvas->second.SetTimeSource(nullptr);
        if (!recording::SaveTimes(gSync.noteId, canvas->second.Times())) {
            gSync.error = "Couldn't save when each piece of writing was done";
        }
    }
    gSync.open = true;
    gSync.lastId = 0;
    gSync.notice.clear();
    SyncLoadPlayer();
}

static void SyncStartRecording(Canvas& canvas) {
    gSync.error.clear();
    gSync.notice.clear();
    gSync.confirmReplace = false;
    gSync.pickMode = false;
    gSync.player.Pause();
    gSync.player.Unload();
    if (!recording::MakeFolder(gSync.noteId)) {
        gSync.error = "Couldn't make a folder for the recording";
        gSync.open = true;
        return;
    }
    std::string error = gSync.recorder.Start(recording::NewWav(gSync.noteId));
    if (!error.empty()) {
        gSync.error = error;
        gSync.open = true;
        return;
    }
    // Writing from here on is timed from the start of the recording
    canvas.ClearTimes();
    canvas.SetTimeSource([] { return gSync.recorder.ElapsedMs(); });
    gSync.recording = true;
    gSync.open = false;
}

static void SyncSwitchNote(EditorUi& ui, Canvas& canvas,
                           const std::string& noteId) {
    SyncStopRecording(ui);
    gSync.player.Pause();
    gSync.player.Unload();
    gSync.noteId = noteId;
    gSync.open = false;
    gSync.pickMode = false;
    gSync.triedLoad = false;
    gSync.confirmReplace = false;
    gSync.confirmDelete = false;
    gSync.hasHighlight = false;
    gSync.lastId = 0;
    gSync.error.clear();
    gSync.notice.clear();
    if (canvas.Times().empty()) {
        canvas.SetTimes(recording::LoadTimes(noteId));
    }
}

// Leaving the note: a recording in progress is finished and kept
static void SyncLeave(EditorUi& ui) {
    SyncStopRecording(ui);
    gSync.player.Pause();
    gSync.pickMode = false;
}

static void SyncSeek(int64_t ms) {
    gSync.player.SeekMs(ms);
    gSync.forceReveal = true;
}

// Shows the writing: its page, and if it's out of view the view moves to
// it. The zoom is kept, so scrubbing doesn't jump in and out
static void RevealWriting(EditorUi& ui, Canvas& canvas,
                          const Canvas::Written& written) {
    if (written.page != canvas.curPageIndex()) {
        canvas.goToPage(written.page);
    }
    if (ui.cameraCanvas.x <= 0 || ui.cameraCanvas.y <= 0) {
        return;
    }
    Vector2 a = ui.camera.LocalToWorldSpace(Vector2(-1, -1));
    Vector2 b = ui.camera.LocalToWorldSpace(Vector2(1, 1));
    double x0 = std::min(a.x, b.x), x1 = std::max(a.x, b.x);
    double y0 = std::min(a.y, b.y), y1 = std::max(a.y, b.y);
    double mx = (x1 - x0) * 0.08, my = (y1 - y0) * 0.08;
    const Rect& box = written.box;
    if (box.x0 >= x0 + mx && box.x1 <= x1 - mx && box.y0 >= y0 + my &&
        box.y1 <= y1 - my) {
        return;
    }
    ui.camera.SetPosition(
        Vector2((box.x0 + box.x1) / 2.0, (box.y0 + box.y1) / 2.0));
}

// Every frame, before the canvas: follows the recording to the writing
// that was happening, and sets how much of the writing is shown
static void SyncUpdateView(EditorUi& ui, Canvas& canvas) {
    gReplayLimitMs = -1;
    gSync.hasHighlight = false;
    if (!gSync.open) {
        gSync.pickMode = false;
        gSync.player.Pause(); // a closed window shouldn't keep playing
    }
    if (gSync.pickMode && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        gSync.pickMode = false;
    }
    if (!gSync.open || gSync.recording || !gSync.player.Loaded()) {
        return;
    }
    int64_t position = gSync.player.PositionMs();
    Canvas::Written written;
    if (canvas.WrittenAt(position, written)) {
        gSync.highlight = written;
        gSync.hasHighlight = true;
        if (written.id != gSync.lastId || gSync.forceReveal) {
            RevealWriting(ui, canvas, written);
            gSync.lastId = written.id;
        }
    }
    gSync.forceReveal = false;
    if (gSync.replay) {
        gReplayLimitMs = position;
    }
}

// Presses on the canvas while it's locked. A tap in pick mode seeks to
// the writing under it. Returns true when the event is used up
static bool SyncSwallow(EditorUi& ui, Canvas& canvas, const BrushEvent& event,
                        InputPoint point, Vector2 canvasSize,
                        const std::function<Vector2(float, float)>& toWorld) {
    if (!SyncLocked()) {
        return false;
    }
    if (event.phase == BrushPhase::Up) {
        // A stroke that was already started still gets its end
        if (canvas.IsDrawing() || canvas.IsShaping()) {
            return false;
        }
        canvas.endSelect();
        return true;
    }
    if (gSync.pickMode && event.phase == BrushPhase::Down) {
        float pxToWorld =
            static_cast<float>(ui.camera.GetSize().x / canvasSize.x);
        Vector2 world = toWorld(point.x, point.y);
        InputPoint at;
        at.x = static_cast<float>(world.x);
        at.y = static_cast<float>(world.y);
        Canvas::Written hit;
        if (canvas.WrittenUnder(at, 12.0f * pxToWorld, hit)) {
            SyncSeek(hit.startMs);
            gSync.pickMode = false;
            gSync.error.clear();
            gSync.notice = "Jumped to " + FormatMs(hit.startMs);
        } else {
            gSync.notice =
                "That wasn't written during the recording. Tap something "
                "that was";
        }
    }
    return true;
}

// A blue box over the writing that was being done at the playback position
static void
DrawSyncHighlight(ImDrawList* draw,
                  const std::function<ImVec2(float, float)>& project,
                  int page) {
    if (!gSync.hasHighlight || gSync.highlight.page != page) {
        return;
    }
    const Rect& b = gSync.highlight.box;
    const float pad = 6.0f; // world units
    ImVec2 p[4] = {
        project(b.x0 - pad, b.y0 - pad), project(b.x1 + pad, b.y0 - pad),
        project(b.x1 + pad, b.y1 + pad), project(b.x0 - pad, b.y1 + pad)};
    float pulse =
        0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 4.0f);
    draw->AddConvexPolyFilled(p, 4,
                              IM_COL32(60, 130, 255, 35 + int(25 * pulse)));
    draw->AddPolyline(p, 4, IM_COL32(40, 100, 230, 230), ImDrawFlags_Closed,
                      2.5f);
}

// The tint and the note across the canvas while it's locked
static void DrawSyncOverlay(ImDrawList* draw, ImVec2 min, ImVec2 max) {
    if (!SyncLocked()) {
        return;
    }
    bool pick = gSync.pickMode;
    draw->AddRectFilled(min, max, IM_COL32(30, 40, 70, pick ? 16 : 26));
    const char* text = pick ? "Tap a piece of writing to jump the recording to "
                              "it  (Esc to cancel)"
                            : "Listening - writing is paused. Pause the "
                              "recording to write again.";
    ImVec2 size = ImGui::CalcTextSize(text);
    ImVec2 at((min.x + max.x) / 2 - size.x / 2, min.y + 14);
    draw->AddRectFilled(ImVec2(at.x - 12, at.y - 6),
                        ImVec2(at.x + size.x + 12, at.y + size.y + 6),
                        IM_COL32(25, 35, 70, 215), 8.0f);
    draw->AddText(at, IM_COL32_WHITE, text);
}

static void ToggleRecording(EditorUi& ui, Canvas& canvas) {
    if (gSync.recording) {
        SyncStopRecording(ui);
    } else if (recording::Exists(gSync.noteId)) {
        gSync.confirmReplace = true;
    } else {
        SyncStartRecording(canvas);
    }
}

// Starts or stops recording. Red, with a pulsing dot and the time, while
// it's recording, so it's clear it's on
static void DrawRecordButton(EditorUi& ui, Canvas& canvas) {
    bool on = gSync.recording;
    if (on) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.78f, 0.14f, 0.14f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                              ImVec4(0.88f, 0.22f, 0.22f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,
                              ImVec4(0.66f, 0.10f, 0.10f, 1));
    }
    std::string label =
        on ? "      Stop  " + FormatMs(gSync.recorder.ElapsedMs()) + "###record"
           : "Record###record";
    bool clicked = ImGui::Button(label.c_str());
    if (on) {
        ImGui::PopStyleColor(3);
        ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        float pulse =
            0.55f +
            0.45f * std::sin(static_cast<float>(ImGui::GetTime()) * 5.0f);
        ImGui::GetWindowDrawList()->AddCircleFilled(
            ImVec2(a.x + 16, (a.y + b.y) / 2), 5.0f,
            IM_COL32(255, 255, 255, static_cast<int>(255 * pulse)));
    }
    ImGui::SetItemTooltip(
        on ? "Stop recording. Writing you do while recording "
             "is tied to the audio"
           : "Record audio while you write, to play back with "
             "the writing");
    if (clicked) {
        ToggleRecording(ui, canvas);
    }
}

// The Recording window: play, pause, skip, a slider to scrub, and
// a button to tap writing and jump to it
static void DrawRecordingWindow(EditorUi&, Canvas& canvas) {
    if (gSync.confirmReplace) {
        ImGui::OpenPopup("Replace recording?");
        gSync.confirmReplace = false;
    }
    if (ImGui::BeginPopupModal("Replace recording?", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(
            "This note already has a recording. Recording again "
            "replaces it.");
        if (ImGui::Button("Replace")) {
            SyncStartRecording(canvas);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (!gSync.open || gSync.recording) {
        return;
    }
    if (!gSync.triedLoad) {
        SyncLoadPlayer();
    }

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(
        ImVec2(viewport->WorkPos.x + viewport->WorkSize.x / 2,
               viewport->WorkPos.y + viewport->WorkSize.y - 16),
        ImGuiCond_FirstUseEver, ImVec2(0.5f, 1.0f));
    if (!ImGui::Begin("Recording", &gSync.open,
                      ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }

    if (!gSync.player.Loaded()) {
        ImGui::TextUnformatted("No recording yet. Press Record at the top, "
                               "then write while you talk.");
        if (!gSync.error.empty()) {
            ImGui::TextColored(ImVec4(0.85f, 0.2f, 0.2f, 1), "%s",
                               gSync.error.c_str());
        }
        ImGui::End();
        return;
    }

    audio::Player& player = gSync.player;
    int64_t position = player.PositionMs();
    int64_t length = player.LengthMs();

    if (ImGui::Button("<< 10s"))
        SyncSeek(position - 10000);
    ImGui::SameLine();
    if (ImGui::Button("< 5s"))
        SyncSeek(position - 5000);
    ImGui::SameLine();
    if (ImGui::Button(player.Playing() ? "Pause" : "Play", ImVec2(64, 0))) {
        if (player.Playing()) {
            player.Pause();
        } else {
            gSync.pickMode = false;
            gSync.forceReveal = true;
            player.Play();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("5s >"))
        SyncSeek(position + 5000);
    ImGui::SameLine();
    if (ImGui::Button("10s >>"))
        SyncSeek(position + 10000);

    // Dragging seeks as it goes, and the view follows the writing
    float seconds = static_cast<float>(position) / 1000.0f;
    ImGui::SetNextItemWidth(360);
    if (ImGui::SliderFloat("##scrub", &seconds, 0.0f,
                           std::max(0.1f, static_cast<float>(length) / 1000.0f),
                           "")) {
        SyncSeek(static_cast<int64_t>(seconds * 1000.0f));
    }
    ImGui::SameLine();
    ImGui::Text("%s / %s", FormatMs(position).c_str(),
                FormatMs(length).c_str());

    if (ImGui::Checkbox("Show writing as it was done", &gSync.replay)) {
        gSync.forceReveal = true;
    }
    ImGui::SetItemTooltip("Hides what was written after the playback position, "
                          "so the page builds up as you listen");

    if (ImGui::Button(gSync.pickMode ? "Tap writing to jump...  (cancel)"
                                     : "Tap writing to jump")) {
        gSync.pickMode = !gSync.pickMode;
        gSync.notice.clear();
        if (gSync.pickMode) {
            player.Pause();
        }
    }
    ImGui::SetItemTooltip("Press this, then tap a piece of writing. The "
                          "recording moves to when it was written");
    ImGui::SameLine();
    if (ImGui::Button(gSync.confirmDelete ? "Click again to delete"
                                          : "Delete recording")) {
        if (gSync.confirmDelete) {
            player.Pause();
            player.Unload();
            recording::Remove(gSync.noteId);
            canvas.ClearTimes();
            gSync.confirmDelete = false;
            gSync.hasHighlight = false;
            gSync.notice = "Recording deleted";
        } else {
            gSync.confirmDelete = true;
        }
    } else if (gSync.confirmDelete && ImGui::IsMouseClicked(0) &&
               !ImGui::IsItemHovered()) {
        gSync.confirmDelete = false;
    }

    if (!gSync.notice.empty()) {
        ImGui::TextDisabled("%s", gSync.notice.c_str());
    }
    if (!gSync.error.empty()) {
        ImGui::TextColored(ImVec4(0.85f, 0.2f, 0.2f, 1), "%s",
                           gSync.error.c_str());
    }
    ImGui::End();
}

static void DrawCanvas(EditorUi& ui, const Fonts& fonts, Canvas& canvas,
                       const std::string& noteId, InputManager& input,
                       int64_t now, bool viewOnly, PageBackground background) {
    // The input only reports brush events when it isn't in read mode, and
    // tapping writing to jump needs those events, so it goes by the real
    // viewOnly. SyncSwallow stops the events from drawing
    const bool inputReadOnly = viewOnly;
    viewOnly = viewOnly || SyncLocked();
    ImVec2 min = ImGui::GetCursorScreenPos();
    ImVec2 size = ImGui::GetContentRegionAvail();
    ImVec2 max(min.x + size.x, min.y + size.y);
    ImGui::InvisibleButton("canvas", size);
    bool overCanvas = ImGui::IsItemHovered() || ImGui::IsItemActive();
    ui.canvasRect = {min.x, min.y, size.x, size.y};

    double time = ImGui::GetTime();

    Vector2 dSize(size.x, size.y);
    FitCamera(ui, noteId, dSize);
    HandleMousePan(ui, dSize, overCanvas);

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
    bool readMode = ui.readMode || inputReadOnly;
    bool keyDraws =
        !readMode && !ui.trackpad && ImGui::IsItemHovered() && fingerOnPad &&
        !ImGui::GetIO().WantTextInput &&
        (ui.drawKey == DrawKeyMode::Toggle
             ? ui.drawKeyOn
             : ui.drawKey == DrawKeyMode::Hold &&
                   abstrack::HotkeyHeld(ui.shortcuts, kShortcutDraw));
    if (!ui.inputToOverlay) {
        input.update({size.x, size.y, ui.trackpad, keyDraws, ui.trackpadArea,
                      ui.trackpadRotation, readMode},
                     !ImGui::IsItemHovered());
    }

    static int n = 0;
    if (++n % 30 == 0) {
        const ViewDelta& d = input.viewDelta();
        printf("abs=%d pad=%d dx=%.2f scale=%.3f rot=%.3f\n", (int)ui.trackpad,
               (int)input.trackpad().found, d.dx, d.scale, d.rotation);
    }

    static const std::vector<BrushEvent> kNoEvents;
    // In relative mode a pan or pinch over the bars or the side strip
    // scrolls them, not the note. Absolute mode maps the pad to the
    // canvas, so it pans wherever the pointer is
    if (!ui.inputToOverlay && (ui.trackpad || overCanvas)) {
        OnViewDelta(ui, canvas, input.viewDelta(), dSize);
    }
    HandleZoomKeys(ui, dSize);
    if (abstrack::HotkeyPressed(ui.shortcuts, kShortcutZoomToSelection)) {
        ZoomToSelection(ui, canvas);
    }
    HandleWheelZoom(ui, input, min, dSize, overCanvas);
    CommentUi& comments = ui.comments;
    bool exporting = ui.exporter.IsCapturing();
    for (const BrushEvent& event :
         ui.inputToOverlay ? kNoEvents : input.events()) {
        InputPoint point = ToCanvas(event, min);
        if (event.source == BrushSource::Touchpad) {
            ui.lastTouch = point;
        }
        if (!exporting &&
            SyncSwallow(ui, canvas, event, point, dSize, toWorld)) {
            continue;
        }

        if (!exporting) {
            ImVec2 onScreen(min.x + point.x, min.y + point.y);
            if (event.phase == BrushPhase::Down) {
                comments.pressing = false;
                comments.swallowing = false;
                // A press on a pin opens that comment, whatever the tool,
                // and shouldn't also draw under it
                uint64_t hit = comments.showMarkers
                                   ? CommentAtPoint(canvas, ui.camera,
                                                    ui.canvasRect, onScreen)
                                   : 0;
                if (hit != 0) {
                    comments.selected = hit;
                    comments.draft.active = false;
                    comments.swallowing = true;
                } else if (comments.tool) {
                    comments.pressing = true;
                    comments.pressPoint = ImVec2(point.x, point.y);
                    comments.lastPoint = comments.pressPoint;
                }
            } else if (event.phase == BrushPhase::Drawing) {
                comments.lastPoint = ImVec2(point.x, point.y);
            }
            if (comments.swallowing) {
                if (event.phase == BrushPhase::Up) {
                    comments.swallowing = false;
                }
                continue;
            }
            if (comments.tool) {
                // A click, not a drag, leaves a comment where it began
                if (event.phase == BrushPhase::Up && comments.pressing) {
                    comments.pressing = false;
                    float dx = comments.lastPoint.x - comments.pressPoint.x;
                    float dy = comments.lastPoint.y - comments.pressPoint.y;
                    if (dx * dx + dy * dy <= 36.0f) {
                        Vector2 spot = toWorld(comments.pressPoint.x,
                                               comments.pressPoint.y);
                        BeginComment(comments, canvas,
                                     static_cast<float>(spot.x),
                                     static_cast<float>(spot.y));
                    }
                }
                // Comments are placed, not drawn
                continue;
            }
        }

        // The select tool moves images and placing waits for a click
        // instead of drawing, but the end of a stroke still gets through
        // so none is left open
        if ((!ui.selectTool && !ui.placingShape && !TextToolOn(ui)) ||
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
    if (ui.placingShape && !viewOnly) {
        // Placed on release so the same click doesn't start a stroke
        if (ImGui::IsItemDeactivated() &&
            ImGui::IsMouseHoveringRect(min, max)) {
            canvas.AddShape(placed);
            ui.placingShape = false;
        } else if (ImGui::IsKeyPressed(ImGuiKey_Escape) ||
                   ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            ui.placingShape = false;
        }
    }

    // The box being typed in is let go when the tool, page or note
    // changes, and the one picked with Select too
    float zoom = dSize.x / static_cast<float>(ui.camera.GetSize().x);
    TextEdit& edit = ui.textEdit;
    bool samePage = edit.noteId == noteId && edit.page == canvas.curPageIndex();
    if (edit.index >= 0 && (!TextToolOn(ui) || !samePage)) {
        StopEditingText(ui);
    }
    if ((!ui.selectTool && !TextToolOn(ui)) || !samePage) {
        edit.selected = -1;
    }
    // A resize lasts while the canvas is held, and is recorded on release
    if (!ImGui::IsItemActive() && !ImGui::IsItemDeactivated()) {
        edit.resizing = 0;
    }

    // The pointer's move this frame in the note, which isn't the
    // pointer's if the view is zoomed or turned
    auto dragInNote = [&]() {
        ImVec2 delta = ImGui::GetIO().MouseDelta;
        Vector2 before =
            toWorld(mouse.x - min.x - delta.x, mouse.y - min.y - delta.y);
        return Vector2(mouseWorld.x - before.x, mouseWorld.y - before.y);
    };

    // The dragged side follows the pointer and the other one stays. From
    // then on the box keeps its width instead of fitting its text
    auto resizeBox = [&](TextBox& box, int side) {
        TextFrame frame = FrameOf(fonts, box, toScreen(box.x, box.y), zoom);
        float dx = ImGui::GetIO().MouseDelta.x * side;
        float width = std::max(frame.size.x + dx, box.size * zoom * 2);
        if (side < 0) {
            float right = frame.text.x + frame.size.x;
            Vector2 left = toWorld(right - width - min.x, frame.text.y - min.y);
            box.x = static_cast<float>(left.x);
            box.y = static_cast<float>(left.y);
        }
        box.width = width / zoom;
        box.fixedWidth = true;
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    };

    if (ui.selectTool && !viewOnly) {
        // Click picks the text box or image under the pointer, drag moves
        // it. Text boxes are drawn on top, so they're hit first
        float x = static_cast<float>(mouseWorld.x);
        float y = static_cast<float>(mouseWorld.y);
        std::vector<TextBox>& boxes = canvas.TextBoxes(canvas.curPageIndex());
        int handle =
            TextHandleAt(fonts, boxes, edit.selected, mouse, toScreen, zoom);
        if (ImGui::IsItemActivated()) {
            // A handle of the selected box resizes it
            edit.resizing = handle;
            if (handle == 0) {
                edit.noteId = noteId;
                edit.page = canvas.curPageIndex();
                edit.selected = TextBoxAt(fonts, boxes, mouse, toScreen, zoom);
                if (edit.selected >= 0) {
                    ui.importer.ClearSelection(noteId);
                } else {
                    ui.importer.Select(noteId, canvas.curPageIndex(), x, y);
                }
            }
        } else if (ImGui::IsItemActive() && edit.resizing != 0) {
            // The side follows the pointer and the other one stays. From
            // then on the box keeps its width instead of fitting its text
            TextBox& box = boxes[edit.selected];
            TextFrame frame = FrameOf(fonts, box, toScreen(box.x, box.y), zoom);
            float dx = ImGui::GetIO().MouseDelta.x * edit.resizing;
            float width = std::max(frame.size.x + dx, box.size * zoom * 2);
            if (edit.resizing < 0) {
                float right = frame.text.x + frame.size.x;
                Vector2 left =
                    toWorld(right - width - min.x, frame.text.y - min.y);
                box.x = static_cast<float>(left.x);
                box.y = static_cast<float>(left.y);
            }
            box.width = width / zoom;
            box.fixedWidth = true;
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            // A handle of the selected box resizes it
            edit.resizing = handle;
            if (handle == 0) {
                edit.noteId = noteId;
                edit.page = canvas.curPageIndex();
                edit.selected = TextBoxAt(fonts, boxes, mouse, toScreen, zoom);
                if (edit.selected >= 0) {
                    ui.importer.ClearSelection(noteId);
                } else {
                    ui.importer.Select(noteId, canvas.curPageIndex(), x, y);
                }
            }
            if (edit.selected >= 0) {
                edit.before = boxes[edit.selected];
            }
        } else if (ImGui::IsItemActive() && edit.resizing != 0) {
            resizeBox(boxes[edit.selected], edit.resizing);
        } else if (ImGui::IsItemActive()) {
            Vector2 drag = dragInNote();
            if (edit.selected >= 0) {
                boxes[edit.selected].x += static_cast<float>(drag.x);
                boxes[edit.selected].y += static_cast<float>(drag.y);
            } else {
                ui.importer.MoveSelected(noteId, canvas.curPageIndex(), drag.x,
                                         drag.y);
            }
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        } else if (ImGui::IsItemDeactivated() && edit.selected >= 0) {
            // A move or resize is one step, a click alone records nothing
            canvas.RecordTextBox(edit.page, edit.before, boxes[edit.selected]);
        } else if (ImGui::IsItemHovered() && handle != 0) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        } else if (ImGui::IsItemHovered() &&
                   (TextBoxAt(fonts, boxes, mouse, toScreen, zoom) >= 0 ||
                    ui.importer.HitTest(noteId, canvas.curPageIndex(), x, y) >=
                        0)) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
    }
    if (TextToolOn(ui) && !viewOnly) {
        std::vector<TextBox>& boxes = canvas.TextBoxes(canvas.curPageIndex());
        int handle =
            TextHandleAt(fonts, boxes, edit.selected, mouse, toScreen, zoom);
        if (ImGui::IsItemActivated() && handle != 0) {
            // Finishing an empty box removes it, which moves the ones after
            int typing = edit.index;
            size_t count = boxes.size();
            StopEditingText(ui);
            if (boxes.size() < count && typing < edit.selected) {
                edit.selected--;
            }
            edit.resizing = handle;
            edit.before = boxes[edit.selected];
        } else if (ImGui::IsItemActivated()) {
            InputPoint at = {static_cast<float>(mouseWorld.x),
                             static_cast<float>(mouseWorld.y)};
            HandleTextClick(ui, fonts, canvas, noteId, at, mouse, toScreen,
                            zoom);
        }
        if (edit.resizing != 0 && ImGui::IsItemActive()) {
            resizeBox(boxes[edit.selected], edit.resizing);
        } else if (edit.resizing != 0) {
            canvas.RecordTextBox(edit.page, edit.before, boxes[edit.selected]);
        }
        if (edit.pressed >= 0 && ImGui::IsItemActive() &&
            ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            Vector2 drag = dragInNote();
            boxes[edit.pressed].x += static_cast<float>(drag.x);
            boxes[edit.pressed].y += static_cast<float>(drag.y);
            edit.dragged = true;
        } else if (edit.pressed >= 0 && ImGui::IsItemDeactivated()) {
            if (edit.dragged) {
                canvas.RecordTextBox(canvas.curPageIndex(), edit.before,
                                     boxes[edit.pressed]);
            } else {
                StartEditingText(ui, noteId, canvas.curPageIndex(),
                                 edit.pressed, boxes[edit.pressed].text);
            }
            edit.pressed = -1;
        }
        if (edit.dragged && edit.pressed >= 0) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        } else if (ImGui::IsItemHovered() && handle != 0) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        } else if (ImGui::IsItemHovered() && edit.resizing == 0) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
        }
        // The box under the pointer shows its handles, and dragging one
        // resizes it like Select does
        if (!ImGui::IsItemActive()) {
            edit.selected = ImGui::IsItemHovered()
                                ? TextBoxNear(fonts, boxes, edit.index, mouse,
                                              toScreen, zoom)
                                : -1;
            if (edit.selected >= 0) {
                edit.noteId = noteId;
                edit.page = canvas.curPageIndex();
            }
        }
    }

    // Overlays are left out of a PNG capture. Select works on images and
    // text boxes, so it shows the normal cursor rather than a tool's
    bool capturing = ui.exporter.IsCapturing();
    bool overPin = !capturing && overCanvas && comments.showMarkers &&
                   CommentAtPoint(canvas, ui.camera, ui.canvasRect, mouse) != 0;

    // The tool's cursor goes where the next ink would: the last touch in
    // absolute mode, otherwise the mouse while it's over the canvas
    std::optional<ImVec2> at;
    if (!ui.mousePanning && !ui.selectTool && !ui.placingShape &&
        !comments.tool && !overPin && !TextToolOn(ui) && !capturing &&
        !viewOnly) {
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
    draw->AddRectFilled(min, max, PaperColor());
    // The view can be turned, so the background covers all four corners
    Rect seen = {FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX};
    for (ImVec2 corner :
         {ImVec2(0, 0), ImVec2(size.x, 0), ImVec2(0, size.y), size}) {
        Vector2 p = toWorld(corner.x, corner.y);
        seen = {std::min(seen.x0, float(p.x)), std::min(seen.y0, float(p.y)),
                std::max(seen.x1, float(p.x)), std::max(seen.y1, float(p.y))};
    }
    DrawPageBackground(draw, background, seen,
                       float(dSize.x / ui.camera.GetSize().x), toScreen);
    // A PDF's later pages are only drawn once their page is shown
    ui.importer.RenderPage(noteId, canvas.curPageIndex());
    DrawImages(draw, toScreen, ui.importer.Images(noteId),
               canvas.curPageIndex(),
               ui.importer.SelectedIndex(noteId, canvas.curPageIndex()),
               ui.selectTool && !capturing && !viewOnly);

    if (ui.showCue && !capturing) {
        draw->AddRectFilled(
            min, max, IM_COL32(kCueColor.r, kCueColor.g, kCueColor.b, 16));
    }
    DrawStrokes(draw, min, ui.camera, dSize, canvas, DarkPages());
    DrawTextBoxes(draw, fonts, toScreen, zoom,
                  canvas.TextBoxes(canvas.curPageIndex()), edit.index,
                  capturing ? -1 : edit.selected,
                  TextToolOn(ui) && !capturing && !viewOnly);
    if (!capturing) {
        DrawStrokes(draw, min, ui.camera, dSize, ui.cueCanvas, DarkPages());
        // Comments are notes about the note, so they're not exported
        DrawCommentMarkers(draw, ui.camera, ui.canvasRect, canvas, comments,
                           now);
    }

    // Yellow boxes over the handwriting that Find matched
    if (!capturing) {
        DrawFindHighlights(draw, toScreen, canvas.curPageIndex());
        DrawSyncHighlight(draw, toScreen, canvas.curPageIndex());
    }

    if (!capturing && !ui.shapeTool && ui.tool == Tool::Lasso) {
        float k = dSize.x / static_cast<float>(ui.camera.GetSize().x);
        DrawSelectionOverlay(draw, toScreen, ui.showCue ? ui.cueCanvas : canvas,
                             k);
    }

    if (ui.placingShape && overCanvas && !capturing && !viewOnly) {
        // Faded so it reads as a preview
        placed.borderColor =
            WithOpacity(placed.borderColor, GetOpacity(placed.borderColor) / 2);
        placed.fillColor =
            WithOpacity(placed.fillColor, GetOpacity(placed.fillColor) / 2);
        DrawStroke(draw, min, ui.camera, dSize, MakeShapeStroke(placed),
                   DarkPages());
    } else if (!ui.shapeTool && ui.tool == Tool::Eraser && at) {
        ImU32 ring = ui.showCue
                         ? IM_COL32(kCueColor.r, kCueColor.g, kCueColor.b, 255)
                         : IM_COL32(120, 120, 120, 255);
        draw->AddCircle(*at, ui.width * 2, ring);
    }
    if (!capturing) {
        DrawSyncOverlay(draw, min, max);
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
    if (overPin || (gSync.pickMode && overCanvas)) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    if (at) {
        DrawToolCursor(ui, *at, min, max);
    }
    if (edit.index >= 0 && !capturing) {
        TextBox& box = canvas.TextBoxes(edit.page)[edit.index];
        DrawTextEditor(ui, box, toScreen(box.x, box.y), zoom);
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
static void DrawPenIcon(ImDrawList* draw, ImVec2 min, float size, ImU32 color) {
    auto at = [&](float x, float y) {
        return ImVec2(min.x + x * size, min.y + y * size);
    };
    draw->AddQuadFilled(at(0.68f, 0.18f), at(0.82f, 0.32f), at(0.42f, 0.72f),
                        at(0.28f, 0.58f), color);
    draw->AddTriangleFilled(at(0.28f, 0.58f), at(0.42f, 0.72f), at(0.2f, 0.8f),
                            color);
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
    draw->AddTriangleFilled(at(0.84f, 0.56f), at(0.9f, 0.72f), at(0.78f, 0.72f),
                            color);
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
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(
                                                       ImGuiCol_ButtonActive));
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
    if (ImGui::Button(ui.placingShape ? "Cancel###place"
                                      : "Place shape###place")) {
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

    if (ui::IconButton("##history", ImGui::GetFont(), Icon::History, size,
                       ui.showHistory,
                       "Undo history: every change, with "
                       "branches, click one to go back")) {
        ui.showHistory = !ui.showHistory;
    }
    ImGui::SameLine();
    bool undo = ui::IconButton(
        "##undo", ImGui::GetFont(), Icon::Undo, size, false, kUndoTip,
        canvas.CanUndo() ? Palette::Text : Palette::TextFaint);
    undo |= keys && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z);
    ImGui::SameLine();
    bool redo = ui::IconButton(
        "##redo", ImGui::GetFont(), Icon::Redo, size, false, kRedoTip,
        canvas.CanRedo() ? Palette::Text : Palette::TextFaint);
    redo |= keys && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift |
                                             ImGuiKey_Z);
    ImGui::SameLine();
    ImGui::Spacing();
    ImGui::SameLine();

    if (idle && (undo || redo)) {
        LeaveTextBoxes(ui);
    }
    if (idle && undo) {
        // A conversion is taken back first, then the normal undo
        if (!UndoConversion(canvas))
            canvas.Undo();
    } else if (idle && redo) {
        canvas.Redo();
    }
}

// Click the title to rename the note. Enter or clicking away keeps the
// new name, Escape drops it
// The note's name, bigger than the buttons beside it
constexpr float kTitleSize = 18.0f;

// Bold and centered in a box the buttons' height. A bigger font in a text
// item would sit below their labels. True when clicked
static bool TitleText(const Fonts& fonts, const char* title) {
    // Read before the bigger font is pushed, which would make it taller
    float height = ImGui::GetFrameHeight();
    ImGui::PushFont(fonts.cardTitle, kTitleSize);
    ImVec2 text = ImGui::CalcTextSize(title);
    bool clicked =
        ImGui::InvisibleButton("##title-text", ImVec2(text.x, height));
    ImVec2 at = ImGui::GetItemRectMin();
    at.y += (height - text.y) / 2;
    ImGui::GetWindowDrawList()->AddText(
        at, ImGui::GetColorU32(ImGuiCol_Text), title);
    ImGui::PopFont();
    return clicked;
}

static void DrawTitle(App& app, const NoteSummary& note) {
    EditorUi& ui = app.editorUi;
    if (app.library.IsOnServer(note.id) || ui.collaboration ||
        ui.collaborationBusy()) {
        TitleText(app.fonts, note.title.c_str());
        if (app.library.IsOnServer(note.id))
            ImGui::SetItemTooltip("Shared by %s", note.owner.name.c_str());
        return;
    }
    if (!ui.renaming) {
        if (TitleText(app.fonts, note.title.c_str())) {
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
    bool enter = ImGui::InputText("##title", ui.titleEdit, sizeof(ui.titleEdit),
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
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error), "%s",
                           ui.renameError.c_str());
    }
}

// Each tag removes itself when clicked. New ones are typed in a popup
static void DrawNoteTags(Library& library, const NoteSummary& note) {
    std::string removed;
    for (const std::string& tag : note.tags) {
        ImGui::SameLine();
        ImGui::PushID(tag.c_str());
        std::string label = tag + "  " + Icon::Close;
        ImGui::PushStyleColor(ImGuiCol_Text, Palette::Accent);
        if (ImGui::Button(label.c_str())) {
            removed = tag;
        }
        ImGui::PopStyleColor();
        ImGui::SetItemTooltip("Remove this tag");
        ImGui::PopID();
    }

    if (!removed.empty()) {
        library.RemoveTag(note.id, removed);
    }
}

static void MutedText(const char* text) {
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextMuted), "%s",
                       text);
}

static bool SavePressed(const char* label, const char* tip) {
    bool save = ImGui::Button(label);
    ImGui::SetItemTooltip("%s", tip);
    return save || (!ImGui::GetIO().WantTextInput &&
                    ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S));
}

// How the last cloud save of this note went. True if it showed something
static bool DrawCloudStatus(App& app, const NoteSummary& note,
                            const Canvas& canvas) {
    EditorUi& ui = app.editorUi;
    if (ui.cloudNoteId != note.id) {
        return false;
    }
    // A change after the upload means the cloud copy is behind again
    if (ui.cloudSaved && !canvas.IsSaved()) {
        ui.cloudSaved = false;
    }
    if (ui.cloudSaving.valid()) {
        MutedText(ui.cloudAutosaving ? "Autosaving to the cloud..."
                                     : "Saving to the cloud...");
    } else if (!ui.cloudError.empty()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error),
                           ui.cloudAutosaving ? "Cloud autosave failed"
                                              : "Not saved to the cloud");
        if (ui.cloudAutosaving) {
            ImGui::SetItemTooltip("%s\nAutosave tries again in %d seconds, "
                                  "or after your next change",
                                  ui.cloudError.c_str(),
                                  static_cast<int>(AutosaveTimer::kRetryDelay));
        } else {
            ImGui::SetItemTooltip("%s", ui.cloudError.c_str());
        }
    } else if (ui.cloudSaved) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextMuted),
                           ui.cloudAutosaving ? "%s  Autosaved to the cloud"
                                              : "%s  In the cloud",
                           Icon::Cloud);
        if (ui.cloudAutosaving) {
            ImGui::SetItemTooltip("Sent to your account when you stopped "
                                  "editing");
        }
    } else {
        return false;
    }
    return true;
}

// A shared note has no copy on disk. An editor's Save sends it back to
// the owner's account
static void DrawSharedSaveButton(App& app, const NoteSummary& note,
                                 const Canvas& canvas) {
    ImGui::AlignTextToFramePadding();
    if (note.viewOnly) {
        MutedText("View only");
        ImGui::SetItemTooltip("The owner shared this note for viewing");
        return;
    }
    if (!DrawCloudStatus(app, note, canvas)) {
        if (canvas.IsSaved()) {
            MutedText("No changes");
        } else {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Warning),
                               "Unsaved changes");
            if (app.settings.autosaveCloud) {
                ImGui::SetItemTooltip("They're saved to the owner's note "
                                      "when you stop editing for %d s, or "
                                      "press Save",
                                      app.settings.autosaveDelay);
            } else {
                ImGui::SetItemTooltip("They're saved to the owner's note "
                                      "when you press Save");
            }
        }
    }
    ImGui::SameLine();
    std::string label = std::string(Icon::CloudUpload) + "  Save";
    ImGui::BeginDisabled(app.editorUi.cloudSaving.valid());
    bool save = SavePressed(label.c_str(), "Save your changes to the "
                                           "owner's note");
    ImGui::EndDisabled();
    if (save && !app.editorUi.cloudSaving.valid()) {
        StopEditingText(app.editorUi);
        app.SaveOpenNoteToCloud();
    }
}

// The status says whether the note matches what's on disk. Undoing back
// to the saved change counts as saved
static void DrawSaveButton(App& app, const NoteSummary& note,
                           const Canvas& canvas) {
    const EditorUi& ui = app.editorUi;
    if (app.library.IsOnServer(note.id)) {
        DrawSharedSaveButton(app, note, canvas);
        return;
    }
    std::string status = "Unsaved changes";
    ImU32 color = Palette::Warning;
    std::string tip;
    if (!ui.saveError.empty()) {
        status = "Not saved";
        color = Palette::Error;
        tip = ui.saveError;
    } else if (canvas.IsSaved()) {
        status = std::string(Icon::Check) +
                 (ui.autosaved ? "  Autosaved" : "  Saved");
        color = Palette::TextMuted;
        if (ui.autosaved) {
            tip = "Saved on this device when you stopped editing";
        }
    } else if (app.settings.autosaveLocal ||
               (app.settings.autosaveCloud && app.server.Ready())) {
        tip = "Autosaves when you stop editing for " +
              std::to_string(app.settings.autosaveDelay) + " s";
    }
    // Right-aligned in the width of the longest status, so the buttons
    // don't move when the first stroke turns Saved into Unsaved changes
    float slot = std::max(
        {ImGui::CalcTextSize("Unsaved changes").x,
         ImGui::CalcTextSize("Not saved").x,
         ImGui::CalcTextSize((std::string(Icon::Check) + "  Autosaved").c_str())
             .x});
    ImGui::AlignTextToFramePadding();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + slot -
                         ImGui::CalcTextSize(status.c_str()).x);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(color), "%s",
                       status.c_str());
    if (!tip.empty()) {
        ImGui::SetItemTooltip("%s", tip.c_str());
    }

    ImGui::SameLine();
    std::string label = std::string(Icon::Save) + "  Save";
    if (SavePressed(label.c_str(), kSaveTip)) {
        // The box being typed in is only in the tree once it's finished
        StopEditingText(app.editorUi);
        if (app.SaveOpenNote()) {
            app.editorUi.autosaved = false;
        }
    }

    // Signed in, the note can also go to the account, which sharing needs
    if (!app.server.Ready()) {
        return;
    }
    ImGui::SameLine();
    std::string cloud = std::string(Icon::CloudUpload) + "  Save to cloud";
    ImGui::BeginDisabled(ui.cloudSaving.valid());
    bool upload = ImGui::Button(cloud.c_str());
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Saves it to disk and to your account, so you "
                          "can share it and people you share it with see "
                          "this version");
    // After the button, so the button doesn't move
    ImGui::SameLine();
    DrawCloudStatus(app, note, canvas);
    if (upload) {
        StopEditingText(app.editorUi);
        app.SaveOpenNoteToCloud();
    }
}

// The paper behind the note's pages, and saving it as a template
static void DrawPageMenu(App& app, const NoteSummary& note, Canvas& canvas) {
    std::string label = std::string("Template  ") + Icon::ChevronDown;
    if (ImGui::Button(label.c_str())) {
        ImGui::OpenPopup("##page-menu");
    }
    ImGui::SetItemTooltip("Blank, lined, grid or dotted pages, or save the "
                          "note as a template");
    const TemplatesUi& templates = app.templatesUi;
    if (ImGui::GetTime() < templates.savedUntil) {
        ImGui::SameLine();
        MutedText(("Saved as template \"" + templates.saved + "\"").c_str());
    }
    bool save = false;
    if (ImGui::BeginPopup("##page-menu")) {
        for (PageBackground background :
             {PageBackground::Blank, PageBackground::Lined,
              PageBackground::Grid, PageBackground::Dotted}) {
            if (ImGui::MenuItem(BackgroundName(background), nullptr,
                                note.background == background)) {
                app.library.SetBackground(note.id, background);
            }
        }
        ImGui::Separator();
        save = ImGui::MenuItem("Save as Template...");
        ImGui::EndPopup();
    }
    // Opened out here, since a popup opened in the menu would close with it
    if (save) {
        // Text being typed goes in too
        StopEditingText(app.editorUi);
        OpenSaveTemplate(app, note.title);
    }
    DrawSaveTemplate(app, note, canvas.GetTree());
}

// ---------------------------------------------------------------------------
// Pages and layers
// ---------------------------------------------------------------------------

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

// Where a preview puts the world: the page's frame fitted into a box
struct PreviewFit {
    Rect frame;
    float scale;
    ImVec2 offset;

    ImVec2 At(float x, float y) const {
        return ImVec2(offset.x + (x - frame.x0) * scale,
                      offset.y + (y - frame.y0) * scale);
    }
};

static PreviewFit FitPreview(const Page& page, Vector2 canvasSize, ImVec2 min,
                             ImVec2 max) {
    Rect frame = PageFrame(page, canvasSize);
    float frameW = std::max(frame.x1 - frame.x0, 1.0f);
    float frameH = std::max(frame.y1 - frame.y0, 1.0f);
    float scale = std::min((max.x - min.x) / frameW, (max.y - min.y) / frameH);
    // Centered, so a frame of another shape leaves even margins
    ImVec2 offset(min.x + ((max.x - min.x) - frameW * scale) / 2,
                  min.y + ((max.y - min.y) - frameH * scale) / 2);
    return {frame, scale, offset};
}

// A page's visible strokes as thin lines. Grain, taper and highlighter
// blending don't show at this size
static void DrawPreviewStrokes(ImDrawList* draw, const PreviewFit& fit,
                               const Page& page) {
    float scale = fit.scale;
    auto at = [&](const InkPoint& p) { return fit.At(p.x, p.y); };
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
            ImU32 color = ToImColor(ShownInk(stroke.color, DarkPages()),
                                    stroke.ink[0].alpha);
            if (stroke.ink.size() == 1) {
                draw->AddCircleFilled(at(stroke.ink[0]), width / 2, color);
                continue;
            }
            points.clear();
            for (const InkPoint& p : stroke.ink) {
                points.push_back(at(p));
            }
            draw->AddPolyline(
                points.data(), static_cast<int>(points.size()), color,
                stroke.shape ? ImDrawFlags_Closed : ImDrawFlags_None, width);
        }
    }
}

// Text is too small to read here, so each box is a bar about as long as
// its text
static void DrawPreviewText(ImDrawList* draw, const PreviewFit& fit,
                            const Page& page) {
    for (const TextBox& box : page.textBoxes) {
        float length = std::min(box.width, box.size * 0.5f * box.text.size());
        draw->AddRectFilled(fit.At(box.x, box.y + box.size * 0.25f),
                            fit.At(box.x + length, box.y + box.size * 0.85f),
                            IM_COL32(100, 116, 139, 160), 2);
    }
}

void DrawPagePreview(ImDrawList* draw, ImVec2 min, ImVec2 max, const Page& page,
                     Vector2 canvasSize, PageBackground background) {
    draw->PushClipRect(min, max, true);
    PreviewFit fit = FitPreview(page, canvasSize, min, max);
    DrawPageBackground(draw, background, fit.frame, fit.scale,
                       [&](float x, float y) { return fit.At(x, y); });
    DrawPreviewStrokes(draw, fit, page);
    DrawPreviewText(draw, fit, page);
    draw->PopClipRect();
}

// One preview per page in a row that scrolls sideways, then a box that
// adds a page. Clicking a preview goes to that page
static void DrawPageStrip(EditorUi& ui, Canvas& canvas,
                          PageBackground background) {
    constexpr float kThumbHeight = 48.0f;
    float aspect =
        ui.cameraCanvas.y > 0
            ? static_cast<float>(ui.cameraCanvas.x / ui.cameraCanvas.y)
            : 4.0f / 3.0f;
    ImVec2 thumb(std::clamp(kThumbHeight * aspect, 32.0f, 96.0f), kThumbHeight);
    float labelHeight = ImGui::GetTextLineHeightWithSpacing();
    float stripHeight =
        thumb.y + labelHeight + 8 + ImGui::GetStyle().ScrollbarSize;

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

        // Pages are white paper in every theme, like the canvas
        draw->AddRectFilled(min, max, add ? Palette::PreviewBg : PaperColor(),
                            3.0f);
        if (add) {
            ImVec2 center((min.x + max.x) / 2, (min.y + max.y) / 2);
            draw->AddLine(ImVec2(center.x - 8, center.y),
                          ImVec2(center.x + 8, center.y), Palette::TextMuted,
                          2.0f);
            draw->AddLine(ImVec2(center.x, center.y - 8),
                          ImVec2(center.x, center.y + 8), Palette::TextMuted,
                          2.0f);
        } else {
            DrawPagePreview(draw, min, max, canvas.page(i), ui.cameraCanvas,
                            background);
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

static void CloseQuickView(EditorUi& ui) {
    ui.quickView = false;
    ImGui::CloseCurrentPopup();
}

static void GoToPageFromQuickView(EditorUi& ui, Canvas& canvas, int page) {
    canvas.goToPage(page);
    ui.pageToastUntil = ImGui::GetTime() + 1.2;
    CloseQuickView(ui);
}

// Every page of the note in order, with its images, ink and text boxes.
// Clicking one, or typing its number, goes there and closes quick view
static void DrawQuickView(EditorUi& ui, const Fonts& fonts, Canvas& canvas,
                          const std::string& noteId,
                          PageBackground background) {
    if (ui.quickView && !ImGui::IsPopupOpen("Quick view")) {
        ui.jumpTo[0] = '\0';
        ui.jumpError.clear();
        ImGui::OpenPopup("Quick view");
    }
    const ImGuiViewport* view = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(view->GetCenter(), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(view->Size.x * 0.85f, view->Size.y * 0.85f),
                             ImGuiCond_Always);
    if (!ImGui::BeginPopupModal("Quick view", &ui.quickView,
                                ImGuiWindowFlags_NoResize |
                                    ImGuiWindowFlags_NoMove |
                                    ImGuiWindowFlags_NoSavedSettings)) {
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        CloseQuickView(ui);
        ImGui::EndPopup();
        return;
    }
    bool appearing = ImGui::IsWindowAppearing();

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Go to page");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(60);
    if (appearing) {
        ImGui::SetKeyboardFocusHere();
    }
    bool go = ImGui::InputText("##jump", ui.jumpTo, sizeof(ui.jumpTo),
                               ImGuiInputTextFlags_CharsDecimal |
                                   ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    go |= ImGui::Button("Go");
    if (go) {
        int page = ParsePageNumber(ui.jumpTo, canvas.pageCount(), ui.jumpError);
        if (page >= 0) {
            GoToPageFromQuickView(ui, canvas, page);
            ImGui::EndPopup();
            return;
        }
    }
    ImGui::SameLine();
    if (!ui.jumpError.empty()) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error), "%s",
                           ui.jumpError.c_str());
    } else {
        ImGui::TextDisabled("%d pages, on page %d", canvas.pageCount(),
                            canvas.curPageIndex() + 1);
    }
    ImGui::SameLine();
    if (ImGui::Button(ui.readMode ? "Read mode: on" : "Read mode: off")) {
        ui.readMode = !ui.readMode;
    }
    ImGui::SetItemTooltip("Nothing draws. Click and drag with one finger to "
                          "pan the view");

    constexpr float kThumbWidth = 240.0f;
    constexpr float kGap = 16.0f;
    float aspect =
        ui.cameraCanvas.x > 0
            ? static_cast<float>(ui.cameraCanvas.y / ui.cameraCanvas.x)
            : 3.0f / 4.0f;
    ImVec2 thumb(kThumbWidth, kThumbWidth * aspect);

    ImGui::BeginChild("##quickPages");
    float avail = ImGui::GetContentRegionAvail().x;
    int columns =
        std::max(1, static_cast<int>((avail + kGap) / (thumb.x + kGap)));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    std::vector<PlacedImage>& images = ui.importer.Images(noteId);
    int clicked = -1;
    for (int i = 0; i < canvas.pageCount(); i++) {
        if (i % columns != 0) {
            ImGui::SameLine(0, kGap);
        }
        bool current = i == canvas.curPageIndex();
        ImGui::PushID(i);
        ImGui::BeginGroup();
        ImVec2 min = ImGui::GetCursorScreenPos();
        ImVec2 max(min.x + thumb.x, min.y + thumb.y);
        if (ImGui::InvisibleButton("##page", thumb)) {
            clicked = i;
        }
        bool hovered = ImGui::IsItemHovered();
        draw->AddRectFilled(min, max, PaperColor(), 4.0f);
        // Only pages scrolled into view are drawn, so a long PDF isn't
        // rendered all at once
        if (ImGui::IsItemVisible()) {
            ui.importer.RenderPage(noteId, i);
            const Page& page = canvas.page(i);
            PreviewFit fit = FitPreview(page, ui.cameraCanvas, min, max);
            auto project = [&](float x, float y) { return fit.At(x, y); };
            draw->PushClipRect(min, max, true);
            DrawPageBackground(draw, background, fit.frame, fit.scale, project);
            DrawImages(draw, project, images, i, -1, false);
            DrawPreviewStrokes(draw, fit, page);
            DrawTextBoxes(draw, fonts, project, fit.scale, page.textBoxes, -1,
                          -1, false);
            draw->PopClipRect();
        }
        draw->AddRect(min, max,
                      current   ? Palette::Accent
                      : hovered ? Palette::TextFaint
                                : Palette::CardBorder,
                      4.0f, 0, current ? 2.0f : 1.0f);
        if (current) {
            ImGui::Text("Page %d", i + 1);
        } else {
            ImGui::TextDisabled("Page %d", i + 1);
        }
        ImGui::EndGroup();
        if (appearing && current) {
            ImGui::SetScrollHereY(0.5f);
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    if (clicked >= 0) {
        GoToPageFromQuickView(ui, canvas, clicked);
    }
    ImGui::EndPopup();
}

// A view only note can still be paged through and its layers hidden
static void DrawPagesWindow(EditorUi& ui, Canvas& canvas,
                            const std::string& noteId, bool viewOnly,
                            PageBackground background) {
    if (!ui.showLayers) {
        return;
    }
    ImGui::SetNextWindowSize(ImVec2(320, 0), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Pages and layers", &ui.showLayers)) {
        ImGui::End();
        return;
    }

    ImGui::Text("Page %d of %d", canvas.curPageIndex() + 1, canvas.pageCount());
    DrawPageStrip(ui, canvas, background);
    if (ImGui::Button("Prev")) {
        canvas.prevPage();
    }
    ImGui::SameLine();
    if (ImGui::Button("Next")) {
        canvas.nextPage();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(canvas.pageCount() <= 1 || viewOnly);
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

    const std::vector<Layer>& layers = canvas.layers();
    for (int i = static_cast<int>(layers.size()) - 1; i >= 0; i--) {
        ImGui::PushID(i);
        bool visible = layers[i].visible;
        ImGui::BeginDisabled(viewOnly);
        if (ImGui::Checkbox("##visible", &visible))
            canvas.setLayerVisible(i, visible);
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Selectable(layers[i].name.c_str(),
                              i == canvas.activeLayer())) {
            canvas.setActiveLayer(i);
        }
        ImGui::PopID();
    }

    int active = canvas.activeLayer();
    ImGui::BeginDisabled(viewOnly);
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
    ImGui::EndDisabled();
    ImGui::TextDisabled("Lasso: tap sets the paste spot");

    ImGui::End();
}

// ---------------------------------------------------------------------------
// Search across notes and related notes
// ---------------------------------------------------------------------------

static bool gTextWindowOpen = false;

static void DrawTextWindow(App& app, Canvas& canvas, const NoteSummary& note) {
    if (!gTextWindowOpen)
        return;
    ImGui::SetNextWindowSize(ImVec2(340, 0), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Search and related notes", &gTextWindowOpen)) {
        ImGui::End();
        return;
    }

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
        if (message.empty())
            textindex::ForgetPagesFrom(note.id, canvas.pageCount());
    }
    if (!message.empty())
        ImGui::TextWrapped("%s", message.c_str());

    ImGui::Separator();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##notesearch",
                             "Search the handwriting in all notes", query,
                             sizeof(query));
    if (query[0]) {
        static std::string lastQuery;
        static int lastGeneration = -1;
        static std::vector<textindex::Hit> hits;
        if (lastQuery != query || lastGeneration != textindex::Generation()) {
            hits = textindex::Search(query);
            lastQuery = query;
            lastGeneration = textindex::Generation();
        }
        if (hits.empty())
            ImGui::TextDisabled("No note has that text.");
        for (int i = 0; i < static_cast<int>(hits.size()); i++) {
            const NoteSummary* n = app.library.FindNote(hits[i].noteId);
            if (!n)
                continue;
            ImGui::PushID(i);
            std::string label =
                n->title + "  (page " + std::to_string(hits[i].page + 1) + ")";
            if (ImGui::Selectable(label.c_str())) {
                openId = hits[i].noteId;
                openPage = hits[i].page;
            }
            ImGui::TextDisabled(
                "read as \"%s\"   %d%%   %d match%s", hits[i].read.c_str(),
                static_cast<int>(hits[i].confidence * 100 + 0.5f),
                hits[i].count, hits[i].count == 1 ? "" : "es");
            ImGui::PopID();
        }
    }

    ImGui::Separator();
    ImGui::TextUnformatted("Related notes");
    static std::string relatedFor;
    static int relatedGeneration = -1;
    static size_t relatedTags = 0;
    static std::vector<textindex::Related> related;
    if (relatedFor != note.id || relatedGeneration != textindex::Generation() ||
        relatedTags != note.tags.size()) {
        related = textindex::RelatedTo(note.id, [&](const std::string& id) {
            std::set<std::string> out;
            if (const NoteSummary* n = app.library.FindNote(id))
                textindex::TagWords(n->tags, out);
            return out;
        });
        relatedFor = note.id;
        relatedGeneration = textindex::Generation();
        relatedTags = note.tags.size();
    }
    if (related.empty())
        ImGui::TextDisabled(
            "None yet. Index this note and another one that shares a tag.");
    for (int i = 0; i < static_cast<int>(related.size()); i++) {
        const NoteSummary* n = app.library.FindNote(related[i].noteId);
        if (!n)
            continue;
        ImGui::PushID(1000 + i);
        if (ImGui::Selectable(n->title.c_str())) {
            openId = related[i].noteId;
            openPage = 0;
        }
        std::string shared;
        for (const std::string& w : related[i].shared)
            shared += (shared.empty() ? "" : ", ") + w;
        ImGui::TextDisabled("shares: %s", shared.c_str());
        ImGui::PopID();
    }
    ImGui::End();

    if (!openId.empty()) {
        app.OpenNote(openId);
        Canvas& other = app.editorUi.canvases[openId];
        if (openPage < other.pageCount())
            other.goToPage(openPage);
    }
}

// ---------------------------------------------------------------------------
// The editor screen
// ---------------------------------------------------------------------------

// The button and the box that names a new tag
static void DrawAddTag(Library& library, EditorUi& ui,
                       const NoteSummary& note) {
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
        if (ImGui::InputTextWithHint("##tag", "Tag name, then Enter", ui.newTag,
                                     sizeof(ui.newTag),
                                     ImGuiInputTextFlags_EnterReturnsTrue) &&
            library.AddTag(note.id, ui.newTag)) {
            ui.newTag[0] = '\0';
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

// A button that drops down a menu. True while it's open, and then the
// caller ends the popup
static bool BeginDropdown(const char* name) {
    std::string label = std::string(name) + "  " + Icon::ChevronDown;
    if (ImGui::Button(label.c_str())) {
        ImGui::OpenPopup(name);
    }
    ImVec2 below(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + 4);
    ImGui::SetNextWindowPos(below, ImGuiCond_Appearing);
    return ImGui::BeginPopup(name);
}

// The editor's features by category, so the bars and the canvas stay clear.
// A viewer only gets what doesn't change the note
static void DrawEditorMenus(App& app, Canvas& canvas, const NoteSummary& note,
                            bool viewOnly) {
    EditorUi& ui = app.editorUi;
    bool& open = app.settings.editorMenus;
    float arrow = ImGui::GetFrameHeight();
    if (ui::IconButton("##editor-menus", ImGui::GetFont(),
                       open ? Icon::ChevronLeft : Icon::ChevronRight,
                       ImVec2(arrow, arrow), false,
                       open ? "Hide the menus" : "Show the menus")) {
        open = !open;
    }
    // Recording stays on the bar while it runs, so it's clear it's on
    if (gSync.recording) {
        ImGui::SameLine();
        DrawRecordButton(ui, canvas);
    }
    if (!open) {
        return;
    }
    // Notes from the server and shared sessions can't be tagged
    if (!app.library.IsOnServer(note.id) && !ui.collaboration &&
        !ui.collaborationBusy()) {
        ImGui::SameLine();
        DrawAddTag(app.library, ui, note);
    }
    ImGui::SameLine();
    if (BeginDropdown("View")) {
        ImGui::MenuItem("Pages and layers", nullptr, &ui.showLayers);
        if (!viewOnly) {
            if (ImGui::MenuItem("Quick view")) {
                ui.quickView = true;
            }
            std::string zoomKey =
                ShortcutName(ui.shortcuts, kShortcutZoomToSelection);
            if (ImGui::MenuItem("Zoom to selection", zoomKey.c_str(), false,
                                canvas.hasSelection())) {
                ZoomToSelection(ui, canvas);
            }
            std::string backKey =
                ShortcutName(ui.shortcuts, kShortcutPreviousView);
            if (ImGui::MenuItem("Previous view", backKey.c_str(), false,
                                ui.viewHistory.CanGoBack())) {
                GoToPreviousView(ui);
            }
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (BeginDropdown("Comments")) {
        // Click the note to leave a comment there
        if (!viewOnly &&
            ImGui::MenuItem("Add comment", nullptr, ui.comments.tool)) {
            ui.comments.tool = !ui.comments.tool;
            ui.shapeTool = false;
            ui.selectTool = false;
            ui.placingShape = false;
        }
        std::string list =
            "View comments (" +
            std::to_string(canvas.Comments().Open().size()) + ")";
        ImGui::MenuItem(list.c_str(), nullptr, &ui.comments.showPanel);
        ImGui::EndPopup();
    }
    if (viewOnly) {
        return;
    }
    ImGui::SameLine();
    if (BeginDropdown("Audio")) {
        if (ImGui::MenuItem(gSync.recording ? "Stop recording" : "Record")) {
            ToggleRecording(ui, canvas);
        }
        if (ImGui::MenuItem("Listen", nullptr, gSync.open, !gSync.recording)) {
            gSync.open = !gSync.open;
            gSync.triedLoad = false;
            gSync.error.clear();
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (BeginDropdown("Tools")) {
        if (ImGui::MenuItem("Find in note", "Ctrl+F", gFind.open)) {
            gFind.open = !gFind.open;
            gFind.focusBox = gFind.open;
        }
        ImGui::MenuItem("Search and related notes", nullptr, &gTextWindowOpen);
        ImGui::MenuItem("Convert to LaTeX", nullptr, &gLatexOpen);
        ImGui::MenuItem("Read aloud", nullptr, &gReadOpen);
        ImGui::MenuItem("Handwriting test", nullptr, &gTestOpen);
        ImGui::Separator();
        ImGui::MenuItem("Plugin commands", nullptr, &ui.showPluginCommands);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    DrawPageMenu(app, note, canvas);
}

void DrawEditorScreen(App& app) {
    EditorUi& ui = app.editorUi;
    const NoteSummary* note = app.library.FindNote(app.openNoteId);
    // The bars scroll sideways when the window is too narrow for them.
    // Their width is set up front, so a group that grew this frame and
    // is placed with last frame's width can't flash a scrollbar, which
    // would push the canvas down for a frame
    ui.barsRight = std::max(ImGui::GetContentRegionAvail().x, ui.barsNeed);
    ui.barsNeed = 0;
    ImGui::SetNextWindowContentSize(ImVec2(ui.barsRight, 0));
    ImGui::BeginChild("##editor-bars", ImVec2(0, 0),
                      ImGuiChildFlags_AutoResizeY,
                      ImGuiWindowFlags_HorizontalScrollbar);
    std::string back = std::string(Icon::ArrowLeft) + "  Library";
    // Filled like Share, which reads in every theme and accent
    ImGui::PushStyleColor(ImGuiCol_Button, Palette::Accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Palette::AccentHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Palette::AccentHover);
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::White);
    ImGui::PushFont(app.fonts.medium, 0.0f);
    bool leave = ImGui::Button(back.c_str());
    ImGui::PopFont();
    ImGui::PopStyleColor(4);
    if (leave || !note) {
        if (ui.collaborationBusy()) {
            ImGui::EndChild();
            return;
        }
        SyncLeave(ui);
        StopEditingText(ui);
        if (ui.collaborationOwned && note) {
            ui.collaborationConfirmExit = true;
            ImGui::OpenPopup("End collaboration?");
        } else {
            if (ui.collaboration) {
                if (auto* canvas = app.OpenCanvas()) {
                    canvas->EndStroke();
                    canvas->EndShape();
                    canvas->EndErase();
                }
                app.EndEditorCollaboration(true);
            } else if (note) {
                // Autosaves, asks to save (with that setting on), or goes
                app.LeaveEditor();
            } else {
                app.CloseEditor(); // the note is gone, so nothing to save
            }
            ImGui::EndChild();
            return;
        }
    }
    ImGui::SameLine();
    DrawTitle(app, *note);
    // The rename can move the note, so it's looked up again
    note = app.library.FindNote(app.openNoteId);
    if (!app.library.IsOnServer(note->id) && !ui.collaboration &&
        !ui.collaborationBusy()) {
        DrawNoteTags(app.library, *note);
    }

    Canvas& canvas = ui.canvases[note->id];
    bool viewOnly = (app.library.IsOnServer(note->id) && note->viewOnly) ||
                    ui.collaborationBusy() ||
                    (ui.collaboration && (!ui.collaborationInitialized ||
                                          !ui.collaboration->Connected() ||
                                          !ui.collaborationError.empty()));

    if (ImGui::BeginPopupModal("End collaboration?", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        const bool dirty = !canvas.IsSaved() ||
                           (ui.collaboration && ui.collaboration->HasPending());
        ImGui::TextUnformatted(
            dirty ? "Save the collaboration changes before ending?"
                  : "End this collaboration?");
        if (dirty) {
            ImGui::BeginDisabled(!ui.collaboration ||
                                 !ui.collaboration->Connected() ||
                                 !ui.collaborationError.empty());
            if (ImGui::Button("Save and end") &&
                app.SaveCollaboration(true, ui.collaborationConfirmExit))
                ImGui::CloseCurrentPopup();
            ImGui::EndDisabled();
            ImGui::SameLine();
        }
        if (ImGui::Button(dirty ? (ui.collaborationConfirmExit
                                       ? "Discard and exit"
                                       : "End without saving")
                                : "End collaboration")) {
            app.EndEditorCollaboration(ui.collaborationConfirmExit);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (gSync.noteId != note->id) {
        SyncSwitchNote(ui, canvas, note->id);
    }
    SyncUpdateView(ui, canvas);
    ImGui::SameLine();
    DrawEditorMenus(app, canvas, *note, viewOnly);

    // The canvas is drawn at framebuffer resolution, so PDFs and SVGs are
    // rendered at that scale to stay sharp
    ui.importer.SetCanvasScale(ImGui::GetIO().DisplayFramebufferScale.x);
    // A PDF's extra pages are added at the end of the note, and the page
    // being looked at stays put
    PageTarget pageTarget{canvas.curPageIndex(),
                          [&canvas]() { return canvas.appendPage(); }};
    // Files dropped on a view only note are thrown away
    if (viewOnly || ui.collaboration) {
        ui.importer.Cancel();
    } else {
        ui.importer.ImportQueued(note->id, ui.canvasRect, pageTarget);
    }
    for (uint32_t texture : ui.importer.TakeReleasedTextures()) {
        DeleteTexture(texture);
    }
    // The export menu closed when its item was clicked, so a PNG
    // requested last frame can be captured this one
    ui.exporter.BeginFrame();

    // Right-aligned with last frame's width, since a group's width is
    // only known once it's drawn
    ImGui::SameLine();
    ui.barsNeed =
        std::max(ui.barsNeed,
                 ImGui::GetCursorPosX() + EditorUi::kBarsGap + ui.headerWidth);
    ImGui::SetCursorPosX(
        std::max(ImGui::GetCursorPosX(), ui.barsRight - ui.headerWidth));
    ImGui::BeginGroup();
    if (ui.collaboration) {
        if (ui.collaborationOwned) {
            auto saving =
                ui.collaborationSave != EditorUi::CollaborationSave::Idle;
            bool disabled = viewOnly || saving;
            ImGui::BeginDisabled(disabled);
            bool save = SavePressed(saving ? "Saving..." : "Save collaboration",
                                    "Save the shared note");
            ImGui::EndDisabled();
            if (save && !disabled) {
                StopEditingText(ui);
                app.SaveCollaboration();
            }
            if (!ui.saveError.empty()) {
                ImGui::SameLine();
                ImGui::TextColored(
                    ImGui::ColorConvertU32ToFloat4(Palette::Error),
                    "Save failed");
                ImGui::SetItemTooltip("%s", ui.saveError.c_str());
            }
        } else {
            ImGui::TextDisabled("Only the owner can save");
        }
    } else {
        ImGui::BeginDisabled(ui.collaborationBusy());
        DrawSaveButton(app, *note, canvas);
        ImGui::EndDisabled();
    }
    ImGui::SameLine();
    if (!viewOnly && !ui.collaboration) {
        DrawImportMenu(ui.importer, note->id, ui.canvasRect, pageTarget,
                       ui.importPath, sizeof(ui.importPath));
        ImGui::SameLine();
    }
    DrawExportMenu(ui.exporter, note->title, app.libraryUi.notesFolder,
                   canvas.GetStrokes(), ui.canvasRect, ui.exportPath,
                   sizeof(ui.exportPath));
    ImGui::SameLine();
    // Sharing sits by Settings at the right end, so the save status
    // starts the group
    if (app.server.Ready() &&
        (app.library.IsOnServer(note->id) || app.library.IsInCloud(note->id))) {
        ImGui::BeginDisabled(ui.collaborationBusy());
        if (ui.collaboration || ui.collaborationOwned) {
            if (ImGui::Button(ui.collaborationOwned ? "End collaboration"
                                                    : "Leave collaboration")) {
                if (ui.collaborationOwned) {
                    StopEditingText(ui);
                    ui.collaborationConfirmExit = false;
                    ImGui::OpenPopup("End collaboration?");
                } else {
                    StopEditingText(ui);
                    canvas.EndStroke();
                    canvas.EndShape();
                    canvas.EndErase();
                    app.EndEditorCollaboration(false);
                }
            }
        } else if (ImGui::Button(app.library.IsOnServer(note->id)
                                     ? "Join collaboration"
                                     : "Start collaboration")) {
            StopEditingText(ui);
            app.BeginCollaboration();
        }
        ImGui::EndDisabled();
        if (ui.collaboration && ui.collaborationError.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled(
                "%s", ui.collaborationLeaving       ? "Sending final edits..."
                      : ui.collaborationInitialized ? "Connected"
                                                    : "Connecting...");
        }
        if (!ui.collaborationError.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::Error),
                               "Session error");
            ImGui::SetItemTooltip("%s", ui.collaborationError.c_str());
        }
        ImGui::SameLine();
    }
    DrawShareButton(app, *note);
    ImGui::SameLine();
    // Opens on the tab used last, so it works as a plain open and close
    std::string settings = std::string(Icon::Settings) + "  Settings";
    if (ImGui::Button(settings.c_str())) {
        ToggleSettingsWindow(ui, ui.settingsWindow.tab);
    }
    ImGui::SetItemTooltip("Saving, shortcuts, the trackpad area and "
                          "appearance");
    ImGui::EndGroup();
    ui.headerWidth = ImGui::GetItemRectSize().x;

    // Keys typed into a comment aren't tool shortcuts
    bool idle = !canvas.IsDrawing() && !canvas.IsShaping() &&
                !ImGui::GetIO().WantTextInput;
    bool side = app.settings.toolbar == ToolbarPlace::Side && !viewOnly;
    if (viewOnly) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Palette::TextMuted),
                           "View only. %s shared this note with you, so it "
                           "can't be changed.",
                           note->owner.name.c_str());
        ImGui::SameLine();
        DrawZoomButtons(ui);
    } else {
        DrawUndoButtons(ui, canvas);
        DrawZoomButtons(ui);
        ImGui::SameLine(0, 16);
        if (!side) {
            DrawTools(ui, idle, false);
        }
        if (!side) {
            DrawSizeSlider(ui, false);
            DrawColorButtons(ui, false);
        }
        ImGui::SameLine();
        DrawCueToggle(ui, canvas);
    }
    ImGui::EndChild();
    // The bands behind the title row and the toolbar. Drawn after the
    // rows so the toolbar's band grows with the scrollbar, and they still
    // sit under the rows, which are in their own window
    {
        const ImGuiStyle& style = ImGui::GetStyle();
        ImVec2 pos = ImGui::GetWindowPos();
        float right = pos.x + ImGui::GetWindowWidth();
        float title = ImGui::GetItemRectMin().y + ImGui::GetFrameHeight() +
                      style.ItemSpacing.y / 2;
        float toolbar = ImGui::GetItemRectMax().y + style.ItemSpacing.y / 2;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(pos, ImVec2(right, title), Palette::HeaderBg);
        draw->AddRectFilled(ImVec2(pos.x, title), ImVec2(right, toolbar),
                            Palette::BarBg);
    }
    ImGui::Separator();

    // Ctrl+F opens Find from any tool
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_F)) {
        gFind.open = true;
        gFind.focusBox = true;
    }

    // TODO: load and render strokes through StrokeDrawer and save them
    // in the note file
    // Delete removes the selected image or text box
    if (ui.tool == Tool::Lasso && !ui.shapeTool && !ui.selectTool &&
        !ImGui::GetIO().WantTextInput && !viewOnly) {
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_C))
            canvas.copySelection();
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_X))
            canvas.cutSelection();
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_V))
            canvas.pasteClipboard();
        if (ImGui::IsKeyPressed(ImGuiKey_Delete) ||
            ImGui::IsKeyPressed(ImGuiKey_Backspace))
            canvas.deleteSelection();
    }
    if (ui.selectTool && !ImGui::GetIO().WantTextInput && !viewOnly &&
        (ImGui::IsKeyPressed(ImGuiKey_Delete) ||
         ImGui::IsKeyPressed(ImGuiKey_Backspace))) {
        int& box = ui.textEdit.selected;
        if (box >= 0) {
            std::vector<TextBox>& boxes = canvas.TextBoxes(ui.textEdit.page);
            TextBox removed = boxes[box];
            removed.text.clear();
            canvas.RecordTextBox(ui.textEdit.page, boxes[box], removed);
            boxes.erase(boxes.begin() + box);
            box = -1;
        } else {
            ui.importer.RemoveSelected(note->id, canvas.curPageIndex());
        }
    }
    if (side) {
        DrawSideStrip(ui, idle);
    }
    ui.inputToOverlay = app.overlayUi.show;
    DrawCanvas(ui, app.fonts, canvas, note->id, app.input, app.now, viewOnly,
               note->background);
    if (!ui.exporter.IsCapturing()) {
        if (!viewOnly) {
            DrawShapeWindow(ui);
        }
        DrawPagesWindow(ui, canvas, note->id, viewOnly, note->background);
        DrawQuickView(ui, app.fonts, canvas, note->id, note->background);
        DrawSettingsWindow(app);
        if (!viewOnly) {
            DrawFindWindow(ui, canvas, note->id);
            DrawRecordingWindow(ui, canvas);
            DrawRecognitionTest(canvas, note->id);
            DrawLatexWindow(canvas);
            DrawReadAloudWindow(canvas, note->id);
            DrawTextWindow(app, canvas, *note);
        }
        if (!viewOnly) {
            DrawUndoHistory(canvas, ui.showHistory,
                            [&ui] { LeaveTextBoxes(ui); });
            // Plugin commands change the canvas, so a viewer can't run them
            DrawPluginCommandsWindow(app, canvas);
        }
        Person user = app.source ? app.source->GetCurrentUser()
                                 : Person{"local:me", "Me"};
        // Comments are signed with the logged in account, not the device's
        // user
        user.name = app.UserName();

        // Override user.id from GetCurrentUser.
        // Without an account it stays the device's user
        if (!app.accountUi.email.empty() || !app.accountUi.loginName.empty()) {
            user.id = "account:" + user.name;
        }
        // A viewer can read the comments but can't add or change them
        ui.comments.readOnly = viewOnly;
        DrawCommentWindows(ui.comments, canvas, ui.camera, ui.canvasRect, user,
                           app.now);
        DrawCommentsPanel(ui.comments, canvas, ui.camera, user, app.now);
    }
}
