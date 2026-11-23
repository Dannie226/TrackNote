#include "editor/Overlay.hpp"

#include <algorithm>

void OverlayState::Toggle() {
    if (show) {
        Hide();
    } else {
        show = true;
    }
}

void OverlayState::Hide() {
    canvas.EndStroke();
    canvas.EndErase();
    show = false;
}

void OverlayState::SetOpacity(float value) {
    opacity = std::clamp(value, kMinOpacity, kMaxOpacity);
}

void OverlayState::Clear() {
    canvas.EndStroke();
    canvas.EndErase();
    canvas.Clear();
}

std::vector<Stroke> OverlayState::StrokesForNote(Vector2 screen,
                                                 Vector2 area) const {
    float scale = 1.0f;
    if (screen.x > 0 && screen.y > 0) {
        // Never bigger than it was drawn
        scale = static_cast<float>(
            std::min({area.x / screen.x, area.y / screen.y, 1.0}));
    }
    std::vector<Stroke> strokes;
    for (int i = 0; i < canvas.pageCount(); i++) {
        for (const Layer& layer : canvas.page(i).layers) {
            if (!layer.visible) {
                continue;
            }
            for (const Stroke& stroke : layer.strokes) {
                Stroke copy{
                    stroke.tool, stroke.color, stroke.width * scale, {}, {}};
                for (const InputPoint& point : stroke.input) {
                    copy.input.push_back({point.x * scale, point.y * scale});
                }
                strokes.push_back(std::move(copy));
            }
        }
    }
    return strokes;
}

bool OverlayState::HasDrawing() const {
    for (int i = 0; i < canvas.pageCount(); i++) {
        for (const Layer& layer : canvas.page(i).layers) {
            if (!layer.strokes.empty()) {
                return true;
            }
        }
    }
    return false;
}
