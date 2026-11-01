#include "./App.hpp"
#include "./Icons.hpp"
#include "./Widgets.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

// A static mock of the marketplace. Plugins are a backlog story, so
// nothing here talks to a server yet
// TODO: load listings from the plugin server

static constexpr float kSidebarWidth = 210.0f;
static constexpr float kHeaderHeight = 88.0f;
static constexpr float kPad = 32.0f;

enum Category { Trending, Productivity, Math, Drawing, Automation };
static const char* kCategories[] = {"Trending", "Productivity",
                                    "Math & Science", "Drawing & Art",
                                    "Automation"};

struct Plugin {
    const char* id;
    const char* name;
    const char* author;
    const char* description;
    float rating;
    const char* downloads;
    int category;
    bool hasUpdate;
};

static const Plugin kPlugins[] = {
    {"ink", "Ink Stabilizer Pro", "V-Labs",
     "Applies real-time bezier smoothing filters to eliminate jitter on "
     "laptop trackpads.",
     4.9f, "142K", Drawing, false},
    {"lens", "LaTeX Lens", "TeX-Group",
     "Directly converts handwritten formulas into pure scientific LaTeX "
     "formatting blocks.",
     4.7f, "89K", Math, false},
    {"focus", "Focus Canvas", "Aura Inc.",
     "Distraction-free drawing slate mimicking traditional drafting table "
     "paper profiles.",
     4.5f, "24K", Productivity, true},
    {"snap", "Diagram Snap", "DevToolbox",
     "Aligns handdrawn circles, arrows and rectangles to crisp layout "
     "structures.",
     4.8f, "56K", Drawing, false},
    {"recall", "Study Recall OCR", "MentalSpace",
     "Indexes handwritten trackpad notes into quick quiz models.", 4.2f, "12K",
     Productivity, false},
    {"pdf", "PDF Annotator Extra", "Fintrex Core",
     "Layered vector annotation and sketching overlays on embedded "
     "multi-page PDFs.",
     4.6f, "110K", Automation, false},
};

/*
 * Gets a plugin from the server and installs it. A download that fails,
 * is corrupted or isn't valid is dropped and the reason shown, with
 * nothing installed. Without a server yet (fetchPlugin is empty) it only
 * marks the mock plugin installed
 */
static void InstallPlugin(App& app, const std::string& id) {
    MarketplaceUi& ui = app.marketplaceUi;
    ui.installError.clear();
    ui.installWarning.clear();
    if (!ui.fetchPlugin) {
        ui.installed[id] = true;
        return;
    }
    DownloadedPlugin download;
    std::string error;
    if (!ui.fetchPlugin(id, download, error)) {
        ui.installError = error.empty() ? "The download failed" : error;
        return;
    }
    app.ImportPlugin(download);
}

// A message as one line, since the plugin checks can give several
static std::string OneLine(std::string text) {
    for (size_t at = 0; (at = text.find('\n', at)) != std::string::npos;) {
        text.replace(at, 1, "  \xC2\xB7  "); // a dot between the reasons
    }
    return text;
}

static bool ContainsText(const std::string& text, const std::string& part) {
    auto lower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return s;
    };
    return lower(text).find(lower(part)) != std::string::npos;
}

static void DrawHero(App& app, ImVec2 pos, float width) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    constexpr float kHeight = 250.0f;
    ImVec2 end(pos.x + width, pos.y + kHeight);
    draw->AddRectFilled(pos, end, Palette::CardBg, 14);
    draw->AddRect(pos, end, Palette::CardBorder, 14);

    // Plot-like artwork in place of the mockup's image
    ImVec2 art(pos.x + 28, pos.y + 46);
    ImVec2 artEnd(art.x + 240, art.y + 160);
    draw->AddRectFilled(art, artEnd, Palette::Rgb(0x0F1B33), 10);
    const ImU32 kWaveColors[] = {Palette::Rgb(0x60A5FA), Palette::Rgb(0xA78BFA),
                                 Palette::Rgb(0x34D399)};
    for (int wave = 0; wave < 3; wave++) {
        ImVec2 points[48];
        for (int i = 0; i < 48; i++) {
            float t = i / 47.0f;
            points[i] = ImVec2(
                art.x + 16 + t * 208,
                art.y + 70 + std::sin(t * 9 + wave * 1.3f) * (26 - wave * 6));
        }
        draw->AddPolyline(points, 48, kWaveColors[wave], ImDrawFlags_None,
                          2.0f);
    }

    float x = artEnd.x + 32;
    ui::Badge(draw, app.fonts.badge, ImVec2(x, pos.y + 40),
              "FEATURED HIGHLIGHT", Palette::AccentSoft, Palette::Accent);
    ui::DrawText(draw, app.fonts.heading, ImVec2(x, pos.y + 64), Palette::Text,
                 "LaTeX Formula Recognition V2.5");
    ui::DrawText(draw, app.fonts.body, ImVec2(x, pos.y + 98),
                 Palette::TextMuted,
                 "The ultimate companion for STEM students and researchers. "
                 "Converts direct trackpad handwriting gestures into "
                 "structured LaTeX codes instantly.",
                 std::min(360.0f, width - (x - pos.x) - 28));

    ImGui::SetCursorScreenPos(ImVec2(x, pos.y + 180));
    bool& installed = app.marketplaceUi.installed["featured"];
    if (ui::Button(
            "##featured", app.fonts, installed ? Icon::Check : Icon::Download,
            installed ? "Installed" : "Install Extension", !installed, 38)) {
        installed = true;
    }
    ui::DrawText(draw, app.fonts.body,
                 ImVec2(ImGui::GetItemRectMax().x + 20, pos.y + 190),
                 Palette::TextMuted, "Developer: TeX-Group      Rating: 4.9");
}

static void DrawPluginCard(App& app, ImVec2 pos, ImVec2 size,
                           const Plugin& plugin) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 end(pos.x + size.x, pos.y + size.y);
    draw->AddRectFilled(pos, end, Palette::CardBg, 12);
    draw->AddRect(pos, end, Palette::CardBorder, 12);

    ImVec2 head(pos.x + 16, pos.y + 16);
    draw->AddRectFilled(head, ImVec2(end.x - 16, head.y + 58),
                        Palette::PreviewBg, 8);
    draw->AddRectFilled(ImVec2(head.x + 10, head.y + 11),
                        ImVec2(head.x + 46, head.y + 47), Palette::White, 6);
    ui::DrawText(draw, app.fonts.icon, ImVec2(head.x + 19, head.y + 20),
                 Palette::Accent, Icon::Package);
    ui::DrawText(draw, app.fonts.medium, ImVec2(head.x + 58, head.y + 12),
                 Palette::Text, plugin.name);
    std::string by = std::string("By ") + plugin.author;
    ui::DrawText(draw, app.fonts.small, ImVec2(head.x + 58, head.y + 32),
                 Palette::TextMuted, by.c_str());

    ui::DrawText(draw, app.fonts.body, ImVec2(pos.x + 16, pos.y + 92),
                 Palette::Rgb(0x4B4852), plugin.description, size.x - 32);

    float footerY = end.y - 46;
    draw->AddLine(ImVec2(pos.x + 16, footerY), ImVec2(end.x - 16, footerY),
                  Palette::CardBorder);
    ui::Star(draw, ImVec2(pos.x + 23, footerY + 23), 6, false, Palette::Star);
    char rating[16];
    std::snprintf(rating, sizeof(rating), "%.1f", plugin.rating);
    ui::DrawText(draw, app.fonts.medium, ImVec2(pos.x + 34, footerY + 14),
                 Palette::Text, rating);
    std::string downloads = std::string(plugin.downloads) + " DLs";
    ui::DrawText(draw, app.fonts.small, ImVec2(pos.x + 64, footerY + 16),
                 Palette::TextFaint, downloads.c_str());

    // Installed for real, or in the mock. A plugin that's installed can't
    // be downloaded again
    bool installed = app.marketplaceUi.installed[plugin.id] ||
                     app.HasPlugin(plugin.id);
    bool update = plugin.hasUpdate && installed;
    const char* label = update ? "Update" : (installed ? "Installed" : "Get");
    float buttonWidth = ui::Measure(app.fonts.medium, label).x + 44;
    ImGui::SetCursorScreenPos(ImVec2(end.x - 16 - buttonWidth, footerY + 7));
    ImGui::PushID(plugin.id);
    if (ui::Button("##get", app.fonts, "", label, update, 32) && !installed) {
        InstallPlugin(app, plugin.id);
    }
    ImGui::PopID();
}

void DrawMarketplaceScreen(App& app) {
    MarketplaceUi& ui = app.marketplaceUi;
    DrawSidebar(app, kSidebarWidth);

    ImVec2 window = ImGui::GetWindowPos();
    ImVec2 size = ImGui::GetWindowSize();
    ImVec2 origin(window.x + kSidebarWidth, window.y);
    float width = size.x - kSidebarWidth;
    ImDrawList* draw = ImGui::GetWindowDrawList();

    draw->AddRectFilled(origin,
                        ImVec2(origin.x + width, origin.y + kHeaderHeight),
                        Palette::HeaderBg);
    ui::DrawText(draw, app.fonts.heading,
                 ImVec2(origin.x + kPad, origin.y + 24), Palette::Text,
                 "Plugin Marketplace");
    ui::DrawText(draw, app.fonts.body, ImVec2(origin.x + kPad, origin.y + 52),
                 Palette::TextMuted,
                 "Discover plugins designed to enhance your notes.");

    float right = origin.x + width - kPad;
    float libraryWidth = ui::Measure(app.fonts.medium, "My Library").x + 64;
    ImGui::SetCursorScreenPos(ImVec2(right - libraryWidth, origin.y + 25));
    if (ui::Button("##to-library", app.fonts, Icon::Library, "My Library",
                   false)) {
        app.screen = Screen::Library;
    }
    float searchWidth = std::min(260.0f, width * 0.24f);
    ImGui::SetCursorScreenPos(
        ImVec2(right - libraryWidth - 12 - searchWidth, origin.y + 26));
    ui::SearchBox("##plugin-search", app.fonts, ui.search, sizeof(ui.search),
                  searchWidth, "Search extensions...");

    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + kHeaderHeight));
    ImGui::BeginChild("##market-content",
                      ImVec2(width, size.y - kHeaderHeight));
    ImVec2 start = ImGui::GetCursorScreenPos();
    float inner = width - kPad * 2;
    DrawHero(app, ImVec2(start.x + kPad, start.y + 24), inner);

    // Why an install failed, or didn't run. Pushes the rest of the page
    // down while it's there
    const bool failed = !ui.installError.empty();
    const std::string& notice = failed ? ui.installError : ui.installWarning;
    float noticeHeight = 0;
    if (!notice.empty()) {
        noticeHeight = 30;
        ImVec2 at(start.x + kPad, start.y + 24 + 250 + 12);
        ImVec2 noticeEnd(start.x + kPad + inner, at.y + 24);
        std::string text = OneLine(notice);
        ImGui::SetCursorScreenPos(at);
        ImGui::InvisibleButton("##install-notice",
                               ImVec2(inner, noticeEnd.y - at.y));
        ui::DrawText(ImGui::GetWindowDrawList(), app.fonts.body, at,
                     failed ? Palette::Error : Palette::Warning,
                     ui::Ellipsize(app.fonts.body, text, inner).c_str());
        if (ImGui::IsItemHovered()) {
            ui::Tooltip(text.c_str()); // the whole message
        }
    }

    ImGui::SetCursorScreenPos(
        ImVec2(start.x + kPad, start.y + 298 + noticeHeight));
    for (int i = 0; i < IM_ARRAYSIZE(kCategories); i++) {
        ImGui::PushID(i);
        if (ui::Chip("##category", app.fonts.body, kCategories[i],
                     ui.category == i)) {
            ui.category = i;
        }
        ImGui::PopID();
        ImGui::SameLine(0, 8);
    }

    // Trending shows every plugin. The other chips and search filter
    std::vector<const Plugin*> shown;
    for (const Plugin& plugin : kPlugins) {
        bool inCategory =
            ui.category == Trending || plugin.category == ui.category;
        bool matches = ContainsText(plugin.name, ui.search) ||
                       ContainsText(plugin.description, ui.search);
        if (inCategory && matches) {
            shown.push_back(&plugin);
        }
    }

    constexpr float kGap = 20.0f;
    constexpr float kCardHeight = 220.0f;
    int columns = std::max(1, static_cast<int>((inner + kGap) / (300 + kGap)));
    float cardWidth = (inner - kGap * (columns - 1)) / columns;
    float gridY = start.y + 346 + noticeHeight;
    for (size_t i = 0; i < shown.size(); i++) {
        int column = static_cast<int>(i) % columns;
        int row = static_cast<int>(i) / columns;
        DrawPluginCard(app,
                       ImVec2(start.x + kPad + column * (cardWidth + kGap),
                              gridY + row * (kCardHeight + kGap)),
                       ImVec2(cardWidth, kCardHeight), *shown[i]);
    }
    if (shown.empty()) {
        ui::DrawText(ImGui::GetWindowDrawList(), app.fonts.body,
                     ImVec2(start.x + kPad, gridY), Palette::TextMuted,
                     "No plugins match yet");
    }

    int rows = static_cast<int>(shown.size() + columns - 1) / columns;
    ImGui::SetCursorScreenPos(
        ImVec2(start.x, gridY + rows * (kCardHeight + kGap)));
    ImGui::Dummy(ImVec2(width, kPad));
    ImGui::EndChild();
}
