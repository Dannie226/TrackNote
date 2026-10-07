#include "./StrokeDrawer.hpp"
#include <cmath>
#include <stdexcept>
#include <vector>

StrokeDrawer::StrokeDrawer() {
    points.reserve(128);
    triangles.reserve(384);
}

size_t StrokeDrawer::StartStroke(Color color, double strokeWidth,
                                 Vector2 startPoint) {

    if (state == Drawing) {
        throw std::logic_error("Stroke is in drawing state");
    }

    strokePoints.clear();
    state = Started;
    strokeHalfWidth = strokeWidth / 2;
    prev = startPoint;
    strokeColor = color;
    strokePoints.push_back(startPoint);

    return points.size();
}

size_t StrokeDrawer::AddPoint(Vector2 nextPoint) {
    if (state == NotDrawing) {
        throw std::logic_error("Stroke is not in drawing state");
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

    size_t triangleCount = 2;

    points.insert(points.end(), std::begin(pts), std::end(pts));
    triangles.insert(triangles.end(), std::begin(inds), std::end(inds));

    if (state == Drawing) {
        if (c > 0) {
            triangles.insert(triangles.end(),
                             {numPoints - 2, numPoints, numPoints + 2});
        } else {
            triangles.insert(triangles.end(),
                             {numPoints - 1, numPoints + 1, numPoints + 2});
        }

        triangleCount++;
    }

    prev = nextPoint;
    state = Drawing;

    strokePoints.push_back(nextPoint);

    return triangleCount;
}

Span<Vector2> StrokeDrawer::FinishStroke() {
    if (state == NotDrawing) {
        throw std::logic_error("Stroke is not in drawing state");
    }

    if (state == Started) {
        Vertex pts[GetCirclePointCount() + 1];
        uint32_t inds[3 * GetCirclePointCount()] = {0};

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

template <typename T>
static bool IsSliceWithinVector(const std::vector<T>& v, size_t start,
                                size_t length) {
    return start < v.size() && (start + length) <= v.size();
}

/*
 * Removes a subset of points and triangles from the
 * stroke.
 * This does have to do re-indexing, so beware that if you do a
 * removal near the start of the data, it can take a while.
 */
void StrokeDrawer::RemoveStroke(size_t vertexStart, size_t vertexLength,
                                size_t triangleStart, size_t triangleLength) {
    if (!IsSliceWithinVector(points, vertexStart, vertexLength)) {
        throw std::out_of_range("Vertex start or end is out of range");
    }

    triangleStart *= 3;
    triangleLength *= 3;
    if (!IsSliceWithinVector(triangles, triangleStart, triangleLength)) {
        throw std::out_of_range("Triangle start or end is out of range");
    }

    points.erase(points.begin() + vertexStart,
                 points.begin() + vertexStart + vertexLength);

    triangles.erase(triangles.begin() + triangleStart,
                    triangles.begin() + triangleStart + triangleLength);

    for (size_t i = triangleStart; i < triangles.size(); i++) {
        triangles[i] -= vertexLength;
    }
};
