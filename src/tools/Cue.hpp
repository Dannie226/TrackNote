#pragma once

#include "tools/Shape.hpp"
#include "tools/Tool.hpp"

/*
 * The mark a tool would leave at one point. Drawn under the pointer so
 * the user can judge the stroke before drawing
 */
struct ToolCue {
    float size;    // ink width, or the full width the eraser reaches
    bool round;    // the highlighter's tip is flat
    uint8_t alpha; // the ink's opacity
};

float EraserRadius(float width);

ToolCue GetToolCue(Tool tool, Color color, float width);

/*
 * The outline a click with the shape tool places, centered on point
 */
std::vector<InputPoint> ShapeCue(const ShapeParams& shape, InputPoint point);
