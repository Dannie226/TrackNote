#pragma once

#include "editor/Canvas.hpp"

#include <vector>

/*
 * The screen overlay's drawing and controls, apart from its window, so
 * tests don't need one. The drawing is a Canvas with one unit per screen
 * pixel. It stays while the overlay is hidden, until it's cleared or the
 * app quits
 */
struct OverlayState {
    // Fully clear pixels let clicks through to the app underneath on
    // macOS, so the overlay never goes all the way to clear
    static constexpr float kMinOpacity = 0.02f;
    static constexpr float kMaxOpacity = 0.8f;

    bool show = false;
    Tool tool = Tool::Pen;
    Color color = Color(0xDC2626);
    float width = 4.0f;
    float opacity = 0.06f; // how much the overlay dims the screen
    Canvas canvas;
    Camera camera = Camera(Vector2(), Vector2(1.0, 1.0));

    void Toggle();
    // A stroke or erase in progress ends here, so it isn't left open
    void Hide();
    // Kept between kMinOpacity and kMaxOpacity
    void SetOpacity(float value);
    // Removes every stroke. The overlay has no undo, so this is final
    void Clear();
    bool HasDrawing() const;

    /*
     * The drawing's visible strokes, bottom first, for a new note. A
     * screen of the given size is shrunk to fit area, keeping its shape,
     * so the whole drawing shows when the note opens. Only the tool,
     * color, width and input points are set, for Canvas::AddStroke
     */
    std::vector<Stroke> StrokesForNote(Vector2 screen, Vector2 area) const;
};
