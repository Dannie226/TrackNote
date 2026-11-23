#include "./App.hpp"
#include "./Icons.hpp"
#include "./Widgets.hpp"

#include <algorithm>
#include <string>

// The Settings screen's Appearance tab. Every pick applies at once, so
// the whole app is the preview

static void Heading(const char* text) {
    ImGui::Dummy(ImVec2(0, 2));
    ImGui::TextUnformatted(text);
}

// A small drawing of the theme: sidebar, header, a card and an accent
// button. Returns true when clicked
static bool ThemeTile(const Fonts& fonts, ThemeKind theme, const char* name,
                      bool selected, ImU32 accent, float width) {
    float scale = ImGui::GetStyle().FontScaleMain;
    ImVec2 size(width, width * 84 / 136);
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::PushID(name);
    bool clicked = ImGui::InvisibleButton("##theme", size);
    bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();

    ThemeSample sample = SampleTheme(theme);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 end(pos.x + size.x, pos.y + size.y);
    float side = size.x * 0.22f;
    float head = size.y * 0.2f;
    draw->AddRectFilled(pos, end, sample.content, 8);
    draw->AddRectFilled(pos, ImVec2(pos.x + side, end.y), sample.sidebar, 8,
                        ImDrawFlags_RoundCornersLeft);
    draw->AddRectFilled(ImVec2(pos.x + side, pos.y),
                        ImVec2(end.x, pos.y + head), sample.header, 8,
                        ImDrawFlags_RoundCornersTopRight);
    ImVec2 card(pos.x + side + 8 * scale, pos.y + head + 8 * scale);
    ImVec2 cardEnd(end.x - 8 * scale, end.y - 8 * scale);
    draw->AddRectFilled(card, cardEnd, sample.card, 4);
    draw->AddRect(card, cardEnd, sample.border, 4);
    draw->AddLine(ImVec2(card.x + 6 * scale, card.y + 9 * scale),
                  ImVec2(cardEnd.x - 24 * scale, card.y + 9 * scale),
                  sample.text, 2 * scale);
    draw->AddRectFilled(ImVec2(card.x + 6 * scale, cardEnd.y - 14 * scale),
                        ImVec2(card.x + 34 * scale, cardEnd.y - 6 * scale),
                        accent, 3);
    draw->AddRect(pos, end,
                  selected  ? Palette::Accent
                  : hovered ? Palette::TextFaint
                            : Palette::CardBorder,
                  8, 0, selected ? 2.0f : 1.0f);

    ImVec2 label = ui::Measure(fonts.small, name);
    ui::DrawText(draw, fonts.small,
                 ImVec2(pos.x + (size.x - label.x) / 2, end.y + 6 * scale),
                 selected ? Palette::Accent : Palette::TextMuted, name);
    ImGui::Dummy(ImVec2(size.x, label.y + 8 * scale));
    return clicked;
}

// A label, then one chip per choice on the same row. Returns the index
// picked this frame, or -1
static int ChoiceRow(const Fonts& fonts, const char* label,
                     const char* const* choices, int count, int selected) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine(120 * ImGui::GetStyle().FontScaleMain);
    int picked = -1;
    for (int i = 0; i < count; i++) {
        std::string id = std::string(label) + "-" + choices[i];
        if (ui::Chip(id.c_str(), fonts.small, choices[i], i == selected)) {
            picked = i;
        }
        ImGui::SameLine();
    }
    ImGui::NewLine();
    return picked;
}

// Where the sidebar and the editor's tools go. Applied on the next frame,
// so the screen moves around this tab
static void DrawLayout(App& app) {
    AppSettings& settings = app.settings;
    const char* const kSides[] = {"Left", "Right"};
    int side = ChoiceRow(app.fonts, "Sidebar", kSides, 2,
                         static_cast<int>(settings.sidebarSide));
    if (side >= 0) {
        settings.sidebarSide = static_cast<SidebarSide>(side);
    }
    // Under the chips
    ImGui::Dummy(ImVec2(0, 0));
    ImGui::SameLine(120 * ImGui::GetStyle().FontScaleMain);
    ImGui::Checkbox("Collapse to icons", &settings.sidebarCollapsed);

    const char* const kPlaces[] = {"Top", "Side"};
    int place = ChoiceRow(app.fonts, "Editor tools", kPlaces, 2,
                          static_cast<int>(settings.toolbar));
    if (place >= 0) {
        settings.toolbar = static_cast<ToolbarPlace>(place);
    }
    ImGui::TextDisabled("Side puts the drawing tools, size and colors in a "
                        "strip beside the canvas");
}

// The accent on the controls it colors, so a pick can be judged in place
static void Sample(const Fonts& fonts) {
    ui::Button("##sample-primary", fonts, Icon::Check, "Primary", true, 32);
    ImGui::SameLine();
    ui::Button("##sample-plain", fonts, "", "Secondary", false, 32);
    ImGui::SameLine();
    ui::Chip("##sample-chip", fonts.small, "Selected", true);
    ImGui::SameLine();
    bool checked = true;
    ImGui::Checkbox("Checked", &checked);
}

void DrawAppearanceSettings(App& app) {
    AppSettings& settings = app.settings;
    bool themeChanged = false;

    Heading("Theme");
    const struct {
        ThemeKind theme;
        const char* name;
    } kThemes[] = {{ThemeKind::Light, "Light"},
                   {ThemeKind::Dark, "Dark"},
                   {ThemeKind::HighContrast, "High contrast"}};
    // Three in a row, shrunk to fit when the UI is scaled up
    float spacing = ImGui::GetStyle().ItemSpacing.x;
    float width =
        std::min(136 * ImGui::GetStyle().FontScaleMain,
                 (ImGui::GetContentRegionAvail().x - 2 * spacing) / 3);
    for (const auto& option : kThemes) {
        ImGui::BeginGroup();
        if (ThemeTile(app.fonts, option.theme, option.name,
                      settings.theme == option.theme, settings.accent, width)) {
            settings.theme = option.theme;
            themeChanged = true;
        }
        ImGui::EndGroup();
        ImGui::SameLine();
    }
    ImGui::NewLine();

    Heading("Accent color");
    themeChanged |= ui::AccentPicker("##accent", settings.accent);

    Heading("UI scale");
    const float kScales[] = {0.9f, 1.0f, 1.1f, 1.25f};
    for (float scale : kScales) {
        std::string label =
            std::to_string(static_cast<int>(scale * 100 + 0.5f)) + "%";
        if (ui::Chip(label.c_str(), app.fonts.small, label.c_str(),
                     settings.uiScale == scale)) {
            settings.uiScale = scale;
            SetUiScale(scale);
        }
        ImGui::SameLine();
    }
    ImGui::NewLine();

    Heading("Layout");
    DrawLayout(app);

    Heading("Preview");
    Sample(app.fonts);

    if (themeChanged) {
        ApplyTheme(settings.theme, settings.accent);
    }
}
