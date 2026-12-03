//
// Created by mt917 on 10/4/2026.
//

#ifndef TRACKNOTE_INPUTMANAGER_H
#define TRACKNOTE_INPUTMANAGER_H

#pragma once
#include <memory>
#include <set>
#include <utility>
#include <vector>

#include <GLFW/glfw3.h>

#include "abstrack/tracking/Tracking.hpp"
#include "gestures/GestureBridge.hpp"

enum class BrushSource {

    Mouse,
    Touchpad
    // others later

};

enum class BrushPhase {

    Up,     // connects to endStroke
    Down,   // connects to startStroke
    Drawing // connects to addPoint

};

enum class InputType {

    Draw,
    Scroll,
    Pinch

};

// Backends report the mouse in window coordinates and touchpad contacts
// as 0 to 1 across the pad (origin top-left). The manager maps touchpad
// contacts onto the canvas before making events
struct BrushDetails {

    BrushSource source;
    int id;
    float x;
    float y;
};

struct BrushEvent {

    BrushSource source;
    int id;
    BrushPhase phase;
    float x;
    float y;
};

struct InputContext {

    float canvasWidth;
    float canvasHeight;

    // Absolute mode: touchpad contacts draw. Otherwise only the mouse does
    bool touchpadDraws = true;
    // The draw key is down: the mouse draws as if its button were held
    bool mouseDraws = false;
    // Part of the pad that maps onto the whole canvas, as fractions of the
    // pad, turned by trackpadRotation degrees
    Area trackpadArea = {0.5f, 0.5f, 1.0f, 1.0f};
    float trackpadRotation = 0.0f;
    // Read mode: nothing draws, and clicking and dragging with one finger
    // counts as a two finger drag so it pans the view
    bool readMode = false;
};

class InputBackend {
public:
    virtual ~InputBackend() = default;
    virtual void poll(const InputContext& ctx,
                      std::vector<BrushDetails>& out) = 0;

    // The touchpad this backend reads, if it reads one
    virtual TrackpadInfo trackpadInfo() const { return {}; }

    // Absolute mode is drawing with the pad: the system's own cursor
    // movement from it should be off, and back on when this is false.
    // Called every frame, so it has to be cheap when nothing changes
    virtual void setSystemCursorOff(bool off) { (void)off; }
};

class InputManager {
public:

    void addBackend(std::unique_ptr<InputBackend> backend);

    void update(const InputContext& ctx, bool uiWantsMouse);

    // Call once per frame of the app, after the screens have been drawn.
    // When update() wasn't called this frame (the editor isn't open) the
    // pad is given back to the system, so leaving the editor in absolute
    // mode can't leave the pad dead
    void endFrame();

    const std::vector<BrushEvent>& events() const { return event_vec; }

    // The first backend's touchpad that was found
    TrackpadInfo trackpad() const;

    // A finger on the pad in the last update, 0 to 1 across it. Reported
    // in relative mode too, so the trackpad area window can show it
    bool padFinger(float& x, float& y) const;

    /*
     * What the two finger gesture on the pad changed in the last update,
     * in canvas pixels (see ViewDelta). Neutral when there is no gesture.
     * Only read while the pad is not drawing (relative mode), so drawing
     * and gestures never share fingers. Nothing is applied here, the
     * editor decides what a pan, zoom or rotate does
     */
    const ViewDelta& viewDelta() const { return view_delta; }

private:

    using Key = std::pair<int, int>;
    static Key keyOf(const BrushDetails& s) { return {(int)s.source, s.id}; }

    bool updatedThisFrame = false;

    std::vector<std::unique_ptr<InputBackend>> backends_vec;
    std::vector<BrushDetails> brushes_vec;
    std::vector<BrushEvent> event_vec;

    std::set<Key> blocked;
    std::set<Key> seen;

    bool hasPrimary = false;
    Key primary_{};
    BrushSource primarySource = BrushSource::Mouse;
    float last_x = 0;
    float last_y = 0;
    bool lockout = false; // if primary lifts. No one gets anything

    GestureBridge gestures;
    ViewDelta view_delta;

    // Drawing needs exactly one finger on the pad. Once two have been down
    // the pad only gestures until every finger lifts, so a finger left over
    // after a gesture doesn't start a stroke
    bool padLatched = false;
    // A lone finger waits a moment before inking, so a second finger that
    // lands just after it starts a gesture and not a dot. This is when the
    // lone finger landed, and (absolute mode) where, so a stroke that does
    // start keeps its beginning
    double padHoldSince = -1.0;
    bool haveHold = false;
    float holdX = 0;
    float holdY = 0;

    bool padFingerDown = false;
    float padFingerX = 0;
    float padFingerY = 0;
};

#endif // TRACKNOTE_INPUTMANAGER_H