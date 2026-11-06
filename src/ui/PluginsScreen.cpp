#include "./App.hpp"
#include "./Icons.hpp"
#include "./OpenFolder.hpp"
#include "./Widgets.hpp"

#include "market/PluginTransfer.hpp"

#include <cfloat>
#include <chrono>
#include <filesystem>
#include <future>
#include <string>
#include <vector>

// The plugins in the plugins folder (App::plugins): which are running,
// and flags on the ones that need a look

static constexpr float kSidebarWidth = 210.0f;
static constexpr float kHeaderHeight = 88.0f;
static constexpr float kPad = 32.0f;
static constexpr float kRowPad = 16.0f;
static constexpr size_t kMessagesShown = 12;

enum class Health {
    Running,
    Erroring,   // running, but has logged errors
    NotRunning, // failed to load, or turned off since
};

static Health HealthOf(const App& app, const PluginInfo& info) {
    if (!info.running) {
        return Health::NotRunning;
    }
    return app.pluginHost.ErrorCount(info.manifest.id) > 0 ? Health::Erroring
                                                           : Health::Running;
}

int PluginsNeedingAttention(const App& app) {
    int count = 0;
    for (const PluginInfo& info : app.plugins.Plugins()) {
        count += HealthOf(app, info) != Health::Running;
    }
    return count;
}

static float WrappedHeight(ImFont* font, const std::string& text,
                           float width) {
    return font->CalcTextSizeA(font->LegacySize, FLT_MAX, width, text.c_str())
        .y;
}

static std::string FolderName(const std::string& folder) {
    return std::filesystem::u8path(folder).filename().u8string();
}

static size_t CommandCount(const App& app, const std::string& pluginId) {
    size_t count = 0;
    for (const PluginCommand& command : app.plugins.Commands()) {
        count += command.pluginId == pluginId;
    }
    return count;
}

/*
 * The lines under a plugin's name that say what's wrong, with their color.
 * The row's height comes from these, since they wrap
 */
struct Note {
    std::string text;
    ImU32 color;
};

static std::vector<Note> NotesFor(const App& app, const PluginInfo& info,
                                  Health health) {
    std::vector<Note> notes;
    if (health == Health::Erroring) {
        int errors = app.pluginHost.ErrorCount(info.manifest.id);
        std::string count = errors == 1 ? "1 error" : std::to_string(errors) +
                                                          " errors";
        notes.push_back({count + " since loading. Latest: " +
                             app.pluginHost.LastError(info.manifest.id),
                         Palette::Warning});
    }
    for (const std::string& problem : info.problems) {
        notes.push_back({problem, Palette::Error});
    }
    for (const std::string& warning : info.warnings) {
        notes.push_back({warning, Palette::Warning});
    }
    return notes;
}

static float RowHeight(const App& app, const PluginInfo& info,
                       const std::vector<Note>& notes, float width) {
    float text = width - kRowPad * 2;
    float height = 58;
    if (!info.manifest.description.empty()) {
        height += 20;
    }
    for (const Note& note : notes) {
        height += WrappedHeight(app.fonts.body, note.text, text) + 4;
    }
    return height + 12;
}

// buttonWidth is kept free left of the status, for the Share button
static void DrawRow(const App& app, ImVec2 pos, float width,
                    const PluginInfo& info, Health health,
                    const std::vector<Note>& notes, float buttonWidth) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    float height = RowHeight(app, info, notes, width);
    ImVec2 end(pos.x + width, pos.y + height);
    draw->AddRectFilled(pos, end, Palette::CardBg, 12);
    draw->AddRect(pos, end, Palette::CardBorder, 12);

    const char* status = "RUNNING";
    ImU32 statusBg = Palette::AccentSoft;
    ImU32 statusText = Palette::Accent;
    if (health == Health::Erroring) {
        status = "RUNNING WITH ERRORS";
        statusBg = Palette::Rgb(0xFEF3C7);
        statusText = Palette::Warning;
    } else if (health == Health::NotRunning) {
        status = "NOT RUNNING";
        statusBg = Palette::Rgb(0xFDE2E2);
        statusText = Palette::Error;
    }
    // A stripe down the left of flagged rows, so they stand out in a list
    if (health != Health::Running) {
        draw->AddRectFilled(pos, ImVec2(pos.x + 5, end.y), statusText, 12,
                            ImDrawFlags_RoundCornersLeft);
    }
    float statusWidth = ui::Measure(app.fonts.badge, status).x + 12; // Badge's
    ui::Badge(draw, app.fonts.badge,
              ImVec2(end.x - kRowPad - statusWidth, pos.y + 16), status,
              statusBg, statusText);

    // An unreadable plugin.json has no name, so show the folder's
    const PluginManifest& manifest = info.manifest;
    std::string name =
        manifest.name.empty() ? FolderName(info.folder) : manifest.name;
    float textWidth = width - kRowPad * 2;
    ui::DrawText(
        draw, app.fonts.cardTitle, ImVec2(pos.x + kRowPad, pos.y + 12),
        Palette::Text,
        ui::Ellipsize(app.fonts.cardTitle, name,
                      textWidth - statusWidth - 12 - buttonWidth)
            .c_str());

    std::string details;
    if (!manifest.version.empty()) {
        details = "v" + manifest.version;
    }
    if (!manifest.author.empty()) {
        details += (details.empty() ? "By " : "  ·  By ") + manifest.author;
    }
    details += (details.empty() ? "" : "  ·  ") + FolderName(info.folder);
    if (info.running) {
        size_t commands = CommandCount(app, manifest.id);
        details += "  ·  " + std::to_string(commands) +
                   (commands == 1 ? " command" : " commands");
    }
    ui::DrawText(draw, app.fonts.small, ImVec2(pos.x + kRowPad, pos.y + 36),
                 Palette::TextMuted,
                 ui::Ellipsize(app.fonts.small, details, textWidth).c_str());

    float y = pos.y + 58;
    if (!manifest.description.empty()) {
        ui::DrawText(
            draw, app.fonts.body, ImVec2(pos.x + kRowPad, y),
            Palette::Rgb(0x4B4852),
            ui::Ellipsize(app.fonts.body, manifest.description, textWidth)
                .c_str());
        y += 20;
    }
    for (const Note& note : notes) {
        ui::DrawText(draw, app.fonts.body, ImVec2(pos.x + kRowPad, y),
                     note.color, note.text.c_str(), textWidth);
        y += WrappedHeight(app.fonts.body, note.text, textWidth) + 4;
    }
}

/*
 * The newest messages from print, tracknote.log and failed commands.
 * Returns the height used
 */
static float DrawMessages(const App& app, ImVec2 pos, float width) {
    const auto& entries = app.pluginHost.Entries();
    if (entries.empty()) {
        return 0;
    }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    float y = pos.y;
    ui::DrawText(draw, app.fonts.medium, ImVec2(pos.x, y), Palette::Text,
                 "Recent messages");
    y += 26;
    size_t first =
        entries.size() > kMessagesShown ? entries.size() - kMessagesShown : 0;
    for (size_t i = first; i < entries.size(); i++) {
        const PluginLogEntry& entry = entries[i];
        std::string line = entry.pluginId + ": " + entry.message;
        ImU32 color = entry.level == PluginLogLevel::Error
                          ? Palette::Error
                          : Palette::TextMuted;
        ui::DrawText(draw, app.fonts.body, ImVec2(pos.x, y), color,
                     line.c_str(), width);
        y += WrappedHeight(app.fonts.body, line, width) + 4;
    }
    return y - pos.y;
}

// Packs the plugin's folder and uploads it in the background
static void SharePlugin(App& app, const PluginInfo& info) {
    PluginsUi& ui = app.pluginsUi;
    if (ui.sharing.valid() || !app.server.Ready()) {
        return;
    }
    ui.shareMessage.clear();
    ui.sharingId = info.manifest.id;
    ui.sharing = std::async(
        std::launch::async,
        [server = app.server, folder = info.folder, manifest = info.manifest] {
            std::vector<PluginFile> files;
            std::string error = ReadPluginFolder(folder, files);
            if (!error.empty()) {
                return error;
            }
            return UploadPlugin(server, manifest, PackPluginArchive(files));
        });
}

static void FinishSharing(App& app) {
    PluginsUi& ui = app.pluginsUi;
    if (!ui.sharing.valid() || ui.sharing.wait_for(std::chrono::seconds(0)) !=
                                   std::future_status::ready) {
        return;
    }
    std::string error = ui.sharing.get();
    ui.shareFailed = !error.empty();
    ui.shareMessage = ui.shareFailed
                          ? "Couldn't share " + ui.sharingId + ": " + error
                          : "Shared " + ui.sharingId +
                                " on the plugin market";
    if (!ui.shareFailed) {
        app.marketplaceUi.asked = false; // the market shows it next time
    }
}

// Only a plugin that loads goes on the market, so others can run it
static bool CanShare(const App& app, const PluginInfo& info) {
    return app.server.Ready() && info.running && !info.manifest.id.empty();
}

void DrawPluginsScreen(App& app) {
    PluginsUi& ui = app.pluginsUi;
    FinishSharing(app);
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
                 "Installed Plugins");
    // Installing is dropping a plugin's folder into the plugins folder,
    // so Open folder shows it in the file manager, then Reload loads it
    float right = origin.x + width - kPad;
    float reloadWidth = ui::Measure(app.fonts.medium, "Reload").x + 44;
    float openWidth = ui::Measure(app.fonts.medium, "Open folder").x + 64;
    float buttonsWidth = openWidth + 8 + reloadWidth;

    std::string folder = app.pluginsFolder.empty()
                             ? "There's no app data folder to load plugins from"
                             : "From " + app.pluginsFolder;
    bool failed = !ui.folderError.empty();
    std::string line = failed ? ui.folderError : folder;
    if (ui.sharing.valid()) {
        line = "Sharing " + ui.sharingId + " on the plugin market...";
    } else if (!failed && !ui.shareMessage.empty()) {
        line = ui.shareMessage;
        failed = ui.shareFailed;
    }
    ui::DrawText(draw, app.fonts.body, ImVec2(origin.x + kPad, origin.y + 52),
                 failed ? Palette::Error : Palette::TextMuted,
                 ui::Ellipsize(app.fonts.body, line,
                               width - kPad * 2 - buttonsWidth - 16)
                     .c_str());

    ImGui::SetCursorScreenPos(ImVec2(right - buttonsWidth, origin.y + 25));
    ImGui::BeginDisabled(app.pluginsFolder.empty());
    if (ui::Button("##open-plugins", app.fonts, Icon::Folder, "Open folder",
                   true)) {
        // The folder is made at startup, but may have been deleted since
        std::error_code error;
        std::filesystem::create_directories(
            std::filesystem::u8path(app.pluginsFolder), error);
        ui.folderError = OpenInFileManager(app.pluginsFolder)
                             ? ""
                             : "Couldn't open the file manager. The folder "
                               "is " + app.pluginsFolder;
    }
    ImGui::EndDisabled();
    ui::Tooltip("Put each plugin's folder in here, then press Reload");
    ImGui::SameLine(0, 8);
    if (ui::Button("##reload-plugins", app.fonts, "", "Reload", false)) {
        app.LoadPlugins();
    }
    ui::Tooltip("Load every plugin again from the folder");

    // Work out each plugin's health once, for the counts and the rows
    std::vector<PluginInfo> plugins = app.plugins.Plugins();
    std::vector<Health> health;
    int running = 0;
    int attention = 0;
    for (const PluginInfo& info : plugins) {
        health.push_back(HealthOf(app, info));
        running += info.running;
        attention += health.back() != Health::Running;
    }

    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + kHeaderHeight));
    ImGui::BeginChild("##plugins-content",
                      ImVec2(width, size.y - kHeaderHeight));
    ImVec2 start = ImGui::GetCursorScreenPos();
    float inner = width - kPad * 2;
    ImDrawList* content = ImGui::GetWindowDrawList();

    ImGui::SetCursorScreenPos(ImVec2(start.x + kPad, start.y + 24));
    std::string all = "All (" + std::to_string(plugins.size()) + ")";
    if (ui::Chip("##all", app.fonts.body, all.c_str(), !ui.attentionOnly)) {
        ui.attentionOnly = false;
    }
    ImGui::SameLine(0, 8);
    std::string needs = "Needs attention (" + std::to_string(attention) + ")";
    if (ui::Chip("##attention", app.fonts.body, needs.c_str(),
                 ui.attentionOnly)) {
        ui.attentionOnly = true;
    }
    ImGui::SameLine(0, 16);
    std::string summary = std::to_string(running) + " of " +
                          std::to_string(plugins.size()) + " running";
    ImVec2 chipsEnd = ImGui::GetCursorScreenPos();
    ui::DrawText(content, app.fonts.body, ImVec2(chipsEnd.x, chipsEnd.y + 7),
                 Palette::TextMuted, summary.c_str());

    float y = start.y + 76;
    bool shownAny = false;
    for (size_t i = 0; i < plugins.size(); i++) {
        if (ui.attentionOnly && health[i] == Health::Running) {
            continue;
        }
        std::vector<Note> notes = NotesFor(app, plugins[i], health[i]);
        bool share = CanShare(app, plugins[i]);
        float shareWidth =
            share ? ui::Measure(app.fonts.medium, "Share").x + 44 : 0;
        DrawRow(app, ImVec2(start.x + kPad, y), inner, plugins[i], health[i],
                notes, share ? shareWidth + 8 : 0);
        if (share) {
            // Left of the status badge, which DrawRow puts top right
            const char* status = health[i] == Health::Erroring
                                     ? "RUNNING WITH ERRORS"
                                     : "RUNNING";
            float statusWidth = ui::Measure(app.fonts.badge, status).x + 12;
            ImGui::SetCursorScreenPos(
                ImVec2(start.x + kPad + inner - kRowPad - statusWidth - 8 -
                           shareWidth,
                       y + 10));
            ImGui::PushID(static_cast<int>(i));
            ImGui::BeginDisabled(ui.sharing.valid());
            if (ui::Button("##share-plugin", app.fonts, "", "Share", false,
                           26)) {
                SharePlugin(app, plugins[i]);
            }
            ImGui::EndDisabled();
            ui::Tooltip("Upload this plugin to the plugin market, so other "
                        "TrackNote users can get it");
            ImGui::PopID();
        }
        y += RowHeight(app, plugins[i], notes, inner) + 12;
        shownAny = true;
    }
    if (!shownAny) {
        const char* empty =
            plugins.empty()
                ? "No plugins installed yet. Press Open folder, drag each "
                  "plugin's folder into it, then press Reload. "
                  "PluginFormat.md explains how to write one."
                : "Every plugin is running without errors.";
        float textWidth = inner - kRowPad * 2;
        float boxHeight = WrappedHeight(app.fonts.body, empty, textWidth) + 32;
        ImVec2 box(start.x + kPad, y);
        ImVec2 end(box.x + inner, y + boxHeight);
        content->AddRectFilled(box, end, Palette::CardBg, 12);
        content->AddRect(box, end, Palette::CardBorder, 12);
        ui::DrawText(content, app.fonts.body,
                     ImVec2(box.x + kRowPad, box.y + 16), Palette::TextMuted,
                     empty, textWidth);
        y += boxHeight + 12;
    }

    y += 12;
    y += DrawMessages(app, ImVec2(start.x + kPad, y), inner);

    ImGui::SetCursorScreenPos(ImVec2(start.x, y));
    ImGui::Dummy(ImVec2(width, kPad));
    ImGui::EndChild();
}
