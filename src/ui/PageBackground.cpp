#include "ui/PageBackground.hpp"

#include "ui/Theme.hpp"

#include <algorithm>
#include <cmath>

// A college ruled line apart at the default zoom
static constexpr float kSpacing = 32.0f;
// Only the dark theme has dark pages, so these don't follow the accent
static constexpr ImU32 kRule = IM_COL32(176, 196, 222, 255);
static constexpr ImU32 kDot = IM_COL32(150, 165, 185, 255);
static constexpr ImU32 kDarkPaper = IM_COL32(30, 30, 36, 255);
static constexpr ImU32 kDarkRule = IM_COL32(58, 68, 88, 255);
static constexpr ImU32 kDarkDot = IM_COL32(88, 98, 118, 255);

ImU32 PaperColor() { return DarkPages() ? kDarkPaper : IM_COL32_WHITE; }

Color ShownInk(Color ink, bool darkPage) {
    int lo = std::min({ink.r, ink.g, ink.b});
    int hi = std::max({ink.r, ink.g, ink.b});
    // Dark or light grays only, like the slate lines of the Cornell
    // template, so red stays red and a middle gray stays put
    bool gray = hi - lo <= 40 && (hi <= 110 || lo >= 145);
    if (!darkPage || !gray) {
        return ink;
    }
    // Lightness flips and the slight tint stays, so the default slate
    // pen turns a cool white
    int mid = (ink.r + ink.g + ink.b) / 3;
    auto flip = [mid](int c) {
        return static_cast<uint8_t>(std::clamp(255 - mid + (c - mid), 0, 255));
    };
    return Color(flip(ink.r), flip(ink.g), flip(ink.b), ink.a);
}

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
    ImU32 rule = DarkPages() ? kDarkRule : kRule;
    ImU32 dot = DarkPages() ? kDarkDot : kDot;
    float x0 = std::floor(world.x0 / step) * step;
    float y0 = std::floor(world.y0 / step) * step;
    for (float y = y0; y <= world.y1; y += step) {
        if (background == PageBackground::Dotted) {
            for (float x = x0; x <= world.x1; x += step) {
                draw->AddCircleFilled(at(x, y), 1.5f, dot, 6);
            }
        } else {
            draw->AddLine(at(world.x0, y), at(world.x1, y), rule);
        }
    }
    if (background == PageBackground::Grid) {
        for (float x = x0; x <= world.x1; x += step) {
            draw->AddLine(at(x, world.y0), at(x, world.y1), rule);
        }
    }
}
