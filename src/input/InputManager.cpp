//
// Created by mt917 on 10/3/2026.
//
#include "InputManager.h"
#include "abstrack/tracking/Mapping.hpp"
#include <iterator>
#include <map>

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

    std::vector<BrushDetails> raw;
    for (auto& backend : backends_vec) {
        backend->poll(ctx, raw);
    }

    // Touchpad contacts come in as fractions of the pad. In absolute mode
    // the trackpad area maps onto the canvas, otherwise they don't draw
    TrackingSettings mapping;
    mapping.screenArea = {ctx.canvasWidth / 2, ctx.canvasHeight / 2,
                          ctx.canvasWidth, ctx.canvasHeight};
    mapping.trackpadArea = ctx.trackpadArea;
    mapping.rotation = ctx.trackpadRotation;
    TrackpadInfo pad = trackpad();
    float padWidth = pad.widthMm > 0 ? pad.widthMm : 1.0f;
    float padHeight = pad.heightMm > 0 ? pad.heightMm : 1.0f;

    // Every finger on the pad, 0 to 1 across it, for the gesture bridge
    struct PadContact {
        float x;
        float y;
    };
    std::map<int, PadContact> padContacts;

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
        if (!ctx.touchpadDraws) {
            it = raw.erase(it);
            continue;
        }
        ScreenPoint p = MapFingerToScreen(mapping, it->x, it->y, padWidth,
                                          padHeight);
        it->x = p.x;
        it->y = p.y;
        ++it;
    }

    // Two finger gestures only in relative mode, where the pad doesn't
    // draw. Fed every frame, even with no fingers, so a lift is noticed.
    // The aspect ratio is pad height over width, 1 if the size is unknown
    if (ctx.touchpadDraws) {
        gestures.Reset();
        view_delta = ViewDelta();
    } else {
        float aspect = padHeight / padWidth;
        view_delta = gestures.update(glfwGetTime(), padContacts, aspect,
                                     ctx.canvasWidth, ctx.canvasHeight);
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
        event_vec.push_back(
            {pick->source, pick->id, BrushPhase::Down, pick->x, pick->y});
    } else if (primary && (primary->x != last_x || primary->y != last_y)) {
        last_x = primary->x;
        last_y = primary->y;
        event_vec.push_back({primary->source, primary->id, BrushPhase::Drawing,
                             primary->x, primary->y});
    }

    // Two finger gestures only in relative mode, where the pad doesn't
    // draw. Fed every frame, even with no fingers, so a lift is noticed.
    // The aspect ratio is pad height over width, 1 if the size is unknown
    // When drawing there will be a 0.1 second lockout each frame if one doesn't
    // exist already
    const bool drawingActive = hasPrimary || lockout || ctx.mouseDraws;
    if (ctx.touchpadDraws || drawingActive) {
        gestures.Reset();
        view_delta = ViewDelta();
        gestures.Lockout(glfwGetTime());
    } else {
        float aspect = padHeight / padWidth;
        view_delta = gestures.update(glfwGetTime(), padContacts, aspect,
                                     ctx.canvasWidth, ctx.canvasHeight);
    }
}
