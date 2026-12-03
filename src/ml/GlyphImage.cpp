#include "ml/GlyphImage.hpp"
#include <algorithm>
#include <cmath>

static std::vector<unsigned char> Render(const std::vector<Polyline>& strokes,
                                         int W, int H, float maxW, float maxH,
                                         bool centerX) {
    std::vector<unsigned char> img(W * H, 0);

    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    for (const Polyline& s : strokes)
        for (auto [x, y] : s) {
            minX = std::min(minX, x);
            maxX = std::max(maxX, x);
            minY = std::min(minY, y);
            maxY = std::max(maxY, y);
        }
    if (minX > maxX)
        return img; // nothing to draw

    float w = std::max(maxX - minX, 1.0f);
    float h = std::max(maxY - minY, 1.0f);
    float scale =
        std::min(maxW / w, maxH / h); // shrink or grow to fit the allowed box
    float offX = centerX ? (W - w * scale) / 2.0f : 4.0f;
    float offY = (H - h * scale) / 2.0f;

    auto stamp = [&](float px, float py) {
        for (int dy = -2; dy <= 2; dy++)
            for (int dx = -2; dx <= 2; dx++) {
                int ix = int(px) + dx, iy = int(py) + dy;
                float d = std::hypot(ix + 0.5f - px, iy + 0.5f - py);
                if (ix >= 0 && ix < W && iy >= 0 && iy < H && d <= 1.5f)
                    img[iy * W + ix] = 255;
            }
    };

    for (const Polyline& s : strokes)
        for (size_t i = 0; i < s.size(); i++) {
            auto [x0, y0] = s[i];
            auto [x1, y1] = s[std::min(i + 1, s.size() - 1)];
            int steps =
                std::max(1, int(std::hypot(x1 - x0, y1 - y0) * scale * 2));
            for (int k = 0; k <= steps; k++) {
                float t = float(k) / steps;
                stamp(offX + (x0 + (x1 - x0) * t - minX) * scale,
                      offY + (y0 + (y1 - y0) * t - minY) * scale);
            }
        }
    return img;
}

std::vector<unsigned char> RenderGlyph(const std::vector<Polyline>& strokes) {
    return Render(strokes, 28, 28, 20.0f, 20.0f, true);
}

std::vector<unsigned char> RenderWord(const std::vector<Polyline>& strokes) {
    // The word's box is at most 24 dots tall and fits inside the width with a
    // margin
    return Render(strokes, kWordW, kWordH, kWordW - 8.0f, 24.0f, false);
}