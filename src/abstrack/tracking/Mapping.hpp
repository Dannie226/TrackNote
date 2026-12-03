#pragma once
// Shared by the OS backends: turns a finger position into a point in the screen
// area
#include <algorithm>
#include <cmath>

#include "abstrack/tracking/Tracking.hpp"

struct ScreenPoint {
    float x = 0.0f;
    float y = 0.0f;
};

// fingerX, fingerY: fractions (0 to 1) of the trackpad, origin top-left.
// padWidth, padHeight: trackpad size in mm (only the shape matters, pass 1, 1
// if unknown). Returns OS desktop coordinates inside settings.screenArea.
// Fingers outside the trackpad area are clamped to its edge.
inline ScreenPoint MapFingerToScreen(const TrackingSettings& settings,
                                     float fingerX, float fingerY,
                                     float padWidth, float padHeight) {
    constexpr float pi = 3.14159265f;
    const Area& pad = settings.trackpadArea;

    // Finger relative to the trackpad area's centre in mm, with the area's
    // rotation undone
    const float dx = (fingerX - pad.centerX) * padWidth;
    const float dy = (fingerY - pad.centerY) * padHeight;
    const float radians = settings.rotation * pi / 180.0f;
    const float localX = dx * std::cos(radians) + dy * std::sin(radians);
    const float localY = -dx * std::sin(radians) + dy * std::cos(radians);

    // 0 to 1 across the area
    const float u =
        std::clamp(localX / (pad.width * padWidth) + 0.5f, 0.0f, 1.0f);
    const float v =
        std::clamp(localY / (pad.height * padHeight) + 0.5f, 0.0f, 1.0f);

    const Area& screen = settings.screenArea;
    return {screen.centerX - screen.width / 2 + u * screen.width,
            screen.centerY - screen.height / 2 + v * screen.height};
}
