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
