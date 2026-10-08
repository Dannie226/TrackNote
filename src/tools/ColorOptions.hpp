#pragma once

#include "math/Color.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

/*
 * Hue, saturation, value form of a color.
 * The picker edits shade through this because brightness is
 * one number here instead of three.
 * h is 0 to 360, s and v are 0 to 1
 */
struct Hsv {
    float h = 0.0f;
    float s = 0.0f;
    float v = 0.0f;
};

/*
 * Grays have no hue, so their h is 0
 */
Hsv ColorToHsv(Color color);

/*
 * Hue wraps around (-120 is 240), s and v are clamped to 0 to 1
 */
Color HsvToColor(Hsv hsv, uint8_t alpha = 255);

/*
 * Sets brightness (0 is black, 1 is full color) and keeps hue,
 * saturation, and opacity
 */
Color WithShade(Color color, float value);

/*
 * Opacity is 0 to 1 and lives in the alpha byte, so it travels
 * with the color into strokes and undo actions
 */
float GetOpacity(Color color);
Color WithOpacity(Color color, float opacity);

bool SameColor(Color a, Color b);

/*
 * Most recently used colors, newest first.
 * Using a color that is already in the list moves it to the front
 * instead of adding a copy
 */
class RecentColors {
  public:
    static constexpr size_t kDefaultCapacity = 8;

    explicit RecentColors(size_t capacity = kDefaultCapacity);

    void Add(Color color);
    void Clear();

    const std::vector<Color>& GetColors() const { return colors; }
    size_t GetCapacity() const { return capacity; }

  private:
    std::vector<Color> colors;
    size_t capacity;
};
