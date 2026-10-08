#include "./ColorOptions.hpp"

#include <algorithm>
#include <cmath>

namespace {

float Clamp01(float x) { return std::clamp(x, 0.0f, 1.0f); }

uint8_t ToByte(float x) {
    return static_cast<uint8_t>(std::lround(Clamp01(x) * 255.0f));
}

} // namespace

Hsv ColorToHsv(Color color) {
    float r = color.GetFloatR();
    float g = color.GetFloatG();
    float b = color.GetFloatB();

    float maxC = std::max({r, g, b});
    float minC = std::min({r, g, b});
    float delta = maxC - minC;

    Hsv hsv;
    hsv.v = maxC;
    hsv.s = maxC > 0.0f ? delta / maxC : 0.0f;

    if (delta > 0.0f) {
        if (maxC == r) {
            hsv.h = 60.0f * std::fmod((g - b) / delta, 6.0f);
        } else if (maxC == g) {
            hsv.h = 60.0f * ((b - r) / delta + 2.0f);
        } else {
            hsv.h = 60.0f * ((r - g) / delta + 4.0f);
        }

        if (hsv.h < 0.0f) {
            hsv.h += 360.0f;
        }
    }

    return hsv;
}

Color HsvToColor(Hsv hsv, uint8_t alpha) {
    float h = std::fmod(hsv.h, 360.0f);
    if (h < 0.0f) {
        h += 360.0f;
    }

    float s = Clamp01(hsv.s);
    float v = Clamp01(hsv.v);

    // Standard sector formula, c is the strongest channel's share
    float c = v * s;
    float x = c * (1.0f - std::fabs(std::fmod(h / 60.0f, 2.0f) - 1.0f));
    float m = v - c;

    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;

    switch (static_cast<int>(h / 60.0f)) {
    case 0:
        r = c;
        g = x;
        break;
    case 1:
        r = x;
        g = c;
        break;
    case 2:
        g = c;
        b = x;
        break;
    case 3:
        g = x;
        b = c;
        break;
    case 4:
        r = x;
        b = c;
        break;
    default:
        r = c;
        b = x;
        break;
    }

    return Color(ToByte(r + m), ToByte(g + m), ToByte(b + m), alpha);
}

Color WithShade(Color color, float value) {
    Hsv hsv = ColorToHsv(color);
    hsv.v = value;
    return HsvToColor(hsv, color.a);
}

float GetOpacity(Color color) { return color.GetFloatA(); }

Color WithOpacity(Color color, float opacity) {
    color.a = ToByte(opacity);
    return color;
}

bool SameColor(Color a, Color b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

RecentColors::RecentColors(size_t capacity) : capacity(capacity) {
    colors.reserve(capacity);
}

void RecentColors::Add(Color color) {
    if (capacity == 0) {
        return;
    }

    auto same = [&](Color c) { return SameColor(c, color); };
    colors.erase(std::remove_if(colors.begin(), colors.end(), same),
                 colors.end());

    colors.insert(colors.begin(), color);

    if (colors.size() > capacity) {
        colors.resize(capacity);
    }
}

void RecentColors::Clear() { colors.clear(); }
