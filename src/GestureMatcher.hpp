#pragma once

#include "math/Vector2.hpp"
#include <cstddef>
#include <string>
#include <vector>

/*
 * Matches up to a three finger trackpad gesture
 *
 * Input is three lists of points with no timing information
 *
 */
class GestureMatcher {
  public:
    using Points = std::vector<Vector2>;

    enum class Type {
        None,
        SwipeLeft,
        SwipeRight,
        SwipeUp,
        SwipeDown,
        PinchIn,
        PinchOut,
        RotateClockwise,
        RotateCounterClockwise,
    };

    struct Config {
        // Centroid travel distance needed to count as a swipe
        double swipeDistance = 0.10;
        // Spread change needed to count as a pinch
        double pinchRatio = 1.3;
        // Rotation angle (radians) needed to count as a rotate
        double rotateAngle = 20.0 * 3.14159265358979323846 / 180.0;
    };

    struct Result {
        Type type = Type::None;
        size_t fingers = 0;
        // 0.0 to 1.0, rating of how well it matches the gesture type
        double score = 0.0;
        Vector2 translation;
        double scale = 1.0;
        double rotation = 0.0;
    };

    struct TemplateMatch {
        // Empty if nothing matched above minScore
        std::string name;
        double score = 0.0;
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

    /*
     * Stores a custom gesture. Matching ignores position and size
     * but keeps direction and aspect ratio
     */
    void AddTemplate(std::string& name, Points& a);
    void AddTemplate(std::string& name, Points& a, Points& b);
    void AddTemplate(std::string& name, Points& a, Points& b, Points& c);

    /*
     * Finds the best matching template.
     * Returns an empty name if the best score is below minScore
     */
    TemplateMatch MatchTemplate(Points& a, double minScore = 0.0) ;
    TemplateMatch MatchTemplate(Points& a, Points& b, double minScore = 0.0) ;
    TemplateMatch MatchTemplate(Points& a, Points& b, Points& c, double minScore = 0.0) ;

  private:
    struct Template {
        std::string name;
        size_t fingers = 0;
        Points path;
    };

    Result ClassifyFingers(Points** fingers, size_t count);

    void AddTemplateFingers(std::string& name, Points** fingers, size_t count);

    TemplateMatch MatchTemplateFingers(Points** fingers, size_t count, double minScore);

    Points NormalizePath(Points& a, Points& b, Points& c);

    Config config;
    std::vector<Template> templates;
};
