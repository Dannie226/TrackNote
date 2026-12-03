#include "./Shape.hpp"

#include <algorithm>
#include <cmath>

constexpr float kPi = 3.14159265358979f;
constexpr int kEllipseSegments = 64;

const char* ShapeName(ShapeKind kind) {
    static const char* kNames[] = {"Rectangle", "Square",  "Ellipse", "Circle",
                                   "Triangle",  "Polygon", "Star",    "Arrow"};
    return kNames[static_cast<int>(kind)];
}

bool LocksAspect(ShapeKind kind) {
    return kind == ShapeKind::Square || kind == ShapeKind::Circle;
}

// Points around the center, starting at the top. Every other point
// sits at inner times the radius, which makes a star
static std::vector<InputPoint> Ring(int count, float inner) {
    std::vector<InputPoint> points;
    for (int i = 0; i < count; i++) {
        float angle = -kPi / 2 + 2 * kPi * i / count;
        float radius = (inner != 1.0f && i % 2 == 1) ? inner : 1.0f;
        points.push_back({radius * std::cos(angle), radius * std::sin(angle)});
    }
    return points;
}

// Block arrow with its tip on the side it points to. Built pointing
// right, then turned so up and down arrows still fill the whole box
static std::vector<InputPoint> Arrow(ArrowDirection direction) {
    std::vector<InputPoint> points = {{-1, -0.4f}, {0.2f, -0.4f}, {0.2f, -1},
                                      {1, 0},      {0.2f, 1},     {0.2f, 0.4f},
                                      {-1, 0.4f}};
    for (InputPoint& p : points) {
        InputPoint right = p;
        switch (direction) {
        case ArrowDirection::Up:
            p = {right.y, -right.x};
            break;
        case ArrowDirection::Down:
            p = {-right.y, right.x};
            break;
        case ArrowDirection::Left:
            p = {-right.x, right.y};
            break;
        case ArrowDirection::Right:
            break;
        }
    }
    return points;
}

// The shape before it is sized, in any units
static std::vector<InputPoint> UnitOutline(const ShapeParams& params) {
    int points = std::max(params.points, 3);
    switch (params.kind) {
    case ShapeKind::Rectangle:
    case ShapeKind::Square:
        return {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    case ShapeKind::Ellipse:
    case ShapeKind::Circle:
        return Ring(kEllipseSegments, 1.0f);
    case ShapeKind::Triangle:
        return Ring(3, 1.0f);
    case ShapeKind::Polygon:
        return Ring(points, 1.0f);
    case ShapeKind::Star:
        return Ring(points * 2, std::clamp(params.innerRatio, 0.05f, 1.0f));
    case ShapeKind::Arrow:
        return Arrow(params.direction);
    }
    return {};
}

std::vector<InputPoint> ShapeOutline(const ShapeParams& params) {
    std::vector<InputPoint> outline = UnitOutline(params);

    float width = std::abs(params.width);
    float height = LocksAspect(params.kind) ? width : std::abs(params.height);

    // Stretch the outline to fill the box exactly. A pentagon or star
    // doesn't reach the bottom of its circle, so the circle isn't used
    float minX = outline[0].x, maxX = outline[0].x;
    float minY = outline[0].y, maxY = outline[0].y;
    for (const InputPoint& p : outline) {
        minX = std::min(minX, p.x);
        maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y);
        maxY = std::max(maxY, p.y);
    }

    float radians = params.rotation * kPi / 180.0f;
    float c = std::cos(radians);
    float s = std::sin(radians);

    for (InputPoint& p : outline) {
        float x = ((p.x - minX) / (maxX - minX) - 0.5f) * width;
        float y = ((p.y - minY) / (maxY - minY) - 0.5f) * height;
        p.x = params.x + x * c - y * s;
        p.y = params.y + x * s + y * c;
    }
    return outline;
}

ShapeParams ShapeFromDrag(const ShapeParams& base, InputPoint start,
                          InputPoint end) {
    float dx = end.x - start.x;
    float dy = end.y - start.y;

    if (LocksAspect(base.kind)) {
        float side = std::max(std::abs(dx), std::abs(dy));
        dx = dx < 0 ? -side : side;
        dy = dy < 0 ? -side : side;
    }

    ShapeParams params = base;
    params.x = start.x + dx / 2;
    params.y = start.y + dy / 2;
    params.width = std::abs(dx);
    params.height = std::abs(dy);
    return params;
}
