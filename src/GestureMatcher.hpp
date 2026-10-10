#pragma once

#include "math/Vector2.hpp"
#include <cstddef>
#include <vector>

/*
 * Incremental matcher for up to three finger trackpad gestures
 *
 * Input is one time-stamped track per finger, sorted by ascending time.
 * Whenever any finger changes, every finger must get a new sample at that
 * time, a finger that did not move repeats its last position. That keeps
 * the tracks lined up so nothing has to be interpolated. A finger's
 * position at a time is its latest sample at or before it.
 *
 * The caller keeps appending to the same tracks and calls Update() after
 * new samples arrive. Only samples newer than the previous Update() are
 * processed, and each one is a frame to compare with the one before.
 *
 * A gesture starts when all fingers are down. Once the movement since the
 * start passes a threshold the matcher locks to one gesture type, then
 * every Update() reports how much the gesture changed since the last one.
 * The lock holds until the fingers lift (an empty track), the number of
 * fingers changes, time goes backward, or Reset() is called.
 */
class GestureMatcher {
  public:
    struct Sample {
        Vector2 position;
        // Seconds, any consistent origin
        double time = 0.0;
    };

    using Points = std::vector<Sample>;

    struct Touch {
        // Unique per finger when down
        int id;
        bool down;
        Vector2 position;
    };

    enum class Type {
        // Nothing recognized yet, or no fingers down
        None,
        // Centroid movement in any direction
        Scroll,
        // Fingers moving toward or away from their centroid
        Pinch,
        // Fingers turning around their centroid
        Rotate,
    };

    struct Config {
        // Centroid travel needed to lock to a scroll
        double scrollDistance = 0.03;
        // Spread change needed to lock to a pinch
        double pinchRatio = 1.1;
        // Rotation (radians) needed to lock to a rotate
        double rotateAngle = 10.0 * 3.14159265358979323846 / 180.0;
        // Multi-finger gestures only start once all fingers have been
        // down together for at least this long (seconds)
        double minOverlap = 0.03;
    };

    /*
     * Only the component belonging to `type` is filled in per update, the
     * others stay at their neutral value. The totals are always filled in.
     */
    struct Result {
        Type type = Type::None;
        size_t fingers = 0;
        // 0.0 to 1.0, statistical likelyhood of matching the gesture type,
        // measured when the gesture locked
        double score = 0.0;

        // Change since the previous Update()
        // Scroll: centroid movement, in the same axes as the input
        Vector2 translation;
        // Pinch: multiplicative factor, above 1 when fingers move apart
        double scale = 1.0;
        // Rotate: radians, positive is counter clockwise when y points up
        double rotation = 0.0;

        // Rates for the same update, per second
        Vector2 velocity;
        double scaleRate = 0.0;       // d ln(scale) / dt
        double angularVelocity = 0.0; // radians

        // Centroid of the fingers at the end of this update, input units
        Vector2 center;

        // Everything since the gesture started
        Vector2 totalTranslation;
        double totalScale = 1.0;
        double totalRotation = 0.0;
        // Seconds since all fingers were down
        double duration = 0.0;
    };

    GestureMatcher();
    explicit GestureMatcher(Config config);


    /*
     * Gives platform independent data to the GestureMatcher
     * Feeds one poll from the trackpad and returns the current gesture.
     */
    Result Feed(double time, const std::vector<Touch>& touches);

    /*
     * Feeds the latest tracks. Returns Type::None until a gesture locks,
     * then the type and what changed since the last call.
     */
    Result Update(const Points& a);
    Result Update(const Points& a, const Points& b);
    Result Update(const Points& a, const Points& b, const Points& c);

    // Reset current gesture and the fingers 
    void Clear();

    // Fingers currently down
    size_t FingerCount() const;

    // Forgets the current gesture
    void Reset();

  private:
    struct Frame {
        std::vector<Vector2> points;
        Vector2 center;
        double spread = 0.0;
    };

    // Fingers given to Feed()
    struct Finger {
        int id;
        Vector2 position;
        Points track;
    };

    struct State {
        bool active = false;
        size_t count = 0;
        double startTime = 0.0;
        // Everything up to this time has been processed
        double lastTime = 0.0;
        Frame prev;
        // Totals since start
        Vector2 accTranslation;
        double accLogScale = 0.0;
        double accRotation = 0.0;
        Type locked = Type::None;
        double score = 0.0;
    };

    Result UpdateFingers(const Points* const* fingers, size_t count);
    // Locks to a type if the totals passed a threshold
    bool TryLock();

    static Frame TakeFrame(const Points* const* fingers, size_t count,
                           double t);
    static double FrameRotation(const Frame& a, const Frame& b);
    
    static constexpr size_t maxSamples = 256;
    // In touch order for Feed()
    std::vector<Finger> fingers;
    Config config;
    State state;
};
