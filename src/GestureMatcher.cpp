#include "./GestureMatcher.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace {

double pi = 3.14159265358979323846;

using Points = GestureMatcher::Points;
using Fingers = Points**

double NormalizeAngle(double a) {
    a = std::fmod(a, 2.0 * pi);
    if (a > pi) {
        a -= 2.0 * pi;
    } else {
        a += 2.0 * pi;
    }
    return a;
}

Vector2 Centroid(Points& points) {
    Vector2 sum;
    for (const Vector2& p : points) {
        sum += p;
    }
    return points.empty() ? sum : sum / (double)points.size();
}

bool AllHavePoints(Fingers& fingers, size_t count) {
    if (count == 0) {
	    return false;
    }
    for (size_t i = 0; i < count; i++) {
        if (fingers[i]->empty()) {
            return false;
        }
    }
    return true;
}

/*
 * Positions of every finger at the first or last point, plus
 * their centroid and average distance from it
 */
struct Snapshot {
    Points points;
    Vector2 center;
    double spread = 0.0;
};

Snapshot TakeSnapshot(Fingers& fingers, size_t count, bool atStart) {
    Snapshot s;
    for (size_t i = 0; i < count; i++) {
        s.points.push_back(atStart ? fingers[i]->front() : fingers[i]->back());
    }

    s.center = Centroid(s.points);

    for (Vector2& p : s.points) {
        s.spread += (p - s.center).Length();
    }
    s.spread /= (double)s.points.size();

    return s;
}


} // namespace


GestureMatcher::GestureMatcher() {}

GestureMatcher::GestureMatcher(Config cfg) : config(cfg) {}

GestureMatcher::Result GestureMatcher::Classify(Points& a) {
    Points* fingers[] = {&a};
    return ClassifyFingers(fingers, 1);
}

GestureMatcher::Result GestureMatcher::Classify(Points& a,
                                                Points& b) {
    Points* fingers[] = {&a, &b};
    return ClassifyFingers(fingers, 2);
}

GestureMatcher::Result GestureMatcher::Classify(Points& a,
                                                Points& b,
                                                Points& c) {
    Points* fingers[] = {&a, &b, &c};
    return ClassifyFingers(fingers, 3);
}

void GestureMatcher::AddTemplate(std::string& name, Points& a) {
    Points* fingers[] = {&a};
    AddTemplateFingers(name, fingers, 1);
}

void GestureMatcher::AddTemplate(std::string& name, Points& a,
                                 Points& b) {
    Points* fingers[] = {&a, &b};
    AddTemplateFingers(name, fingers, 2);
}

void GestureMatcher::AddTemplate(std::string& name, Points& a,
                                 Points& b, Points& c) {
    Points* fingers[] = {&a, &b, &c};
    AddTemplateFingers(name, fingers, 3);
}

GestureMatcher::TemplateMatch GestureMatcher::MatchTemplate(
    Points& a, double minScore) {
    Points* fingers[] = {&a};
    return MatchTemplateFingers(fingers, 1, minScore);
}

GestureMatcher::TemplateMatch GestureMatcher::MatchTemplate(
    Points& a, Points& b, double minScore) {
    Points* fingers[] = {&a, &b};
    return MatchTemplateFingers(fingers, 2, minScore);
}

GestureMatcher::TemplateMatch GestureMatcher::MatchTemplate(
    Points& a, Points& b, Points& c, double minScore) {
    Points* fingers[] = {&a, &b, &c};
    return MatchTemplateFingers(fingers, 3, minScore);
}

GestureMatcher::Result GestureMatcher::ClassifyFingers(
    Points** fingers, size_t count) {
    Result result;

    if (!AllHavePoints(fingers, count)) {
        return result;
    }

    result.fingers = count;

    Snapshot start = TakeSnapshot(fingers, count, true);
    Snapshot end = TakeSnapshot(fingers, count, false);

    Vector2 delta = end.center - start.center;
    double move = delta.Length();

    // Spread ratio is above 1 when fingers move apart
    double ratio = 1.0;
    double rotation = 0.0;

    if (start.spread > 0 && end.spread > 0) {
        ratio = end.spread / start.spread;

        // Average angle change of each finger around the centroid.
        double sum = 0.0;
        size_t used = 0;

        for (size_t i = 0; i < count; i++) {
            Vector2 s = start.points[i] - start.center;
            Vector2 e = end.points[i] - end.center;
            // TODO: 0.25 is not mathematical, needs to be tuned
            if (s.Length() < 0.25 * start.spread ||
                e.Length() < 0.25 * end.spread) {
                continue;
            }

            sum += NormalizeAngle(std::atan2(e.y, e.x) - std::atan2(s.y, s.x));
            used++;
        }

        if (used > 0) {
            rotation = sum / (double)used;
        }
    }

    result.translation = delta;
    result.scale = ratio;
    result.rotation = rotation;

    // Each measurement normalized so 1.0 is the threshold to count as a gesture
    double moveN = move / config.swipeDistance;
    double pinchN = std::abs(std::log(ratio)) / std::log(config.pinchRatio);
    double rotateN = std::abs(rotation) / config.rotateAngle;

    if (std::max({moveN, pinchN, rotateN}) < 1.0) {
        return result;
    }

    // Highest gesture over the threshold is the one recognized
    double total = moveN + pinchN + rotateN;
    double max;

    if (moveN >= pinchN && moveN >= rotateN) {
        max = moveN;
        if (std::abs(delta.x) > std::abs(delta.y)) {
            result.type = delta.x > 0 ? Type::SwipeRight : Type::SwipeLeft;
        } else {
            result.type = delta.y > 0 ? Type::SwipeUp : Type::SwipeDown;
        }
    } else if (pinchN >= rotateN) {
        max = pinchN;
        result.type = ratio > 1.0 ? Type::PinchOut : Type::PinchIn;
    } else {
        max = rotateN;
        result.type = rotation > 0.0 ? Type::RotateCounterClockwise
                                     : Type::RotateClockwise;
    }

    result.score = max / total;
    return result;
}
