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

// The color at a fraction of its opacity
static ImU32 Faded(ImU32 color, float t) {
    ImU32 alpha = (color >> IM_COL32_A_SHIFT) & 0xFF;
    return (color & ~IM_COL32_A_MASK) |
           (static_cast<ImU32>(alpha * t) << IM_COL32_A_SHIFT);
}

// Whether a line sits on the coarser grid, which is every fourth one
static bool Coarse(long i) { return i % 4 == 0; }

void DrawPageBackground(ImDrawList* draw, PageBackground background,
                        Rect world, float scale,
                        const std::function<ImVec2(float, float)>& at) {
    if (background == PageBackground::Blank || scale <= 0) {
        return;
    }
    // Zoomed out, every fourth line stays and the ones between fade away
    // as they close in, so the page zooms smoothly instead of jumping.
    // Both fade over the whole step. Dots are one shape each, so they
    // thin out sooner
    bool dots = background == PageBackground::Dotted;
    float gap = dots ? 16.0f : 8.0f;
    float gone = gap / 4;
    float step = kSpacing;
    while (step * scale < gap) {
        step *= 4;
    }
    float fine = step;
    float fade = 1;
    if (step > kSpacing) {
        fine = step / 4;
        fade = std::clamp((fine * scale - gone) / (gap - gone), 0.0f, 1.0f);
    }
    if (fade <= 0) {
        fine = step;
        fade = 1;
    }
    ImU32 color = dots ? (DarkPages() ? kDarkDot : kDot)
                       : (DarkPages() ? kDarkRule : kRule);
    ImU32 faint = Faded(color, fade);
    // Counted from the page's origin, so the same lines stay coarse
    bool thinned = fine < step;
    auto shade = [&](long i) {
        return !thinned || Coarse(i) ? color : faint;
    };
    long xa = static_cast<long>(std::floor(world.x0 / fine));
    long xb = static_cast<long>(std::ceil(world.x1 / fine));
    long ya = static_cast<long>(std::floor(world.y0 / fine));
    long yb = static_cast<long>(std::ceil(world.y1 / fine));
    for (long j = ya; j <= yb; j++) {
        float y = j * fine;
        if (dots) {
            for (long i = xa; i <= xb; i++) {
                bool coarse = !thinned || (Coarse(i) && Coarse(j));
                // Fading dots shrink too, and the faintest are skipped, which
                // keeps the count near the old one
                if (!coarse && fade < 0.4f) {
                    continue;
                }
                draw->AddCircleFilled(at(i * fine, y),
                                      coarse ? 1.5f : 1.5f * fade,
                                      coarse ? color : faint, 6);
            }
        } else {
            draw->AddLine(at(world.x0, y), at(world.x1, y), shade(j));
        }
    }
    if (background == PageBackground::Grid) {
        for (long i = xa; i <= xb; i++) {
            draw->AddLine(at(i * fine, world.y0), at(i * fine, world.y1),
                          shade(i));
        }
    }
}
