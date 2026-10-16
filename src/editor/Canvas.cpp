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

    StrokeData d;
    d.strokeType = stroke.tool;
    d.strokeWidth = stroke.width;
    d.strokeColor = stroke.color;
    d.points = std::move(points);

    Action a(strokeId, std::move(d), 0, 0);
    stroke.id = strokeId;

    tree.AddAction(std::move(a));
    strokes.back().id = strokeId;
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
    strokes.back().id = shapeId;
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
    erasing.clear();
    erased.clear();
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

void Canvas::Remove(uint64_t id) {
    auto it = std::find_if(strokes.begin(), strokes.end(),
                           [&](const Stroke& s) { return s.id == id; });
    if (it != strokes.end()) {
        strokes.erase(it);
    }
}

// Ids grow with each new item, so the drawing order is the id order
void Canvas::Restore(uint64_t id) {
    auto it = erased.find(id);
    if (it == erased.end()) {
        return;
    }
    auto at = std::find_if(strokes.begin(), strokes.end(),
                           [&](const Stroke& s) { return s.id > id; });
    strokes.insert(at, std::move(it->second));
    erased.erase(it);
}

void Canvas::UndoAction(const Action& a) {
    switch (a.data.index()) {
    case 1:
    case 9:
        Remove(a.itemId);
        break;

    case 7:
        Restore(a.itemId);
        break;

    case 8: {
        const auto& actions = std::get<GroupData>(a.data).actions;
        for (auto it = actions.rbegin(); it != actions.rend(); ++it) {
            UndoAction(*it);
        }
        break;
    }

    default:
        break;
    }
}

void Canvas::RedoAction(const Action& a) {
    switch (a.data.index()) {
    case 1: {
        std::vector<InputPoint> pts;
        const StrokeData& d = std::get<1>(a.data);

        for (Vector2 v : d.points) {
            InputPoint p;
            p.x = v.x;
            p.y = v.y;

            pts.emplace_back(p);
        }

        strokes.push_back(
            {d.strokeType, d.strokeColor, (float)d.strokeWidth, pts, {}});
        // Without its ink the redone stroke has nothing to draw
        Reshape(strokes.back());
        strokes.back().id = a.itemId;
        break;
    }

    case 9: {
        strokes.push_back(MakeShapeStroke(std::get<ShapeData>(a.data).params));
        strokes.back().id = a.itemId;
        break;
    }

    case 7: {
        auto it = std::find_if(strokes.begin(), strokes.end(),
                               [&](auto& s) { return s.id == a.itemId; });
        if (it != strokes.end()) {
            erased[a.itemId] = std::move(*it);
            strokes.erase(it);
        }
        break;
    }

    case 8:
        for (const Action& child : std::get<GroupData>(a.data).actions) {
            RedoAction(child);
        }
        break;

    default:
        break;
    }
}

void Canvas::Undo() {
    EndErase();
    if (tree.CanUndo()) {
        UndoAction(*tree.Undo());
    }
}

void Canvas::Redo() {
    EndErase();
    if (tree.CanRedo()) {
        RedoAction(*tree.Redo());
    }
}

void Canvas::Replay() {
    strokes.clear();
    erased.clear();
    tree.TraverseCurrentTree(
        [&](SharedRef<UndoTree::Node> n, size_t) { RedoAction(*n->action); });
}

void Canvas::GoTo(const SharedRef<UndoTree::Node>& node) {
    EndErase();
    std::vector<SharedRef<Action>> undos, redos;
    tree.GotoNode(node, undos, redos);

    for (const SharedRef<Action>& a : undos) {
        UndoAction(*a);
    }
    for (const SharedRef<Action>& a : redos) {
        RedoAction(*a);
    }
}

int Canvas::EraseAt(InputPoint point, float radius) {
    auto hit = std::stable_partition(
        strokes.begin(), strokes.end(),
        [&](const Stroke& s) { return !Touches(s, point, radius); });
    int count = static_cast<int>(strokes.end() - hit);
    for (auto it = hit; it != strokes.end(); ++it) {
        erasing.emplace_back(it->id, DeleteData{}, 0, 0);
        erased[it->id] = std::move(*it);
    }
    strokes.erase(hit, strokes.end());
    return count;
}

void Canvas::EndErase() {
    if (erasing.size() == 1) {
        tree.AddAction(std::move(erasing.front()));
    } else if (erasing.size() > 1) {
        GroupData group;
        group.actions = std::move(erasing);
        tree.AddAction(Action(0, std::move(group), 0, 0));
    }
    erasing.clear();
}
