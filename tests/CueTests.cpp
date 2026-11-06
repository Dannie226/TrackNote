// The cue matches the size and shape of what the tool would draw

#include "./Check.hpp"
#include "editor/Canvas.hpp"
#include "tools/Cue.hpp"

#include <algorithm>

static void TestCueMatchesInkWidth() {
    Color black(0, 0, 0);
    for (Tool tool : {Tool::Pen, Tool::Pencil, Tool::Highlighter}) {
        std::vector<InkPoint> ink = ShapeStroke(tool, black, 6.0f, {{0, 0}});
        CHECK(GetToolCue(tool, black, 6.0f).size == ink[0].width);
    }
    // The brush tapers at the ends, so the cue shows its full width
    CHECK(GetToolCue(Tool::Brush, black, 6.0f).size == 6.0f * 1.8f);
}

// A single tap leaves a mark as big as the cue, brush included
static void TestTapMatchesCue() {
    Color black(0, 0, 0);
    for (Tool tool :
         {Tool::Pen, Tool::Pencil, Tool::Brush, Tool::Highlighter}) {
        std::vector<InkPoint> ink = ShapeStroke(tool, black, 6.0f, {{0, 0}});
        CHECK(ink[0].width == GetToolCue(tool, black, 6.0f).size);
    }
}

static void TestCueGrowsWithWidth() {
    Color black(0, 0, 0);
    for (Tool tool : {Tool::Pen, Tool::Pencil, Tool::Brush,
                      Tool::Highlighter, Tool::Eraser}) {
        CHECK(GetToolCue(tool, black, 10.0f).size >
              GetToolCue(tool, black, 2.0f).size);
    }
}

static void TestCueStyle() {
    Color black(0, 0, 0);
    CHECK(GetToolCue(Tool::Pen, black, 4.0f).round);
    CHECK(!GetToolCue(Tool::Highlighter, black, 4.0f).round);
    CHECK(GetToolCue(Tool::Pen, black, 4.0f).alpha == 255);
    CHECK(GetToolCue(Tool::Highlighter, black, 4.0f).alpha < 128);

    // The eraser cue covers everything EraseAt reaches
    CHECK(GetToolCue(Tool::Eraser, black, 4.0f).size == EraserRadius(4.0f) * 2);
}

static void TestShapeCueSizeAndPosition() {
    ShapeParams shape;
    shape.kind = ShapeKind::Rectangle;
    shape.width = 80.0f;
    shape.height = 40.0f;

    std::vector<InputPoint> outline = ShapeCue(shape, {300, 200});
    auto [minX, maxX] = std::minmax_element(
        outline.begin(), outline.end(),
        [](InputPoint a, InputPoint b) { return a.x < b.x; });
    auto [minY, maxY] = std::minmax_element(
        outline.begin(), outline.end(),
        [](InputPoint a, InputPoint b) { return a.y < b.y; });
    CHECK(maxX->x - minX->x == 80.0f);
    CHECK(maxY->y - minY->y == 40.0f);
    CHECK((minX->x + maxX->x) / 2 == 300.0f);
    CHECK((minY->y + maxY->y) / 2 == 200.0f);
}

static void TestClickPlacesCueShape() {
    ShapeParams shape;
    shape.kind = ShapeKind::Circle;
    shape.width = 50.0f;

    Canvas canvas;
    canvas.BeginShape(shape, {120, 90});
    canvas.EndShape();
    CHECK(canvas.GetStrokes().size() == 1);

    const ShapeParams& placed = *canvas.GetStrokes()[0].shape;
    CHECK(placed.x == 120.0f && placed.y == 90.0f);
    CHECK(placed.width == 50.0f);
}

int main() {
    TestCueMatchesInkWidth();
    TestTapMatchesCue();
    TestCueGrowsWithWidth();
    TestCueStyle();
    TestShapeCueSizeAndPosition();
    TestClickPlacesCueShape();
    return CheckResult("CueTests");
}
