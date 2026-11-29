#pragma once

// Zooming the editor's view from the mouse wheel, about the pointer so the
// part of the note under it stays under it. The camera does the moving
// (Camera::ZoomAbout); these turn the wheel and the pointer into its terms

#include "Camera.hpp"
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

// A box in the note's world space, like a lasso selection's bounds
struct WorldBox {
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};

// The space left around a fitted box on each side, as a share of the view
constexpr double kFitMargin = 0.1;
// The closest a fit zooms in, so a dot doesn't fill the screen
constexpr double kMaxFitZoom = 8.0;

/*
 * The camera that shows the whole box as large as it fits on a canvas of
 * that size, centered, with margin left on each side. The view keeps its
 * rotation, so the box is measured along the view's axes: a turned view
 * fits the box's corners as they lie on screen. It zooms in no closer
 * than maxZoom (canvas width over the camera's). A box that's inside out
 * or a canvas with no size gives the camera back unchanged
 */
inline Camera FitCameraToBox(const Camera& camera, const WorldBox& box,
                             Vector2 canvas, double margin = kFitMargin,
                             double maxZoom = kMaxFitZoom) {
    if (canvas.x <= 0 || canvas.y <= 0 || box.x1 < box.x0 || box.y1 < box.y0) {
        return camera;
    }
    Vector2 center((box.x0 + box.x1) / 2, (box.y0 + box.y1) / 2);

    // Half the box along the view's axes, the same turn as Camera::WorldSpaceToLocal
    double c = std::cos(camera.GetRotation());
    double s = std::sin(camera.GetRotation());
    double halfX = 0, halfY = 0;
    for (double x : {box.x0, box.x1}) {
        for (double y : {box.y0, box.y1}) {
            double dx = x - center.x, dy = y - center.y;
            halfX = std::max(halfX, std::abs(dx * c - dy * s));
            halfY = std::max(halfY, std::abs(dx * s + dy * c));
        }
    }

    // The view keeps the canvas's shape, so the box tighter side sets
    // the width, grown so the box fills all but the margins
    double aspect = canvas.y / canvas.x;
    double fill = std::max(0.1, 1 - 2 * margin);
    double width = std::max(2 * halfX, 2 * halfY / aspect) / fill;
    width = std::max(width, canvas.x / maxZoom);

    Camera fitted = camera;
    fitted.SetPosition(center);
    fitted.SetSize(Vector2(width, width * aspect));
    return fitted;
}
