#pragma once

#include "imgui.h"

// windows.h defines small as char, which breaks Fonts::small
#ifdef small
#undef small
#endif

// The colors every screen draws with, set by the theme when the app starts.
// They can change while it runs, so read them when drawing, never copy them
// into statics
namespace Palette {
constexpr ImU32 Rgb(unsigned hex, unsigned alpha = 255) {
    return IM_COL32((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF, alpha);
}

inline ImU32 SidebarBg;
inline ImU32 SidebarText;
inline ImU32 SidebarActive;
inline ImU32 HeaderBg;
inline ImU32 BarBg;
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
inline ImU32 Star;
inline ImU32 CloudBadge;
inline ImU32 LocalBadge;
inline ImU32 LocalBadgeText;
inline ImU32 Error;
inline ImU32 Warning;
inline ImU32 Shadow;
} // namespace Palette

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
