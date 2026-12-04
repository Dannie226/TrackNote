// Tools give different strokes, and the eraser
// removes the strokes it touches

#include "Camera.hpp"
#include "./Check.hpp"
#include "editor/Canvas.hpp"

#include <cmath>

static std::vector<InputPoint> Line(int count, float step) {
    std::vector<InputPoint> points;
    for (int i = 0; i < count; i++) {
        points.push_back({i * step, 0.0f});
    }
    return points;
}

static bool SameInk(const std::vector<InkPoint>& a,
                    const std::vector<InkPoint>& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); i++) {
        if (a[i].width != b[i].width || a[i].alpha != b[i].alpha) {
            return false;
        }
    }
    return true;
}

static void TestSameInputDiffersPerTool() {
    std::vector<InputPoint> input = Line(20, 5.0f);
    Color black(0, 0, 0);
    Tool tools[] = {Tool::Pen, Tool::Pencil, Tool::Brush, Tool::Highlighter};

    for (Tool a : tools) {
        for (Tool b : tools) {
            if (a != b) {
                CHECK(!SameInk(ShapeStroke(a, black, 4.0f, input),
                               ShapeStroke(b, black, 4.0f, input)));
            }
        }
    }
    CHECK(ShapeStroke(Tool::Eraser, black, 4.0f, input).empty());
}

static void TestPenIsSteady() {
    auto ink = ShapeStroke(Tool::Pen, Color(0, 0, 0), 4.0f, Line(10, 5.0f));
    CHECK(ink.size() == 10);
    for (const InkPoint& point : ink) {
        CHECK(point.width == 4.0f && point.alpha == 255);
    }
}

static void TestHighlighterIsWideAndSeeThrough() {
    auto ink =
        ShapeStroke(Tool::Highlighter, Color(0xFFE066), 4.0f, Line(5, 5.0f));
    CHECK(ink[0].width == 16.0f);
    CHECK(ink[0].alpha < 100);
    CHECK(!GetToolStyle(Tool::Highlighter).roundCaps);
}

// The color's own opacity carries into the ink
static void TestColorOpacityCounts() {
    auto ink = ShapeStroke(Tool::Pen, Color(0, 0, 0, 128), 4.0f, Line(3, 5));
    CHECK(ink[0].alpha == 128);
}

static void TestBrushTapersAndThinsWithSpeed() {
    auto slow = ShapeStroke(Tool::Brush, Color(0, 0, 0), 4.0f, Line(30, 2));
    auto fast = ShapeStroke(Tool::Brush, Color(0, 0, 0), 4.0f, Line(30, 40));
    CHECK(slow[0].width < slow[15].width);  // starts thin
    CHECK(slow[29].width < slow[15].width); // ends thin
    CHECK(fast[15].width < slow[15].width);
}

static void TestPencilGrainIsStable() {
    auto a = ShapeStroke(Tool::Pencil, Color(0, 0, 0), 4.0f, Line(20, 5));
    auto b = ShapeStroke(Tool::Pencil, Color(0, 0, 0), 4.0f, Line(20, 5));
    CHECK(SameInk(a, b));
}

// The pencil's tone is even along the stroke, and its texture comes
// from grain inside the stroke instead of opacity jumping per segment
static void TestPencilToneIsEven() {
    auto ink = ShapeStroke(Tool::Pencil, Color(0, 0, 0), 4.0f, Line(20, 5));
    for (const InkPoint& p : ink) {
        CHECK(p.alpha == ink[0].alpha);
    }
}

static void TestPencilGrainStaysInsideStroke() {
    auto ink = ShapeStroke(Tool::Pencil, Color(0, 0, 0), 10.0f, Line(20, 5));
    auto grain = PencilGrain(ink);
    CHECK(grain.size() > 100); // about 2 marks per pixel of stroke
    for (const InkPoint& g : grain) {
        CHECK(std::abs(g.y) <= ink[0].width / 2);
        CHECK(g.alpha > 0 && g.alpha < ink[0].alpha);
    }
}

// Drawing more of the stroke doesn't move the grain already drawn
static void TestPencilGrainKeepsItsPlaceAsStrokeGrows() {
    Color black(0, 0, 0);
    auto shorter =
        PencilGrain(ShapeStroke(Tool::Pencil, black, 4.0f, Line(10, 5)));
    auto longer =
        PencilGrain(ShapeStroke(Tool::Pencil, black, 4.0f, Line(20, 5)));
    CHECK(longer.size() > shorter.size());
    CHECK(SameInk(shorter,
                  std::vector<InkPoint>(longer.begin(),
                                        longer.begin() + shorter.size())));
}

static const Vector2 kView(800, 600);

static void TestCanvasDrawsStrokes() {
    Canvas canvas;
    // Looks straight at the canvas, so points land where they are given
    Camera cam(Vector2(400, 300), kView);
    canvas.BeginStroke(Tool::Pen, Color(0, 0, 0), 4.0f, {0, 0}, cam,
                       kView);
    CHECK(canvas.IsDrawing());
    canvas.AddPoint({10, 0}, cam, kView);
    canvas.AddPoint({10.5f, 0}, cam, kView); // too close, skipped
    canvas.AddPoint({20, 0}, cam, kView);
    canvas.EndStroke();
    canvas.AddPoint({30, 0}, cam, kView); // not drawing, ignored

    CHECK(!canvas.IsDrawing());
    CHECK(canvas.GetStrokes().size() == 1);
    CHECK(canvas.GetStrokes()[0].ink.size() == 3);
}

static void TestEraserRemovesTouchedStrokes() {
    Canvas canvas;
    // Looks straight at the canvas, so points land where they are given
    Camera cam(Vector2(400, 300), kView);
    canvas.BeginStroke(Tool::Pen, Color(0, 0, 0), 4.0f, {0, 0}, cam,
                       kView);
    canvas.AddPoint({100, 0}, cam, kView);
    canvas.EndStroke();
    canvas.BeginStroke(Tool::Pen, Color(0, 0, 0), 4.0f, {0, 50}, cam,
                       kView);
    canvas.AddPoint({100, 50}, cam, kView);
    canvas.EndStroke();

    CHECK(canvas.EraseAt({50, 25}, 5.0f) == 0); // between the lines
    CHECK(canvas.EraseAt({50, 6}, 5.0f) == 1);  // on the first segment
    CHECK(canvas.GetStrokes().size() == 1);
    CHECK(canvas.GetStrokes()[0].input[0].y == 50);

    // A single dot can be erased too
    canvas.BeginStroke(Tool::Pen, Color(0, 0, 0), 4.0f, {200, 200}, cam,
                       kView);
    canvas.EndStroke();
    CHECK(canvas.EraseAt({203, 200}, 2.0f) == 1);
}

static void TestArrowPointsItsWay() {
    ShapeParams arrow;
    arrow.kind = ShapeKind::Arrow;
    arrow.width = 100.0f;
    arrow.height = 40.0f;

    // The tip touches the middle of the side it points to
    arrow.direction = ArrowDirection::Right;
    std::vector<InputPoint> right = ShapeOutline(arrow);
    CHECK(right[3].x == 50.0f && right[3].y == 0.0f);

    arrow.direction = ArrowDirection::Up;
    std::vector<InputPoint> up = ShapeOutline(arrow);
    CHECK(up[3].x == 0.0f && up[3].y == -20.0f);

    arrow.direction = ArrowDirection::Left;
    CHECK(ShapeOutline(arrow)[3].x == -50.0f);

    arrow.direction = ArrowDirection::Down;
    CHECK(ShapeOutline(arrow)[3].y == 20.0f);
}

int main() {
    TestSameInputDiffersPerTool();
    TestPenIsSteady();
    TestHighlighterIsWideAndSeeThrough();
    TestColorOpacityCounts();
    TestBrushTapersAndThinsWithSpeed();
    TestPencilGrainIsStable();
    TestPencilToneIsEven();
    TestPencilGrainStaysInsideStroke();
    TestPencilGrainKeepsItsPlaceAsStrokeGrows();
    TestCanvasDrawsStrokes();
    TestEraserRemovesTouchedStrokes();
    TestArrowPointsItsWay();
    return CheckResult("ToolTests");
}
