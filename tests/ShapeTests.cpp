// Shape outlines, drag to create, and erasing shapes

#include "./Check.hpp"
#include "editor/Canvas.hpp"

#include <cmath>

struct Box {
    float minX, minY, maxX, maxY;
};

static Box Bounds(const std::vector<InputPoint>& points) {
    Box box{points[0].x, points[0].y, points[0].x, points[0].y};
    for (const InputPoint& p : points) {
        box.minX = std::min(box.minX, p.x);
        box.minY = std::min(box.minY, p.y);
        box.maxX = std::max(box.maxX, p.x);
        box.maxY = std::max(box.maxY, p.y);
    }
    return box;
}

static bool Near(float a, float b) { return std::abs(a - b) < 0.01f; }

static void TestOutlineFillsBox() {
    ShapeParams shape;
    shape.x = 50;
    shape.y = 40;
    shape.width = 100;
    shape.height = 60;
    for (int i = 0; i < kShapeKindCount; i++) {
        shape.kind = static_cast<ShapeKind>(i);
        Box box = Bounds(ShapeOutline(shape));
        float height = LocksAspect(shape.kind) ? 100.0f : 60.0f;
        CHECK(Near(box.maxX - box.minX, 100.0f));
        CHECK(Near(box.maxY - box.minY, height));
        CHECK(Near((box.minX + box.maxX) / 2, 50.0f));
    }
}

static void TestPointCounts() {
    ShapeParams shape;
    shape.kind = ShapeKind::Triangle;
    CHECK(ShapeOutline(shape).size() == 3);
    shape.kind = ShapeKind::Polygon;
    shape.points = 6;
    CHECK(ShapeOutline(shape).size() == 6);
    shape.points = 1; // fewer than 3 sides still makes a triangle
    CHECK(ShapeOutline(shape).size() == 3);
    shape.kind = ShapeKind::Star;
    shape.points = 5;
    CHECK(ShapeOutline(shape).size() == 10);
}

static void TestRotationTurnsTheBox() {
    ShapeParams shape;
    shape.width = 100;
    shape.height = 40;
    shape.rotation = 90;
    Box box = Bounds(ShapeOutline(shape));
    CHECK(Near(box.maxX - box.minX, 40.0f));
    CHECK(Near(box.maxY - box.minY, 100.0f));
}

static void TestDragInAnyDirection() {
    ShapeParams base;
    base.kind = ShapeKind::Rectangle;
    ShapeParams up = ShapeFromDrag(base, {100, 100}, {40, 70});
    CHECK(up.x == 70.0f && up.y == 85.0f);
    CHECK(up.width == 60.0f && up.height == 30.0f);

    // Squares use the longer side and still grow toward the drag
    base.kind = ShapeKind::Square;
    ShapeParams square = ShapeFromDrag(base, {100, 100}, {40, 130});
    CHECK(square.width == 60.0f && square.height == 60.0f);
    CHECK(square.x == 70.0f && square.y == 130.0f);
}

static void TestEraseShapes() {
    ShapeParams shape;
    shape.x = 100;
    shape.y = 100;
    shape.width = 80;
    shape.height = 80;

    // An empty shape is only erased on its border
    Canvas canvas;
    canvas.AddShape(shape);
    CHECK(canvas.EraseAt({100, 100}, 4.0f) == 0);
    CHECK(canvas.EraseAt({60, 100}, 4.0f) == 1); // the closing edge

    // A filled one is erased from anywhere inside
    shape.filled = true;
    canvas.AddShape(shape);
    CHECK(canvas.EraseAt({100, 100}, 4.0f) == 1);
}

int main() {
    TestOutlineFillsBox();
    TestPointCounts();
    TestRotationTurnsTheBox();
    TestDragInAnyDirection();
    TestEraseShapes();
    return CheckResult("ShapeTests");
}
