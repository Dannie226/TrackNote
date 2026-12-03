#pragma once

#include "math/Color.hpp"

#include <cstdint>
#include <vector>

enum class Tool : uint8_t {
    Pen,
    Pencil,
    Brush,
    Highlighter,
    Eraser,
    Lasso,
    Text
};

constexpr int kToolCount = 7;

const char* ToolName(Tool tool);

/*
 * How a tool turns input into ink. Width is a multiple of the chosen
 * width so one size slider works for every tool
 */
struct ToolStyle {
    float widthScale = 1.0f;
    float opacity = 1.0f;    // multiplied into the color's own opacity
    bool roundCaps = true;   // highlighter ends are flat
    bool speedWidth = false; // brush thins out when moving fast
    bool taper = false;      // brush ends come to a point
    bool grain = false;      // pencil has graphite grain inside the stroke
    bool underInk = false;   // highlighter is drawn below other strokes
};

ToolStyle GetToolStyle(Tool tool);

struct InputPoint {
    float x;
    float y;
};

struct InkPoint {
    float x;
    float y;
    float width;
    uint8_t alpha;
};

/*
 * Shapes raw input into ink for the tool. The same input gives a
 * different stroke for each tool. The eraser gives no ink
 */
std::vector<InkPoint> ShapeStroke(Tool tool, Color color, float width,
                                  const std::vector<InputPoint>& input);

/*
 * Graphite grain for a pencil stroke: small marks scattered inside the
 * ink. They are placed by distance along the stroke, so they stay put
 * between frames and while the stroke grows
 */
std::vector<InkPoint> PencilGrain(const std::vector<InkPoint>& ink);
