#include "./Cue.hpp"

float EraserRadius(float width) { return width * 2; }

ToolCue GetToolCue(Tool tool, Color color, float width) {
    if (tool == Tool::Eraser) {
        return {EraserRadius(width) * 2, true, 0};
    }
    // Same scale and opacity ShapeStroke gives the ink, so the cue
    // matches the stroke the tool would draw
    ToolStyle style = GetToolStyle(tool);
    return {width * style.widthScale, style.roundCaps,
            static_cast<uint8_t>(color.a * style.opacity)};
}

std::vector<InputPoint> ShapeCue(const ShapeParams& shape, InputPoint point) {
    ShapeParams placed = shape;
    placed.x = point.x;
    placed.y = point.y;
    return ShapeOutline(placed);
}
