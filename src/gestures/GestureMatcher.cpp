#include "./GestureMatcher.hpp"
#include <algorithm>
#include <cmath>

namespace {

constexpr double pi = 3.14159265358979323846;
constexpr double eps = 1e-9;

using Points = GestureMatcher::Points;
using Sample = GestureMatcher::Sample;

// Wraps an angle into [-pi, pi]
double NormalizeAngle(double a) {
    a = std::fmod(a, 2.0 * pi);
    if (a > pi) {
        a -= 2.0 * pi;
    } else if (a < -pi) {
        a += 2.0 * pi;
    }
    return a;
}

Vector2 Centroid(const std::vector<Vector2>& points) {
    Vector2 sum;
    for (const Vector2& p : points) {
        sum += p;
    }
    return points.empty() ? sum : sum / (double)points.size();
}

bool AllHavePoints(const Points* const* tracks, size_t count) {
    if (count == 0) {
        return false;
    }
    for (size_t i = 0; i < count; i++) {
        if (tracks[i]->empty()) {
            return false;
        }
    }
    return true;
}

// default Result with matching fingers for when no gesture is happening
GestureMatcher::Result NoGesture(size_t count) {
    GestureMatcher::Result r;
    r.fingers = count;
    return r;
}

/*
 * Position of a finger at time t: its latest sample at or before t. Times
 * before its first sample use the first sample. Nothing is interpolated,
 * tracks are expected to have a sample for every finger at every update.
 */
Vector2 PositionAt(const Points& track, double t) {
    // Time v before the sample
    auto after = std::upper_bound(
            track.begin(), track.end(), t,
        [](double v, const Sample& s) { return v < s.time; });

    return after == track.begin() ? track.front().position
                                  : (after - 1)->position;
}

} // namespace

GestureMatcher::GestureMatcher() {}

GestureMatcher::GestureMatcher(Config cfg) : config(cfg) {}

void GestureMatcher::Reset() {
    state = State();
}

void GestureMatcher::Clear() {
    state = State();
    fingers.clear();
}

size_t GestureMatcher::FingerCount() const {
    return fingers.size();
}

GestureMatcher::Result GestureMatcher::Feed(
        double time, const std::vector<Touch>& touches) {

    // Fingers got added or removed
    bool membershipChanged = false;

    // Drop fingers whose id is no longer reported, they have lifted
    for (auto it = fingers.begin(); it != fingers.end();) {
        bool down = false;
        for (const Touch& t : touches) {
            if (t.id == it->id) {
                down = true;
                break;
            }
        }

        if (down) {
            ++it;
        } else {
            it = fingers.erase(it);
            membershipChanged = true;
        }
    }

    // Sync active fingers whenever an update happens
    for (const Touch& t : touches) {
        Finger* found = nullptr;
        for (Finger& f : fingers) {
            if (f.id == t.id) {
                found = &f;
                break;
            }
        }

        if (found) {
            found->position = t.position;
        } else {
            Finger f;
            f.id = t.id;
            f.position = t.position;
            fingers.push_back(f);
            membershipChanged = true;
        }
    }

    if (membershipChanged) {
        Reset();
    }


    // Every report gives every finger a sample. A finger that did not move repeats its position
    for (Finger& f : fingers) {
        Sample sample;
        sample.position = f.position;
        sample.time = time;

        if (!f.track.empty() && sample.time < f.track.back().time) {
            sample.time = f.track.back().time;
        }

        f.track.push_back(sample);

        if (f.track.size() > maxSamples) {
            f.track.erase(f.track.begin(), f.track.end() - maxSamples);
        }
    }

    switch (fingers.size()) {
        case 2:
            return Update(fingers[0].track, fingers[1].track);
         case 3: 
            return Update(fingers[0].track, fingers[1].track, fingers[2].track);
         default: {
            // Gesture stopped
            Reset();
            Result result;
            result.fingers = fingers.size();
            return result;
         }
    }
}

GestureMatcher::Result GestureMatcher::Update(const Points& a) {
    const Points* tracks[] = {&a};
    return UpdateFingers(tracks, 1);
}

GestureMatcher::Result GestureMatcher::Update(const Points& a,
                                              const Points& b) {
    const Points* tracks[] = {&a, &b};
    return UpdateFingers(tracks, 2);
}

GestureMatcher::Result GestureMatcher::Update(const Points& a,
                                              const Points& b,
                                              const Points& c) {
    const Points* tracks[] = {&a, &b, &c};
    return UpdateFingers(tracks, 3);
}

/*
 * Positions of every finger at one instant, plus
 * their centroid and average distance from it
 */
GestureMatcher::Frame GestureMatcher::TakeFrame(const Points* const* tracks,
                                                size_t count, double t) {
    Frame f;
    for (size_t i = 0; i < count; i++) {
        f.points.push_back(PositionAt(*tracks[i], t));
    }

    f.center = Centroid(f.points);

    for (const Vector2& p : f.points) {
        f.spread += (p - f.center).Length();
    }
    if (!f.points.empty()) {
        f.spread /= (double)f.points.size();
    }

    return f;
}

/*
 * Average angle change of each finger around the centroid between two
 * frames. Frames are close in time so the change is always small and
 * never aliases.
 */
double GestureMatcher::FrameRotation(const Frame& a, const Frame& b) {
    if (a.spread <= eps || b.spread <= eps) {
        return 0.0;
    }

    double sum = 0.0;
    size_t used = 0;

    for (size_t i = 0; i < a.points.size(); i++) {
        Vector2 s = a.points[i] - a.center;
        Vector2 e = b.points[i] - b.center;
        // Ignore fingers too close to the centroid
        // TODO: 0.25 is not mathematical, needs to be tuned
        if (s.Length() < 0.25 * a.spread || e.Length() < 0.25 * b.spread) {
            continue;
        }

        sum += NormalizeAngle(std::atan2(e.y, e.x) - std::atan2(s.y, s.x));
        used++;
    }

    return used > 0 ? sum / (double)used : 0.0;
}

bool GestureMatcher::TryLock() {
    // Each measurement normalized so 1.0 is the threshold to count as a gesture
    double moveN = state.accTranslation.Length() / config.scrollDistance;
    double pinchN = std::abs(state.accLogScale) / std::log(config.pinchRatio);
    double rotateN = std::abs(state.accRotation) / config.rotateAngle;

    double max = std::max({moveN, pinchN, rotateN});
    if (max < 1.0) {
        return false;
    }

    // Highest gesture over the threshold is the one recognized
    if (moveN >= pinchN && moveN >= rotateN) {
        state.locked = Type::Scroll;
    } else if (pinchN >= rotateN) {
        state.locked = Type::Pinch;
    } else {
        state.locked = Type::Rotate;
    }

    state.score = max / (moveN + pinchN + rotateN);
    return true;
}

GestureMatcher::Result GestureMatcher::UpdateFingers(
    const Points* const* tracks, size_t count) {

    // Fingers lifted, the gesture is over
    if (!AllHavePoints(tracks, count)) {
        Reset();
        return NoGesture(count);
    }

    if (state.active && state.count != count) {
        Reset();
    }

    // Only the window where every finger is down is comparable
    double t0 = tracks[0]->front().time;
    double t1 = tracks[0]->back().time;
    for (size_t i = 1; i < count; i++) {
        t0 = std::max(t0, tracks[i]->front().time);
        t1 = std::min(t1, tracks[i]->back().time);
    }

    if (t1 < t0) {
        Reset();
        return NoGesture(count);
    }

    // Time went backward, or there is a gap in the data: new gesture
    if (state.active && (t1 < state.lastTime || t0 > state.lastTime)) {
        Reset();
    }

    if (!state.active) {
        if (count > 1 && t1 - t0 < config.minOverlap) {
            return NoGesture(count);
        }
        state.active = true;
        state.count = count;
        state.startTime = t0;
        state.lastTime = t0;
        state.prev = TakeFrame(tracks, count, t0);
    }

    // Change over this update
    Vector2 dTranslation;
    double dLogScale = 0.0;
    double dRotation = 0.0;

    // Start of the period the deltas cover
    double periodStart = state.lastTime;
    // Each sample of the first finger newer than the last update is a frame
    const Points& lead = *tracks[0];
    // Time v before the sample
    auto next = std::upper_bound(
        lead.begin(), lead.end(), state.lastTime,
        [](double v, const Sample& s) { return v < s.time; });

    double newest = state.lastTime;

    for (; next != lead.end() && next->time <= t1; ++next) {
        Frame cur = TakeFrame(tracks, count, next->time);
        newest = next->time;

        Vector2 ft = cur.center - state.prev.center;
        double fl = 0.0;
        if (state.prev.spread > eps && cur.spread > eps) {
            fl = std::log(cur.spread / state.prev.spread);
        }
        double fr = FrameRotation(state.prev, cur);

        state.accTranslation += ft;
        state.accLogScale += fl;
        state.accRotation += fr;

        dTranslation += ft;
        dLogScale += fl;
        dRotation += fr;

        state.prev = cur;

        // On the frame it locks, report everything so far so no
        // movement is lost to the recognition delay
        if (state.locked == Type::None && TryLock()) {
            dTranslation = state.accTranslation;
            dLogScale = state.accLogScale;
            dRotation = state.accRotation;
            periodStart = state.startTime;
        }
    }

    double dt = newest - periodStart;
    state.lastTime = newest;

    Result result;
    result.type = state.locked;
    result.fingers = count;
    result.score = state.score;
    result.duration = state.lastTime - state.startTime;
    result.center = state.prev.center;
    result.totalTranslation = state.accTranslation;
    result.totalScale = std::exp(state.accLogScale);
    result.totalRotation = state.accRotation;

    switch (state.locked) {
    case Type::Scroll:
        result.translation = dTranslation;
        if (dt > 0.0) {
            result.velocity = dTranslation / dt;
        }
        break;
    case Type::Pinch:
        result.scale = std::exp(dLogScale);
        if (dt > 0.0) {
            result.scaleRate = dLogScale / dt;
        }
        break;
    case Type::Rotate:
        result.rotation = dRotation;
        if (dt > 0.0) {
            result.angularVelocity = dRotation / dt;
        }
        break;
    case Type::None:
        break;
    }

    return result;
}
