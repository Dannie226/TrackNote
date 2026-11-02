  #include "./StrokeDrawer.hpp"
#include <cmath>
#include <stdexcept>
#include <vector>

StrokeDrawer::StrokeDrawer() {
    points.reserve(128);
    triangles.reserve(384);
}

void StrokeDrawer::StartStroke(Color color, double strokeWidth,
                               Vector2 startPoint, uint64_t strokeId) {

    if (state == Drawing) {
        throw std::logic_error("Stroke is in drawing state");
    }

    strokePoints.clear();
    state = Started;
    strokeHalfWidth = strokeWidth / 2;
    prev = startPoint;
    strokeColor = color;
    strokePoints.push_back(startPoint);
    currentStrokeId = strokeId;

    auto s = strokes.find(strokeId);

    if (s != strokes.end()) {
        throw std::logic_error("Already have stroke with the given id");
    }

    strokes.emplace(strokeId, StrokeInfo{
                                  .vertexStartIndex = points.size(),
                                  .vertexCount = 0,
                                  .triangleStartIndex = triangles.size(),
                                  .triangleCount = 0,
                                  .numPoints = 1,
                              });
}

void StrokeDrawer::AddPoint(Vector2 nextPoint) {
    if (state == NotDrawing) {
        throw std::logic_error("Stroke is not in drawing state");
    }

    auto s = strokes.find(currentStrokeId);

    if (s == strokes.end()) {
        throw std::runtime_error("Failed to find current stroke");
    }

    Vector2 d = nextPoint - prev;
    Vector2 n = d;

    double c = n.Cross(prevDir);

    prevDir = n;

    n.Normalize();
    n.Perp();
    n *= strokeHalfWidth;

    uint32_t numPoints = points.size();

    Vertex pts[] = {
        Vertex(prev + n, strokeColor),      Vertex(prev - n, strokeColor),
        Vertex(prev, strokeColor),          Vertex(nextPoint + n, strokeColor),
        Vertex(nextPoint - n, strokeColor),
    };

    uint32_t inds[] = {numPoints + 0, numPoints + 1, numPoints + 2,
                       numPoints + 1, numPoints + 2, numPoints + 3};

    points.insert(points.end(), std::begin(pts), std::end(pts));
    triangles.insert(triangles.end(), std::begin(inds), std::end(inds));

    s->second.numPoints++;
    s->second.vertexCount += 5;
    s->second.triangleCount += 6;

    if (state == Drawing) {
        if (c > 0) {
            triangles.insert(triangles.end(),
                             {numPoints - 2, numPoints, numPoints + 2});
        } else {
            triangles.insert(triangles.end(),
                             {numPoints - 1, numPoints + 1, numPoints + 2});
        }

        s->second.triangleCount += 3;
    }

    prev = nextPoint;
    state = Drawing;

    strokePoints.push_back(nextPoint);
}

Span<Vector2> StrokeDrawer::FinishStroke() {
    if (state == NotDrawing) {
        throw std::logic_error("Stroke is not in drawing state");
    }

    if (state == Started) {
        auto s = strokes.find(currentStrokeId);

        if (s == strokes.end()) {
            throw std::runtime_error("Failed to find current stroke");
        }

        Vertex pts[GetCirclePointCount() + 1];
        uint32_t inds[3 * GetCirclePointCount()] = {0};

        s->second.vertexCount = GetCirclePointCount() + 1;
        s->second.triangleCount = 3 * GetCirclePointCount();

        pts[0] = Vertex(prev, strokeColor);

        uint32_t numPoints = points.size();

        for (size_t i = 0; i < GetCirclePointCount(); i++) {
            double a =
                ((double)i) / ((double)GetCirclePointCount()) * 2.0 * M_PI;

            double c = cos(a);
            double s = sin(a);

            pts[i + 1] =
                Vertex(Vector2(c, s) * strokeHalfWidth + prev, strokeColor);

            inds[i * 3 + 0] = numPoints;
            inds[i * 3 + 1] = numPoints + i + 1;
            inds[i * 3 + 2] = numPoints + ((i + 1) % GetCirclePointCount()) + 1;
        }

        points.insert(points.end(), std::begin(pts), std::end(pts));
        triangles.insert(triangles.end(), std::begin(inds), std::end(inds));
    }

    state = NotDrawing;
    currentStrokeId = 0;

    return Span(strokePoints, 0, points.size());
}

Span<StrokeDrawer::Vertex> StrokeDrawer::GetVertices(size_t start,
                                                     size_t length) const {
    return Span(points, start, length);
}

/*
 * Returns a readonly view of the triangles from the
 * given bounds.
 * Start and length are triangle indices, and it will
 * return triples of uint32_ts.
 * The span is valid until StartStroke, AddPoint, or
 * FinishStroke is called.
 */
Span<uint32_t> StrokeDrawer::GetTriangles(size_t start, size_t length) const {
    return Span(triangles, start * 3, length * 3);
};

bool StrokeDrawer::RemoveStroke(uint64_t strokeId) {
    if (state != NotDrawing) {
        throw std::logic_error("Cannot remove stroke while drawing");
    }

    auto s = strokes.find(strokeId);

    if (s == strokes.end()) {
        return false;
    }

    auto pointStart = points.begin() + s->second.vertexStartIndex;
    auto triStart = triangles.begin() + s->second.triangleStartIndex;

    points.erase(pointStart, pointStart + s->second.vertexCount);
    triangles.erase(triStart, triStart + s->second.triangleCount);

    for (auto i = triStart; i != triangles.end(); ++i) {
        (*i) -= s->second.vertexCount;
    }

    return true;
};

void StrokeDrawer::ReturnStroke(uint64_t strokeId, Span<Vector2> pts,
                                Color strokeColor, double strokeWidth) {
    if (state != NotDrawing) {
        throw std::logic_error("Cannot return stroke while drawing");
    }

    auto s = strokes.find(strokeId);

    if (s == strokes.end()) {
        throw std::runtime_error("Failed to find stroke info");
    }

    if (s->second.numPoints != points.size()) {
        throw std::runtime_error(
            "Given number of points didn't match stroke info");
    }

    auto pointStart = points.begin() + s->second.vertexStartIndex;
    auto triStart = triangles.begin() + s->second.triangleStartIndex;

    for (auto i = triStart; i != triangles.end(); ++i) {
        (*i) += s->second.vertexCount;
    }

    if (points.size() == 1) {
        Vertex pts[GetCirclePointCount() + 1];
        uint32_t inds[3 * GetCirclePointCount()] = {0};

        pts[0] = Vertex(prev, strokeColor);

        uint32_t numPoints = s->second.vertexStartIndex;

        for (size_t i = 0; i < GetCirclePointCount(); i++) {
            double a =
                ((double)i) / ((double)GetCirclePointCount()) * 2.0 * M_PI;

            double c = cos(a);
            double s = sin(a);

            pts[i + 1] =
                Vertex(Vector2(c, s) * strokeWidth / 2 + prev, strokeColor);

            inds[i * 3 + 0] = numPoints;
            inds[i * 3 + 1] = numPoints + i + 1;
            inds[i * 3 + 2] = numPoints + ((i + 1) % GetCirclePointCount()) + 1;
        }

        points.insert(pointStart, std::begin(pts), std::end(pts));
        triangles.insert(triStart, std::begin(inds), std::end(inds));
    } else {
        Vector2 prev = points[0].position;
        Vector2 prevDir;
        bool isFirst = true;

        uint32_t numPoints = s->second.vertexStartIndex;

        for (auto i = points.begin() + 1; i != points.end(); i++) {
            Vector2 nextPoint = (*i).position;
            Vector2 d = nextPoint - prev;
            Vector2 n = d;

            double c = n.Cross(prevDir);

            prevDir = n;

            n.Normalize();
            n.Perp();
            n *= strokeWidth / 2;

            Vertex pts[] = {
                Vertex(prev + n, strokeColor),
                Vertex(prev - n, strokeColor),
                Vertex(prev, strokeColor),
                Vertex(nextPoint + n, strokeColor),
                Vertex(nextPoint - n, strokeColor),
            };

            uint32_t inds[] = {numPoints + 0, numPoints + 1, numPoints + 2,
                               numPoints + 1, numPoints + 2, numPoints + 3};

            points.insert(pointStart, std::begin(pts), std::end(pts));
            triangles.insert(triStart, std::begin(inds), std::end(inds));

            pointStart += 5;
            numPoints += 5;
            triStart += 6;

            if (!isFirst) {
                if (c > 0) {
                    triangles.insert(triStart,
                                     {numPoints - 2, numPoints, numPoints + 2});
                } else {
                    triangles.insert(triStart, {numPoints - 1, numPoints + 1,
                                                numPoints + 2});
                }

                triStart += 3;
            }

            prev = nextPoint;
            isFirst = false;
        }
    }
}
