#pragma once

#include "editor/Canvas.hpp"

#include <optional>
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
    // Cue strokes are red, like the editor's, so they can't pass for ink
    static inline const Color kCueColor = Color(220, 38, 38);

    bool show = false;
    Tool tool = Tool::Pen;
    Color color = Color(0xDC2626);
    float width = 4.0f;
    float opacity = 0.06f; // how much the overlay dims the screen
    // Absolute mode: the trackpad area maps onto the screen and touching
    // draws. Relative: the pointer draws when clicked or the draw key is down
    bool absolute = false;
    bool drawKeyOn = false; // the draw key's toggle, in relative mode
    std::optional<InputPoint> lastTouch; // absolute mode, screen pixels
    Canvas canvas;
    // Cue mode's practice strokes, never saved and cleared when it ends
    bool cue = false;
    Canvas cueCanvas;
    Camera camera = Camera(Vector2(), Vector2(1.0, 1.0));

    void Toggle();
    // Switching mode or cue ends a stroke in progress. Ending cue mode
    // clears its strokes
    void SetAbsolute(bool on);
    void SetCue(bool on);

    /*
     * A press, drag and release at point (screen pixels on a screen of
     * the given size), from the mouse or the trackpad. The pen and
     * highlighter draw, the eraser removes whole strokes it touches.
     * In cue mode it all goes to cueCanvas, in red
     */
    void PenDown(InputPoint point, Vector2 screen);
    void PenMove(InputPoint point, Vector2 screen);
    void PenUp();
    // The canvas a press goes to now
    Canvas& Target() { return cue ? cueCanvas : canvas; }

    // A stroke or erase in progress ends here, so it isn't left open
    void Hide();
    // Kept between kMinOpacity and kMaxOpacity
    void SetOpacity(float value);
    // Removes every stroke, cue ones too. The overlay has no undo, so
    // this is final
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
