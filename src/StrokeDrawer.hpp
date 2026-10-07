#pragma once

#include "math/Color.hpp"
#include "math/Vector2.hpp"
#include <cstdint>
#include <vector>

class StrokeDrawer {
  public:
    struct Vertex {
        Vector2 position;
        Color color;

        Vertex() : position(), color() {}
        Vertex(Vector2 position, Color color)
            : position(position), color(color) {}
    };

    StrokeDrawer();

    bool IsDrawing() const { return state != NotDrawing; };

    void StartStroke(Color color, double strokeWidth, Vector2 startPoint);
    void AddPoint(Vector2 nextPoint);
    void FinishStroke();

  private:
    enum DrawingState : uint8_t { NotDrawing, Started, Drawing };

    std::vector<Vertex> points;
    std::vector<uint32_t> triangles;

    Vector2 prev;
    Vector2 prevDir;
    double strokeHalfWidth = 0.0;
    Color strokeColor;
    DrawingState state = NotDrawing;
};
