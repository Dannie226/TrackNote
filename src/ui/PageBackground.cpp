#include "ui/PageBackground.hpp"

#include <cmath>

// A college ruled line apart at the default zoom
static constexpr float kSpacing = 32.0f;
// Pages are white in every theme, so these don't follow it
static constexpr ImU32 kRule = IM_COL32(176, 196, 222, 255);
static constexpr ImU32 kDot = IM_COL32(150, 165, 185, 255);

const char* BackgroundName(PageBackground background) {
    switch (background) {
    case PageBackground::Lined:
        return "Lined";
    case PageBackground::Grid:
        return "Grid";
    case PageBackground::Dotted:
        return "Dotted";
    default:
        return "Blank";
    }
}

void DrawPageBackground(ImDrawList* draw, PageBackground background,
                        Rect world, float scale,
                        const std::function<ImVec2(float, float)>& at) {
    if (background == PageBackground::Blank || scale <= 0) {
        return;
    }
    // Zoomed out, only every fourth line is kept so the page doesn't fill
    // in. Dots are one shape each, so they thin out sooner
    float gap = background == PageBackground::Dotted ? 16.0f : 8.0f;
    float step = kSpacing;
    while (step * scale < gap) {
        step *= 4;
    }
    float x0 = std::floor(world.x0 / step) * step;
    float y0 = std::floor(world.y0 / step) * step;
    for (float y = y0; y <= world.y1; y += step) {
        if (background == PageBackground::Dotted) {
            for (float x = x0; x <= world.x1; x += step) {
                draw->AddCircleFilled(at(x, y), 1.5f, kDot, 6);
            }
        } else {
            draw->AddLine(at(world.x0, y), at(world.x1, y), kRule);
        }
    }
    if (background == PageBackground::Grid) {
        for (float x = x0; x <= world.x1; x += step) {
            draw->AddLine(at(x, world.y0), at(x, world.y1), kRule);
        }
    }
}
