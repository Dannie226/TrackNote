#include "./App.hpp"
#include "./ImageTexture.hpp"
#include "./Widgets.hpp"

#include "auth/Wipe.hpp"

#ifdef __APPLE__
#include "MacBundle/BundlePaths.hpp"
#endif

#include <cstdint>
#include <filesystem>

// A card in the middle of the window with the logo, the two fields, the
// login button, and a button per account provider

static constexpr float kCardWidth = 360.0f;
static constexpr float kCardPad = 32.0f;
static constexpr float kRowHeight = 40.0f;
static constexpr float kProviderIcon = 18.0f;
static constexpr float kLogoWidth = 176.0f;
// Height over width of tracknote-logo.svg's viewBox (1000 x 192)
static constexpr float kLogoAspect = 192.0f / 1000.0f;
static constexpr float kLogoHeight = kLogoWidth * kLogoAspect;
static constexpr float kToggleHeight = 24.0f;

static const char* Subtitle(const LoginUi& login) {
    return login.registering ? "Create your account" : "Sign in to your workspace";
}

struct ProviderButtonInfo {
    OAuthProvider provider;
    const char* id;
    const char* label;
    const char* signUpLabel; // while the card is creating an account
    const char* logo;        // in assets/oauth
};

// One row per OAuthProvider, in its order
static const ProviderButtonInfo kProviders[] = {
    {OAuthProvider::Google, "##login-google", "Continue with Google",
     "Sign up with Google", "google.svg"},
    {OAuthProvider::Microsoft, "##login-microsoft", "Continue with Microsoft",
     "Sign up with Microsoft", "microsoft.svg"},
    {OAuthProvider::Apple, "##login-apple", "Continue with Apple",
     "Sign up with Apple", "apple.svg"},
};
static_assert(sizeof(kProviders) / sizeof(kProviders[0]) ==
                  static_cast<size_t>(OAuthProvider::Count),
              "every provider needs a button");

static std::filesystem::path AssetDir() {
#ifdef __APPLE__
    // CMake copies assets into the app bundle, so it runs once installed
    return MacBundle::ResourcesDir() / "assets";
#else
    return std::filesystem::path(TRACKNOTE_ASSETS);
#endif
}

// Needs the GL context, so it runs on the first frame, not at startup.
// Everything is drawn at twice its size, so it stays sharp on high-DPI
// screens
static void LoadProviderIcons(LoginUi& login) {
    int size = static_cast<int>(kProviderIcon * 2);
    for (const ProviderButtonInfo& info : kProviders) {
        int i = static_cast<int>(info.provider);
        std::filesystem::path path = AssetDir() / "oauth" / info.logo;
        login.providerIcons[i] = LoadSvgTexture(path, size, size);
        login.providerIconsWhite[i] = LoadSvgTexture(path, size, size, true);
    }
    std::filesystem::path logo = AssetDir() / "tracknote-logo.svg";
    int logoWidth = static_cast<int>(kLogoWidth * 2);
    int logoHeight = static_cast<int>(kLogoHeight * 2);
    login.logo = LoadSvgTexture(logo, logoWidth, logoHeight);
    login.logoWhite = LoadSvgTexture(logo, logoWidth, logoHeight, true);
    login.iconsLoaded = true;
}

static constexpr float kSubtitleGap = 10.0f; // logo to subtitle
static constexpr float kHeaderGap = 24.0f;   // subtitle to the first field

static float LogoHeight(const LoginUi& login, const Fonts& fonts) {
    return login.logo != 0 ? kLogoHeight
                           : ui::Measure(fonts.heading, "TrackNote").y;
}

// From the top of the logo to the first field
static float HeaderHeight(const LoginUi& login, const Fonts& fonts) {
    return LogoHeight(login, fonts) + kSubtitleGap +
           ui::Measure(fonts.body, Subtitle(login)).y + kHeaderGap;
}

// The logo with a muted line under it, centred over the fields. Without
// the logo file it falls back to the name in the heading font, like the
// sidebar
static void Header(const LoginUi& login, const Fonts& fonts, ImVec2 pos,
                   float width) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (login.logo != 0) {
        float x = pos.x + (width - kLogoWidth) / 2;
        uint32_t logo = DarkPages() ? login.logoWhite : login.logo;
        draw->AddImage(static_cast<ImTextureID>(static_cast<intptr_t>(logo)),
                       ImVec2(x, pos.y),
                       ImVec2(x + kLogoWidth, pos.y + kLogoHeight));
    } else {
        ImVec2 name = ui::Measure(fonts.heading, "TrackNote");
        ui::DrawText(draw, fonts.heading,
                     ImVec2(pos.x + (width - name.x) / 2, pos.y),
                     Palette::Text, "TrackNote");
    }
    float y = pos.y + LogoHeight(login, fonts) + kSubtitleGap;
    ImVec2 subtitle = ui::Measure(fonts.body, Subtitle(login));
    ui::DrawText(draw, fonts.body, ImVec2(pos.x + (width - subtitle.x) / 2, y),
                 Palette::TextMuted, Subtitle(login));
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

// Full width, filled with the accent like ui::Button's primary style.
// `label` carries its own ImGui id
static bool LoginButton(const Fonts& fonts, const char* label, float width) {
    ImGui::PushFont(fonts.medium, fonts.medium->LegacySize);
    ImGui::PushStyleColor(ImGuiCol_Button, Palette::Accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Palette::AccentHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Palette::AccentHover);
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::White);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
    bool clicked = ImGui::Button(label, ImVec2(width, kRowHeight));
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
    ImGui::PopFont();
    return clicked;
}

// Text-only button, centred, that flips the card between logging in and
// registering
static bool ModeToggle(const Fonts& fonts, const char* label, const char* id,
                       float width) {
    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(id, ImVec2(width, kToggleHeight));
    bool hovered = ImGui::IsItemHovered();
    ImVec2 text = ui::Measure(fonts.medium, label);
    ui::DrawText(ImGui::GetWindowDrawList(), fonts.medium,
                 ImVec2(pos.x + (width - text.x) / 2,
                        pos.y + (kToggleHeight - text.y) / 2),
                 hovered ? Palette::AccentHover : Palette::Accent, label);
    if (hovered) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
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
static bool ProviderButton(const ProviderButtonInfo& info, const char* label,
                           const Fonts& fonts, uint32_t icon, float width) {
    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(info.id, ImVec2(width, kRowHeight));
    bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 end(pos.x + width, pos.y + kRowHeight);
    draw->AddRectFilled(pos, end,
                        hovered ? Palette::ContentBg : Palette::CardBg, 8);
    draw->AddRect(pos, end, Palette::CardBorder, 8);

    if (icon != 0) {
        ImVec2 iconPos(pos.x + 14, pos.y + (kRowHeight - kProviderIcon) / 2);
        draw->AddImage(static_cast<ImTextureID>(static_cast<intptr_t>(icon)),
                       iconPos,
                       ImVec2(iconPos.x + kProviderIcon,
                              iconPos.y + kProviderIcon));
    }
    ImVec2 text = ui::Measure(fonts.medium, label);
    ui::DrawText(draw, fonts.medium,
                 ImVec2(pos.x + (width - text.x) / 2,
                        pos.y + (kRowHeight - text.y) / 2),
                 Palette::Text, label);
    return clicked;
}

// Outlined like the provider buttons, for stopping a provider sign-in
static bool CancelButton(const Fonts& fonts, float width) {
    ImGui::PushFont(fonts.medium, fonts.medium->LegacySize);
    ImGui::PushStyleColor(ImGuiCol_Button, Palette::CardBg);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Palette::ContentBg);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Palette::ContentBg);
    ImGui::PushStyleColor(ImGuiCol_Border, Palette::CardBorder);
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::Text);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    bool clicked =
        ImGui::Button("Cancel##login-cancel", ImVec2(width, kRowHeight));
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(5);
    ImGui::PopFont();
    return clicked;
}

void DrawLoginScreen(App& app) {
    LoginUi& login = app.loginUi;
    if (!login.iconsLoaded) {
        LoadProviderIcons(login);
    }
    app.PollProviderLogin();
    if (app.screen != Screen::Login) {
        return; // signed in this frame
    }
    // A provider sign-in waiting on the browser
    const bool busy = app.providerLogin.Busy();
    const std::string status = busy ? app.providerLogin.Status() : "";

    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 window = ImGui::GetWindowPos();
    ImVec2 size = ImGui::GetWindowSize();
    float spacing = ImGui::GetStyle().ItemSpacing.y;
    float inner = kCardWidth - 2 * kCardPad;

    // Two fields, the main button, the divider, the provider buttons, and
    // the toggle between logging in and registering
    int providers = static_cast<int>(OAuthProvider::Count);
    int items = 5 + providers;
    float content = (3 + providers) * kRowHeight + ImGui::GetFontSize() +
                    kToggleHeight;
    // Long messages wrap inside the card, so they can take a few lines
    if (!login.error.empty()) {
        items++;
        content += ImGui::CalcTextSize(login.error.c_str(), nullptr, false,
                                       inner).y;
    }
    if (!login.notice.empty()) {
        items++;
        content += ImGui::CalcTextSize(login.notice.c_str(), nullptr, false,
                                       inner).y;
    }
    if (busy) { // the status line, the hint, and the cancel button
        items += 3;
        content += 2 * ImGui::GetFontSize() + kRowHeight;
    }
    content += (items - 1) * spacing;
    float header = HeaderHeight(login, app.fonts);
    float height = header + content + 2 * kCardPad;

    ImVec2 card(window.x + (size.x - kCardWidth) / 2,
                window.y + (size.y - height) / 2);
    ImVec2 cardEnd(card.x + kCardWidth, card.y + height);
    // Soft drop shadow
    draw->AddRectFilled(ImVec2(card.x, card.y + 2),
                        ImVec2(cardEnd.x, cardEnd.y + 2), Palette::Shadow, 14);
    draw->AddRectFilled(card, cardEnd, Palette::CardBg, 14);
    draw->AddRect(card, cardEnd, Palette::CardBorder, 14);

    float left = card.x + kCardPad;
    Header(login, app.fonts, ImVec2(left, card.y + kCardPad), inner);
    ImGui::SetCursorScreenPos(ImVec2(left, card.y + kCardPad + header));
    ImGui::BeginGroup();
    bool registering = login.registering;
    Field("##login-username", "Email", login.username,
          sizeof(login.username), inner, ImGuiInputTextFlags_None);
    // Enter in the password field submits, like the button
    bool entered = Field("##login-password",
                         registering ? "Password (15 to 64 characters)"
                                     : "Password",
                         login.password,
                         sizeof(login.password), inner,
                         ImGuiInputTextFlags_Password |
                             ImGuiInputTextFlags_EnterReturnsTrue);
    // Nothing here waits on a provider sign-in: the server never hears
    // when its browser tab is closed, so every button drops the waiting
    // sign-in and does its own thing instead
    if (LoginButton(app.fonts,
                    registering ? "Create account##register" : "Log in##login",
                    inner) ||
        entered) {
        app.providerLogin.Stop();
        if (registering) {
            app.Register();
        } else {
            app.LogIn();
        }
    }
    ImGui::PushTextWrapPos(left + inner - window.x);
    if (!login.error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, Palette::Error);
        ImGui::TextUnformatted(login.error.c_str());
        ImGui::PopStyleColor();
    }
    if (!login.notice.empty()) {
        ImGui::TextUnformatted(login.notice.c_str());
    }
    ImGui::PopTextWrapPos();

    Divider(app.fonts, inner);
    for (const ProviderButtonInfo& info : kProviders) {
        int i = static_cast<int>(info.provider);
        uint32_t icon = DarkPages() ? login.providerIconsWhite[i]
                                    : login.providerIcons[i];
        const char* label = registering ? info.signUpLabel : info.label;
        // Starting again drops the one that's waiting, so the button works
        // after the browser tab was closed
        if (ProviderButton(info, label, app.fonts, icon, inner)) {
            app.LogInWith(info.provider, registering ? OidcIntent::SignUp
                                                     : OidcIntent::LogIn);
        }
    }
    if (busy) {
        ImGui::PushStyleColor(ImGuiCol_Text, Palette::TextMuted);
        ImGui::TextUnformatted(status.c_str());
        ImGui::TextUnformatted("Closed the tab? Click again to retry");
        ImGui::PopStyleColor();
        if (CancelButton(app.fonts, inner)) {
            app.providerLogin.Cancel();
        }
    }
    if (ModeToggle(app.fonts,
                   registering ? "Already have an account? Log in"
                               : "New here? Create an account",
                   "##login-mode", inner)) {
        // A sign-in from the other mode would finish in this one, so drop it
        app.providerLogin.Stop();
        // Start the other form clean, and don't leave a password behind
        login.registering = !registering;
        login.error.clear();
        login.notice.clear();
        Wipe(login.password, sizeof(login.password));
    }
    ImGui::EndGroup();
}
