#pragma once

#include "../math/Color.hpp"
#include "../math/Vector2.hpp"

#include <variant>
#include <vector>

struct DrawnStrokeData {
    size_t firstTriangle;
    size_t triangleCount;
    size_t firstPoint;
    size_t pointCount;
    double strokeWidth;
};

struct UndrawnStrokeData {
    std::vector<Vector2> points;
    double strokeWidth;
    Color strokeColor;
};

struct BoxData {
    double x, y, width, height;
    BoxData() : x(0), y(0), width(0), height(0) {}
};

struct EllipseData {
    double x, y, width, height;
    EllipseData() : x(0), y(0), width(0), height(0) {}
};

using Action = std::variant<std::monostate, DrawnStrokeData, UndrawnStrokeData,
                            BoxData, EllipseData>;
