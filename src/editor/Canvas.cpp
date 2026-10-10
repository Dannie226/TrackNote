#include "./Canvas.hpp"

#include <algorithm>
#include <cmath>

void Canvas::BeginStroke(Tool tool, Color color, float width,
                         InputPoint point) {
    strokes.push_back({tool, color, width, {point}, {}});
    strokes.back().ink = ShapeStroke(tool, color, width, {point});
    drawing = true;
}

void Canvas::AddPoint(InputPoint point) {
    if (!drawing) {
        return;
    }
    Stroke& stroke = strokes.back();

    // Holding still adds nothing
    const InputPoint& last = stroke.input.back();
    if (std::hypot(point.x - last.x, point.y - last.y) < 1.0f) {
        return;
    }
    stroke.input.push_back(point);
    stroke.ink = ShapeStroke(stroke.tool, stroke.color, stroke.width,
                             stroke.input);
}

void Canvas::EndStroke() { drawing = false; }

static float DistanceToSegment(InputPoint p, const InkPoint& a,
                               const InkPoint& b) {
    float dx = b.x - a.x;
    float dy = b.y - a.y;
    float lengthSq = dx * dx + dy * dy;
    float t = lengthSq > 0.0f
                  ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / lengthSq,
                               0.0f, 1.0f)
                  : 0.0f;
    return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}

static bool Touches(const Stroke& stroke, InputPoint point, float radius) {
    const std::vector<InkPoint>& ink = stroke.ink;
    for (size_t i = 0; i < ink.size(); i++) {
        const InkPoint& next = ink[std::min(i + 1, ink.size() - 1)];
        if (DistanceToSegment(point, ink[i], next) <=
            radius + ink[i].width / 2) {
            return true;
        }
    }
    return false;
}

int Canvas::EraseAt(InputPoint point, float radius) {
    // TODO: record removals as undo actions
    size_t before = strokes.size();
    strokes.erase(std::remove_if(strokes.begin(), strokes.end(),
                                 [&](const Stroke& stroke) {
                                     return Touches(stroke, point, radius);
                                 }),
                  strokes.end());
    return static_cast<int>(before - strokes.size());
}
