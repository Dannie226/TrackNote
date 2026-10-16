#include "./Canvas.hpp"
#include "math/Vector2.hpp"
#include "undo/Action.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

static void Reshape(Stroke& stroke) {
    stroke.ink =
        ShapeStroke(stroke.tool, stroke.color, stroke.width, stroke.input);
    if (GetToolStyle(stroke.tool).grain) {
        stroke.grain = PencilGrain(stroke.ink);
    }
}

void Canvas::BeginStroke(Tool tool, Color color, float width, InputPoint point,
                         Camera& cam, Vector2 canvasSize) {
    Vector2 pt(point.x, point.y);

    pt.x /= canvasSize.x / 2;
    pt.y /= canvasSize.y / 2;

    pt -= Vector2(1.0);

    pt = cam.LocalToWorldSpace(pt);

    InputPoint mapped;
    mapped.x = pt.x;
    mapped.y = pt.y;

    strokes.push_back({tool, color, width, {mapped}, {}});
    Reshape(strokes.back());
    drawing = true;
}

void Canvas::AddPoint(InputPoint point, Camera& cam, Vector2 canvasSize) {
    if (!drawing) {
        return;
    }
    Stroke& stroke = strokes.back();

    Vector2 pt(point.x, point.y);

    pt.x /= canvasSize.x / 2;
    pt.y /= canvasSize.y / 2;

    pt -= Vector2(1.0);

    pt = cam.LocalToWorldSpace(pt);

    InputPoint mapped;
    mapped.x = pt.x;
    mapped.y = pt.y;

    // Holding still adds nothing
    const InputPoint& last = stroke.input.back();
    if (std::hypot(mapped.x - last.x, mapped.y - last.y) < 1.0f) {
        return;
    }
    stroke.input.push_back(mapped);
    Reshape(stroke);
}

void Canvas::EndStroke() {
    drawing = false;

    uint64_t strokeId = tree.GetItemID();

    std::vector<Vector2> points;

    Stroke& stroke = strokes.back();

    for (InputPoint p : stroke.input) {
        points.emplace_back(p.x, p.y);
    }

    size_t strokeInd = strokes.size() - 1;

    StrokeData d;
    d.strokeType = stroke.tool;
    d.strokeWidth = stroke.width;
    d.strokeColor = stroke.color;
    d.points = std::move(points);

    Action a(strokeId, std::move(d), 0, 0);
    stroke.itemId = strokeId;

    tree.AddAction(std::move(a));
    strokeIndices.emplace(strokeId, strokeInd);
}

constexpr float kMinShapeSize = 3.0f;

Stroke MakeShapeStroke(const ShapeParams& params) {
    Stroke stroke{Tool::Pen,
                  params.borderColor,
                  params.borderWidth,
                  ShapeOutline(params),
                  {},
                  params};
    stroke.ink =
        ShapeStroke(stroke.tool, stroke.color, stroke.width, stroke.input);
    return stroke;
}

void Canvas::RecordShape() {
    uint64_t shapeId = tree.GetItemID();
    ShapeData data{*strokes.back().shape};
    tree.AddAction(Action(shapeId, std::move(data), 0, 0));
    strokes.back().itemId = shapeId;
    strokeIndices.emplace(shapeId, strokes.size() - 1);
}

void Canvas::AddShape(const ShapeParams& params) {
    strokes.push_back(MakeShapeStroke(params));
    RecordShape();
}

void Canvas::BeginShape(const ShapeParams& base, InputPoint start) {
    shapeBase = base;
    shapeStart = start;
    strokes.push_back(MakeShapeStroke(ShapeFromDrag(base, start, start)));
    shaping = true;
}

void Canvas::DragShape(InputPoint point) {
    if (!shaping) {
        return;
    }
    strokes.back() =
        MakeShapeStroke(ShapeFromDrag(shapeBase, shapeStart, point));
}

void Canvas::EndShape() {
    if (!shaping) {
        return;
    }
    shaping = false;

    // A click without a drag places the shape the cue showed
    const ShapeParams& params = *strokes.back().shape;
    if (std::max(params.width, params.height) < kMinShapeSize) {
        ShapeParams placed = shapeBase;
        placed.x = shapeStart.x;
        placed.y = shapeStart.y;
        strokes.back() = MakeShapeStroke(placed);
    }
    RecordShape();
}

void Canvas::Clear() {
    strokes.clear();
    drawing = false;
    shaping = false;
}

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

static bool Inside(const std::vector<InkPoint>& outline, InputPoint p) {
    bool inside = false;
    for (size_t i = 0, j = outline.size() - 1; i < outline.size(); j = i++) {
        const InkPoint& a = outline[i];
        const InkPoint& b = outline[j];
        if ((a.y > p.y) != (b.y > p.y) &&
            p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) {
            inside = !inside;
        }
    }
    return inside;
}

static bool Touches(const Stroke& stroke, InputPoint point, float radius) {
    const std::vector<InkPoint>& ink = stroke.ink;
    // lets filled shape be erased from anywhere inside it
    if (stroke.shape && stroke.shape->filled && Inside(ink, point)) {
        return true;
    }
    for (size_t i = 0; i < ink.size(); i++) {
        const InkPoint& next = stroke.shape
                                   ? ink[(i + 1) % ink.size()]
                                   : ink[std::min(i + 1, ink.size() - 1)];
        if (DistanceToSegment(point, ink[i], next) <=
            radius + ink[i].width / 2) {
            return true;
        }
    }
    return false;
}

void Canvas::Undo() {
    if (tree.CanUndo()) {
        SharedRef<Action> a = tree.Undo();

        if (a->data.index() != 7) {
            size_t index = strokeIndices.at(a->itemId);

            strokes.erase(strokes.begin() + index);
        } else {
            auto p = deletedStrokes.find(a->itemId);
            Stroke s = (*p).second;
            deletedStrokes.erase(p);

            strokeIndices.emplace(s.itemId, strokes.size());
            strokes.push_back(s);
        }
    }
}

void Canvas::Redo() {
    if (tree.CanRedo()) {
        SharedRef<Action> a = tree.Redo();

        switch (a->data.index()) {
        case 0: {
            break;
        }

        case 1: {
            std::vector<InputPoint> pts;
            const StrokeData& d = std::get<1>(a->data);

            for (Vector2 v : d.points) {
                InputPoint p;
                p.x = v.x;
                p.y = v.y;

                pts.emplace_back(p);
            }

            Stroke s;
            s.tool = d.strokeType;
            s.color = d.strokeColor;
            s.input = std::move(pts);
            s.itemId = a->itemId;
            s.width = d.strokeWidth;

            strokes.push_back(s);
            // Without its ink the redone stroke has nothing to draw
            Reshape(strokes.back());
            break;
        }

        case 7: {
            size_t index = strokeIndices.at(a->itemId);

            deletedStrokes.emplace(a->itemId, *(strokes.begin() + index));
            strokes.erase(strokes.begin() + index);
            strokeIndices.erase(a->itemId);
            break;
        }

        case 9: {
            strokes.push_back(
                MakeShapeStroke(std::get<ShapeData>(a->data).params));
            strokes.back().itemId = a->itemId;
            break;
        }
        }
    }
}

int Canvas::EraseAt(InputPoint point, float radius) {
    // TODO: record removals as undo actions
    size_t before = strokes.size();

    strokes.erase(
        std::remove_if(strokes.begin(), strokes.end(),
                       [&](const Stroke& stroke) {
                           if (Touches(stroke, point, radius)) {
                               tree.AddAction(std::move(
                                   Action(stroke.itemId, DeleteData{}, 0, 0)));
                               deletedStrokes.emplace(stroke.itemId, stroke);
                               return true;
                           } else {
                               return false;
                           }
                       }),
        strokes.end());

    strokeIndices.clear();

    for (size_t i = 0; i < strokes.size(); i++) {
        strokeIndices[strokes[i].itemId] = i;
    }

    return static_cast<int>(before - strokes.size());
}
