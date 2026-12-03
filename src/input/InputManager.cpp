//
// Created by mt917 on 10/3/2026.
//
#include "InputManager.h"
#include "abstrack/tracking/Mapping.hpp"
#include <iterator>
#include <map>

namespace {
// How long a lone finger waits before inking, in seconds. Fingers of a two
// finger gesture land within about this much of each other
constexpr double kGestureHold = 0.06;
}

void InputManager::addBackend(std::unique_ptr<InputBackend> backend) {
    backends_vec.push_back(std::move(backend));
}

TrackpadInfo InputManager::trackpad() const {
    for (const auto& backend : backends_vec) {
        TrackpadInfo info = backend->trackpadInfo();
        if (info.found) {
            return info;
        }
    }
    return {};
}

void InputManager::endFrame() {
    if (!updatedThisFrame) {
        for (auto& backend : backends_vec) {
            backend->setSystemCursorOff(false);
        }
    }
    updatedThisFrame = false;
}

bool InputManager::padFinger(float& x, float& y) const {
    if (!padFingerDown) {
        return false;
    }
    x = padFingerX;
    y = padFingerY;
    return true;
}

void InputManager::update(const InputContext& ctx, bool uiWantsMouse) {
    event_vec.clear();
    brushes_vec.clear();
    updatedThisFrame = true;

    std::vector<BrushDetails> raw;
    TrackpadInfo pad;
    bool padFromFingers = false;
    for (auto& backend : backends_vec) {
        size_t before = raw.size();
        backend->poll(ctx, raw);
        if (padFromFingers) {
            continue;
        }
        for (size_t i = before; i < raw.size(); i++) {
            if (raw[i].source != BrushSource::Touchpad) {
                continue;
            }
            TrackpadInfo info = backend->trackpadInfo();
            if (info.found) {
                pad = info;
                padFromFingers = true;
            }
            break;
        }
    }

    // Touchpad contacts come in as fractions of the pad. In absolute mode
    // the trackpad area maps onto the canvas, otherwise they don't draw
    TrackingSettings mapping;
    mapping.screenArea = {ctx.canvasWidth / 2, ctx.canvasHeight / 2,
                          ctx.canvasWidth, ctx.canvasHeight};
    mapping.trackpadArea = ctx.trackpadArea;
    mapping.rotation = ctx.trackpadRotation;
    if (!padFromFingers) {
        pad = trackpad();
    }
    float padWidth = pad.widthMm > 0 ? pad.widthMm : 1.0f;
    float padHeight = pad.heightMm > 0 ? pad.heightMm : 1.0f;

    // Every finger on the pad, 0 to 1 across it, for the gesture bridge
    struct PadContact {
        float x;
        float y;
    };
    std::map<int, PadContact> padContacts;

    const bool padDraws = ctx.touchpadDraws && !ctx.readMode;
    // The pad is the pen in absolute mode, so the system's own cursor
    // movement from it is turned off while it is (read mode needs it back,
    // clicking and dragging there pans)
    for (auto& backend : backends_vec) {
        backend->setSystemCursorOff(padDraws);
    }
    padFingerDown = false;
    for (auto it = raw.begin(); it != raw.end();) {
        if (it->source != BrushSource::Touchpad) {
            ++it;
            continue;
        }
        padContacts[it->id] = {it->x, it->y};
        if (!padFingerDown) {
            padFingerDown = true;
            padFingerX = it->x;
            padFingerY = it->y;
        }
        if (!padDraws) {
            it = raw.erase(it);
            continue;
        }
        ScreenPoint p = MapFingerToScreen(mapping, it->x, it->y, padWidth,
                                          padHeight);
        it->x = p.x;
        it->y = p.y;
        ++it;
    }

    // One finger draws, two or more don't. Read mode has its own rules.
    // A click in relative mode always draws, whatever is on the pad: a
    // click and drag often has one finger holding the click and another
    // moving the cursor
    const double now = glfwGetTime();
    bool clicking = false;
    if (!ctx.touchpadDraws && !ctx.mouseDraws) {
        for (const BrushDetails& brush : raw) {
            if (brush.source == BrushSource::Mouse) {
                clicking = true;
            }
        }
    }
    if (ctx.readMode || padContacts.empty()) {
        padLatched = false;
        padHoldSince = -1.0;
        haveHold = false;
    } else {
        if (padContacts.size() >= 2) {
            padLatched = true;
        } else if (!padLatched && !hasPrimary && padHoldSince < 0.0) {
            padHoldSince = now;
        }
        const bool holding = !padLatched && !hasPrimary &&
                             now - padHoldSince < kGestureHold;
        if ((padLatched || holding) && !clicking) {
            // Ink from any source stops, which ends a stroke already going
            for (auto it = raw.begin(); it != raw.end();) {
                if (holding && !haveHold && it->source == BrushSource::Touchpad) {
                    haveHold = true;
                    holdX = it->x;
                    holdY = it->y;
                }
                it = raw.erase(it);
            }
        }
    }

    // Ignore mouse presses that began on an ImGui widget, until released
    std::set<Key> nowDown;
    for (const BrushDetails& brush : raw) {
        Key k = keyOf(brush);
        nowDown.insert(k);

        if (brush.source == BrushSource::Mouse && !seen.count(k) &&
            uiWantsMouse) {
            blocked.insert(k);
        }

        if (!blocked.count(k)) {
            brushes_vec.push_back(brush);
        }
    }

    for (auto it = blocked.begin(); it != blocked.end();) {
        it = nowDown.count(*it) ? std::next(it) : blocked.erase(it);
    }
    seen = nowDown;

    // Read mode: Click and drag pans by inserting a ghost finger
    // that mimics the single finger
    const bool clicked = ctx.readMode && !brushes_vec.empty();
    if (ctx.readMode) {
        brushes_vec.clear();
    }

    // Stay with one primary pointer until it lifts
    const BrushDetails* primary = nullptr;
    if (hasPrimary) {
        for (const auto& s : brushes_vec) {
            if (keyOf(s) == primary_) {
                primary = &s;
                break;
            }
        }
    }

    if (hasPrimary && !primary) {
        event_vec.push_back(
            {primarySource, primary_.second, BrushPhase::Up, last_x, last_y});
        hasPrimary = false;
        lockout = true;
    }

    if (brushes_vec.empty()) {
        lockout = false;
    }

    if (!hasPrimary && !lockout && !brushes_vec.empty()) {
        // Touchpad beats mouse, since Windows also moves the cursor for the pad
        const BrushDetails* pick = &brushes_vec.front();
        for (const auto& s : brushes_vec) {
            if (s.source == BrushSource::Touchpad) {
                pick = &s;
                break;
            }
        }

        hasPrimary = true;
        primary_ = keyOf(*pick);
        primarySource = pick->source;
        last_x = pick->x;
        last_y = pick->y;
        if (pick->source == BrushSource::Touchpad && haveHold) {
            // Start where the finger landed, not where it is after the wait
            event_vec.push_back({pick->source, pick->id, BrushPhase::Down,
                                 holdX, holdY});
            if (holdX != pick->x || holdY != pick->y) {
                event_vec.push_back({pick->source, pick->id,
                                     BrushPhase::Drawing, pick->x, pick->y});
            }
        } else {
            event_vec.push_back(
                {pick->source, pick->id, BrushPhase::Down, pick->x, pick->y});
        }
        haveHold = false;
    } else if (primary && (primary->x != last_x || primary->y != last_y)) {
        last_x = primary->x;
        last_y = primary->y;
        event_vec.push_back({primary->source, primary->id, BrushPhase::Drawing,
                             primary->x, primary->y});
    }

    // Two finger gestures, which never draw
    // While locked out the gestures are reset and nothing is reported; 
    // Lockout keeps them disabled for a moment after to prevent misinput
    // Otherwise they are fed every frame, even with no fingers, so a lift is
    // noticed. The aspect ratio is pad height over width, 1 if the size is
    // unknown
    // The draw key doesn't count while two fingers are down, they gesture
    const bool drawingActive =
        hasPrimary || lockout || (ctx.mouseDraws && !padLatched);
    // In absolute mode the pad gestures once two fingers have come down
    if ((padDraws && !padLatched) || drawingActive) {
        gestures.Reset();
        view_delta = ViewDelta();
        if (drawingActive) {
            gestures.Lockout(now);
        }
    } else {
        // Read mode: a single finger that is clicking gets a copy beside it
        // (id -1, a little to the right) so the matcher sees a two finger drag
        if (clicked && padContacts.size() == 1) {
            PadContact c = padContacts.begin()->second;
            padContacts[-1] = {c.x + 0.05f, c.y};
        }
        float aspect = padHeight / padWidth;
        view_delta = gestures.update(glfwGetTime(), padContacts, aspect,
                                     ctx.canvasWidth, ctx.canvasHeight);
    }
}
