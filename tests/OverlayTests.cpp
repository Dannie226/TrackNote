// The screen overlay's state: shown and hidden with its drawing kept,
// opacity, clearing, cue and drawing modes, and saving the drawing as a
// note

#include "./Check.hpp"
#include "editor/Overlay.hpp"
#include "file/NoteFile.hpp"

#include <cmath>
#include <filesystem>

// A finished stroke in screen pixels, like one drawn on the overlay
static void Draw(OverlayState& overlay, std::vector<InputPoint> points) {
    overlay.canvas.AddStroke(overlay.tool, overlay.color, overlay.width,
                             points);
}

static int StrokeCount(const Canvas& canvas) {
    int count = 0;
    for (int i = 0; i < canvas.pageCount(); i++) {
        for (const Layer& layer : canvas.page(i).layers) {
            count += static_cast<int>(layer.strokes.size());
        }
    }
    return count;
}

// Hiding and showing again keeps the drawing until it's cleared
static void TestDrawingStaysWhileHidden() {
    OverlayState overlay;
    CHECK(!overlay.show);
    CHECK(!overlay.HasDrawing());

    overlay.Toggle();
    CHECK(overlay.show);
    Draw(overlay, {{100, 100}, {200, 150}});
    CHECK(overlay.HasDrawing());

    overlay.Toggle();
    CHECK(!overlay.show);
    CHECK(overlay.HasDrawing());

    overlay.Toggle();
    CHECK(overlay.show);
    CHECK(StrokeCount(overlay.canvas) == 1);
}

// Esc or the key mid stroke ends the stroke, so it's kept and the next
// one starts fresh
static void TestHideEndsStroke() {
    OverlayState overlay;
    overlay.show = true;
    Vector2 screen(1000, 800);
    overlay.camera.SetSize(screen);
    overlay.camera.SetPosition(screen / 2);
    overlay.canvas.BeginStroke(Tool::Pen, overlay.color, 4, {10, 10},
                               overlay.camera, screen);
    overlay.canvas.AddPoint({60, 40}, overlay.camera, screen);
    CHECK(overlay.canvas.IsDrawing());

    overlay.Hide();
    CHECK(!overlay.show);
    CHECK(!overlay.canvas.IsDrawing());
    CHECK(StrokeCount(overlay.canvas) == 1);
}

static void TestOpacityStaysInRange() {
    OverlayState overlay;
    CHECK(overlay.opacity >= OverlayState::kMinOpacity);
    CHECK(overlay.opacity <= OverlayState::kMaxOpacity);

    overlay.SetOpacity(0.4f);
    CHECK(overlay.opacity == 0.4f);
    // All the way clear would let clicks through on macOS
    overlay.SetOpacity(0.0f);
    CHECK(overlay.opacity == OverlayState::kMinOpacity);
    overlay.SetOpacity(1.5f);
    CHECK(overlay.opacity == OverlayState::kMaxOpacity);
}

static void TestClear() {
    OverlayState overlay;
    Draw(overlay, {{0, 0}, {50, 50}});
    overlay.tool = Tool::Highlighter;
    Draw(overlay, {{0, 50}, {50, 0}});
    CHECK(StrokeCount(overlay.canvas) == 2);

    overlay.Clear();
    CHECK(!overlay.HasDrawing());
    CHECK(overlay.StrokesForNote(Vector2(100, 100), Vector2(100, 100)).empty());

    // Drawing works again after a clear
    Draw(overlay, {{5, 5}, {6, 6}});
    CHECK(StrokeCount(overlay.canvas) == 1);
}

static bool Near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

// A 2000 by 1000 screen goes into a 1000 by 1000 canvas at half size,
// keeping its shape, tools and colors
static void TestStrokesFitTheCanvas() {
    OverlayState overlay;
    overlay.width = 8.0f;
    Draw(overlay, {{0, 0}, {2000, 1000}});
    overlay.tool = Tool::Highlighter;
    overlay.color = Color(0xFACC15);
    Draw(overlay, {{1000, 500}, {1200, 500}});

    std::vector<Stroke> strokes =
        overlay.StrokesForNote(Vector2(2000, 1000), Vector2(1000, 1000));
    CHECK(strokes.size() == 2);
    if (strokes.size() == 2) {
        CHECK(strokes[0].tool == Tool::Pen);
        CHECK(Near(strokes[0].width, 4.0f));
        CHECK(Near(strokes[0].input[1].x, 1000) &&
              Near(strokes[0].input[1].y, 500));
        CHECK(strokes[1].tool == Tool::Highlighter);
        CHECK(strokes[1].color.r == 0xFA && strokes[1].color.b == 0x15);
        CHECK(Near(strokes[1].input[0].x, 500));
    }

    // A screen smaller than the canvas isn't blown up
    strokes = overlay.StrokesForNote(Vector2(500, 500), Vector2(1000, 1000));
    CHECK(!strokes.empty() && Near(strokes[0].input[1].x, 2000));
}

// The note made from the overlay reads back with the same strokes, and
// the overlay keeps its drawing
static void TestSaveAsNote() {
    std::filesystem::path path =
        std::filesystem::temp_directory_path() / "OverlayTests.trkn";
    OverlayState overlay;
    Draw(overlay, {{100, 100}, {300, 200}, {500, 100}});
    overlay.tool = Tool::Highlighter;
    Draw(overlay, {{100, 300}, {900, 300}});

    Canvas note;
    for (const Stroke& stroke :
         overlay.StrokesForNote(Vector2(1000, 800), Vector2(500, 400))) {
        note.AddStroke(stroke.tool, stroke.color, stroke.width, stroke.input);
    }
    NoteSummary summary;
    summary.id = "Screen Drawing";
    CHECK(WriteNoteFile(path.string(), summary, note.GetTree()));

    Canvas loaded;
    NoteSummary read;
    CHECK(ReadNoteFile(path.string(), read, &loaded.GetTree()));
    loaded.Replay();
    CHECK(StrokeCount(loaded) == 2);
    const std::vector<Stroke>& strokes = loaded.page(0).layers[0].strokes;
    if (strokes.size() == 2) {
        CHECK(strokes[0].tool == Tool::Pen);
        CHECK(strokes[1].tool == Tool::Highlighter);
        CHECK(strokes[0].input.size() == 3);
        CHECK(Near(strokes[0].input[2].x, 250) &&
              Near(strokes[0].input[2].y, 50));
    }
    CHECK(StrokeCount(overlay.canvas) == 2);

    std::filesystem::remove(path);
}

// A press, drag and release through the overlay's pen, like the mouse
// in relative mode or a finger in absolute mode
static void Drag(OverlayState& overlay, InputPoint from, InputPoint to) {
    Vector2 screen(1000, 800);
    overlay.camera.SetSize(screen);
    overlay.camera.SetPosition(screen / 2);
    overlay.PenDown(from, screen);
    overlay.PenMove({(from.x + to.x) / 2, (from.y + to.y) / 2}, screen);
    overlay.PenMove(to, screen);
    overlay.PenUp();
}

// Cue strokes are red, on their own canvas, never saved, and gone when
// cue mode ends. The real drawing is left alone
static void TestCueStaysApart() {
    OverlayState overlay;
    overlay.color = Color(0x2563EB);
    Drag(overlay, {100, 100}, {300, 100});

    overlay.SetCue(true);
    Drag(overlay, {100, 200}, {300, 200});
    CHECK(StrokeCount(overlay.canvas) == 1);
    CHECK(StrokeCount(overlay.cueCanvas) == 1);
    const Stroke& practice = overlay.cueCanvas.page(0).layers[0].strokes[0];
    CHECK(practice.color.r == 220 && practice.color.g == 38);
    CHECK(
        overlay.StrokesForNote(Vector2(1000, 800), Vector2(1000, 800)).size() ==
        1);

    // The eraser in cue mode only reaches cue strokes
    overlay.tool = Tool::Eraser;
    Drag(overlay, {200, 90}, {200, 210});
    CHECK(StrokeCount(overlay.canvas) == 1);
    CHECK(StrokeCount(overlay.cueCanvas) == 0);

    overlay.tool = Tool::Pen;
    Drag(overlay, {100, 300}, {300, 300});
    overlay.SetCue(false);
    CHECK(StrokeCount(overlay.cueCanvas) == 0);
    CHECK(StrokeCount(overlay.canvas) == 1);
}

// Switching mode or cue mid stroke ends it, so it isn't left open on a
// canvas that no longer gets the input
static void TestSwitchingEndsStroke() {
    OverlayState overlay;
    Vector2 screen(1000, 800);
    overlay.camera.SetSize(screen);
    overlay.camera.SetPosition(screen / 2);
    overlay.PenDown({10, 10}, screen);
    overlay.PenMove({80, 40}, screen);
    overlay.SetAbsolute(true);
    CHECK(overlay.absolute);
    CHECK(!overlay.canvas.IsDrawing());
    CHECK(StrokeCount(overlay.canvas) == 1);

    overlay.PenDown({10, 100}, screen);
    overlay.SetCue(true);
    CHECK(!overlay.canvas.IsDrawing());
    CHECK(StrokeCount(overlay.canvas) == 2);

    // Clear takes the cue strokes too
    Drag(overlay, {0, 0}, {50, 50});
    overlay.Clear();
    CHECK(StrokeCount(overlay.canvas) == 0);
    CHECK(StrokeCount(overlay.cueCanvas) == 0);
}

int main() {
    TestDrawingStaysWhileHidden();
    TestHideEndsStroke();
    TestOpacityStaysInRange();
    TestClear();
    TestStrokesFitTheCanvas();
    TestSaveAsNote();
    TestCueStaysApart();
    TestSwitchingEndsStroke();
    return CheckResult("OverlayTests");
}
