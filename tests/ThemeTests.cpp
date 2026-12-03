// Switching themes, the accent and the UI scale change every color the
// screens and ImGui draw with, straight away, with no window needed

#include "./Check.hpp"
#include "ui/PageBackground.hpp"
#include "ui/Theme.hpp"

#include "imgui.h"

static bool Same(const ImVec4& color, ImU32 packed) {
    ImU32 drawn = ImGui::ColorConvertFloat4ToU32(color);
    return drawn == packed;
}

// Each theme sets its own colors, and ImGui's follow without a restart
static void TestThemesSwitch() {
    ApplyTheme(ThemeKind::Light, kAccents[0]);
    ImU32 lightContent = Palette::ContentBg;
    ImU32 lightText = Palette::Text;

    ApplyTheme(ThemeKind::Dark, kAccents[0]);
    CHECK(Palette::ContentBg != lightContent);
    CHECK(Palette::Text != lightText);
    CHECK(
        Same(ImGui::GetStyle().Colors[ImGuiCol_WindowBg], Palette::ContentBg));
    CHECK(Same(ImGui::GetStyle().Colors[ImGuiCol_Text], Palette::Text));

    ApplyTheme(ThemeKind::HighContrast, kAccents[0]);
    CHECK(Palette::SidebarBg == Palette::Rgb(0x000000));
    CHECK(
        Same(ImGui::GetStyle().Colors[ImGuiCol_WindowBg], Palette::ContentBg));

    // Back to light gives the same colors as before
    ApplyTheme(ThemeKind::Light, kAccents[0]);
    CHECK(Palette::ContentBg == lightContent);
    CHECK(Palette::Text == lightText);
}

// Buttons, selections and highlights take the picked accent, with its
// hover and soft shades worked out from it
static void TestAccentColorsControls() {
    for (ImU32 accent : kAccents) {
        ApplyTheme(ThemeKind::Light, accent);
        CHECK(Palette::Accent == accent);
        CHECK(Palette::AccentHover != accent);
        CHECK(Palette::AccentSoft != accent);
        CHECK(Same(ImGui::GetStyle().Colors[ImGuiCol_CheckMark], accent));
        CHECK(Same(ImGui::GetStyle().Colors[ImGuiCol_SliderGrab], accent));
    }
    // Any color from the picker works too, not only the presets
    ImU32 custom = Palette::Rgb(0x123456);
    ApplyTheme(ThemeKind::Dark, custom);
    CHECK(Palette::Accent == custom);
}

// The Appearance tab's tiles read other themes without switching to them
static void TestSampleKeepsTheTheme() {
    ApplyTheme(ThemeKind::Dark, kAccents[2]);
    ImU32 dark = Palette::ContentBg;
    ThemeSample light = SampleTheme(ThemeKind::Light);
    CHECK(light.content != dark);
    CHECK(Palette::ContentBg == dark);
    CHECK(Palette::Accent == kAccents[2]);
    CHECK(Same(ImGui::GetStyle().Colors[ImGuiCol_WindowBg], dark));
}

// Scaling grows spacing and text, and keeps the theme's colors
static void TestUiScaleKeepsTheme() {
    ApplyTheme(ThemeKind::Dark, kAccents[1]);
    SetUiScale(1.0f);
    float spacing = ImGui::GetStyle().ItemSpacing.x;

    SetUiScale(1.25f);
    CHECK(ImGui::GetStyle().FontScaleMain == 1.25f);
    CHECK(ImGui::GetStyle().ItemSpacing.x == spacing * 1.25f);
    CHECK(
        Same(ImGui::GetStyle().Colors[ImGuiCol_WindowBg], Palette::ContentBg));
    CHECK(Same(ImGui::GetStyle().Colors[ImGuiCol_CheckMark], kAccents[1]));

    SetUiScale(1.0f);
    CHECK(ImGui::GetStyle().ItemSpacing.x == spacing);
}

static bool SameColor(Color a, Color b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

// Only the dark theme has dark pages, and switching back puts the white
// page back. Showing a theme's colors in Appearance doesn't switch pages
static void TestDarkPagesFollowTheTheme() {
    ApplyTheme(ThemeKind::Light, kAccents[0]);
    CHECK(!DarkPages());
    CHECK(PaperColor() == IM_COL32_WHITE);
    SampleTheme(ThemeKind::Dark);
    CHECK(!DarkPages());

    ApplyTheme(ThemeKind::Dark, kAccents[0]);
    CHECK(DarkPages());
    CHECK(PaperColor() != IM_COL32_WHITE);

    ApplyTheme(ThemeKind::HighContrast, kAccents[0]);
    CHECK(!DarkPages());
    ApplyTheme(ThemeKind::Light, kAccents[0]);
    CHECK(PaperColor() == IM_COL32_WHITE);
}

// On a dark page black ink shows white and white shows black, colors and
// opacity stay, and a light page shows ink as drawn
static void TestInkOnDarkPages() {
    Color black(0, 0, 0);
    CHECK(SameColor(ShownInk(black, true), Color(255, 255, 255)));
    CHECK(SameColor(ShownInk(Color(255, 255, 255), true), black));
    CHECK(SameColor(ShownInk(black, false), black));

    // The default slate pen turns light, keeping its cool tint
    Color slate = ShownInk(Color(0x1F2937), true);
    CHECK(slate.r > 180 && slate.b > slate.r);

    // The Cornell template's slate lines too
    CHECK(ShownInk(Color(71, 85, 105), true).r > 140);

    Color red(220, 38, 38);
    CHECK(SameColor(ShownInk(red, true), red));
    Color gray(128, 128, 128);
    CHECK(SameColor(ShownInk(gray, true), gray));
    CHECK(ShownInk(Color(0, 0, 0, 90), true).a == 90);
}

int main() {
    // The theme sets ImGui's style, which needs a context but no window
    ImGui::CreateContext();
    TestThemesSwitch();
    TestAccentColorsControls();
    TestSampleKeepsTheTheme();
    TestUiScaleKeepsTheme();
    TestDarkPagesFollowTheTheme();
    TestInkOnDarkPages();
    ImGui::DestroyContext();
    return CheckResult("ThemeTests");
}
