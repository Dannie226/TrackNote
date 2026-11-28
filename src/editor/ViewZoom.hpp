#pragma once

// Zooming the editor's view from the mouse wheel, about the pointer so the
// part of the note under it stays under it. The camera does the moving
// (Camera::ZoomAbout); these turn the wheel and the pointer into its terms

#include "math/Vector2.hpp"

#include <algorithm>
#include <cmath>

// How much one notch of the wheel zooms in, or out when divided by
constexpr double kWheelZoomStep = 1.2;

/*
 * The zoom factor for the wheel turned by notches, positive away from the
 * user to zoom in.
 */
inline double WheelZoomFactor(double notches) {
    return std::pow(kWheelZoomStep, notches);
}

/*
 * A point in the canvas, in pixels from its top-left, in the camera's -1
 * to 1 space
 */
inline Vector2 CanvasPixelToLocal(Vector2 pixel, Vector2 canvas) {
    return Vector2(pixel.x / (canvas.x / 2) - 1, pixel.y / (canvas.y / 2) - 1);
}

/*
 * factor, cut back so the zoom ends up between 1 / maxZoom and maxZoom
 */
inline double ClampZoomFactor(double factor, double zoom, double maxZoom) {
    return std::clamp(factor, 1.0 / (maxZoom * zoom), maxZoom / zoom);
}
