#pragma once

// Zooming the editor's view from the mouse wheel, about the pointer so the
// part of the note under it stays under it. The camera does the moving
// (Camera::ZoomAbout); these turn the wheel and the pointer into its terms

#include "Camera.hpp"
#include "math/Vector2.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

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

    // Half the box along the view's axes, the same turn as
    // Camera::WorldSpaceToLocal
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

// A view to come back to: the camera, and the canvas size it was shown on
struct SavedView {
    Camera camera;
    Vector2 canvas;
};

/*
 * The saved view on a canvas of this size. It's centered on the same
 * point, turned the same way and zoomed the same amount, so a window
 * resized since still shows the same part of the note
 */
inline Camera RestoreView(const SavedView& view, Vector2 canvas) {
    Camera camera = view.camera;
    if (canvas.x <= 0 || canvas.y <= 0 || view.canvas.x <= 0) {
        return camera;
    }
    double scale = view.camera.GetSize().x / view.canvas.x;
    camera.SetSize(canvas * scale);
    return camera;
}

/*
 * The views a jump left behind, like a zoom to a selection, newest last,
 * for Previous view to go back through. Only jumps are remembered, not
 * every pan and zoom, so going back undoes the jump and not the scrolling
 * around after it. It keeps the newest kMaxViews
 */
class ViewHistory {
public:
    static constexpr size_t kMaxViews = 20;

    // Before a jump: the view being left. The same view twice in a row is
    // kept once
    void Remember(const Camera& camera, Vector2 canvas) {
        if (!views.empty() && SameView(views.back().camera, camera)) {
            return;
        }
        views.push_back({camera, canvas});
        if (views.size() > kMaxViews) {
            views.erase(views.begin());
        }
    }

    bool CanGoBack() const { return !views.empty(); }
    size_t Size() const { return views.size(); }

    /*
     * Takes the newest view off, as it would show on a canvas of this
     * size (see RestoreView). False, with out unchanged, if there's none
     */
    bool Back(Vector2 canvas, Camera& out) {
        if (views.empty()) {
            return false;
        }
        out = RestoreView(views.back(), canvas);
        views.pop_back();
        return true;
    }

    // Another note was opened, so these views are of the wrong note
    void Clear() { views.clear(); }

private:
    static bool SameView(const Camera& a, const Camera& b) {
        return a.GetPosition().x == b.GetPosition().x &&
               a.GetPosition().y == b.GetPosition().y &&
               a.GetSize().x == b.GetSize().x &&
               a.GetSize().y == b.GetSize().y &&
               a.GetRotation() == b.GetRotation();
    }

    std::vector<SavedView> views;
};

/*
 * Zooming to a selection, the view that fits the box (FitCameraToBox),
 * the view being left is kept first so Previous view comes back
 * to it
 */
inline Camera JumpToBox(ViewHistory& history, const Camera& camera,
                        const WorldBox& box, Vector2 canvas) {
    if (canvas.x <= 0 || canvas.y <= 0 || box.x1 < box.x0 || box.y1 < box.y0) {
        return camera;
    }
    history.Remember(camera, canvas);
    return FitCameraToBox(camera, box, canvas);
}

// Zoom levels shown as a percent. Past them the readout is a factor
constexpr double kPercentMin = 0.1;  // 10%
constexpr double kPercentMax = 10.0; // 1000%

/*
 * A count kept short for a toolbar: 250, then 2.5k, 25k, then M and B,
 * and an exponent past those
 */
inline std::string ShortNumber(double n) {
    char text[32];
    const struct {
        double size;
        const char* suffix;
    } kUnits[] = {{1e9, "B"}, {1e6, "M"}, {1e3, "k"}};
    if (n >= 1e12 * 0.9995) {
        // Like 3e14, the power of ten it's nearest
        std::snprintf(text, sizeof(text), "1e%.0f", std::round(std::log10(n)));
        return text;
    }
    for (const auto& unit : kUnits) {
        // Just under a unit goes up to it, so 999.6 shows as 1.0k and not
        // 1000, and 999,999 as 1.0M and not 1000k
        if (n >= unit.size * 0.9995) {
            double scaled = n / unit.size;
            std::snprintf(text, sizeof(text),
                          scaled < 9.95 ? "%.1f%s" : "%.0f%s", scaled,
                          unit.suffix);
            return text;
        }
    }
    std::snprintf(text, sizeof(text), "%.0f", n);
    return text;
}

/*
 * The zoom level for the toolbar, zoom being the canvas width over the
 * camera's (1 is 100%). From 10% to 1000% it's a percent. Further in it's
 * how many times bigger (x40), and further out how many times smaller
 * (÷40), so it never rounds down to 0% however far out the view goes
 */
inline std::string ZoomLabel(double zoom) {
    if (!(zoom > 0) || std::isinf(zoom)) {
        return "?";
    }
    if (zoom > kPercentMax) {
        return "\xC3\x97" + ShortNumber(zoom); // ×
    }
    if (zoom < kPercentMin) {
        return "\xC3\xB7" + ShortNumber(1 / zoom); // ÷
    }
    char text[16];
    std::snprintf(text, sizeof(text), "%.0f%%", zoom * 100);
    return text;
}
