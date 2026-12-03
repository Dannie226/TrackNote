#include "./Theme.hpp"

#include "./Icons.hpp"

#ifdef __APPLE__
#include "MacBundle/BundlePaths.hpp"
#endif

#include <filesystem>
#include <string>

#ifdef __APPLE__
// CMake copies assets into the app bundle, so it runs once installed
static const std::string kFontDir =
    (MacBundle::ResourcesDir() / "assets" / "fonts").string() + "/";
#else

#include <cstdlib>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

static std::string FontDir() {

#ifdef _WIN32
    wchar_t buf[MAX_PATH];
    DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);

    if (len > 0 && len < MAX_PATH) {

        std::filesystem::path dir =
            std::filesystem::path(buf).parent_path() / "assets" / "fonts";

        if (std::filesystem::exists(dir)) {

            return dir.string() + "\\";
        }
    }
#else
    if (const char* appdir = std::getenv("APPDIR")) {

        return std::string(appdir) + "/usr/share/tracknote/assets/fonts/";
    }
#endif
    return std::string(TRACKNOTE_ASSETS) + "/fonts/";
}
static const std::string kFontDir = FontDir();
#endif

// ImGui keeps a pointer to this, so it must outlive the atlas
static const ImWchar kIconRange[] = {Icon::kFirst, Icon::kLast, 0};

static ImFont* AddFont(const char* file, float size) {
    return ImGui::GetIO().Fonts->AddFontFromFileTTF((kFontDir + file).c_str(),
                                                    size);
}

// Merges Lucide glyphs into the font added just before
static void MergeIcons(float size) {
    ImFontConfig config;
    config.MergeMode = true;
    config.GlyphMinAdvanceX = size; // fixed width keeps icons aligned
    config.GlyphOffset.y = size * 0.12f;
    ImGui::GetIO().Fonts->AddFontFromFileTTF((kFontDir + "lucide.ttf").c_str(),
                                             size, &config, kIconRange);
}

static ImVec4 Float4(ImU32 color) {
    return ImGui::ColorConvertU32ToFloat4(color);
}

// The Figma mockups' colors
static void UseLight() {
    using namespace Palette;
    SidebarBg = Rgb(0x1F1E24);
    SidebarText = Rgb(0xB9B6C1);
    SidebarActive = Rgb(0x2E2C36);
    HeaderBg = Rgb(0xE4E0D7);
    BarBg = Rgb(0xB6AE9E);
    BarText = Rgb(0xFFFFFF);
    ContentBg = Rgb(0xFAF8F4);
    CardBg = Rgb(0xFFFFFF);
    CardBorder = Rgb(0xE3DFD7);
    PreviewBg = Rgb(0xF7F5F0);
    ChipBg = Rgb(0xEFECE6);
    ChipBorder = Rgb(0xD3CEC4);
    Text = Rgb(0x1E1D22);
    TextBody = Rgb(0x4B4852);
    TextMuted = Rgb(0x6F6B76);
    TextFaint = Rgb(0x9C98A3);
    White = Rgb(0xFFFFFF);
    Star = Rgb(0xF59E0B);
    CloudBadge = Rgb(0x7E907F);
    LocalBadge = Rgb(0xF6E7C9);
    LocalBadgeText = Rgb(0x5B4A2A);
    Error = Rgb(0xDC2626);
    Warning = Rgb(0xB45309); // readable on the header
    BarDivider = TextFaint;
    Shadow = Rgb(0x000000, 18);
}

static void UseDark() {
    using namespace Palette;
    SidebarBg = Rgb(0x131217);
    SidebarText = Rgb(0xB9B6C1);
    SidebarActive = Rgb(0x2A2833);
    HeaderBg = Rgb(0x232229);
    BarBg = Rgb(0x2D2B34);
    BarText = Rgb(0xECEAF1);
    ContentBg = Rgb(0x18171C);
    CardBg = Rgb(0x222128);
    CardBorder = Rgb(0x34323C);
    PreviewBg = Rgb(0x1C1B21);
    ChipBg = Rgb(0x2D2B34);
    ChipBorder = Rgb(0x44414C);
    Text = Rgb(0xECEAF1);
    TextBody = Rgb(0xC4C1CB);
    TextMuted = Rgb(0x9E9AA6);
    TextFaint = Rgb(0x6E6A76);
    White = Rgb(0xFFFFFF);
    Star = Rgb(0xFBBF24);
    CloudBadge = Rgb(0x5E7360);
    LocalBadge = Rgb(0x4A3F28);
    LocalBadgeText = Rgb(0xF6E7C9);
    Error = Rgb(0xF87171);
    Warning = Rgb(0xFBBF24);
    BarDivider = CardBorder;
    Shadow = Rgb(0x000000, 70);
}

// Black on white with black borders, and light gray bars so both their
// labels and their icons stay black
static void UseHighContrast() {
    using namespace Palette;
    SidebarBg = Rgb(0x000000);
    SidebarText = Rgb(0xFFFFFF);
    SidebarActive = Rgb(0x3A3A3A);
    HeaderBg = Rgb(0xFFFFFF);
    BarBg = Rgb(0xD9D9D9);
    BarText = Rgb(0x000000);
    ContentBg = Rgb(0xFFFFFF);
    CardBg = Rgb(0xFFFFFF);
    CardBorder = Rgb(0x000000);
    PreviewBg = Rgb(0xF2F2F2);
    ChipBg = Rgb(0xEEEEEE);
    ChipBorder = Rgb(0x000000);
    Text = Rgb(0x000000);
    TextBody = Rgb(0x000000);
    TextMuted = Rgb(0x2B2B2B);
    TextFaint = Rgb(0x555555);
    White = Rgb(0xFFFFFF);
    Star = Rgb(0x9A5B00);
    CloudBadge = Rgb(0x1F4D2B);
    LocalBadge = Rgb(0xFFE9B0);
    LocalBadgeText = Rgb(0x000000);
    Error = Rgb(0xB00000);
    Warning = Rgb(0x8A4B00);
    BarDivider = CardBorder;
    Shadow = Rgb(0x000000, 60);
}

static ImU32 Mix(ImU32 a, ImU32 b, float t) {
    ImVec4 x = Float4(a);
    ImVec4 y = Float4(b);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(x.x + (y.x - x.x) * t,
                                                 x.y + (y.y - x.y) * t,
                                                 x.z + (y.z - x.z) * t, 1.0f));
}

// Hover leans toward the text color, so it darkens on light themes and
// lightens on dark ones
static void SetAccent(ImU32 accent) {
    using namespace Palette;
    Accent = accent;
    AccentHover = Mix(accent, Text, 0.15f);
    AccentSoft = Mix(accent, CardBg, 0.86f);
    AccentLight = Mix(accent, White, 0.35f);
}

static void ApplyStyle() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.FontSizeBase = 14.0f;
    style.WindowPadding = {16, 14};
    style.WindowBorderSize = 0;
    style.ChildBorderSize = 0;
    style.FrameRounding = 6;
    style.FrameBorderSize = 1;
    // Windows and popups round like the buttons and chips
    style.WindowRounding = 6;
    style.PopupRounding = 6;
    style.PopupBorderSize = 1;
    style.GrabRounding = 4;
    style.ScrollbarSize = 10;
    style.ScrollbarRounding = 5;
    style.ItemSpacing = {8, 10};
    style.FramePadding = {10, 6};
}

// ImGui's own widgets take their colors from the palette
static void ApplyColors() {
    ImVec4* c = ImGui::GetStyle().Colors;
    c[ImGuiCol_Text] = Float4(Palette::Text);
    c[ImGuiCol_TextDisabled] = Float4(Palette::TextFaint);
    c[ImGuiCol_WindowBg] = Float4(Palette::ContentBg);
    c[ImGuiCol_ChildBg] = {0, 0, 0, 0};
    c[ImGuiCol_PopupBg] = Float4(Palette::CardBg);
    c[ImGuiCol_Border] = Float4(Palette::CardBorder);
    c[ImGuiCol_FrameBg] = Float4(Palette::CardBg);
    c[ImGuiCol_FrameBgHovered] = Float4(Palette::ChipBg);
    c[ImGuiCol_FrameBgActive] = Float4(Palette::ChipBg);
    c[ImGuiCol_Header] = Float4(Palette::AccentSoft);
    c[ImGuiCol_HeaderHovered] = Float4(Palette::ChipBg);
    c[ImGuiCol_HeaderActive] = Float4(Palette::AccentSoft);
    // Plain buttons are the card color with a border. Primary actions use
    // the accent through ui::Button
    c[ImGuiCol_Button] = Float4(Palette::CardBg);
    c[ImGuiCol_ButtonHovered] = Float4(Palette::ChipBg);
    c[ImGuiCol_ButtonActive] = Float4(Palette::AccentSoft);
    c[ImGuiCol_CheckMark] = Float4(Palette::Accent);
    c[ImGuiCol_SliderGrab] = Float4(Palette::Accent);
    c[ImGuiCol_SliderGrabActive] = Float4(Palette::AccentHover);
    c[ImGuiCol_Separator] = Float4(Palette::CardBorder);
    c[ImGuiCol_TableHeaderBg] = Float4(Palette::ChipBg);
    c[ImGuiCol_TableRowBgAlt] = Float4(Palette::PreviewBg);
    c[ImGuiCol_TitleBg] = Float4(Palette::HeaderBg);
    c[ImGuiCol_TitleBgActive] = Float4(Palette::HeaderBg);
    c[ImGuiCol_ScrollbarBg] = {0, 0, 0, 0};
    c[ImGuiCol_ScrollbarGrab] = Float4(Palette::ChipBorder);
    c[ImGuiCol_ScrollbarGrabHovered] = Float4(Palette::TextFaint);
    c[ImGuiCol_ScrollbarGrabActive] = Float4(Palette::TextMuted);
    c[ImGuiCol_ModalWindowDimBg] = {0.1f, 0.1f, 0.12f, 0.35f};
    // The rest of ImGui's colors, so nothing stays light on a dark theme
    c[ImGuiCol_TitleBgCollapsed] = Float4(Palette::HeaderBg);
    c[ImGuiCol_MenuBarBg] = Float4(Palette::HeaderBg);
    c[ImGuiCol_SeparatorHovered] = Float4(Palette::Accent);
    c[ImGuiCol_SeparatorActive] = Float4(Palette::Accent);
    c[ImGuiCol_ResizeGrip] = Float4(Palette::ChipBorder);
    c[ImGuiCol_ResizeGripHovered] = Float4(Palette::Accent);
    c[ImGuiCol_ResizeGripActive] = Float4(Palette::AccentHover);
    c[ImGuiCol_Tab] = Float4(Palette::ChipBg);
    c[ImGuiCol_TabHovered] = Float4(Palette::AccentSoft);
    c[ImGuiCol_TabSelected] = Float4(Palette::CardBg);
    c[ImGuiCol_TabSelectedOverline] = Float4(Palette::Accent);
    c[ImGuiCol_TabDimmed] = Float4(Palette::ChipBg);
    c[ImGuiCol_TabDimmedSelected] = Float4(Palette::CardBg);
    c[ImGuiCol_TableBorderStrong] = Float4(Palette::CardBorder);
    c[ImGuiCol_TableBorderLight] = Float4(Palette::CardBorder);
    c[ImGuiCol_TextSelectedBg] = Float4(Palette::AccentSoft);
    c[ImGuiCol_NavCursor] = Float4(Palette::Accent);
    c[ImGuiCol_CheckboxSelectedBg] = Float4(Palette::AccentSoft);
    c[ImGuiCol_InputTextCursor] = Float4(Palette::Text);
    c[ImGuiCol_TextLink] = Float4(Palette::Accent);
    c[ImGuiCol_TreeLines] = Float4(Palette::CardBorder);
    c[ImGuiCol_DragDropTarget] = Float4(Palette::Accent);
    c[ImGuiCol_UnsavedMarker] = Float4(Palette::Text);
}

// What ApplyTheme last set, so SampleTheme can put it back
static ThemeKind currentTheme = ThemeKind::Light;
static ImU32 currentAccent = kAccents[0];

static void UsePalette(ThemeKind theme) {
    switch (theme) {
    case ThemeKind::Light:
        UseLight();
        break;
    case ThemeKind::Dark:
        UseDark();
        break;
    case ThemeKind::HighContrast:
        UseHighContrast();
        break;
    }
}

void ApplyTheme(ThemeKind theme, ImU32 accent) {
    currentTheme = theme;
    currentAccent = accent;
    UsePalette(theme);
    SetAccent(accent);
    ApplyColors();
}

bool DarkPages() { return currentTheme == ThemeKind::Dark; }

// Reads the theme's colors by setting it, then puts the current one back.
// ImGui's colors aren't touched, so nothing on screen changes
ThemeSample SampleTheme(ThemeKind theme) {
    UsePalette(theme);
    ThemeSample sample = {Palette::SidebarBg,  Palette::HeaderBg,
                          Palette::ContentBg,  Palette::CardBg,
                          Palette::CardBorder, Palette::Text};
    UsePalette(currentTheme);
    SetAccent(currentAccent);
    return sample;
}

// Starts from ImGui's own sizes each time, since ScaleAllSizes multiplies
// whatever is there
void SetUiScale(float scale) {
    ImGuiStyle& style = ImGui::GetStyle();
    style = ImGuiStyle();
    ImGui::StyleColorsLight(&style);
    ApplyStyle();
    ApplyColors();
    style.ScaleAllSizes(scale);
    style.FontScaleMain = scale;
}

Fonts LoadTheme() {
    ApplyStyle();
    ApplyTheme(ThemeKind::Light, kAccents[0]);

    Fonts fonts;
    std::error_code error;
    if (!std::filesystem::exists(kFontDir + "lucide.ttf", error)) {
        ImFont* font = ImGui::GetIO().Fonts->AddFontDefault();
        fonts = {font, font, font, font, font, font, font};
        return fonts;
    }

    fonts.body = AddFont("PlusJakartaSans-Regular.ttf", 14);
    MergeIcons(15);
    fonts.medium = AddFont("PlusJakartaSans-SemiBold.ttf", 14);
    MergeIcons(15);
    fonts.small = AddFont("PlusJakartaSans-Medium.ttf", 12);
    MergeIcons(13);
    fonts.badge = AddFont("PlusJakartaSans-Bold.ttf", 10);
    fonts.cardTitle = AddFont("PlusJakartaSans-Bold.ttf", 16);
    fonts.heading = AddFont("PlusJakartaSans-Bold.ttf", 20);

    ImFontConfig iconConfig;
    iconConfig.GlyphOffset.y = 1;
    fonts.icon = ImGui::GetIO().Fonts->AddFontFromFileTTF(
        (kFontDir + "lucide.ttf").c_str(), 18, &iconConfig, kIconRange);

    ImGui::GetIO().FontDefault = fonts.body;
    return fonts;
}
