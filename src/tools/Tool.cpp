#include "./Tool.hpp"

#include <algorithm>
#include <cmath>

const char* ToolName(Tool tool) {
    static const char* kNames[] = {"Pen", "Pencil", "Brush", "Highlighter",
                                   "Eraser"};
    return kNames[static_cast<int>(tool)];
}

ToolStyle GetToolStyle(Tool tool) {
    ToolStyle style;
    switch (tool) {
    case Tool::Pen:
    case Tool::Eraser:
        break;
    case Tool::Pencil:
        style.widthScale = 0.6f;
        style.opacity = 0.85f;
        style.grain = true;
        break;
    case Tool::Brush:
        style.widthScale = 1.8f;
        style.speedWidth = true;
        style.taper = true;
        break;
    case Tool::Highlighter:
        style.widthScale = 4.0f;
        style.opacity = 0.35f;
        style.roundCaps = false;
        style.underInk = true;
        break;
    }
    return style;
}

// Fixed noise per point index, so a stroke looks the same every frame
static float Grain(size_t i) {
    uint32_t h = static_cast<uint32_t>(i) * 2654435761u;
    return ((h >> 16) & 0xFF) / 255.0f;
}

std::vector<InkPoint> ShapeStroke(Tool tool, Color color, float width,
                                  const std::vector<InputPoint>& input) {
    std::vector<InkPoint> ink;
    if (tool == Tool::Eraser) {
        return ink;
    }

    ToolStyle style = GetToolStyle(tool);
    float base = width * style.widthScale;
    float alpha = color.a * style.opacity;
    float brushWidth = base;

    for (size_t i = 0; i < input.size(); i++) {
        InkPoint point{input[i].x, input[i].y, base,
                       static_cast<uint8_t>(alpha)};

        if (style.speedWidth && i > 0) {
            // Input arrives once a frame, so distance stands in for speed.
            // Smoothing keeps the width from jumping between samples
            float d = std::hypot(input[i].x - input[i - 1].x,
                                 input[i].y - input[i - 1].y);
            float target = base * std::clamp(1.3f - d / 30.0f, 0.45f, 1.3f);
            brushWidth = brushWidth * 0.7f + target * 0.3f;
            point.width = brushWidth;
        }

        if (style.taper) {
            constexpr float kTaperPoints = 6.0f;
            size_t fromEnd = std::min(i, input.size() - 1 - i);
            point.width *= std::min(1.0f, (fromEnd + 1) / kTaperPoints);
        }

        if (style.grain) {
            point.alpha =
                static_cast<uint8_t>(alpha * (0.6f + 0.4f * Grain(i)));
        }
        ink.push_back(point);
    }
    return ink;
}
