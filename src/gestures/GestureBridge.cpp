#include "GestureBridge.hpp"

#include <cmath>

GestureBridge::GestureBridge() {}

GestureBridge::GestureBridge(Config cfg, GestureMatcher::Config matcherConfig)
    : config(cfg), matcher(matcherConfig) {}

void GestureBridge::Reset() {
    matcher.Clear();
    result = GestureMatcher::Result();
    driving = false;
}

ViewDelta GestureBridge::Process(double time, float canvasWidth,
                                 float canvasHeight) {
    result = matcher.Feed(time, touches);

    ViewDelta delta;
    driving = false;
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
