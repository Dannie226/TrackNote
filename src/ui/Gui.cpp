#include "ui/Gui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "imgui.h"

namespace {

constexpr float minScreenAreaSize       = 50.0f;  // px
constexpr float minTrackpadAreaFraction = 0.05f;  // 5% of the trackpad
constexpr float buttonWidth             = 90.0f;
const ImVec4    warningColor            = { 0.95f, 0.75f, 0.30f, 1.0f };


// shows trackpad size in mm if known or in % if unkn.
float TrackpadWidth(const AppState& state)  { return state.trackpad.widthMm  > 0.0f ? state.trackpad.widthMm  : 100.0f; }
float TrackpadHeight(const AppState& state) { return state.trackpad.heightMm > 0.0f ? state.trackpad.heightMm : 100.0f; }
const char* TrackpadUnit(const AppState& state) { return state.trackpad.widthMm > 0.0f ? "mm" : "%"; }

Area FullDesktop(const AppState& state)
{
    return { state.desktopWidth / 2, state.desktopHeight / 2, state.desktopWidth, state.desktopHeight };
}

std::string MonitorLabel(const Monitor& monitor, int index)
{
    char text[160];
    std::snprintf(text, sizeof(text), "%d: %s (%.0f x %.0f)", index + 1, monitor.name.c_str(),
                  monitor.area.width, monitor.area.height);
    return text;
}

// Keeps an area inside [0, maxWidth] x [0, maxHeight]
void KeepAreaInBounds(Area& area, float maxWidth, float maxHeight, float minSize)
{
    area.width   = std::clamp(area.width, minSize, maxWidth);
    area.height  = std::clamp(area.height, minSize, maxHeight);
    area.centerX = std::clamp(area.centerX, area.width / 2, maxWidth - area.width / 2);
    area.centerY = std::clamp(area.centerY, area.height / 2, maxHeight - area.height / 2);
}

// Gives the trackpad area the same shape as the screen area
void FitToScreen(AppState& state, bool keepHeight)
{
    const Area& screenArea = state.settings.screenArea;
    Area& trackpadArea = state.settings.trackpadArea;
    const float screenAspectRatio = screenArea.width / screenArea.height;
    const float trackpadWidth  = TrackpadWidth(state);
    const float trackpadHeight = TrackpadHeight(state);

    float width  = trackpadArea.width * trackpadWidth;
    float height = trackpadArea.height * trackpadHeight;
    if (keepHeight)
        width = height * screenAspectRatio;
    else
        height = width / screenAspectRatio;

    // Shrink both if it no longer fits on the trackpad
    const float shrink = std::min({ 1.0f, trackpadWidth / width, trackpadHeight / height });
    trackpadArea.width  = width * shrink / trackpadWidth;
    trackpadArea.height = height * shrink / trackpadHeight;
}

void FixInvalidValues(AppState& state, bool keepHeight)
{
    KeepAreaInBounds(state.settings.screenArea, state.desktopWidth, state.desktopHeight, minScreenAreaSize);
    if (state.lockAspectRatio)
        FitToScreen(state, keepHeight);
    KeepAreaInBounds(state.settings.trackpadArea, 1.0f, 1.0f, minTrackpadAreaFraction);

    float& rotation = state.settings.rotation;
    rotation = std::fmod(rotation, 360.0f);
    if (rotation < 0.0f)
        rotation += 360.0f;
}

void ResetToDefaults(AppState& state)
{
    state.settings.screenArea   = FullDesktop(state);
    state.settings.trackpadArea = { 0.5f, 0.5f, 1.0f, 1.0f };
    state.settings.rotation     = 0.0f;
    state.lockAspectRatio       = false;
}

void ApplySettings(AppState& state)
{
    state.backend->ApplySettings(state.settings);
    state.appliedSettings = state.settings;
    state.statusMessage   = "Applied";
}

enum class InputResult { Unchanged, Typing, Finished };

InputResult NumberInput(const char* label, float* value, const char* unit, const char* format)
{
    ImGui::PushID(label);

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine();

    const float unitWidth = ImGui::CalcTextSize(unit).x + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SetNextItemWidth(std::max(40.0f, ImGui::GetContentRegionAvail().x - unitWidth));
    const bool changed  = ImGui::InputFloat("##value", value, 0.0f, 0.0f, format);
    const bool finished = ImGui::IsItemDeactivatedAfterEdit();

    ImGui::SameLine();
    ImGui::TextDisabled("%s", unit);

    ImGui::PopID();

    if (finished)
        return InputResult::Finished;
    return changed ? InputResult::Typing : InputResult::Unchanged;
}

void BeginSection(const char* title)
{
    ImGui::TextUnformatted(title);
    ImGui::BeginChild(title, ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
}

void EndSection()
{
    ImGui::EndChild();
    ImGui::Spacing();
}

void DrawMenuBar(AppState& state)
{
    if (!ImGui::BeginMenuBar())
        return;

    if (ImGui::BeginMenu("File"))
    {
        ImGui::MenuItem("Save", nullptr, false, false); // not implemented yet, waiting to see how we save settings across the whole of the app.
        if (ImGui::MenuItem("Reset to defaults"))
            ResetToDefaults(state);
        ImGui::Separator();
        if (ImGui::MenuItem("Exit"))
            state.wantsToQuit = true;
        ImGui::EndMenu();
    }

    ImGui::EndMenuBar();
}

// Dropdown that snaps the screen area to the whole desktop or one monitor
bool DrawMonitorDropdown(AppState& state)
{
    Area& screenArea = state.settings.screenArea;
    const Area fullDesktop = FullDesktop(state);
    bool selected = false;

    std::string currentChoice = "Custom";
    if (screenArea == fullDesktop)
        currentChoice = "All monitors";
    for (size_t i = 0; i < state.monitors.size(); ++i)
        if (screenArea == state.monitors[i].area)
            currentChoice = MonitorLabel(state.monitors[i], static_cast<int>(i));

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Fit to");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(280.0f);
    if (ImGui::BeginCombo("##monitor", currentChoice.c_str()))
    {
        char label[96];
        std::snprintf(label, sizeof(label), "All monitors (%.0f x %.0f)", fullDesktop.width, fullDesktop.height);
        if (ImGui::Selectable(label, screenArea == fullDesktop))
        {
            screenArea = fullDesktop;
            selected = true;
        }
        for (size_t i = 0; i < state.monitors.size(); ++i)
        {
            const Monitor& monitor = state.monitors[i];
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable(MonitorLabel(monitor, static_cast<int>(i)).c_str(), screenArea == monitor.area))
            {
                screenArea = monitor.area;
                selected = true;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    return selected;
}

bool DrawScreenSection(AppState& state)
{
    Area& area = state.settings.screenArea;
    bool editFinished = false;

    BeginSection("Screen Area");

    editFinished |= DrawMonitorDropdown(state);
    ImGui::SameLine();
    if (ImGui::Button("Center##screen"))
    {
        area.centerX = state.desktopWidth / 2;
        area.centerY = state.desktopHeight / 2;
        editFinished = true;
    }

    if (ImGui::BeginTable("screenInputs", 4, ImGuiTableFlags_SizingStretchSame))
    {
        ImGui::TableNextColumn();
        editFinished |= NumberInput("Width", &area.width, "px", "%.0f") == InputResult::Finished;
        ImGui::TableNextColumn();
        editFinished |= NumberInput("Height", &area.height, "px", "%.0f") == InputResult::Finished;
        ImGui::TableNextColumn();
        editFinished |= NumberInput("X", &area.centerX, "px", "%.0f") == InputResult::Finished;
        ImGui::TableNextColumn();
        editFinished |= NumberInput("Y", &area.centerY, "px", "%.0f") == InputResult::Finished;
        ImGui::EndTable();
    }

    ImGui::TextDisabled("Aspect ratio %.4f    Desktop %.0f x %.0f px",
                        area.width / area.height, state.desktopWidth, state.desktopHeight);

    EndSection();
    return editFinished;
}

bool DrawTrackpadSection(AppState& state, bool& heightWasEdited)
{
    Area& area = state.settings.trackpadArea;
    const float trackpadWidth  = TrackpadWidth(state);
    const float trackpadHeight = TrackpadHeight(state);
    const char* unit = TrackpadUnit(state);
    bool editFinished = false;

    BeginSection("Trackpad Area");

    if (!state.trackpad.found)
        ImGui::TextColored(warningColor, "No trackpad detected");
    else if (state.trackpad.widthMm > 0.0f)
        ImGui::TextDisabled("Trackpad: %.0f x %.0f mm", state.trackpad.widthMm, state.trackpad.heightMm);
    else
        ImGui::TextDisabled("Trackpad size unknown, values are in %% of the trackpad");

    if (ImGui::Button("Full area"))
    {
        area = { 0.5f, 0.5f, 1.0f, 1.0f };
        editFinished = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Center##trackpad"))
    {
        area.centerX = 0.5f;
        area.centerY = 0.5f;
        editFinished = true;
    }
    ImGui::SameLine();
    editFinished |= ImGui::Checkbox("Lock aspect ratio to screen area", &state.lockAspectRatio);

    // Area is stored as fractions
    auto trackpadInput = [&](const char* label, float& fraction, float fullSize) {
        float value = fraction * fullSize;
        const InputResult result = NumberInput(label, &value, unit, "%.1f");
        if (result != InputResult::Unchanged)
            fraction = value / fullSize;
        return result == InputResult::Finished;
    };

    if (ImGui::BeginTable("trackpadInputs", 5, ImGuiTableFlags_SizingStretchSame))
    {
        ImGui::TableNextColumn();
        editFinished |= trackpadInput("Width", area.width, trackpadWidth);
        ImGui::TableNextColumn();
        if (trackpadInput("Height", area.height, trackpadHeight))
        {
            editFinished = true;
            heightWasEdited = true;
        }
        ImGui::TableNextColumn();
        editFinished |= trackpadInput("X", area.centerX, trackpadWidth);
        ImGui::TableNextColumn();
        editFinished |= trackpadInput("Y", area.centerY, trackpadHeight);
        ImGui::TableNextColumn();
        editFinished |= NumberInput("Rotation", &state.settings.rotation, "\xC2\xB0", "%.1f") == InputResult::Finished;
        ImGui::EndTable();
    }

    ImGui::TextDisabled("Aspect ratio %.4f", (area.width * trackpadWidth) / (area.height * trackpadHeight));

    EndSection();
    return editFinished;
}

void DrawFooter(AppState& state)
{
    ImGui::Separator();

    ImGui::Checkbox("Enable absolute tracking", &state.settings.enabled);

    const bool hasUnappliedChanges = !(state.settings == state.appliedSettings);
    ImGui::SameLine();
    if (hasUnappliedChanges)
        ImGui::TextColored(warningColor, "Unapplied changes");
    else
        ImGui::TextDisabled("%s", state.statusMessage.c_str());

    const float buttonsWidth = buttonWidth * 2 + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - buttonsWidth));

    ImGui::BeginDisabled();
    ImGui::Button("Save", ImVec2(buttonWidth, 0));
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Saving to a file is not implemented yet");

    ImGui::SameLine();
    ImGui::BeginDisabled(!hasUnappliedChanges);
    if (ImGui::Button("Apply", ImVec2(buttonWidth, 0)))
        ApplySettings(state);
    ImGui::EndDisabled();
}

} // namespace

void InitState(AppState& state, TrackingBackend* backend, std::vector<Monitor> monitors)
{
    state.backend  = backend;
    state.trackpad = backend->GetTrackpadInfo();

    if (monitors.empty())
        monitors.push_back({ "Fallback", { 960.0f, 540.0f, 1920.0f, 1080.0f } });

    float left   = monitors[0].area.centerX - monitors[0].area.width / 2;
    float top    = monitors[0].area.centerY - monitors[0].area.height / 2;
    float right  = left;
    float bottom = top;
    for (const Monitor& monitor : monitors)
    {
        left   = std::min(left, monitor.area.centerX - monitor.area.width / 2);
        top    = std::min(top, monitor.area.centerY - monitor.area.height / 2);
        right  = std::max(right, monitor.area.centerX + monitor.area.width / 2);
        bottom = std::max(bottom, monitor.area.centerY + monitor.area.height / 2);
    }
    for (Monitor& monitor : monitors)
    {
        monitor.area.centerX -= left;
        monitor.area.centerY -= top;
    }
    state.monitors      = std::move(monitors);
    state.desktopWidth  = right - left;
    state.desktopHeight = bottom - top;

    ResetToDefaults(state);
    state.backend->ApplySettings(state.settings);
    state.appliedSettings = state.settings;
}

void ApplyStyle()
{
    ImGui::StyleColorsDark();
}

void DrawUI(AppState& state)
{
    // currently gui filling whole window, can be made into a pane for rest of app later.
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::Begin("Main", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_MenuBar |
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);

    DrawMenuBar(state);

    const float footerHeight = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y + 1.0f;
    ImGui::BeginChild("Content", ImVec2(0, -footerHeight));

    bool heightWasEdited = false;
    bool editFinished = DrawScreenSection(state);
    editFinished |= DrawTrackpadSection(state, heightWasEdited);

    ImGui::EndChild();

    if (editFinished)
        FixInvalidValues(state, heightWasEdited);

    DrawFooter(state);

    ImGui::End();
}
