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
}

ViewDelta GestureBridge::Process(double time, float canvasWidth,
                                 float canvasHeight) {
    result = matcher.Feed(time, touches);

    ViewDelta delta;
    driving = false;

    if (result.fingers == 3) {
        ProcessSwipe(delta);
        return delta;
    }
    swipeFired = false;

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
            delta.dy = result.translation.y / aspect * canvasHeight *
                       config.panGain;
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

void GestureBridge::ProcessSwipe(ViewDelta& delta) {
    if (!config.enableSwipe || swipeFired) {
        return;
    }

    // Totals since the three fingers came down, in pad widths. They are
    // kept whichever gesture type the matcher locked to, since fingers
    // drifting apart during a swipe can look like a pinch
    double dx = result.totalTranslation.x;
    double dy = result.totalTranslation.y;

    if (std::abs(dx) < config.swipeDistance ||
        std::abs(dx) < config.swipeDominance * std::abs(dy)) {
        return;
    }

    // Fingers moving left turn to the next page
    delta.pageSwipe = dx < 0.0 ? 1 : -1;
    swipeFired = true;
}
