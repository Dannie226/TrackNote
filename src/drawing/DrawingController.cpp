//
// Created by mt917 on 10/4/2026.
//

#include "DrawingController.h"

#include <algorithm>
#include <cmath>

Page DrawingController::makePage() {

    Page page;
    page.layers.push_back({"Layer 1", true, {}});
    return page;
}

DrawingController::DrawingController() { pages.push_back(makePage()); }

// stroke functions

void DrawingController::startStroke(float x, float y) {

    Layer& layer = pages[curPage].layers[activeLayer()];

    if (!layer.visible) {

        return;
    }

    strokePage = curPage;
    strokeLayer = activeLayer();
    draw = true;

    if (tool == Tool::Lasso) {

        lastPtrX = x;
        lastPtrY = y;
        Rect b;

        if (selectionBounds(b) && x >= b.x0 && x <= b.x1 && y >= b.y0 &&
            y <= b.y1) {

            moving = true;

        } else {

            clearSelection();
            lasso.push_back({x, y});
            lassoing = true;
        }
        return;
    }

    if (tool == Tool::Eraser) {
        eraseAt(x, y);
        return;
    }

    Stroke stroke;

    stroke.size = brushSize;
    stroke.color = brushColor;
    stroke.points.push_back({x, y});
    layer.strokes.push_back(stroke);
    draw = true;
}

void DrawingController::addPoint(float x, float y) {

    if (!draw) {
        return;
    }

    if (tool == Tool::Lasso) {

        if (moving) {

            moveSelection(x - lastPtrX, y - lastPtrY);

        } else if (lassoing) {

            lasso.push_back({x, y});
        }

        lastPtrX = x;
        lastPtrY = y;
        return;
    }

    if (tool == Tool::Eraser) {

        eraseAt(x, y);
        return;
    }

    auto& strokes = pages[strokePage].layers[strokeLayer].strokes;

    if (!strokes.empty()) {

        strokes.back().points.push_back({x, y});
    }
}

// use for the figuring out whether to erase
static float distToSeg(Point p, Point a, Point b) {

    float dx = b.x - a.x;
    float dy = b.y - a.y;

    float len_to = dx * dx + dy * dy;
    float t = len_to > 0 ? ((p.x) - (a.x) * dx + (p.y - a.y) * dy) / len_to : 0;
    t = std::clamp(t, 0.0f, 1.0f);
    float cx = a.x + t * dx - p.x;
    float cy = a.y + t * dy - p.y;
    return std::sqrt(cx * cx + cy * cy);
}

// Insert points along long segments so no gap is wider than `step`
static std::vector<Point> densify(const std::vector<Point>& pts, float step) {
    std::vector<Point> out;
    if (pts.empty())
        return out;
    out.push_back(pts[0]);
    for (size_t i = 1; i < pts.size(); i++) {
        Point a = pts[i - 1], b = pts[i];
        float dist = std::hypot(b.x - a.x, b.y - a.y);
        int n = std::max(1, (int)std::ceil(dist / step));
        for (int k = 1; k <= n; k++) {
            float t = (float)k / n;
            out.push_back({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t});
        }
    }
    return out;
}

static bool pointInPolygon(const std::vector<Point>& poly, float x, float y) {
    bool inside = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        if (((poly[i].y > y) != (poly[j].y > y)) &&
            (x < (poly[j].x - poly[i].x) * (y - poly[i].y) /
                         (poly[j].y - poly[i].y) +
                     poly[i].x))
            inside = !inside;
    }
    return inside;
}

// erase stroke on active layer if the eraser touches
void DrawingController::eraseAt(float x, float y) {
    auto& strokes = pages[strokePage].layers[strokeLayer].strokes;
    Point p = {x, y};

    strokes.erase(
        std::remove_if(strokes.begin(), strokes.end(),
                       [&](const Stroke& s) {
                           float reach = brushSize / 2.0 + s.size / 2.0;

                           if (s.points.size() == 1) {

                               return std::hypot(s.points[0].x - x,
                                                 s.points[0].y - y) <= reach;
                           }

                           for (size_t i = 1; i < s.points.size(); i++) {

                               if (distToSeg(p, s.points[i - 1], s.points[i]) <=
                                   reach) {

                                   return true;
                               }
                           }

                           return false;
                       }),
        strokes.end());
}

// Brush functions

void DrawingController::endStroke() {

    if (lassoing) {

        finishLasso();
    }

    lassoing = false;
    moving = false;
    draw = false;
}

void DrawingController::setTool(Tool t) {

    tool = t;
    clearSelection();
}

void DrawingController::setBrushSize(float size) { brushSize = size; }

void DrawingController::setBrushColor(Color cur_color) {

    brushColor = cur_color;
}

// Page functions

void DrawingController::newPage() {
    pages.push_back(makePage());
    curPage = (int)pages.size() - 1;
}

void DrawingController::deletePage(int i) {

    auto& page = pages[curPage];

    if ((int)pages.size() <= 1 || i < 0 || i >= (int)pages.size()) {

        return;
    }

    pages.erase(pages.begin() + i);

    if (curPage > 1) {

        curPage--;

    } else if (curPage >= (int)pages.size()) {

        curPage = (int)pages.size() - 1;
    }
}

void DrawingController::nextPage() {

    if (curPage + 1 < (int)pages.size()) {

        curPage++;
    }
}

void DrawingController::prevPage() {

    if (curPage > 0) {
        curPage--;
    }
}

// Layer functions

void DrawingController::addLayer() {

    auto& page = pages[curPage];
    page.layers.push_back(
        {"Layer " + std::to_string(page.layers.size() + 1), true, {}});
    page.activeLayer = (int)page.layers.size() - 1;
}

void DrawingController::deleteLayer(int i) {

    auto& page = pages[curPage];

    if (page.layers.size() <= 1 || i < 0 || i >= (int)page.layers.size()) {

        return;
    }

    page.layers.erase(page.layers.begin() + i);
    page.activeLayer = std::min(page.activeLayer, (int)page.layers.size() - 1);
}

void DrawingController::moveLayer(int i, int dir) {

    auto& page = pages[curPage];
    int j = i + dir;

    if (i < 0 || j < 0 || j >= (int)page.layers.size() ||
        j >= (int)page.layers.size()) {

        return;
    }

    std::swap(page.layers[i], page.layers[j]);

    if (page.activeLayer == i) {

        page.activeLayer = j;

    } else if (page.activeLayer == j) {

        page.activeLayer = i;
    }
}

void DrawingController::setActiveLayer(int i) {

    auto& page = pages[curPage];

    if (i >= 0 && i < (int)page.layers.size()) {

        page.activeLayer = i;
    }
}

void DrawingController::finishLasso() {

    selected.clear();

    if (!lasso.empty()) {

        float maxMove = 0;

        for (const Point& p : lasso) {

            maxMove = std::max(maxMove,
                               std::hypot(p.x - lasso[0].x, p.y - lasso[0].y));
        }

        if (maxMove < 8.0) {

            anchor = lasso[0];
            anchorSet = true;
            lasso.clear();
            return;
        }
    }

    if (lasso.size() >= 3) {

        const auto& strokes = pages[curPage].layers[activeLayer()].strokes;

        for (int i = 0; i < (int)strokes.size(); i++) {

            std::vector<Point> pts = densify(strokes[i].points, 4.0f);

            if (pts.empty()) {
                continue;
            }

            int inside = 0;
            for (const Point& p : pts) {

                if (pointInPolygon(lasso, p.x, p.y))
                    inside++;
            }

            if (inside * 2 >= (int)pts.size()) {

                selected.push_back(i); // grab if at least half inside
            }
        }
    }

    lasso.clear();
}

void DrawingController::moveSelection(float dx, float dy) {
    auto& strokes = pages[curPage].layers[activeLayer()].strokes;

    for (int i : selected) {

        for (Point& p : strokes[i].points) {

            p.x += dx;
            p.y += dy;
        }
    }
}

bool DrawingController::selectionBounds(Rect& r) const {

    if (selected.empty()) {

        return false;
    }

    const auto& strokes = pages[curPage].layers[activeLayer()].strokes;

    bool first = true;
    for (int i : selected) {
        const Stroke& s = strokes[i];
        float pad = s.size / 2.0f + 4.0f;
        for (const Point& p : s.points) {

            if (first) {

                r = {p.x - pad, p.y - pad, p.x + pad, p.y + pad};
                first = false;

            } else {

                r.x0 = std::min(r.x0, p.x - pad);
                r.y0 = std::min(r.y0, p.y - pad);
                r.x1 = std::max(r.x1, p.x + pad);
                r.y1 = std::max(r.y1, p.y + pad);
            }
        }
    }

    return !first;
}

void DrawingController::copySelection() {

    if (selected.empty()) {

        return;
    }

    const auto& strokes = pages[curPage].layers[activeLayer()].strokes;
    clipboard.clear();

    for (int i : selected) {

        clipboard.push_back(strokes[i]);
    }

    pasteCount = 1;
}

void DrawingController::cutSelection() {

    if (selected.empty()) {

        return;
    }

    copySelection();
    deleteSelection();
    pasteCount = 0;
}

void DrawingController::deleteSelection() {

    auto& strokes = pages[curPage].layers[activeLayer()].strokes;

    for (int k = (int)selected.size() - 1; k >= 0; k--) {

        strokes.erase(strokes.begin() + selected[k]);
    }

    selected.clear();
}

void DrawingController::pasteClipboard() {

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

            for (const Point& p : s.points) {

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

    for (Stroke s : clipboard) {

        for (Point& p : s.points) {

            p.x += offX;
            p.y += offY;
        }

        layer.strokes.push_back(s);
        selected.push_back((int)layer.strokes.size() - 1);
    }

    tool = Tool::Lasso;
}

void DrawingController::clearSelection() {

    selected.clear();
    lasso.clear();
    lassoing = false;
    moving = false;
    anchorSet = false;
}