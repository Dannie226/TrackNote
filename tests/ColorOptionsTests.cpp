// Tests for story 9 task 2 (switch colors, shade, opacity).
// Plain checks so the team doesn't need a test framework yet.

#include "tools/ColorOptions.hpp"

#include <cmath>
#include <cstdio>

static int failures = 0;

#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__,        \
                         __LINE__, #cond);                                     \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

static bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

static void TestPrimaryColorsToHsv() {
    Hsv red = ColorToHsv(Color(255, 0, 0));
    CHECK(Near(red.h, 0) && Near(red.s, 1) && Near(red.v, 1));

    Hsv green = ColorToHsv(Color(0, 255, 0));
    CHECK(Near(green.h, 120));

    Hsv blue = ColorToHsv(Color(0, 0, 255));
    CHECK(Near(blue.h, 240));

    Hsv magenta = ColorToHsv(Color(255, 0, 255));
    CHECK(Near(magenta.h, 300));
}

static void TestGrayAndBlackHaveNoHue() {
    Hsv gray = ColorToHsv(Color(128, 128, 128));
    CHECK(Near(gray.h, 0) && Near(gray.s, 0));

    Hsv black = ColorToHsv(Color(0, 0, 0));
    CHECK(Near(black.s, 0) && Near(black.v, 0));
}

// Converting to hsv and back must not drift, or the picker would
// slowly change a color every time it's opened
static void TestRoundTripKeepsEveryColor() {
    for (int r = 0; r < 256; r += 5) {
        for (int g = 0; g < 256; g += 5) {
            for (int b = 0; b < 256; b += 5) {
                Color c(static_cast<uint8_t>(r), static_cast<uint8_t>(g),
                        static_cast<uint8_t>(b), 77);
                Color back = HsvToColor(ColorToHsv(c), c.a);
                if (!SameColor(c, back)) {
                    std::fprintf(stderr, "round trip failed for %d %d %d\n", r,
                                 g, b);
                    ++failures;
                    return;
                }
            }
        }
    }
}

static void TestHueWrapsAndValuesClamp() {
    CHECK(SameColor(HsvToColor({-120, 1, 1}), HsvToColor({240, 1, 1})));
    CHECK(SameColor(HsvToColor({480, 1, 1}), HsvToColor({120, 1, 1})));
    CHECK(SameColor(HsvToColor({0, 2, 5}), Color(255, 0, 0)));
    CHECK(SameColor(HsvToColor({0, -1, -1}), Color(0, 0, 0)));
}

static void TestShadeKeepsHueAndOpacity() {
    Color halfRed = WithShade(Color(255, 0, 0, 100), 0.5f);
    CHECK(SameColor(halfRed, Color(128, 0, 0, 100)));

    Color black = WithShade(Color(30, 200, 90), 0.0f);
    CHECK(SameColor(black, Color(0, 0, 0)));

    Hsv before = ColorToHsv(Color(30, 200, 90));
    Hsv after = ColorToHsv(WithShade(Color(30, 200, 90), 0.4f));
    CHECK(std::fabs(before.h - after.h) < 1.0f);
}

static void TestOpacity() {
    Color c(10, 20, 30);
    CHECK(WithOpacity(c, 0.5f).a == 128);
    CHECK(WithOpacity(c, 2.0f).a == 255);
    CHECK(WithOpacity(c, -1.0f).a == 0);
    CHECK(Near(GetOpacity(Color(0, 0, 0, 0)), 0));
    CHECK(Near(GetOpacity(Color(0, 0, 0, 255)), 1));

    Color faded = WithOpacity(c, 0.25f);
    CHECK(faded.r == 10 && faded.g == 20 && faded.b == 30);
}

static void TestRecentColorsNewestFirst() {
    RecentColors recent;
    recent.Add(Color(1, 0, 0));
    recent.Add(Color(2, 0, 0));
    recent.Add(Color(3, 0, 0));

    const auto& colors = recent.GetColors();
    CHECK(colors.size() == 3);
    CHECK(colors[0].r == 3 && colors[1].r == 2 && colors[2].r == 1);
}

static void TestRecentColorsMovesDuplicateToFront() {
    RecentColors recent;
    recent.Add(Color(1, 0, 0));
    recent.Add(Color(2, 0, 0));
    recent.Add(Color(1, 0, 0));

    const auto& colors = recent.GetColors();
    CHECK(colors.size() == 2);
    CHECK(colors[0].r == 1 && colors[1].r == 2);
}

// Same rgb at a different opacity is a different ink
static void TestRecentColorsAlphaCounts() {
    RecentColors recent;
    recent.Add(Color(1, 0, 0, 255));
    recent.Add(Color(1, 0, 0, 100));
    CHECK(recent.GetColors().size() == 2);
}

static void TestRecentColorsCapacity() {
    RecentColors recent(3);
    for (int i = 0; i < 10; ++i) {
        recent.Add(Color(static_cast<uint8_t>(i), 0, 0));
    }

    const auto& colors = recent.GetColors();
    CHECK(colors.size() == 3);
    CHECK(colors[0].r == 9 && colors[2].r == 7);

    RecentColors none(0);
    none.Add(Color(1, 2, 3));
    CHECK(none.GetColors().empty());

    recent.Clear();
    CHECK(recent.GetColors().empty());
}

int main() {
    TestPrimaryColorsToHsv();
    TestGrayAndBlackHaveNoHue();
    TestRoundTripKeepsEveryColor();
    TestHueWrapsAndValuesClamp();
    TestShadeKeepsHueAndOpacity();
    TestOpacity();
    TestRecentColorsNewestFirst();
    TestRecentColorsMovesDuplicateToFront();
    TestRecentColorsAlphaCounts();
    TestRecentColorsCapacity();

    if (failures > 0) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }

    std::printf("All color option tests passed\n");
    return 0;
}
