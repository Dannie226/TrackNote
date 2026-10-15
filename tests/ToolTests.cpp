// Tools give different strokes, and the eraser
// removes the strokes it touches

#include "./Check.hpp"
#include "editor/Canvas.hpp"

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
    auto ink = ShapeStroke(Tool::Highlighter, Color(0xFFE066), 4.0f,
                           Line(5, 5.0f));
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

static void TestCanvasDrawsStrokes() {
    Canvas canvas;
    canvas.BeginStroke(Tool::Pen, Color(0, 0, 0), 4.0f, {0, 0});
    CHECK(canvas.IsDrawing());
    canvas.AddPoint({10, 0});
    canvas.AddPoint({10.5f, 0}); // too close, skipped
    canvas.AddPoint({20, 0});
    canvas.EndStroke();
    canvas.AddPoint({30, 0}); // not drawing, ignored

    CHECK(!canvas.IsDrawing());
    CHECK(canvas.GetStrokes().size() == 1);
    CHECK(canvas.GetStrokes()[0].ink.size() == 3);
}

static void TestEraserRemovesTouchedStrokes() {
    Canvas canvas;
    canvas.BeginStroke(Tool::Pen, Color(0, 0, 0), 4.0f, {0, 0});
    canvas.AddPoint({100, 0});
    canvas.EndStroke();
    canvas.BeginStroke(Tool::Pen, Color(0, 0, 0), 4.0f, {0, 50});
    canvas.AddPoint({100, 50});
    canvas.EndStroke();

    CHECK(canvas.EraseAt({50, 25}, 5.0f) == 0); // between the lines
    CHECK(canvas.EraseAt({50, 6}, 5.0f) == 1);  // on the first segment
    CHECK(canvas.GetStrokes().size() == 1);
    CHECK(canvas.GetStrokes()[0].input[0].y == 50);

    // A single dot can be erased too
    canvas.BeginStroke(Tool::Pen, Color(0, 0, 0), 4.0f, {200, 200});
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
    TestCanvasDrawsStrokes();
    TestEraserRemovesTouchedStrokes();
    TestArrowPointsItsWay();
    return CheckResult("ToolTests");
}
