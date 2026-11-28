#include "./App.hpp"
#include "./Icons.hpp"
#include "./Widgets.hpp"

#include "market/PluginListing.hpp"
#include "market/PluginTransfer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <string>

static constexpr float kSidebarWidth = 210.0f;
static constexpr float kHeaderHeight = 88.0f;
static constexpr float kPad = 32.0f;

// The first chip shows every category
static const char* kCategories[] = {"Trending", "Productivity",
                                    "Math & Science", "Drawing & Art",
                                    "Automation"};

/*
 * Gets a plugin from the server and installs it. A download that fails,
 * is corrupted or isn't valid is dropped and the reason shown, with
 * nothing installed. Server plugins download in the background. The
 * samples aren't on the server, so without a download step (fetchPlugin
 * is empty) they're only marked installed until exit
 */
static void InstallPlugin(App& app, const PluginListing& listing) {
    MarketplaceUi& ui = app.marketplaceUi;
    if (ui.downloading.valid()) {
        return; // one at a time
    }
    ui.installError.clear();
    ui.installWarning.clear();
    if (ui.fromServer && app.server.Ready()) {
        ui.downloadingId = listing.id;
        ui.downloading = std::async(
            std::launch::async, [server = app.server, listing] {
                PluginDownload result;
                result.error = DownloadPlugin(server, listing, result.plugin);
                return result;
            });
        return;
    }
    if (!ui.fetchPlugin) {
        ui.installed[listing.id] = true;
        return;
    }
    DownloadedPlugin download;
    std::string error;
    if (!ui.fetchPlugin(listing.id, download, error)) {
        ui.installError = error.empty() ? "The download failed" : error;
        return;
    }
    app.ImportPlugin(download);
}

// Installs the download once it's all here. ImportPlugin checks it first
static void FinishDownload(App& app) {
    MarketplaceUi& ui = app.marketplaceUi;
    if (!ui.downloading.valid() ||
        ui.downloading.wait_for(std::chrono::seconds(0)) !=
            std::future_status::ready) {
        return;
    }
    PluginDownload result = ui.downloading.get();
    ui.downloadingId.clear();
    if (!result.error.empty()) {
        ui.installError = result.error;
        return;
    }
    app.ImportPlugin(result.plugin);
}

// A message as one line, since the plugin checks can give several
static std::string OneLine(std::string text) {
    for (size_t at = 0; (at = text.find('\n', at)) != std::string::npos;) {
        text.replace(at, 1, "  \xC2\xB7  "); // a dot between the reasons
    }
    return text;
}

// Installed for real, or marked installed until exit
static bool IsInstalled(App& app, const PluginListing& listing) {
    return app.marketplaceUi.installed[listing.id] || app.HasPlugin(listing.id);
}

// A plugin that's installed can't be downloaded again
static void DrawGetButton(App& app, const PluginListing& listing,
                          const char* label, float height) {
    bool installed = IsInstalled(app, listing);
    ImGui::PushID(listing.id.c_str());
    ImGui::BeginDisabled(installed);
    bool busy = app.marketplaceUi.downloading.valid();
    if (busy && app.marketplaceUi.downloadingId == listing.id) {
        label = "Installing...";
    }
    ImGui::PushID(listing.id.c_str());
    ImGui::BeginDisabled(installed || busy);
    if (ui::Button("##get", app.fonts, installed ? Icon::Check : Icon::Download,
                   installed ? "Installed" : label, !installed, height)) {
        InstallPlugin(app, listing);
    }
    ImGui::EndDisabled();
    ImGui::PopID();
}

// The most downloaded plugin, given more room
static void DrawHero(App& app, ImVec2 pos, float width,
                     const PluginListing& featured) {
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
    std::string title = featured.name + " " + featured.version;
    ui::DrawText(draw, app.fonts.heading, ImVec2(x, pos.y + 64), Palette::Text,
                 title.c_str());
    ui::DrawText(draw, app.fonts.body, ImVec2(x, pos.y + 98),
                 Palette::TextMuted, featured.description.c_str(),
                 std::min(360.0f, width - (x - pos.x) - 28));

    ImGui::SetCursorScreenPos(ImVec2(x, pos.y + 180));
    // Its card in the grid has a button too
    ImGui::PushID("featured");
    DrawGetButton(app, featured, "Install Plugin", 38);
    ImGui::PopID();
    // The server doesn't count downloads yet
    std::string details = "By " + featured.author;
    if (featured.downloads > 0) {
        details +=
            "      " + FormatDownloads(featured.downloads) + " downloads";
    }
    ui::DrawText(draw, app.fonts.body,
                 ImVec2(ImGui::GetItemRectMax().x + 20, pos.y + 190),
                 Palette::TextMuted, details.c_str());
}

static void DrawPluginCard(App& app, ImVec2 pos, ImVec2 size,
                           const PluginListing& listing) {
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
                 Palette::Text, listing.name.c_str());
    std::string by = "By " + listing.author;
    if (!listing.version.empty()) {
        by += "  v" + listing.version;
    }
    ui::DrawText(draw, app.fonts.small, ImVec2(head.x + 58, head.y + 32),
                 Palette::TextMuted, by.c_str());

    ui::DrawText(draw, app.fonts.body, ImVec2(pos.x + 16, pos.y + 92),
                 Palette::Rgb(0x4B4852), listing.description.c_str(),
                 size.x - 32);
    if (!listing.dependencies.empty()) {
        std::string needs = "Needs";
        for (const std::string& id : listing.dependencies) {
            needs += (needs == "Needs" ? " " : ", ") + id;
        }
        ui::DrawText(draw, app.fonts.small, ImVec2(pos.x + 16, end.y - 70),
                     Palette::TextFaint, needs.c_str());
    }

    float footerY = end.y - 46;
    draw->AddLine(ImVec2(pos.x + 16, footerY), ImVec2(end.x - 16, footerY),
                  Palette::CardBorder);
    if (listing.downloads > 0) {
        std::string downloads =
            FormatDownloads(listing.downloads) + " downloads";
        ui::DrawText(draw, app.fonts.small, ImVec2(pos.x + 16, footerY + 16),
                     Palette::TextFaint, downloads.c_str());
    }

    const MarketplaceUi& ui = app.marketplaceUi;
    bool downloading =
        ui.downloading.valid() && ui.downloadingId == listing.id;
    const char* label = IsInstalled(app, listing) ? "Installed"
                        : downloading             ? "Installing..."
                                                  : "Get";
    float buttonWidth = ui::Measure(app.fonts.medium, label).x + 60;
    ImGui::SetCursorScreenPos(ImVec2(end.x - 16 - buttonWidth, footerY + 7));
    DrawGetButton(app, listing, "Get", 32);
}

// Asks the server for its plugins once it can, and keeps the samples if
// that fails
static void UpdateListings(App& app) {
    MarketplaceUi& ui = app.marketplaceUi;
    if (ui.fetch.valid() && ui.fetch.wait_for(std::chrono::seconds(0)) ==
                                std::future_status::ready) {
        PluginFetch result = ui.fetch.get();
        ui.error = result.error;
        if (result.error.empty()) {
            ui.listings = std::move(result.listings);
            ui.fromServer = true;
        }
    }
    if (ui.asked || !app.server.Ready()) {
        return;
    }
    ui.asked = true;
    ui.fetch = std::async(std::launch::async, [server = app.server] {
        PluginFetch result;
        result.error = FetchPlugins(server, result.listings);
        return result;
    });
}

void DrawMarketplaceScreen(App& app) {
    MarketplaceUi& ui = app.marketplaceUi;
    UpdateListings(app);
    FinishDownload(app);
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
    const char* subtitle =
        ui.fromServer ? "Plugins uploaded by TrackNote users."
                      : "Plugins uploaded by TrackNote users. Sample listings "
                        "until the market connects to the server.";
    ui::DrawText(draw, app.fonts.body, ImVec2(origin.x + kPad, origin.y + 52),
                 ui.error.empty() ? Palette::TextMuted : Palette::Error,
                 ui.error.empty() ? subtitle : ui.error.c_str());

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
    const std::vector<PluginListing>& listings = ui.listings;
    std::vector<const PluginListing*> all = FilterListings(listings, "", "");
    if (!all.empty()) {
        DrawHero(app, ImVec2(start.x + kPad, start.y + 24), inner, *all[0]);
    }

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

    std::vector<const PluginListing*> shown = FilterListings(
        listings, ui.category == 0 ? "" : kCategories[ui.category], ui.search);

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
