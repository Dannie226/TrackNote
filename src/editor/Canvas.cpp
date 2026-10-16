#include "./Canvas.hpp"
#include "math/Vector2.hpp"
#include "undo/Action.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

constexpr float kTapDist = 8.0;
constexpr float kBoundsPadding = 4.0;

static void Reshape(Stroke& stroke) {
    stroke.ink =
        ShapeStroke(stroke.tool, stroke.color, stroke.width, stroke.input);
    if (GetToolStyle(stroke.tool).grain) {
        stroke.grain = PencilGrain(stroke.ink);
    }
}

static InputPoint LocalToWorld(InputPoint point, const Camera& camera, Vector2 canvasSize) {

    Vector2 pt(point.x, point.y);

    pt.x /= canvasSize.x / 2;
    pt.y /= canvasSize.y / 2;

    pt -= Vector2(1.0);

    pt = camera.LocalToWorldSpace(pt);

    InputPoint mapped;
    mapped.x = pt.x;
    mapped.y = pt.y;

    return mapped;

}

void Canvas::BeginStroke(Tool tool, Color color, float width, InputPoint point,
                         Camera& cam, Vector2 canvasSize) {
    Layer& layer = pages[curPage].layers[activeLayer()];

    if (!layer.visible) {

        return;

    }

    strokePage = curPage;
    strokeLayer = activeLayer();

    drawing = true;

    InputPoint mapped = LocalToWorld(point, cam, canvasSize);

    layer.strokes.push_back({tool, color, width, {mapped}, {}});
    Reshape(layer.strokes.back());
    drawing = true;

}

static std::vector<Stroke>& StrokesOf(std::vector<Page>& pages, int page, int layer) {

    return pages[page].layers[layer].strokes;

}

template <typename P> static bool PointInPolygon(const std::vector<P>& polygon, float x, float y) {

    bool inside = false;

    for (size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {

        const P& a = polygon[i];
        const P& b = polygon[j];

        if (((a.y > y) != (b.y > y)) &&
            ((x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x))) {

            inside = !inside;

        }

    }

    return inside;

}

// Insert points along long segments so no gap is wider than `step`
static std::vector<InputPoint> densify(const std::vector<InputPoint>& pts, float step) {

    std::vector<InputPoint> out;

    if (pts.empty()) {

        return out;

    }

    InputPoint first;

    first.x = pts[0].x;
    first.y = pts[0].y;
    out.push_back(first);

    for (size_t i = 1; i < pts.size(); i++) {

        const InputPoint& a = pts[i - 1];
        const InputPoint& b = pts[i];
        float dist = std::hypot(b.x - a.x, b.y - a.y);

        int n = std::max(1, static_cast<int>(std::ceil(dist / step)));

        for (int k = 1; k <= n; k++) {

            float t = static_cast<float>(k) / n;
            InputPoint p;
            p.x = a.x + (b.x - a.x) * t;
            p.y = a.y + (b.y - a.y) * t;
            out.push_back(p);

        }

    }

    return out;

}

Canvas::Canvas() {

    pages.push_back(makePage());

}

void Canvas::ResetInteraction() {

    clearSelection();
    drawing = false;
    shaping = false;

}

Page Canvas::makePage() {

    Page page;
    page.layers.push_back({"Layer 1", true, {}});
    return page;

}

void Canvas::AddPoint(InputPoint point, Camera& cam, Vector2 canvasSize) {
    if (!drawing) {
        return;
    }
    Stroke& stroke = StrokesOf(pages, strokePage, strokeLayer).back();

    InputPoint mapped = LocalToWorld(point, cam, canvasSize);

    const InputPoint& last = stroke.input.back();
    if (std::hypot(mapped.x - last.x, mapped.y - last.y) < 1.0) {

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
    Layer& layer = pages[curPage].layers[activeLayer()];

    if (!layer.visible) {

        return;

    }

    layer.strokes.push_back(MakeShapeStroke(params));

    strokes.push_back(MakeShapeStroke(params));
    RecordShape();
}

void Canvas::BeginShape(const ShapeParams& base, InputPoint start) {
    Layer& layer = pages[curPage].layers[activeLayer()];

    if (!layer.visible) {

        return;

    }

    strokePage = curPage;
    strokeLayer = activeLayer();

    shapeBase = base;
    shapeStart = start;
    layer.strokes.push_back(MakeShapeStroke(ShapeFromDrag(base, start, start)));
    shaping = true;

}

void Canvas::DragShape(InputPoint point) {

    if (!shaping) {

        return;

    }

    StrokesOf(pages, strokePage, strokeLayer).back() = MakeShapeStroke(ShapeFromDrag(shapeBase, shapeStart, point));
}

void Canvas::EndShape() {

    if (!shaping) {

        return;

    }

    shaping = false;

    Stroke& stroke = StrokesOf(pages, strokePage, strokeLayer).back();

    // A click without a drag places the shape the cue showed
    const ShapeParams& params = *stroke.shape;

    if (std::max(params.width, params.height) < kMinShapeSize) {

        ShapeParams placed = shapeBase;
        placed.x = shapeStart.x;
        placed.y = shapeStart.y;
        stroke = MakeShapeStroke(placed);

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

static bool Touches(const Stroke& stroke, InputPoint point, float radius) {
    const std::vector<InkPoint>& ink = stroke.ink;
    // lets filled shape be erased from anywhere inside it
    if (stroke.shape && stroke.shape->filled && PointInPolygon(ink, point.x, point.y)) {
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
    // TODO: record removals as undo actions
    std::vector<Stroke>& strokes = StrokesOf(pages, curPage, activeLayer());
    size_t before = strokes.size();
    strokes.erase(std::remove_if(strokes.begin(), strokes.end(),
                                 [&](const Stroke& stroke) {
                                     return Touches(stroke, point, radius);
                                 }),
                  strokes.end());
    int remove = static_cast<int>(before - strokes.size());

    if (remove > 0) {

        clearSelection();

    }

    return remove;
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

void Canvas::TranslateStroke(Stroke& stroke, float dx, float dy) {

    for (InputPoint& p : stroke.input) {

        p.x += dx;
        p.y += dy;

    }

    for (InkPoint& p : stroke.ink) {

        p.x += dx;
        p.y += dy;

    }

    for (InkPoint& p : stroke.grain) {

        p.x += dx;
        p.y += dy;

    }

    if (stroke.shape) {

        stroke.shape->x += dx;
        stroke.shape->y += dy;

    }

}

bool Canvas::selectionBounds(Rect& r) const {

    const std::vector<Stroke>& strokes = GetStrokes();

    bool first = true;

    for (int i : selected) {

        if (i < 0 || i >= static_cast<int>(strokes.size())) {

            continue;

        }

        for (const InkPoint& p : strokes[i].ink) {

            float pad = p.width / 2 + kBoundsPadding;

            if (first) {

                r = {p.x - pad, p.y - pad, p.x + pad, p.y + pad};
                first = false;

            } else {

                r.x0 = std::min(r.x0, p.x - pad);
                r.x1 = std::max(r.x1, p.x + pad);
                r.y0 = std::min(r.y0, p.y - pad);
                r.y1 = std::max(r.y1, p.y + pad);

            }

        }

    }

    return !first;

}

void Canvas::beginSelect(InputPoint point) {

    if (!pages[curPage].layers[activeLayer()].visible) {

        return;

    }

    lastPtr = point;

    Rect box;

    if (selectionBounds(box) && point.x >=  box.x0 && point.x <= box.x1 && point.y >=  box.y0 && point.y <= box.y1) {

        moving = true;

    } else {

        clearSelection();
        lasso.push_back(point);
        lassoing = true;

    }

}

void Canvas::dragSelect(InputPoint point) {

    if (moving) {

        std::vector<Stroke>& strokes = StrokesOf(pages, curPage, activeLayer());

        for (int i : selected) {

            if (i >= 0 && i < static_cast<int>(strokes.size())) {

                TranslateStroke(strokes[i], point.x - lastPtr.x, point.y - lastPtr.y);

            }

        }

    } else if (lassoing) {

        lasso.push_back(point);

    }

    lastPtr = point;

}

void Canvas::endSelect() {

    if (lassoing) {

        FinishLasso();

    }

    lassoing = false;
    moving = false;

}

void Canvas::FinishLasso() {

    selected.clear();

    if (!lasso.empty()) {

        float maxMove = 0;

        for (const InputPoint& p : lasso) {

            maxMove = std::max(maxMove, std::hypot(p.x - lasso[0].x, p.y - lasso[0].y));

        }

        if (maxMove < kTapDist) {

            anchor = lasso[0];
            anchorSet = true;
            lasso.clear();
            return;

        }

    }

    if (lasso.size() >= 3) {

        const std::vector<Stroke>& strokes = GetStrokes();

        for (int i = 0; i < static_cast<int>(strokes.size()); i++) {

            std::vector<InputPoint> pts = densify(strokes[i].input, 4.0);

            if (pts.empty()) {

                continue;

            }

            int inside = 0;

            for (const InputPoint& p : pts) {

                if (PointInPolygon(lasso, p.x, p.y)) {

                    inside++;

                }

            }

            if (inside * 2 >= static_cast<int>(pts.size())) {

                selected.push_back(i);

            }

        }

    }

    lasso.clear();

}

void Canvas::copySelection() {

    if (selected.empty()) {

        return;

    }

    const std::vector<Stroke>& strokes = GetStrokes();
    clipboard.clear();

    for (int i : selected) {

        if (i >= 0 && i < static_cast<int>(strokes.size())) {

            clipboard.push_back(strokes[i]);

        }

    }

    pasteCount = 1;

}

void Canvas::cutSelection() {

    if (selected.empty()) {

        return;

    }

    copySelection();
    deleteSelection();
    pasteCount = 0;

}

void Canvas::deleteSelection() {

    std::vector<Stroke>& strokes = StrokesOf(pages, curPage, activeLayer());

    for (int k = static_cast<int>(selected.size()) - 1; k >= 0; k--) {

        if (selected[k] >= 0 && selected[k] < static_cast<int>(strokes.size())) {

            strokes.erase(strokes.begin() + selected[k]);

        }

    }

    selected.clear();

}

void Canvas::pasteClipboard() {

    if (clipboard.empty()) {

        return;

    }

    Layer& layer = pages[curPage].layers[activeLayer()];

    if (!layer.visible) {

        return;

    }

    float offX = 0.0;
    float offY = 0.0;

    if (anchorSet) {

        // set the clipboard bound centered around the anchor
        float x0 = 1e9f;
        float y0 = 1e9f;
        float x1 = -1e9f;
        float y1 = -1e9f;

        for (const Stroke& s : clipboard) {

            for (const InkPoint& p : s.ink) {

                x0 = std::min(x0,p.x);
                y0 = std::min(y0,p.y);
                x1 = std::max(x1,p.x);
                y1 = std::max(y1,p.y);

            }

        }

        offX = anchor.x - (x0 + x1) / 2.0;
        offY = anchor.y - (y0 + y1) / 2.0;
        anchorSet = false;

    } else {

        offX = offY = 20 * pasteCount;

    }

    selected.clear();

    for (Stroke s : clipboard) {

        TranslateStroke(s, offX, offY);
        layer.strokes.push_back(std::move(s));
        selected.push_back(static_cast<int>(layer.strokes.size()) - 1);

    }

}

void Canvas::clearSelection() {

    selected.clear();
    lasso.clear();
    lassoing = false;
    moving = false;
    anchorSet = false;

}

void Canvas::newPage() {

    ResetInteraction();
    pages.push_back(makePage());
    curPage = static_cast<int>(pages.size()) - 1;

}

void Canvas::deletePage(int i) {

    if (static_cast<int>(pages.size()) <= 1 || i < 0 || i >= static_cast<int>(pages.size())) {

        return;

    }

    ResetInteraction();
    pages.erase(pages.begin() + i);

    if (curPage > i) {

        curPage--;

    } else if (curPage >= static_cast<int>(pages.size())) {

        curPage = static_cast<int>(pages.size()) - 1;

    }

}

void Canvas::nextPage() {
    if (curPage + 1 < static_cast<int>(pages.size())) {
        ResetInteraction();
        curPage++;
    }
}

void Canvas::prevPage() {
    if (curPage > 0) {
        ResetInteraction();
        curPage--;
    }
}

// ---- layers ----

void Canvas::addLayer() {

    ResetInteraction();
    Page& page = pages[curPage];
    page.layers.push_back(
        {"Layer " + std::to_string(page.layers.size() + 1), true, {}});
    page.activeLayer = static_cast<int>(page.layers.size()) - 1;

}

void Canvas::deleteLayer(int i) {

    Page& page = pages[curPage];
    if (page.layers.size() <= 1 || i < 0 || i >= static_cast<int>(page.layers.size())) {

        return;   // keep at least one layer

    }

    ResetInteraction();
    page.layers.erase(page.layers.begin() + i);

    if (i < page.activeLayer) {

        page.activeLayer--;

    }

    page.activeLayer = std::min(page.activeLayer, static_cast<int>(page.layers.size()) - 1);

}

void Canvas::moveLayer(int i, int dir) {
    Page& page = pages[curPage];
    int j = i + dir;
    int count = static_cast<int>(page.layers.size());

    if (i < 0 || j < 0 || i >= count || j >= count) {

        return;

    }

    ResetInteraction();
    std::swap(page.layers[i], page.layers[j]);

    if (page.activeLayer == i) {

        page.activeLayer = j;

    } else if (page.activeLayer == j) {

        page.activeLayer = i;

    }
}

void Canvas::setActiveLayer(int i) {

    Page& page = pages[curPage];
    if (i < 0 || i >= static_cast<int>(page.layers.size()) || i == page.activeLayer) {

        return;   // clicking the active layer shouldn't drop the selection

    }
    ResetInteraction();
    page.activeLayer = i;

}