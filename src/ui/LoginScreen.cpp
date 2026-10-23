#include "./App.hpp"
#include "./Widgets.hpp"

// A card in the middle of the window with the two fields and the
// login button. The logo goes above the fields later

static constexpr float kCardWidth = 360.0f;
static constexpr float kCardPad = 32.0f;
static constexpr float kRowHeight = 40.0f;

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

void DrawLoginScreen(App& app) {
    LoginUi& login = app.loginUi;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 window = ImGui::GetWindowPos();
    ImVec2 size = ImGui::GetWindowSize();
    float spacing = ImGui::GetStyle().ItemSpacing.y;
    float inner = kCardWidth - 2 * kCardPad;

    float content = 3 * kRowHeight + 2 * spacing;
    if (!login.error.empty()) {
        content += spacing + ImGui::GetFontSize();
    }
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
    ImGui::EndGroup();
}
