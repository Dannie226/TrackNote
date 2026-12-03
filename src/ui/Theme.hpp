#pragma once

#include "imgui.h"
#include "settings/AppSettings.hpp"

#include <cstdint>

// windows.h defines small as char, which breaks Fonts::small
#ifdef small
#undef small
#endif

// The colors every screen draws with, set by ApplyTheme. They can change
// while the app runs, so read them when drawing, never copy them into statics
namespace Palette {
constexpr ImU32 Rgb(unsigned hex, unsigned alpha = 255) {
    return IM_COL32((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF, alpha);
}

inline ImU32 SidebarBg;
inline ImU32 SidebarText;
inline ImU32 SidebarActive;
inline ImU32 HeaderBg;
inline ImU32 BarBg;
inline ImU32 BarText; // labels on the bars
inline ImU32 ContentBg;
inline ImU32 CardBg; // also buttons and fields
inline ImU32 CardBorder;
inline ImU32 PreviewBg;
inline ImU32 ChipBg;
inline ImU32 ChipBorder;
inline ImU32 Text;
inline ImU32 TextBody; // descriptions on cards
inline ImU32 TextMuted;
inline ImU32 TextFaint;
inline ImU32 White; // text on the accent and the sidebar, in every theme
inline ImU32 Accent;
inline ImU32 AccentHover;
inline ImU32 AccentSoft;
inline ImU32 AccentLight; // the accent on the dark sidebar
inline ImU32 Star;
inline ImU32 CloudBadge;
inline ImU32 LocalBadge;
inline ImU32 LocalBadgeText;
inline ImU32 Error;
inline ImU32 Warning;
inline ImU32 BarDivider; // between the tool groups
inline ImU32 Shadow;
} // namespace Palette

// The accents offered in Settings. The first is the default
inline constexpr ImU32 kAccents[] = {
    Palette::Rgb(0x7C3AED), Palette::Rgb(0x2563EB), Palette::Rgb(0x0D9488),
    Palette::Rgb(0x16A34A), Palette::Rgb(0xEA580C), Palette::Rgb(0xDB2777)};
static_assert(AppSettings{}.accent == kAccents[0]);

/*
 * Switches every screen to the theme, with buttons, selections and
 * highlights in accent. Its hover and soft shades are worked out from it.
 * Takes effect from the next frame
 */
void ApplyTheme(ThemeKind theme, ImU32 accent);

// A theme's main colors, to show it before it's picked
struct ThemeSample {
    ImU32 sidebar;
    ImU32 header;
    ImU32 content;
    ImU32 card;
    ImU32 border;
    ImU32 text;
};
ThemeSample SampleTheme(ThemeKind theme);

/*
 * True in the dark theme, where note pages are dark too. Follows
 * ApplyTheme, not SampleTheme
 */
bool DarkPages();

/*
 * Grows or shrinks text, spacing and the team's own widgets together. 1
 * is the mockups' size
 */
void SetUiScale(float scale);

struct Fonts {
    ImFont* body = nullptr;      // 14 regular, with icons
    ImFont* medium = nullptr;    // 14 semibold, with icons
    ImFont* small = nullptr;     // 12 medium, with icons
    ImFont* badge = nullptr;     // 10 bold
    ImFont* cardTitle = nullptr; // 16 bold
    ImFont* heading = nullptr;   // 20 bold
    ImFont* icon = nullptr;      // 18 icons only
};

/*
 * Loads the fonts and applies the light theme and spacing. Falls back to
 * ImGui's own font if the font files can't be found
 */
Fonts LoadTheme();
