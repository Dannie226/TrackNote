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

        std::filesystem::path dir = std::filesystem::path(buf).parent_path() / "assets" / "fonts";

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

static void ApplyStyle() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.FontSizeBase = 14.0f;
    style.WindowPadding = {16, 14};
    style.WindowBorderSize = 0;
    style.ChildBorderSize = 0;
    style.FrameRounding = 6;
    style.FrameBorderSize = 1;
    style.PopupRounding = 8;
    style.PopupBorderSize = 1;
    style.GrabRounding = 4;
    style.ScrollbarSize = 10;
    style.ScrollbarRounding = 5;
    style.ItemSpacing = {8, 10};
    style.FramePadding = {10, 6};

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = Float4(Palette::Text);
    c[ImGuiCol_TextDisabled] = Float4(Palette::TextFaint);
    c[ImGuiCol_WindowBg] = Float4(Palette::ContentBg);
    c[ImGuiCol_ChildBg] = {0, 0, 0, 0};
    c[ImGuiCol_PopupBg] = Float4(Palette::CardBg);
    c[ImGuiCol_Border] = Float4(Palette::CardBorder);
    c[ImGuiCol_FrameBg] = Float4(Palette::White);
    c[ImGuiCol_FrameBgHovered] = Float4(Palette::ChipBg);
    c[ImGuiCol_FrameBgActive] = Float4(Palette::ChipBg);
    c[ImGuiCol_Header] = Float4(Palette::AccentSoft);
    c[ImGuiCol_HeaderHovered] = Float4(Palette::ChipBg);
    c[ImGuiCol_HeaderActive] = Float4(Palette::AccentSoft);
    // Plain buttons are white with a border. Primary actions use the
    // accent through ui::Button
    c[ImGuiCol_Button] = Float4(Palette::White);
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
    c[ImGuiCol_ModalWindowDimBg] = {0.1f, 0.1f, 0.12f, 0.35f};
}

Fonts LoadTheme() {
    ApplyStyle();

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
