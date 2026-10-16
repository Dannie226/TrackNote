#pragma once

#include "tools/Tool.hpp"

#include <cstdint>
#include <vector>

enum class ShapeKind : uint8_t {
    Rectangle,
    Square,
    Ellipse,
    Circle,
    Triangle,
    Polygon,
    Star,
    Arrow
};

constexpr int kShapeKindCount = 8;

enum class ArrowDirection : uint8_t { Up, Down, Left, Right };

const char* ShapeName(ShapeKind kind);

/*
 * Squares and circles keep their width and height equal
 */
bool LocksAspect(ShapeKind kind);

/*
 * Everything needed to rebuild a shape. Position is the center of the
 * shape in canvas coordinates, and the shape is stretched to fill
 * width by height before it is rotated
 */
struct ShapeParams {
    ShapeKind kind = ShapeKind::Rectangle;
    float x = 0.0f;
    float y = 0.0f;
    float width = 100.0f;
    float height = 100.0f;
    float rotation = 0.0f;   // degrees, clockwise
    int points = 5;          // polygon sides or star points
    float innerRatio = 0.5f; // star inner radius as a part of the outer
    ArrowDirection direction = ArrowDirection::Right;

    Color borderColor = Color(0, 0, 0);
    float borderWidth = 2.0f; // 0 leaves only the fill
    bool filled = false;
    Color fillColor = Color(0xBFDBFE);
};

/*
 * Corners of the shape in order, as a closed outline. The last point
 * joins back to the first
 */
std::vector<InputPoint> ShapeOutline(const ShapeParams& params);

/*
 * Takes the kind and settings from base and fits the shape to the box
 * dragged from start to end. Squares and circles use the longer side
 * and grow in the direction of the drag
 */
ShapeParams ShapeFromDrag(const ShapeParams& base, InputPoint start,
                          InputPoint end);
