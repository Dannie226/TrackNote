#include "GestureBridge.hpp"

#include <cmath>

GestureBridge::GestureBridge() {}

GestureBridge::GestureBridge(Config cfg, GestureMatcher::Config matcherConfig)
    : config(cfg), matcher(matcherConfig) {}

void GestureBridge::Reset() {
    matcher.Clear();
    result = GestureMatcher::Result();
    driving = false;
    swipeFired = false;
    lockoutUntil = -1e9;
    trail.clear();
}

ViewDelta GestureBridge::Process(double time, float canvasWidth,
                                 float canvasHeight) {
    result = matcher.Feed(time, touches);

    ViewDelta delta;
    driving = false;

    // The matcher keeps following the fingers during a lockout, so the
    // gesture picks up cleanly after it, but nothing is reported
    const bool lockedOut = time < lockoutUntil;

    if (result.fingers == 3) {
        if (!lockedOut) {
            ProcessSwipe(delta, time);
            if (delta.pageSwipe != 0) {
                lockoutUntil = time + config.swipeLockout;
            }
        }
        return delta;
    }
    swipeFired = false;
    trail.clear();

    if (lockedOut) {
        return delta;
    }

    if (result.fingers != 2 || result.type == GestureMatcher::Type::None) {
        return delta;
    }

    // Pad space back to window pixels
    delta.ax = result.center.x * canvasWidth;
    delta.ay = (result.center.y / aspect) * canvasHeight;

    switch (result.type) {
    case GestureMatcher::Type::Scroll:
        if (config.enablePan) {
            delta.dx = result.translation.x * canvasWidth * config.panGain;
            delta.dy =
                result.translation.y / aspect * canvasHeight * config.panGain;
            driving = true;
        }
        break;
    case GestureMatcher::Type::Pinch:
        if (config.enableZoom) {
            delta.scale = std::pow(result.scale, config.zoomGain);
            driving = true;
        }
        break;
    case GestureMatcher::Type::Rotate:
        if (config.enableRotate) {
            delta.rotation = result.rotation;
            driving = true;
        }
        break;
    case GestureMatcher::Type::None:
        break;
    }

    return delta;
}

void GestureBridge::ProcessSwipe(ViewDelta& delta, double time) {
    if (!config.enableSwipe || swipeFired) {
        return;
    }

    // Totals since the three fingers came down, in pad widths. They are
    // kept whichever gesture type the matcher locked to, since fingers
    // drifting apart during a swipe can look like a pinch
    double dx = result.totalTranslation.x;
    double dy = result.totalTranslation.y;

    // The matcher started the gesture over, so the old trail means nothing
    if (!trail.empty() && result.duration < trail.back().duration) {
        trail.clear();
    }
    trail.push_back({time, result.duration, dx, dy});

    // Keep only the most recent movement
    size_t drop = 0;
    while (drop + 1 < trail.size() &&
           time - trail[drop].time > config.swipeWindow) {
        drop++;
    }
    trail.erase(trail.begin(),
                trail.begin() + static_cast<std::ptrdiff_t>(drop));

    // Needs a little movement to measure a speed from. Too short a span
    // would make one frame's noise look like a flick
    const TrailPoint& oldest = trail.front();
    double span = time - oldest.time;
    if (trail.size() < 2 || span < config.swipeWindow / 4.0) {
        return;
    }

    // Speed over the window, in pad widths per second
    double vx = (dx - oldest.x) / span;
    double vy = (dy - oldest.y) / span;

    // Fast enough, and mostly sideways in both the movement as a whole
    // and the flick itself
    if (std::abs(vx) < config.swipeVelocity ||
        std::abs(vx) < config.swipeDominance * std::abs(vy) ||
        std::abs(dx) < config.swipeDistance ||
        std::abs(dx) < config.swipeDominance * std::abs(dy)) {
        return;
    }

    // The flick has to go the way the fingers went overall, so a quick
    // jerk back at the end of a slow drag doesn't count
    if ((vx < 0.0) != (dx < 0.0)) {
        return;
    }

    // Fingers moving left turn to the next page
    delta.pageSwipe = vx < 0.0 ? 1 : -1;
    swipeFired = true;
    trail.clear();
}
