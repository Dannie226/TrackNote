#pragma once

#include "tools/Tool.hpp"

#include <vector>

struct Stroke {
    Tool tool;
    Color color;
    float width;
    std::vector<InputPoint> input;
    std::vector<InkPoint> ink;
};

/*
 * The strokes of an open note, in canvas coordinates.
 * Input can come from the mouse or the trackpad mapping
 */
class Canvas {
  public:
    void BeginStroke(Tool tool, Color color, float width, InputPoint point);
    void AddPoint(InputPoint point);
    void EndStroke();
    bool IsDrawing() const { return drawing; }

    /*
     * Removes every stroke that passes within radius of the point
     * and returns how many were removed
     */
    int EraseAt(InputPoint point, float radius);

    const std::vector<Stroke>& GetStrokes() const { return strokes; }

  private:
    std::vector<Stroke> strokes;
    bool drawing = false;
};
