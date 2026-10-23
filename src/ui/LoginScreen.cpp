#include "./App.hpp"
#include "./ImageTexture.hpp"
#include "./Widgets.hpp"

#ifdef __APPLE__
#include "MacBundle/BundlePaths.hpp"
#endif

#include <cstdint>
#include <filesystem>

// A card in the middle of the window with the two fields, the login
// button, and a button per account provider. The logo goes above the
// fields later

static constexpr float kCardWidth = 360.0f;
static constexpr float kCardPad = 32.0f;
static constexpr float kRowHeight = 40.0f;
static constexpr float kProviderIcon = 18.0f;

struct ProviderButtonInfo {
    OAuthProvider provider;
    const char* id;
    const char* label;
    const char* logo; // in assets/oauth
};

// One row per OAuthProvider, in its order
static const ProviderButtonInfo kProviders[] = {
    {OAuthProvider::Google, "##login-google", "Continue with Google",
     "google.svg"},
    {OAuthProvider::Microsoft, "##login-microsoft", "Continue with Microsoft",
     "microsoft.svg"},
    {OAuthProvider::Apple, "##login-apple", "Continue with Apple",
     "apple.svg"},
};
static_assert(sizeof(kProviders) / sizeof(kProviders[0]) ==
                  static_cast<size_t>(OAuthProvider::Count),
              "every provider needs a button");

static std::filesystem::path LogoDir() {
#ifdef __APPLE__
    // CMake copies assets into the app bundle, so it runs once installed
    return MacBundle::ResourcesDir() / "assets" / "oauth";
#else
    return std::filesystem::path(TRACKNOTE_ASSETS) / "oauth";
#endif
}

// Needs the GL context, so it runs on the first frame, not at startup
static void LoadProviderIcons(LoginUi& login) {
    // Twice the drawn size, so the logos stay sharp on high-DPI screens
    int size = static_cast<int>(kProviderIcon * 2);
    for (const ProviderButtonInfo& info : kProviders) {
        login.providerIcons[static_cast<int>(info.provider)] =
            LoadSvgTexture(LogoDir() / info.logo, size);
    }
    login.iconsLoaded = true;
}

// Field with the theme's frame, made as tall as the button
static bool Field(const char* id, const char* hint, char* buffer,
                  size_t bufferSize, float width, ImGuiInputTextFlags flags) {
    float padY = (kRowHeight - ImGui::GetFontSize()) / 2;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12, padY));
    ImGui::SetNextItemWidth(width);
    bool entered =
        ImGui::InputTextWithHint(id, hint, buffer, bufferSize, flags);
    ImGui::PopStyleVar();
    return entered;
}

// Full width, filled with the accent like ui::Button's primary style
static bool LoginButton(const Fonts& fonts, float width) {
    ImGui::PushFont(fonts.medium, fonts.medium->LegacySize);
    ImGui::PushStyleColor(ImGuiCol_Button, Palette::Accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Palette::AccentHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Palette::AccentHover);
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::White);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
    bool clicked = ImGui::Button("Log in##login", ImVec2(width, kRowHeight));
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
    ImGui::PopFont();
    return clicked;
}

// A line across the card with "or" in the middle
static void Divider(const Fonts& fonts, float width) {
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float height = ImGui::GetFontSize();
    ImGui::Dummy(ImVec2(width, height));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 text = ui::Measure(fonts.small, "or");
    float mid = pos.y + height / 2;
    float textX = pos.x + (width - text.x) / 2;
    draw->AddLine(ImVec2(pos.x, mid), ImVec2(textX - 10, mid),
                  Palette::CardBorder);
    draw->AddLine(ImVec2(textX + text.x + 10, mid), ImVec2(pos.x + width, mid),
                  Palette::CardBorder);
    ui::DrawText(draw, fonts.small, ImVec2(textX, mid - text.y / 2),
                 Palette::TextMuted, "or");
}

// White and outlined like ui::Button's secondary style, with the logo on
// the left and the label centred
static bool ProviderButton(const ProviderButtonInfo& info, const Fonts& fonts,
                           uint32_t icon, float width) {
    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(info.id, ImVec2(width, kRowHeight));
    bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 end(pos.x + width, pos.y + kRowHeight);
    draw->AddRectFilled(pos, end, hovered ? Palette::ContentBg : Palette::White,
                        8);
    draw->AddRect(pos, end, Palette::CardBorder, 8);

    if (icon != 0) {
        ImVec2 iconPos(pos.x + 14, pos.y + (kRowHeight - kProviderIcon) / 2);
        draw->AddImage(static_cast<ImTextureID>(static_cast<intptr_t>(icon)),
                       iconPos,
                       ImVec2(iconPos.x + kProviderIcon,
                              iconPos.y + kProviderIcon));
    }
    ImVec2 text = ui::Measure(fonts.medium, info.label);
    ui::DrawText(draw, fonts.medium,
                 ImVec2(pos.x + (width - text.x) / 2,
                        pos.y + (kRowHeight - text.y) / 2),
                 Palette::Text, info.label);
    return clicked;
}

void DrawLoginScreen(App& app) {
    LoginUi& login = app.loginUi;
    if (!login.iconsLoaded) {
        LoadProviderIcons(login);
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 window = ImGui::GetWindowPos();
    ImVec2 size = ImGui::GetWindowSize();
    float spacing = ImGui::GetStyle().ItemSpacing.y;
    float inner = kCardWidth - 2 * kCardPad;

    // Two fields, the login button, the divider, and the provider buttons
    int providers = static_cast<int>(OAuthProvider::Count);
    int items = 4 + providers;
    float content = (3 + providers) * kRowHeight + ImGui::GetFontSize();
    if (!login.error.empty()) {
        items++;
        content += ImGui::GetFontSize();
    }
    content += (items - 1) * spacing;
    float height = content + 2 * kCardPad;

    ImVec2 card(window.x + (size.x - kCardWidth) / 2,
                window.y + (size.y - height) / 2);
    ImVec2 cardEnd(card.x + kCardWidth, card.y + height);
    draw->AddRectFilled(card, cardEnd, Palette::CardBg, 14);
    draw->AddRect(card, cardEnd, Palette::CardBorder, 14);

    float left = card.x + kCardPad;
    ImGui::SetCursorScreenPos(ImVec2(left, card.y + kCardPad));
    ImGui::BeginGroup();
    Field("##login-username", "Username", login.username,
          sizeof(login.username), inner, ImGuiInputTextFlags_None);
    // Enter in the password field logs in, like the button
    bool entered = Field("##login-password", "Password", login.password,
                         sizeof(login.password), inner,
                         ImGuiInputTextFlags_Password |
                             ImGuiInputTextFlags_EnterReturnsTrue);
    if (LoginButton(app.fonts, inner) || entered) {
        app.LogIn();
    }
    if (!login.error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, Palette::Error);
        ImGui::TextUnformatted(login.error.c_str());
        ImGui::PopStyleColor();
    }

    Divider(app.fonts, inner);
    for (const ProviderButtonInfo& info : kProviders) {
        uint32_t icon = login.providerIcons[static_cast<int>(info.provider)];
        if (ProviderButton(info, app.fonts, icon, inner)) {
            app.LogInWith(info.provider);
        }
    }
    ImGui::EndGroup();
}
