#pragma once

#include "../math/Vector2.hpp"

#include <cstdint>
#include <utility>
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
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

struct BoxData {
    double x, y, width, height;
    BoxData() : x(0), y(0), width(0), height(0) {}
};

struct EllipseData {
    double x, y, width, height;
    EllipseData() : x(0), y(0), width(0), height(0) {}
};
