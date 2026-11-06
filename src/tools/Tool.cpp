#include "./Tool.hpp"

#include <algorithm>
#include <cmath>

const char* ToolName(Tool tool) {
    static const char* kNames[] = {"Pen",    "Pencil", "Brush", "Highlighter",
                                   "Eraser", "Lasso",  "Text"};
    return kNames[static_cast<int>(tool)];
}

ToolStyle GetToolStyle(Tool tool) {
    ToolStyle style;
    switch (tool) {
    case Tool::Pen:
    case Tool::Eraser:
    case Tool::Lasso:
    case Tool::Text:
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

// Fixed noise from 0 to 1 per index, so grain looks the same every frame
static float Noise(uint32_t i) {
    uint32_t h = i * 2654435761u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return (h & 0xFFFF) / 65535.0f;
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

        // Short strokes taper over fewer points, so a tap or a quick flick
        // keeps the brush's width instead of shrinking to a speck
        float taperPoints = std::min(6.0f, input.size() / 2.0f);
        if (style.taper && taperPoints >= 1.0f) {
            size_t fromEnd = std::min(i, input.size() - 1 - i);
            point.width *= std::min(1.0f, (fromEnd + 1) / taperPoints);
        }

        ink.push_back(point);
    }
    return ink;
}

std::vector<InkPoint> PencilGrain(const std::vector<InkPoint>& ink) {
    constexpr float kStep = 0.5f; // px of stroke between groups of marks
    std::vector<InkPoint> grain;
    uint32_t index = 0;
    float carry = 0.0f; // distance into the current segment of the next mark

    for (size_t i = 0; i + 1 < ink.size(); i++) {
        const InkPoint& a = ink[i];
        const InkPoint& b = ink[i + 1];
        float length = std::hypot(b.x - a.x, b.y - a.y);
        if (length == 0.0f) {
            continue;
        }
        float nx = -(b.y - a.y) / length;
        float ny = (b.x - a.x) / length;

        for (float d = carry; d < length; d += kStep, index++) {
            float t = d / length;
            float x = a.x + (b.x - a.x) * t;
            float y = a.y + (b.y - a.y) * t;
            float width = a.width + (b.width - a.width) * t;
            // Darker marks toward the middle, lighter and sparser at the
            // edges, like graphite catching on paper
            for (uint32_t j = 0; j < 2; j++) {
                uint32_t seed = index * 4 + j;
                float across = Noise(seed) - 0.5f;
                float edge = 1.0f - 2.0f * std::abs(across);
                if (Noise(seed + 1) > 0.35f + 0.6f * edge) {
                    continue;
                }
                float size = 0.5f + 0.7f * Noise(seed + 2);
                float strength = 0.4f + 0.4f * edge * Noise(seed + 3);
                grain.push_back({x + nx * across * width,
                                 y + ny * across * width, size,
                                 static_cast<uint8_t>(a.alpha * strength)});
            }
        }
        carry = std::fmod(carry - length, kStep);
        if (carry < 0.0f) {
            carry += kStep;
        }
    }
    return grain;
}
