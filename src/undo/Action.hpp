#pragma once

#include "../math/Color.hpp"
#include "../math/Vector2.hpp"

#include <variant>
#include <vector>

struct StrokeData {
    double strokeWidth;
    std::vector<Vector2> points;
    size_t firstPoint;
    size_t firstTriangle;
    size_t triangleCount;
    Color strokeColor;
};

struct BoxData {
    Vector2 position;
    Vector2 size;
    BoxData() {}
};

struct EllipseData {
    Vector2 position;
    Vector2 size;
    EllipseData() {}
};

using Action = std::variant<std::monostate, DrawnStrokeData, UndrawnStrokeData,
                            BoxData, EllipseData>;
struct MoveData {
    Vector2 positionDelta;
};

struct ResizeData {
    Vector2 sizeDelta;
};

struct RecolorData {
    Color previous;
    Color current;
};
