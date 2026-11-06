#include "./PluginCommandsWindow.hpp"
#include "./App.hpp"

#include "imgui.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <vector>

static constexpr float kWidth = 280.0f;

static std::string Lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return text;
}

bool RunPluginCommand(App& app, const PluginCommand& command) {
    std::string& error = app.editorUi.pluginError;
    if (app.plugins.RunCommand(command.pluginId, command.name)) {
        error.clear();
        return true;
    }
    error = app.pluginHost.LastError(command.pluginId);
    // Running too long or out of memory turns a plugin off, and its
    // commands go away
    for (const PluginInfo& info : app.plugins.Plugins()) {
        if (info.manifest.id == command.pluginId) {
            error = info.manifest.name + ": " + error;
            if (!info.running) {
                error += ". It was turned off";
            }
        }
    }
    return false;
}

// The header above a plugin's commands, flagged when it has had errors
static void DrawPluginHeader(const App& app, const std::string& id,
                             const std::string& name) {
    ImGui::SeparatorText(name.c_str());
    int errors = app.pluginHost.ErrorCount(id);
    if (errors == 0) {
        return;
    }
    std::string count =
        std::to_string(errors) + (errors == 1 ? " error" : " errors");
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::Warning);
    ImGui::TextUnformatted(count.c_str());
    ImGui::PopStyleColor();
    ImGui::SetItemTooltip("Latest: %s", app.pluginHost.LastError(id).c_str());
}

void DrawPluginCommandsWindow(App& app, const Canvas& canvas) {
    EditorUi& ui = app.editorUi;
    if (!ui.showPluginCommands) {
        return;
    }
    // Starts down the right edge of the canvas, like a sidebar. canvasRect
    // is in window coordinates, from last frame
    const ScreenRect& area = ui.canvasRect;
    if (area.width > 0) {
        ImVec2 window = ImGui::GetMainViewport()->Pos;
        ImGui::SetNextWindowPos(ImVec2(window.x + area.x + area.width - 12,
                                       window.y + area.y + 12),
                                ImGuiCond_FirstUseEver, ImVec2(1, 0));
        ImGui::SetNextWindowSize(ImVec2(kWidth, area.height - 24),
                                 ImGuiCond_FirstUseEver);
    }
    if (!ImGui::Begin("Plugin commands", &ui.showPluginCommands)) {
        ImGui::End();
        return;
    }

    std::vector<PluginCommand> commands = app.plugins.Commands();
    if (commands.empty()) {
        ImGui::TextWrapped("No plugin commands. Running plugins that add "
                           "commands show them here.");
        if (ImGui::Button("Installed plugins")) {
            app.screen = Screen::Plugins;
        }
        ImGui::End();
        return;
    }

    // Plugin names by id, for the headers and the filter
    std::map<std::string, std::string> names;
    for (const PluginInfo& info : app.plugins.Plugins()) {
        names[info.manifest.id] = info.manifest.name;
    }

    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##plugin-filter", "Filter commands",
                             ui.pluginFilter, sizeof(ui.pluginFilter));
    std::string filter = Lower(ui.pluginFilter);

    // At the top, so a long list of commands can't push it out of sight
    if (!ui.pluginError.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, Palette::Error);
        ImGui::TextWrapped("%s", ui.pluginError.c_str());
        ImGui::PopStyleColor();
    }

    // A shape being dragged out would take the command's shape as its own
    bool busy = canvas.IsDrawing() || canvas.IsShaping();
    ImGui::BeginDisabled(busy);
    std::string header;
    bool shownAny = false;
    for (const PluginCommand& command : commands) {
        const std::string& name = names[command.pluginId];
        bool matches = Lower(command.name).find(filter) != std::string::npos ||
                       Lower(name).find(filter) != std::string::npos;
        if (!matches) {
            continue;
        }
        // Commands come grouped by plugin, in load order
        if (command.pluginId != header) {
            header = command.pluginId;
            DrawPluginHeader(app, header, name);
        }
        shownAny = true;

        ImGui::PushID(command.pluginId.c_str());
        ImGui::PushID(command.name.c_str());
        if (ImGui::Button(command.name.c_str(), ImVec2(-FLT_MIN, 0))) {
            RunPluginCommand(app, command);
        }
        ImGui::PopID();
        ImGui::PopID();
    }
    ImGui::EndDisabled();

    if (!shownAny) {
        ImGui::TextDisabled("No commands match");
    }
    if (busy) {
        ImGui::TextDisabled("Finish drawing to run a command");
    }
    ImGui::End();
}
