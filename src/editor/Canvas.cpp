#include "./Canvas.hpp"
#include "math/Vector2.hpp"
#include "undo/Action.hpp"

#include <algorithm>
#include <cmath>
#include <random>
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

static InputPoint LocalToWorld(InputPoint point, const Camera& camera,
                               Vector2 canvasSize) {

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
    strokeStartMs = timeSource ? timeSource() : -1;

    InputPoint mapped = LocalToWorld(point, cam, canvasSize);

    layer.strokes.push_back({tool, color, width, {mapped}, {}});
    Reshape(layer.strokes.back());
    drawing = true;
}

static std::vector<Stroke>& StrokesOf(std::vector<Page>& pages, int page,
                                      int layer) {

    return pages[page].layers[layer].strokes;
}

template <typename P>
static bool PointInPolygon(const std::vector<P>& polygon, float x, float y) {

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
static std::vector<InputPoint> densify(const std::vector<InputPoint>& pts,
                                       float step) {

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

Canvas::Canvas() { pages.push_back(makePage()); }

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
    if (!drawing) {
        return;
    }
    drawing = false;

    uint64_t strokeId = tree.GetItemID();
    Stroke& stroke = StrokesOf(pages, strokePage, strokeLayer).back();

    std::vector<Vector2> points;
    for (InputPoint p : stroke.input) {
        points.emplace_back(p.x, p.y);
    }

    StrokeData d;
    d.strokeType = stroke.tool;
    d.strokeWidth = stroke.width;
    d.strokeColor = stroke.color;
    d.points = std::move(points);

    stroke.id = strokeId;
    where[strokeId] = {strokePage, strokeLayer};
    Mark(strokeId, strokeStartMs);
    strokeStartMs = -1;
    Record(Action(strokeId, std::move(d), strokePage, strokeLayer));
}

bool Canvas::AddStroke(Tool tool, Color color, float width,
                       const std::vector<InputPoint>& points) {
    Layer& layer = pages[curPage].layers[activeLayer()];
    if (!layer.visible || points.empty() || drawing || shaping) {
        return false;
    }
    strokePage = curPage;
    strokeLayer = activeLayer();
    layer.strokes.push_back({tool, color, width, points, {}});
    Reshape(layer.strokes.back());
    strokeStartMs = timeSource ? timeSource() : -1;
    // EndStroke records whatever stroke is being drawn
    drawing = true;
    EndStroke();
    return true;
}

void Canvas::Record(Action action) {
    if (action.pageNumber < pages.size()) {
        const auto& page = pages[action.pageNumber];
        action.collaborationPage = page.collaborationId;
        if (action.layerNumber < page.layers.size())
            action.collaborationLayer =
                page.layers[action.layerNumber].collaborationId;
    }
    if (grouping) {
        grouped.push_back(std::move(action));
    } else {
        tree.AddAction(std::move(action));
    }
}

void Canvas::BeginGroup() {
    EndErase();
    grouping = true;
}

void Canvas::EndGroup() {
    grouping = false;
    if (grouped.size() == 1) {
        tree.AddAction(std::move(grouped.front()));
    } else if (grouped.size() > 1) {
        GroupData group;
        group.actions = std::move(grouped);
        tree.AddAction(Action(0, std::move(group), 0, 0));
    }
    grouped.clear();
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
    Stroke& shape = StrokesOf(pages, strokePage, strokeLayer).back();
    uint64_t shapeId = tree.GetItemID();
    ShapeData data{*shape.shape};
    shape.id = shapeId;
    Mark(shapeId, strokeStartMs);
    strokeStartMs = -1;
    where[shapeId] = {strokePage, strokeLayer};
    Record(Action(shapeId, std::move(data), strokePage, strokeLayer));
}

bool Canvas::AddShape(const ShapeParams& params) {

    Layer& layer = pages[curPage].layers[activeLayer()];

    if (!layer.visible) {

        return false;
    }

    strokePage = curPage;
    strokeLayer = activeLayer();
    strokeStartMs = timeSource ? timeSource() : -1;
    layer.strokes.push_back(MakeShapeStroke(params));
    RecordShape();
    return true;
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
    strokeStartMs = timeSource ? timeSource() : -1;
    layer.strokes.push_back(MakeShapeStroke(ShapeFromDrag(base, start, start)));
    shaping = true;
}

void Canvas::DragShape(InputPoint point) {

    if (!shaping) {

        return;
    }

    StrokesOf(pages, strokePage, strokeLayer).back() =
        MakeShapeStroke(ShapeFromDrag(shapeBase, shapeStart, point));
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

    for (Page& page : pages) {

        for (Layer& layer : page.layers) {

            layer.strokes.clear();
        }
    }
    erasing.clear();
    erased.clear();
    where.clear();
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
    if (stroke.shape && stroke.shape->filled &&
        PointInPolygon(ink, point.x, point.y)) {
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

Layer& Canvas::LayerFor(uint64_t id) {
    auto it = where.find(id);
    int p = 0, l = 0;
    if (it != where.end()) {
        p = it->second.page;
        l = it->second.layer;
    }
    if (p < 0 || p >= (int)pages.size())
        p = 0;
    if (l < 0 || l >= (int)pages[p].layers.size())
        l = 0;
    return pages[p].layers[l];
}

void Canvas::Remove(uint64_t id) {
    for (Page& page : pages) {

        for (Layer& layer : page.layers) {

            auto it = std::find_if(layer.strokes.begin(), layer.strokes.end(),
                                   [&](const Stroke& s) { return s.id == id; });

            if (it != layer.strokes.end()) {

                layer.strokes.erase(it);
                return;
            }
        }
    }
}

// Ids grow with each new item, so the drawing order is the id order
void Canvas::Restore(uint64_t id) {
    if (FindStroke(id))
        return;
    auto it = erased.find(id);
    if (it == erased.end()) {
        return;
    }
    auto location = where.find(id);
    if (location != where.end() &&
        (location->second.page < 0 || location->second.layer < 0))
        return;
    std::vector<Stroke>& list = LayerFor(id).strokes;
    auto at = std::find_if(list.begin(), list.end(),
                           [&](const Stroke& s) { return s.id > id; });
    list.insert(at, std::move(it->second));
    erased.erase(it);
}

static TextBoxState StateOf(const TextBox& box) {
    return {Vector2(box.x, box.y), box.width, box.size, box.fixedWidth,
            box.text};
}

void Canvas::RecordTextBox(int page, const TextBox& before,
                           const TextBox& after) {
    TextBoxData d{StateOf(before), StateOf(after)};
    const TextBoxState& a = d.before;
    const TextBoxState& b = d.after;
    if (a.position == b.position && a.width == b.width && a.size == b.size &&
        a.fixedWidth == b.fixedWidth && a.text == b.text) {
        return;
    }
    where[before.id] = {page, -2};
    Record(Action(before.id, std::move(d), page, 0));

    if (timeSource && times.count(before.id) == 0) {

        Mark(before.id, timeSource());
    }
    tree.AddAction(Action(before.id, std::move(d), page, 0));
}

// Ids grow with each new item, so boxes stay in the order they were made.
// A note's pages aren't saved, so a box on a later page adds pages
void Canvas::SetTextBox(uint64_t id, int page, const TextBoxState& state) {
    auto location = where.find(id);
    if (location != where.end())
        page = location->second.page;
    if (page < 0)
        return;
    where[id] = {page, -2};
    while (static_cast<int>(pages.size()) <= page) {
        pages.push_back(makePage());
    }
    std::vector<TextBox>& boxes = pages[page].textBoxes;
    auto it = std::find_if(boxes.begin(), boxes.end(),
                           [&](const TextBox& b) { return b.id >= id; });
    bool found = it != boxes.end() && it->id == id;
    if (state.text.empty()) {
        if (found) {
            boxes.erase(it);
        }
        return;
    }
    TextBox box{static_cast<float>(state.position.x),
                static_cast<float>(state.position.y),
                static_cast<float>(state.width),
                static_cast<float>(state.size),
                state.text,
                state.fixedWidth,
                id};
    if (found) {
        *it = std::move(box);
    } else {
        boxes.insert(it, std::move(box));
    }
}

void Canvas::CopyDocumentFrom(const Canvas& source, bool preserveView) {
    int oldPage = curPage;
    uint64_t oldPageId = pages[curPage].collaborationId;
    std::map<uint64_t, uint64_t> active;
    if (preserveView)
        for (const auto& page : pages)
            if (page.collaborationId)
                active[page.collaborationId] =
                    page.layers[page.activeLayer].collaborationId;
    ResetInteraction();
    pages = source.pages;
    int retainedPage = preserveView && oldPageId ? FindPage(oldPageId) : -1;
    curPage = retainedPage >= 0
                  ? retainedPage
                  : std::min(preserveView ? oldPage : source.curPage,
                             pageCount() - 1);
    for (int i = 0; i < pageCount(); ++i) {
        auto it = active.find(pages[i].collaborationId);
        if (it != active.end()) {
            int layer = FindLayer(i, it->second);
            if (layer >= 0)
                pages[i].activeLayer = layer;
        }
    }
    where = source.where;
    erased = source.erased;
    erasing.clear();
    saved = tree.CopyFrom(source.tree, source.saved);
    commentBoard.CopyFrom(source.commentBoard);
    structureRevision = source.structureRevision;
    savedStructure = source.savedStructure;
}

Action Canvas::InvertAction(const Action& action) const {
    const auto id = action.itemId;
    const auto page = action.pageNumber;
    const auto layer = action.layerNumber;
    if (std::holds_alternative<StrokeData>(action.data) ||
        std::holds_alternative<ShapeData>(action.data))
        return Action(id, DeleteData{}, page, layer);
    if (const auto* move = std::get_if<MoveData>(&action.data))
        return Action(
            id,
            MoveData{Vector2(-move->positionDelta.x, -move->positionDelta.y)},
            page, layer);
    if (const auto* text = std::get_if<TextBoxData>(&action.data))
        return Action(id, TextBoxData{text->after, text->before}, page, layer);
    if (const auto* group = std::get_if<GroupData>(&action.data)) {
        GroupData inverse;
        for (auto it = group->actions.rbegin(); it != group->actions.rend();
             ++it)
            inverse.actions.push_back(InvertAction(*it));
        return Action(0, std::move(inverse), page, layer);
    }
    if (std::holds_alternative<DeleteData>(action.data)) {
        const auto stroke = erased.find(id);
        const auto location = where.find(id);
        if (stroke != erased.end() && location != where.end() &&
            location->second.page >= 0 && location->second.layer >= 0) {
            const auto& item = stroke->second;
            const auto loc = location->second;
            if (item.shape)
                return Action(id, ShapeData{*item.shape}, loc.page, loc.layer);
            StrokeData data{item.width, {}, item.color, item.tool};
            for (const auto point : item.input)
                data.points.emplace_back(point.x, point.y);
            return Action(id, std::move(data), loc.page, loc.layer);
        }
    }
    return Action(0, std::monostate{}, 0, 0);
}

void Canvas::ApplyRemoteHistory(UndoTree::ChangeKind kind, Action action) {
    if (kind == UndoTree::ChangeKind::Undo)
        action = InvertAction(action);
    if (std::holds_alternative<std::monostate>(action.data))
        return;
    RedoAction(action);
    tree.AddAction(std::move(action));
}

Stroke* Canvas::FindStroke(uint64_t id) {
    auto& strokes = LayerFor(id).strokes;
    auto found =
        std::find_if(strokes.begin(), strokes.end(),
                     [id](const Stroke& stroke) { return stroke.id == id; });
    return found == strokes.end() ? nullptr : &*found;
}

void Canvas::UndoAction(const Action& a) {
    switch (a.data.index()) {
    case 1:
    case 9:
        Remove(a.itemId);
        break;

    case 4:
        if (auto* stroke = FindStroke(a.itemId)) {
            const auto delta = std::get<MoveData>(a.data).positionDelta;
            TranslateStroke(*stroke, -delta.x, -delta.y);
        }
        break;
    case 7:
        Restore(a.itemId);
        break;

    case 8: {
        const auto& actions = std::get<GroupData>(a.data).actions;
        for (auto it = actions.rbegin(); it != actions.rend(); ++it)
            UndoAction(*it);
        break;
    }

    case 10:
        SetTextBox(a.itemId, a.pageNumber,
                   std::get<TextBoxData>(a.data).before);
        break;

    default:
        break;
    }
}

void Canvas::RedoAction(const Action& a) {
    // A loaded tree has no in-memory location map. Reconstruct it from
    // the action before replaying a newly created stroke or shape.
    if ((a.data.index() == 1 || a.data.index() == 9) &&
        where.find(a.itemId) == where.end()) {
        while (pages.size() <= a.pageNumber)
            pages.push_back(makePage());
        auto& layers = pages[a.pageNumber].layers;
        while (layers.size() <= a.layerNumber)
            layers.push_back(
                {"Layer " + std::to_string(layers.size() + 1), true, {}});
        where[a.itemId] = {static_cast<int>(a.pageNumber),
                           static_cast<int>(a.layerNumber)};
    }
    if (a.data.index() == 1 || a.data.index() == 9) {
        const auto loc = where.at(a.itemId);
        if (loc.page < 0 || loc.layer < 0 || FindStroke(a.itemId))
            return;
    }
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
        std::vector<Stroke>& list = LayerFor(a.itemId).strokes;
        list.push_back(
            {d.strokeType, d.strokeColor, (float)d.strokeWidth, pts, {}});
        Reshape(list.back()); // without its ink the redone stroke has nothing
                              // to draw
        list.back().id = a.itemId;
        erased.erase(a.itemId);
        break;
    }

    case 9: {
        std::vector<Stroke>& list = LayerFor(a.itemId).strokes;
        list.push_back(MakeShapeStroke(std::get<ShapeData>(a.data).params));
        list.back().id = a.itemId;
        erased.erase(a.itemId);
        break;
    }

    case 4:
        if (auto* stroke = FindStroke(a.itemId)) {
            const auto delta = std::get<MoveData>(a.data).positionDelta;
            TranslateStroke(*stroke, delta.x, delta.y);
        }
        break;
    case 7: {
        std::vector<Stroke>& list = LayerFor(a.itemId).strokes;
        auto it = std::find_if(list.begin(), list.end(), [&](const Stroke& s) {
            return s.id == a.itemId;
        });
        if (it != list.end()) {
            erased[a.itemId] = std::move(*it);
            list.erase(it);
        }
        break;
    }

    case 8: {
        for (const auto& child : std::get<GroupData>(a.data).actions)
            RedoAction(child);
        break;
    }

    case 10:
        SetTextBox(a.itemId, a.pageNumber, std::get<TextBoxData>(a.data).after);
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

void Canvas::CaptureLayout() {
    tree.layout.clear();
    tree.layoutLocations.clear();
    for (const auto& [id, loc] : where)
        tree.layoutLocations.push_back({id, loc.page, loc.layer});
    for (const auto& page : pages) {
        UndoTree::PageLayout layout;
        layout.id = page.collaborationId;
        for (const auto& layer : page.layers) {
            UndoTree::LayerLayout item{
                layer.name, layer.visible, {}, layer.collaborationId};
            for (const auto& stroke : layer.strokes)
                item.strokes.push_back(stroke.id);
            layout.layers.push_back(std::move(item));
        }
        for (const auto& box : page.textBoxes)
            layout.textBoxes.push_back(box.id);
        tree.layout.push_back(std::move(layout));
    }
}

void Canvas::Replay() {
    pages.assign(1, makePage());
    curPage = 0;
    where.clear();
    for (Page& page : pages) {
        for (Layer& layer : page.layers)
            layer.strokes.clear();
        page.textBoxes.clear();
    }
    erased.clear();
    tree.TraverseCurrentTree(
        [&](SharedRef<UndoTree::Node> n, size_t) { RedoAction(*n->action); });
    if (tree.layout.empty())
        return;

    std::map<uint64_t, Stroke> strokes;
    std::map<uint64_t, TextBox> boxes;
    for (auto& page : pages) {
        for (auto& layer : page.layers)
            for (auto& stroke : layer.strokes)
                strokes.emplace(stroke.id, std::move(stroke));
        for (auto& box : page.textBoxes)
            boxes.emplace(box.id, std::move(box));
    }
    for (const auto& entry : strokes)
        where[entry.first] = {-1, -1};
    for (const auto& entry : boxes)
        where[entry.first] = {-1, -2};
    pages.clear();
    for (const auto& layout : tree.layout) {
        Page page;
        page.collaborationId = layout.id;
        for (const auto& spec : layout.layers) {
            Layer layer{spec.name, spec.visible, {}, spec.id};
            for (uint64_t id : spec.strokes) {
                auto it = strokes.find(id);
                if (it == strokes.end())
                    continue;
                where[id] = {static_cast<int>(pages.size()),
                             static_cast<int>(page.layers.size())};
                layer.strokes.push_back(std::move(it->second));
                strokes.erase(it);
            }
            page.layers.push_back(std::move(layer));
        }
        for (uint64_t id : layout.textBoxes) {
            auto it = boxes.find(id);
            if (it == boxes.end())
                continue;
            where[id] = {static_cast<int>(pages.size()), -2};
            page.textBoxes.push_back(std::move(it->second));
            boxes.erase(it);
        }
        pages.push_back(std::move(page));
    }
    for (const auto& loc : tree.layoutLocations)
        where[loc.id] = {loc.page, loc.layer};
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
    std::vector<Stroke>& list = StrokesOf(pages, curPage, activeLayer());

    auto hit =
        std::stable_partition(list.begin(), list.end(), [&](const Stroke& s) {
            return !Touches(s, point, radius);
        });
    int count = static_cast<int>(list.end() - hit);

    for (auto it = hit; it != list.end(); ++it) {
        erasing.emplace_back(it->id, DeleteData{}, 0, 0);
        where[it->id] = {curPage, activeLayer()};
        erased[it->id] = std::move(*it);
    }
    list.erase(hit, list.end());

    if (count > 0) {
        clearSelection();
    }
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

    if (selectionBounds(box) && point.x >= box.x0 && point.x <= box.x1 &&
        point.y >= box.y0 && point.y <= box.y1) {

        moving = true;
        selectionDelta = Vector2(0, 0);

    } else {

        clearSelection();
        lasso.push_back(point);
        lassoing = true;
    }
}

void Canvas::dragSelect(InputPoint point) {

    if (moving) {
        selectionDelta += Vector2(point.x - lastPtr.x, point.y - lastPtr.y);

        std::vector<Stroke>& strokes = StrokesOf(pages, curPage, activeLayer());

        for (int i : selected) {

            if (i >= 0 && i < static_cast<int>(strokes.size())) {

                TranslateStroke(strokes[i], point.x - lastPtr.x,
                                point.y - lastPtr.y);
            }
        }

    } else if (lassoing) {

        lasso.push_back(point);
    }

    lastPtr = point;
}

void Canvas::endSelect() {
    if (moving && !(selectionDelta == Vector2(0, 0))) {
        BeginGroup();
        for (int index : selected) {
            const auto& strokes = GetStrokes();
            if (index >= 0 && index < static_cast<int>(strokes.size()))
                Record(Action(strokes[index].id, MoveData{selectionDelta},
                              curPage, activeLayer()));
        }
        EndGroup();
    }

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

            maxMove = std::max(maxMove,
                               std::hypot(p.x - lasso[0].x, p.y - lasso[0].y));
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

        if (selected[k] >= 0 &&
            selected[k] < static_cast<int>(strokes.size())) {

            auto& stroke = strokes[selected[k]];
            erasing.emplace_back(stroke.id, DeleteData{}, curPage,
                                 activeLayer());
            erased[stroke.id] = std::move(stroke);
            strokes.erase(strokes.begin() + selected[k]);
        }
    }

    selected.clear();
    EndErase();
}

Canvas::RemovedStrokes Canvas::TakeSelection() {
    RemovedStrokes out;
    out.page = curPage;
    out.layer = activeLayer();
    std::vector<Stroke>& strokes = StrokesOf(pages, curPage, out.layer);

    std::vector<int> chosen = selected;
    std::sort(chosen.begin(), chosen.end());
    for (int i : chosen) {
        if (i >= 0 && i < static_cast<int>(strokes.size()))
            out.strokes.push_back(strokes[i]);
    }
    for (int k = static_cast<int>(chosen.size()) - 1; k >= 0; k--) {
        if (chosen[k] >= 0 && chosen[k] < static_cast<int>(strokes.size()))
            strokes.erase(strokes.begin() + chosen[k]);
    }
    selected.clear();
    return out;
}

void Canvas::PutBack(const RemovedStrokes& removed) {
    if (removed.page < 0 || removed.page >= static_cast<int>(pages.size()))
        return;
    if (removed.layer < 0 ||
        removed.layer >= static_cast<int>(pages[removed.page].layers.size()))
        return;
    std::vector<Stroke>& strokes =
        StrokesOf(pages, removed.page, removed.layer);
    for (const Stroke& s : removed.strokes)
        strokes.push_back(s);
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

                x0 = std::min(x0, p.x);
                y0 = std::min(y0, p.y);
                x1 = std::max(x1, p.x);
                y1 = std::max(y1, p.y);
            }
        }

        offX = anchor.x - (x0 + x1) / 2.0;
        offY = anchor.y - (y0 + y1) / 2.0;
        anchorSet = false;

    } else {

        offX = offY = 20 * pasteCount;
    }

    selected.clear();

    BeginGroup();
    for (Stroke s : clipboard) {

        TranslateStroke(s, offX, offY);
        if (s.shape)
            AddShape(*s.shape);
        else
            AddStroke(s.tool, s.color, s.width, s.input);
        selected.push_back(static_cast<int>(layer.strokes.size()) - 1);
    }
    EndGroup();
}

void Canvas::clearSelection() {

    selected.clear();
    lasso.clear();
    lassoing = false;
    moving = false;
    anchorSet = false;
}

namespace {
uint64_t NewLayoutId() {
    static thread_local std::mt19937_64 random(std::random_device{}());
    return random() | (uint64_t{1} << 63);
}
} // namespace

void Canvas::InitializeCollaborationLayout() {
    uint64_t nextPage = 1;
    for (auto& page : pages) {
        if (!page.collaborationId) {
            while (FindPage(nextPage) >= 0)
                ++nextPage;
            page.collaborationId = nextPage++;
        }
        uint64_t nextLayer = 1;
        for (auto& layer : page.layers) {
            if (layer.collaborationId)
                continue;
            auto used = [&](uint64_t id) {
                return std::any_of(page.layers.begin(), page.layers.end(),
                                   [id](const Layer& item) {
                                       return item.collaborationId == id;
                                   });
            };
            while (used(nextLayer))
                ++nextLayer;
            layer.collaborationId = nextLayer++;
        }
    }
}

int Canvas::FindPage(uint64_t id) const {
    for (int i = 0; i < pageCount(); ++i)
        if (pages[i].collaborationId == id)
            return i;
    return -1;
}

int Canvas::FindLayer(int page, uint64_t id) const {
    const auto& layers = pages[page].layers;
    for (size_t i = 0; i < layers.size(); ++i)
        if (layers[i].collaborationId == id)
            return static_cast<int>(i);
    return -1;
}

void Canvas::NotifyStructure(StructureChange change) {
    if (!structureObserver)
        return;
    if (!change.pageId)
        change.pageId = pages[change.page].collaborationId;
    structureObserver(change);
}

void Canvas::ShiftPageLocations(int page) {
    for (auto& entry : where) {
        auto& loc = entry.second;
        if (loc.page == page)
            loc.page = -1;
        else if (loc.page > page)
            --loc.page;
    }
}

void Canvas::ShiftLayerLocations(int page, int index, int destination) {
    for (auto& entry : where) {
        auto& loc = entry.second;
        if (loc.page != page)
            continue;
        if (loc.layer == index)
            loc.layer = destination;
        else if (destination >= 0 && loc.layer == destination)
            loc.layer = index;
        else if (destination < 0 && loc.layer > index)
            --loc.layer;
    }
}

void Canvas::newPage() {

    ResetInteraction();
    curPage = appendPage();
}

bool Canvas::ApplyRemoteStructure(const StructureChange& incoming) {
    auto change = incoming;
    using Kind = StructureChange::Kind;
    if (change.kind == Kind::AddPage) {
        if (change.pageId ? FindPage(change.pageId) >= 0
                          : change.page != pageCount())
            return false;
        pages.push_back(makePage());
        pages.back().collaborationId = change.pageId;
        if (change.pageId)
            pages.back().layers.front().collaborationId = 1;
        ++structureRevision;
        return true;
    }
    if (change.pageId)
        change.page = FindPage(change.pageId);
    if (change.page < 0 || change.page >= static_cast<int>(pages.size()))
        return false;
    if (change.kind == Kind::DeletePage) {
        if (pages.size() <= 1)
            return false;
        ResetInteraction();
        ShiftPageLocations(change.page);
        pages.erase(pages.begin() + change.page);
        CommentBoard::Change c{};
        c.kind = CommentBoard::Change::Kind::PageDeleted;
        c.page = change.page;
        commentBoard.ApplyRemote(c);
        if (curPage > change.page)
            --curPage;
        else if (curPage >= static_cast<int>(pages.size()))
            curPage = static_cast<int>(pages.size()) - 1;
        ++structureRevision;
        return true;
    }
    Page& page = pages[change.page];
    const int count = static_cast<int>(page.layers.size());
    if (change.kind == Kind::AddLayer) {
        if (change.layerId ? FindLayer(change.page, change.layerId) >= 0
                           : change.index != count)
            return false;
        page.layers.push_back(
            {"Layer " + std::to_string(count + 1), true, {}, change.layerId});
        ++structureRevision;
        return true;
    }
    if (change.layerId)
        change.index = FindLayer(change.page, change.layerId);
    if (change.index < 0 || change.index >= count)
        return false;
    if (change.kind == Kind::DeleteLayer) {
        if (count <= 1)
            return false;
        ShiftLayerLocations(change.page, change.index);
        page.layers.erase(page.layers.begin() + change.index);
        if (change.index < page.activeLayer)
            --page.activeLayer;
        page.activeLayer = std::min(page.activeLayer,
                                    static_cast<int>(page.layers.size()) - 1);
    } else if (change.kind == Kind::MoveLayer) {
        if (change.destinationId)
            change.destination = FindLayer(change.page, change.destinationId);
        if (change.destination < 0 || change.destination >= count ||
            change.destination == change.index)
            return false;
        ShiftLayerLocations(change.page, change.index, change.destination);
        std::swap(page.layers[change.index], page.layers[change.destination]);
        if (page.activeLayer == change.index)
            page.activeLayer = change.destination;
        else if (page.activeLayer == change.destination)
            page.activeLayer = change.index;
    } else if (change.kind == Kind::SetLayerVisibility) {
        page.layers[change.index].visible = change.visible;
    } else
        return false;
    ++structureRevision;
    return true;
}

int Canvas::appendPage() {

    pages.push_back(makePage());
    ++structureRevision;
    if (structureObserver) {
        int page = static_cast<int>(pages.size()) - 1;
        pages.back().collaborationId = NewLayoutId();
        pages.back().layers.front().collaborationId = 1;
        NotifyStructure({StructureChange::Kind::AddPage, page, page});
    }
    return static_cast<int>(pages.size()) - 1;
}

void Canvas::deletePage(int i) {

    if (static_cast<int>(pages.size()) <= 1 || i < 0 ||
        i >= static_cast<int>(pages.size())) {

        return;
    }

    ResetInteraction();
    auto pageId = pages[i].collaborationId;
    ShiftPageLocations(i);
    pages.erase(pages.begin() + i);
    commentBoard.OnPageDeleted(i);

    if (curPage > i) {

        curPage--;

    } else if (curPage >= static_cast<int>(pages.size())) {

        curPage = static_cast<int>(pages.size()) - 1;
    }

    ++structureRevision;
    NotifyStructure({StructureChange::Kind::DeletePage, i, i, 0, true, pageId});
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

void Canvas::goToPage(int i) {
    if (i >= 0 && i < static_cast<int>(pages.size()) && i != curPage) {
        ResetInteraction();
        curPage = i;
    }
}

// ---- layers ----

void Canvas::addLayer() {

    ResetInteraction();
    Page& page = pages[curPage];
    page.layers.push_back(
        {"Layer " + std::to_string(page.layers.size() + 1), true, {}});
    page.activeLayer = static_cast<int>(page.layers.size()) - 1;
    ++structureRevision;
    if (structureObserver) {
        page.layers.back().collaborationId = NewLayoutId();
        NotifyStructure({StructureChange::Kind::AddLayer, curPage,
                         page.activeLayer, 0, true, page.collaborationId,
                         page.layers.back().collaborationId});
    }
}

void Canvas::deleteLayer(int i) {

    Page& page = pages[curPage];
    if (page.layers.size() <= 1 || i < 0 ||
        i >= static_cast<int>(page.layers.size())) {

        return; // keep at least one layer
    }

    ResetInteraction();
    auto layerId = page.layers[i].collaborationId;
    ShiftLayerLocations(curPage, i);
    page.layers.erase(page.layers.begin() + i);

    if (i < page.activeLayer) {

        page.activeLayer--;
    }

    page.activeLayer =
        std::min(page.activeLayer, static_cast<int>(page.layers.size()) - 1);
    ++structureRevision;
    NotifyStructure({StructureChange::Kind::DeleteLayer, curPage, i, 0, true,
                     page.collaborationId, layerId});
}

void Canvas::moveLayer(int i, int dir) {
    Page& page = pages[curPage];
    int j = i + dir;
    int count = static_cast<int>(page.layers.size());

    if (i < 0 || j < 0 || i >= count || j >= count || i == j) {

        return;
    }

    ResetInteraction();
    ShiftLayerLocations(curPage, i, j);
    std::swap(page.layers[i], page.layers[j]);

    if (page.activeLayer == i) {

        page.activeLayer = j;

    } else if (page.activeLayer == j) {

        page.activeLayer = i;
    }
    ++structureRevision;
    NotifyStructure({StructureChange::Kind::MoveLayer, curPage, i, j, true,
                     page.collaborationId, page.layers[j].collaborationId,
                     page.layers[i].collaborationId});
}

void Canvas::setLayerVisible(int i, bool visible) {
    auto& list = pages[curPage].layers;
    if (i < 0 || i >= static_cast<int>(list.size()) ||
        list[i].visible == visible)
        return;
    list[i].visible = visible;
    ++structureRevision;
    NotifyStructure({StructureChange::Kind::SetLayerVisibility, curPage, i, 0,
                     visible, pages[curPage].collaborationId,
                     list[i].collaborationId});
}

void Canvas::setActiveLayer(int i) {

    Page& page = pages[curPage];
    if (i < 0 || i >= static_cast<int>(page.layers.size()) ||
        i == page.activeLayer) {

        return; // clicking the active layer shouldn't drop the selection
    }
    ResetInteraction();
    page.activeLayer = i;
}

static constexpr int64_t kSamePieceGapMs = 2500;
static constexpr int64_t kLongestPieceMs = 15000;

void Canvas::Mark(uint64_t id, int64_t ms) {

    if (id != 0 && ms >= 0) {

        times[id] = ms;
    }
}

static bool StrokeBox(const Stroke& stroke, Rect& box) {

    bool first = true;

    auto add = [&](float x, float y, float pad) {
        if (first) {

            box = {x - pad, y - pad, x + pad, y + pad};
            first = false;

        } else {

            box.x0 = std::min(box.x0, x - pad);
            box.x1 = std::max(box.x1, x + pad);
            box.y0 = std::min(box.y0, y - pad);
            box.y1 = std::max(box.y1, y + pad);
        }
    };

    if (!stroke.ink.empty()) {

        for (const InkPoint& point : stroke.ink) {

            add(point.x, point.y, point.width / 2 + kBoundsPadding);
        }

    } else {

        for (const InputPoint& point : stroke.input) {

            add(point.x, point.y, kBoundsPadding);
        }
    }

    return !first;
}

static Rect TextBoxArea(const TextBox& box) {

    int lines = 1 + static_cast<int>(
                        std::count(box.text.begin(), box.text.end(), '\n'));
    return {box.x, box.y, box.x + box.width, box.y + box.size * 1.4f * lines};
}

namespace {

struct TimedItem {

    int64_t ms;
    uint64_t id;
    Rect box;
};

} // namespace

bool Canvas::WrittenAt(int64_t ms, Written& out) const {

    int bestPage = -1;
    int64_t bestMs = -1;
    uint64_t bestId = 0;
    std::vector<std::vector<TimedItem>> perPage(pages.size());

    for (size_t page = 0; page < pages.size(); page++) {

        auto take = [&](uint64_t id, const Rect& box) {
            auto it = times.find(id);

            if (it == times.end() || it->second > ms) {

                return;
            }

            perPage[page].push_back({it->second, id, box});

            if (it->second > bestMs || (it->second == bestMs && id > bestId)) {

                bestMs = it->second;
                bestId = id;
                bestPage = static_cast<int>(page);
            }
        };

        for (const Layer& layer : pages[page].layers) {

            if (!layer.visible) {

                continue;
            }

            for (const Stroke& stroke : layer.strokes) {

                Rect box;

                if (times.count(stroke.id) && StrokeBox(stroke, box)) {

                    take(stroke.id, box);
                }
            }
        }

        for (const TextBox& box : pages[page].textBoxes) {

            if (times.count(box.id)) {

                take(box.id, TextBoxArea(box));
            }
        }
    }

    if (bestPage < 0) {

        return false;
    }

    std::vector<TimedItem>& items = perPage[bestPage];

    std::sort(items.begin(), items.end(),
              [](const TimedItem& a, const TimedItem& b) {
                  return a.ms != b.ms ? a.ms > b.ms : a.id > b.id;
              });

    Rect box = items.front().box;
    int64_t prev = items.front().ms;

    for (size_t i = 1; i < items.size(); i++) {

        if (prev - items[i].ms > kSamePieceGapMs ||
            bestMs - items[i].ms > kLongestPieceMs) {

            break;
        }

        box.x0 = std::min(box.x0, items[i].box.x0);
        box.y0 = std::min(box.y0, items[i].box.y0);
        box.x1 = std::max(box.x1, items[i].box.x1);
        box.y1 = std::max(box.y1, items[i].box.y1);
        prev = items[i].ms;
    }

    out.page = bestPage;
    out.box = box;
    out.id = bestId;
    out.startMs = bestMs;
    return true;
}

bool Canvas::WrittenUnder(InputPoint world, float radius, Written& out) const {

    const Page& page = pages[curPage];

    for (size_t l = page.layers.size(); l-- > 0;) {

        const Layer& layer = page.layers[l];

        if (!layer.visible) {

            continue;
        }

        for (size_t s = layer.strokes.size(); s-- > 0;) {

            const Stroke& stroke = layer.strokes[s];

            auto it = times.find(stroke.id);
            if (it == times.end() || !Touches(stroke, world, radius)) {

                continue;
            }

            out.page = curPage;
            out.id = stroke.id;
            out.startMs = it->second;
            StrokeBox(stroke, out.box);
            return true;
        }
    }

    for (size_t b = page.textBoxes.size(); b-- > 0;) {

        const TextBox& box = page.textBoxes[b];
        auto it = times.find(box.id);
        Rect area = TextBoxArea(box);

        if (it != times.end() && world.x >= area.x0 && world.x <= area.x1 &&
            world.y >= area.y0 && world.y <= area.y1) {

            out.page = curPage;
            out.id = box.id;
            out.startMs = it->second;
            out.box = area;
            return true;
        }
    }

    return false;
}
