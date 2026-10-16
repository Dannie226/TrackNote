#ifndef TRACKNOTE_GESTUREBRIDGE_H
#define TRACKNOTE_GESTUREBRIDGE_H

#pragma once

#include "GestureMatcher.hpp"
#include <vector>


/*
 *
 *
 * Call 
 * ViewDelta d = bridge.update(glfwGetTime(), touchpadReader.getContacts(),
 *                           touchpadReader.aspectRatio(), width, height);
 * Each frame to get the deltas since the last frame
 */


/*
 * What the two finger gesture changed this frame, in window pixels.
 * Nothing is applied here, the caller decides what to do with it:
 *   pan:    move by (dx, dy)
 *   zoom:   multiply by scale about (ax, ay)
 *   rotate: turn by rotation radians about (ax, ay), window y points down
 * Only the part for the recognized gesture is non-neutral.
 */
struct ViewDelta {
    double dx = 0.0;
    double dy = 0.0;
    double scale = 1.0;
    double rotation = 0.0;
    // Pivot of scale and rotation, the fingers' centroid
    double ax = 0.0;
    double ay = 0.0;
    // Three finger swipe, set on the one frame it is recognized and 0 on
    // every other. +1 for a swipe left (next page), -1 for a swipe right
    // (previous page), like turning the pages of a book
    int pageSwipe = 0;
};

/*
 * Glue between touchpad contacts and GestureMatcher.
 *
 * Contacts are anything iterable that yields (id, contact) pairs where the
 * contact has x and y normalized to 0..1 over the pad, e.g. the
 * std::map<int, Contact> from WindowsTouchpadReader::getContacts(), so no
 * platform header is needed here:
 *
 *     ViewDelta d = bridge.update(glfwGetTime(), reader.getContacts(),
 *                                 reader.aspectRatio(), width, height);
 *
 * Positions are given to the matcher in "pad width" units (y scaled by the
 * pad's aspect ratio) so scroll, pinch and rotate are measured evenly.
 * Results are mapped back to window pixels the same way the touchpad
 * backend maps contacts to the window.
 */
class GestureBridge {
public:
    struct Config {
        // Pan speed multiplier, 1.0 = follows the fingers 1:1
        double panGain = 1.0;
        // Exponent applied to the pinch scale, 1.0 = 1:1
        double zoomGain = 1.0;
        bool enablePan = true;
        bool enableZoom = true;
        bool enableRotate = true;
        bool enableSwipe = true;
        // Three finger travel along the pad needed for a page swipe, as a
        // part of the pad's width
        double swipeDistance = 0.25;
        // The swipe has to be this many times longer sideways than up or
        // down, so a vertical three finger gesture doesn't turn the page
        double swipeDominance = 1.5;
    };

    GestureBridge();
    GestureBridge(Config config, GestureMatcher::Config matcherConfig);

    // Call once per frame. padAspect = pad height / pad width
    template <class Contacts>
    ViewDelta update(double time, const Contacts& contacts, float padAspect,
                     float canvasWidth, float canvasHeight) {
        aspect = padAspect > 0.0f ? (double)padAspect : 1.0;

        touches.clear();
        for (const auto& entry : contacts) {
            GestureMatcher::Touch t;
            t.id = entry.first;
            t.position = Vector2(entry.second.x, entry.second.y * aspect);
            touches.push_back(t);
        }

        return Process(time, canvasWidth, canvasHeight);
    }

    // A two finger gesture is currently recognized
    bool gesturing() const { return driving; }

    // Raw matcher output from the last update, for anything not covered
    // by ViewDelta (type, score, totals, velocities)
    const GestureMatcher::Result& last() const { return result; }

    void Reset();

private:
    ViewDelta Process(double time, float canvasWidth, float canvasHeight);
    // Three fingers: sets delta.pageSwipe once per swipe
    void ProcessSwipe(ViewDelta& delta);

    Config config;
    GestureMatcher matcher;
    std::vector<GestureMatcher::Touch> touches;
    GestureMatcher::Result result;
    double aspect = 1.0;
    bool driving = false;
    // This swipe already turned a page, it can't again until the fingers lift
    bool swipeFired = false;
};

#endif //TRACKNOTE_GESTUREBRIDGE_H
