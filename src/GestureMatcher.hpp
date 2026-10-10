#pragma once

#include "math/Vector2.hpp"
#include <cstddef>
#include <vector>

/*
 * Matches up to a three finger trackpad gesture
 *
 * Input is three lists of points with no timing information
 *
 */
class GestureMatcher {
  public:

    struct Sample {
        Vector2 position;
        double time = 0.0;
    }

    using Points = std::vector<Vector2>;

    enum class Type {
        None,
        Scroll,
        Pinch,
        Rotate,
    };

    struct Config {
        // Centroid travel distance needed to count as a swipe
        double swipeDistance = 0.01;
        // Spread change needed to count as a pinch
        double pinchRatio = 1.1;
        // Rotation angle (radians) needed to count as a rotate
        double rotateAngle = 10.0 * 3.14159265358979323846 / 180.0;
        // Time for fingers down to count as a gesture
        double downThreshold = 0.05;
    };

    struct Result {
        Type type = Type::None;
        size_t fingers = 0;
        // 0.0 to 1.0, likelyhood of matching the gesture type
        double score = 0.0;
        // Changes since the previous update
        Vector2 translation;
        double scale = 1.0;
        double rotation = 0.0;
        // Rates of change
        Vector2 velocity;
        double scaleRate = 0.0;
        double angularVelocity = 0.0;

        // Centroid at the end up an update
        Vector2 center;

        // Seconds since fingers were down
        double duration = 0.0;

    };

    GestureMatcher();
    explicit GestureMatcher(Config config);

    /*
     * Classifies the inputs as one of the gestures.
     * Returns Type::None if no gesture matches the threshold
     */
    Result Classify(Points& a);
    Result Classify(Points& a, Points& b);
    Result Classify(Points& a, Points& b, Points& c);

    void Reset();

  private:

    struct Frame {
        std::vector<Vector2> points;
        Vector2 center;
        double spread = 0.0;
    }

    struct State {
        bool active = false;
        size_t count = 0;
        double startTime = 0.0;
        double lastTime = 0.0;
        Frame prev;
        Vector2 totalTranslation;
        double totalLogScale = 0.0;
        double totalRotation = 0.0;
        double score = 0.0;
        Type lockedType = Type::None;

    Result UpdateFingers(Points** fingers, size_t count);
    bool Lock();


    static Frame TakeFrame(const Points* const* fingers, size_t count,
                           double t);
    static double FrameRotation(const Frame& a, const Frame& b);

    Config config;
    State state;
};
