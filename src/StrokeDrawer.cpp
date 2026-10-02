#include "./StrokeDrawer.hpp"
#include <cmath>

StrokeDrawer::StrokeDrawer() {
    points.reserve(128);
    triangles.reserve(384);
}

void StrokeDrawer::StartStroke(Color color, double strokeWidth,
                               Vector2 startPoint) {
    state = Started;
    strokeHalfWidth = strokeWidth / 2;
    prev = startPoint;
    strokeColor = color;
}
void StrokeDrawer::AddPoint(Vector2 nextPoint) {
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

    if (state == Drawing) {
        if (c > 0) {
            triangles.insert(triangles.end(),
                             {numPoints - 2, numPoints, numPoints + 2});
        } else {
            triangles.insert(triangles.end(),
                             {numPoints - 1, numPoints + 1, numPoints + 2});
        }
    }

    prev = nextPoint;
    state = Drawing;
}

constexpr size_t circlePoints = 8;

void StrokeDrawer::FinishStroke() {
    if (state == Started) {
        Vertex pts[circlePoints + 1];
        uint32_t inds[3 * circlePoints] = {0};

        pts[0] = Vertex(prev, strokeColor);

        uint32_t numPoints = points.size();

        for (size_t i = 0; i < circlePoints; i++) {
            double a = ((double)i) / ((double)circlePoints) * 2.0 * M_PI;

            double c = cos(a);
            double s = sin(a);

            pts[i + 1] =
                Vertex(Vector2(c, s) * strokeHalfWidth + prev, strokeColor);

            inds[i * 3 + 0] = numPoints;
            inds[i * 3 + 1] = numPoints + i + 1;
            inds[i * 3 + 2] = numPoints + ((i + 1) % circlePoints) + 1;
        }

        points.insert(points.end(), std::begin(pts), std::end(pts));
        triangles.insert(triangles.end(), std::begin(inds), std::end(inds));
    }

    state = NotDrawing;
}
