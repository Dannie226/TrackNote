#pragma once

#include "imgui.h"

// windows.h defines small as char, which breaks Fonts::small
#ifdef small
#undef small
#endif

// Colors from the Figma mockups
namespace Palette {
constexpr ImU32 Rgb(unsigned hex, unsigned alpha = 255) {
    return IM_COL32((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF, alpha);
}

constexpr ImU32 SidebarBg = Rgb(0x1F1E24);
constexpr ImU32 SidebarText = Rgb(0xB9B6C1);
constexpr ImU32 SidebarActive = Rgb(0x2E2C36);
constexpr ImU32 HeaderBg = Rgb(0xE4E0D7);
constexpr ImU32 BarBg = Rgb(0xB6AE9E);
constexpr ImU32 ContentBg = Rgb(0xFAF8F4);
constexpr ImU32 CardBg = Rgb(0xFFFFFF);
constexpr ImU32 CardBorder = Rgb(0xE3DFD7);
constexpr ImU32 PreviewBg = Rgb(0xF7F5F0);
constexpr ImU32 ChipBg = Rgb(0xEFECE6);
constexpr ImU32 ChipBorder = Rgb(0xD3CEC4);
constexpr ImU32 Text = Rgb(0x1E1D22);
constexpr ImU32 TextMuted = Rgb(0x6F6B76);
constexpr ImU32 TextFaint = Rgb(0x9C98A3);
constexpr ImU32 White = Rgb(0xFFFFFF);
constexpr ImU32 Accent = Rgb(0x7C3AED);
constexpr ImU32 AccentHover = Rgb(0x6D28D9);
constexpr ImU32 AccentSoft = Rgb(0xEFE7FD);
constexpr ImU32 Star = Rgb(0xF59E0B);
constexpr ImU32 CloudBadge = Rgb(0x7E907F);
constexpr ImU32 LocalBadge = Rgb(0xF6E7C9);
constexpr ImU32 LocalBadgeText = Rgb(0x5B4A2A);
constexpr ImU32 Error = Rgb(0xDC2626);
constexpr ImU32 Warning = Rgb(0xB45309); // readable on the bars
constexpr ImU32 Shadow = Rgb(0x000000, 18);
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
 * Loads the fonts and applies the colors and spacing. Falls back to
 * ImGui's own font if the font files can't be found
 */
Fonts LoadTheme();
