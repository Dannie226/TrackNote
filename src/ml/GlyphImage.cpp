#include "ml/GlyphImage.hpp"
#include <algorithm>
#include <cmath>

std::vector<unsigned char> RenderGlyph(const std::vector<Polyline>& strokes) {
    std::vector<unsigned char> img(28 * 28, 0);

    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    for (const Polyline& s : strokes)
        for (auto [x, y] : s) {
            minX = std::min(minX, x);  maxX = std::max(maxX, x);
            minY = std::min(minY, y);  maxY = std::max(maxY, y);
        }
    if (minX > maxX) return img;   // nothing to draw

    float side = std::max({maxX - minX, maxY - minY, 1.0f});
    float scale = 20.0f / side;    // the letter fills 20 of the 28 dots
    float offX = (28.0f - (maxX - minX) * scale) / 2.0f;
    float offY = (28.0f - (maxY - minY) * scale) / 2.0f;

    auto stamp = [&](float px, float py) {
        for (int dy = -2; dy <= 2; dy++)
            for (int dx = -2; dx <= 2; dx++) {
                int ix = int(px) + dx, iy = int(py) + dy;
                float d = std::hypot(ix + 0.5f - px, iy + 0.5f - py);
                if (ix >= 0 && ix < 28 && iy >= 0 && iy < 28 && d <= 1.5f)
                    img[iy * 28 + ix] = 255;
            }
    };

    for (const Polyline& s : strokes)
        for (size_t i = 0; i < s.size(); i++) {
            auto [x0, y0] = s[i];
            auto [x1, y1] = s[std::min(i + 1, s.size() - 1)];
            int steps = std::max(1, int(std::hypot(x1 - x0, y1 - y0) * scale * 2));
            for (int k = 0; k <= steps; k++) {
                float t = float(k) / steps;
                stamp(offX + (x0 + (x1 - x0) * t - minX) * scale,
                      offY + (y0 + (y1 - y0) * t - minY) * scale);
            }
        }
    return img;
}