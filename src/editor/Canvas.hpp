#pragma once

#include "tools/Shape.hpp"
#include "tools/Tool.hpp"

#include <optional>
#include <vector>

struct Stroke {
    Tool tool;
    Color color;
    float width;
    std::vector<InputPoint> input;
    std::vector<InkPoint> ink;
    std::optional<ShapeParams> shape;
};

/*
 * The stroke a shape is stored as. Also used to preview a shape
 * before it is placed
 */
Stroke MakeShapeStroke(const ShapeParams& params);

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
    
    void AddShape(const ShapeParams& params);
    void BeginShape(const ShapeParams& base, InputPoint start);
    void DragShape(InputPoint point);
    void EndShape();
    bool IsShaping() const { return shaping; }

    /*
     * Removes every stroke that passes within radius of the point
     * and returns how many were removed
     */
    int EraseAt(InputPoint point, float radius);

    const std::vector<Stroke>& GetStrokes() const { return strokes; }

  private:
    std::vector<Stroke> strokes;
    bool drawing = false;

    bool shaping = false;
    ShapeParams shapeBase;
    InputPoint shapeStart{};
};
