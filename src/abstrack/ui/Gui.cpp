#include "abstrack/ui/Gui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#define IMGUI_DEFINE_MATH_OPERATORS // lets ImVec2 use + - * /
#include "imgui.h"

#include "abstrack/ui/AreaEditor.hpp"
#include "abstrack/ui/HotkeyEditor.hpp"
#include "ui/Theme.hpp"

using namespace abstrack;

namespace {

constexpr float minScreenAreaSize = 50.0f; // px
constexpr float buttonWidth = 90.0f;
constexpr float screenPreviewHeight = 180.0f;
constexpr float trackpadPreviewHeight = 160.0f;

Fonts fonts; // TrackNote's, loaded by ApplyStyle

// Filled with TrackNote's accent, like its primary buttons
void PushAccentButton() {
    ImGui::PushStyleColor(ImGuiCol_Button, Palette::Accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Palette::AccentHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Palette::AccentHover);
    ImGui::PushStyleColor(ImGuiCol_Border, Palette::Accent);
    ImGui::PushStyleColor(ImGuiCol_Text, Palette::White);
}

void PopAccentButton() { ImGui::PopStyleColor(5); }

// Bindable actions, in the order InitState adds them
enum HotkeyId { hotkeyToggleTracking, hotkeyToggleOutline, hotkeyOpenSettings };

Area FullDesktop(const AppState& state) {
    return {state.desktopWidth / 2, state.desktopHeight / 2, state.desktopWidth,
            state.desktopHeight};
}

std::string MonitorLabel(const Monitor& monitor, int index) {
    char text[160];
    std::snprintf(text, sizeof(text), "%d: %s (%.0f x %.0f)", index + 1,
                  monitor.name.c_str(), monitor.area.width,
                  monitor.area.height);
    return text;
}

void FixInvalidValues(AppState& state, bool keepHeight) {
    const Area& screenArea = state.settings.screenArea;
    KeepAreaInBounds(state.settings.screenArea, state.desktopWidth,
                     state.desktopHeight, minScreenAreaSize);
    FixTrackpadArea(state.settings.trackpadArea, state.settings.rotation,
                    state.lockAspectRatio ? screenArea.width / screenArea.height
                                          : 0.0f,
                    state.trackpad, keepHeight);
}

void ResetToDefaults(AppState& state) {
    state.settings.screenArea = FullDesktop(state);
    state.settings.trackpadArea = {0.5f, 0.5f, 1.0f, 1.0f};
    state.settings.rotation = 0.0f;
    state.lockAspectRatio = false;
}

// The GUI keeps the screen area relative to the desktop's top-left, the backend
// needs OS coordinates
TrackingSettings SettingsForBackend(const AppState& state,
                                    TrackingSettings settings) {
    settings.screenArea.centerX += state.desktopLeft;
    settings.screenArea.centerY += state.desktopTop;
    settings.desktopArea = {state.desktopLeft + state.desktopWidth / 2,
                            state.desktopTop + state.desktopHeight / 2,
                            state.desktopWidth, state.desktopHeight};
    return settings;
}

void ApplySettings(AppState& state) {
    state.backend->ApplySettings(SettingsForBackend(state, state.settings));
    state.appliedSettings = state.settings;
    state.statusMessage = "Applied";
}

// The areas and hotkeys as they'd be written now
SavedTracking CurrentTracking(const AppState& state) {
    SavedTracking current;
    current.screenArea = state.settings.screenArea;
    current.trackpadArea = state.settings.trackpadArea;
    current.rotation = state.settings.rotation;
    current.lockAspectRatio = state.lockAspectRatio;
    current.hotkeys = ChordsByName(state.hotkeys.map);
    return current;
}

// The areas differ from the file's, so Save has something to do
bool HasUnsavedAreas(const AppState& state) {
    const SavedTracking current = CurrentTracking(state);
    return !(current.screenArea == state.saved.screenArea &&
             current.trackpadArea == state.saved.trackpadArea &&
             current.rotation == state.saved.rotation &&
             current.lockAspectRatio == state.saved.lockAspectRatio);
}

bool WriteSaved(AppState& state, const SavedTracking& tracking) {
    if (state.settingsPath.empty() ||
        !WriteTextFile(state.settingsPath, TrackingToJson(tracking)))
        return false;
    state.saved = tracking;
    return true;
}

// Reads the areas and hotkeys from the file, if there is one. The desktop may
// have changed since they were saved, so the screen area is kept on it
void LoadSaved(AppState& state) {
    state.settingsPath = SettingsFilePath("abstrack.json");
    std::string text;
    SavedTracking loaded = CurrentTracking(state);
    if (!state.settingsPath.empty() && ReadTextFile(state.settingsPath, text)) {
        if (TrackingFromJson(text, loaded)) {
            state.settings.screenArea = loaded.screenArea;
            state.settings.trackpadArea = loaded.trackpadArea;
            state.settings.rotation = loaded.rotation;
            state.lockAspectRatio = loaded.lockAspectRatio;
            ApplyChords(loaded.hotkeys, state.hotkeys.map);
            state.statusMessage = "Loaded saved settings";
        } else {
            state.statusMessage =
                "Saved settings couldn't be read, so the defaults are used";
        }
    }
    FixInvalidValues(state, false);
    state.saved = CurrentTracking(state);
}

// Save applies the areas too, so what's saved is what's tracking
void SaveToDisk(AppState& state) {
    ApplySettings(state);
    state.statusMessage =
        WriteSaved(state, CurrentTracking(state))
            ? "Saved"
            : "Couldn't save to " + (state.settingsPath.empty()
                                         ? std::string("a settings folder")
                                         : state.settingsPath);
}

// Hotkeys have no Save button, so a changed one is written straight away, with
// the areas as last saved
void SaveChangedHotkeys(AppState& state) {
    SavedChords hotkeys = ChordsByName(state.hotkeys.map);
    if (hotkeys == state.saved.hotkeys)
        return;
    SavedTracking tracking = state.saved;
    tracking.hotkeys = hotkeys;
    if (!WriteSaved(state, tracking)) {
        // Not tried again until the next change
        state.saved.hotkeys = hotkeys;
        state.statusMessage = "Couldn't save the hotkeys";
    }
}

// Tracking on/off takes effect straight away, without also applying other
// pending edits
void SetTracking(AppState& state, bool enabled) {
    state.settings.enabled = enabled;
    state.appliedSettings.enabled = enabled;
    state.backend->ApplySettings(
        SettingsForBackend(state, state.appliedSettings));
}

void RunHotkey(AppState& state, int id) {
    switch (id) {
    case hotkeyToggleTracking:
        SetTracking(state, !state.settings.enabled);
        break;
    case hotkeyToggleOutline:
        state.showScreenOutline = !state.showScreenOutline;
        break;
    case hotkeyOpenSettings:
        state.showSettings = !state.showSettings;
        break;
    }
}

// Hotkeys work while the app's window is focused, but not while typing in a
// field or picking a new key
void HandleHotkeys(AppState& state) {
    for (size_t i = 0; i < state.hotkeys.map.All().size(); ++i)
        if (HotkeyPressed(state.hotkeys, static_cast<int>(i)))
            RunHotkey(state, static_cast<int>(i));
}

// Button that stays highlighted while on. Shows the action's hotkey on hover.
bool ToggleButton(const char* label, bool on, const AppState& state, int hotkey,
                  float width = 0.0f) {
    if (on)
        PushAccentButton();
    const bool clicked = ImGui::Button(label, ImVec2(width, 0));
    if (on)
        PopAccentButton();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(
            "Hotkey: %s",
            ChordName(state.hotkeys.map.Get(hotkey).chord).c_str());
    return clicked;
}

// A white card with a border and a bold title, like TrackNote's library cards
void BeginSection(const char* title) {
    ImGui::PushFont(fonts.medium);
    ImGui::TextUnformatted(title);
    ImGui::PopFont();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::CardBg);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 12));
    ImGui::BeginChild(title, ImVec2(0, 0),
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY |
                          ImGuiChildFlags_AlwaysUseWindowPadding);
}

void EndSection() {
    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
    ImGui::Spacing();
}

void DrawMenuBar(AppState& state) {
    if (!ImGui::BeginMenuBar())
        return;

    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Save", nullptr, false, HasUnsavedAreas(state)))
            SaveToDisk(state);
        if (ImGui::MenuItem("Reset to defaults"))
            ResetToDefaults(state);
        ImGui::Separator();
        if (ImGui::MenuItem("Exit"))
            state.wantsToQuit = true;
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Settings")) {
        auto shortcut = [&](int hotkey) {
            static std::string text; // MenuItem only reads it during the call
            const int chord = state.hotkeys.map.Get(hotkey).chord;
            text = chord ? ChordName(chord) : "";
            return text.c_str();
        };
        if (ImGui::MenuItem("Absolute tracking", shortcut(hotkeyToggleTracking),
                            state.settings.enabled))
            SetTracking(state, !state.settings.enabled);
        if (ImGui::MenuItem("Show screen outline",
                            shortcut(hotkeyToggleOutline),
                            state.showScreenOutline))
            state.showScreenOutline = !state.showScreenOutline;
        ImGui::Separator();
        if (ImGui::MenuItem("Settings && hotkeys...",
                            shortcut(hotkeyOpenSettings)))
            state.showSettings = true;
        ImGui::EndMenu();
    }

    ImGui::EndMenuBar();
}

// Dropdown that snaps the screen area to the whole desktop or one monitor
bool DrawMonitorDropdown(AppState& state) {
    Area& screenArea = state.settings.screenArea;
    const Area fullDesktop = FullDesktop(state);
    bool selected = false;

    std::string currentChoice = "Custom";
    if (screenArea == fullDesktop)
        currentChoice = "All monitors";
    for (size_t i = 0; i < state.monitors.size(); ++i)
        if (screenArea == state.monitors[i].area)
            currentChoice =
                MonitorLabel(state.monitors[i], static_cast<int>(i));

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Fit to");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(280.0f);
    if (ImGui::BeginCombo("##monitor", currentChoice.c_str())) {
        char label[96];
        std::snprintf(label, sizeof(label), "All monitors (%.0f x %.0f)",
                      fullDesktop.width, fullDesktop.height);
        if (ImGui::Selectable(label, screenArea == fullDesktop)) {
            screenArea = fullDesktop;
            selected = true;
        }
        for (size_t i = 0; i < state.monitors.size(); ++i) {
            const Monitor& monitor = state.monitors[i];
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable(
                    MonitorLabel(monitor, static_cast<int>(i)).c_str(),
                    screenArea == monitor.area)) {
                screenArea = monitor.area;
                selected = true;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    return selected;
}

bool DrawScreenSection(AppState& state) {
    Area& area = state.settings.screenArea;
    bool editFinished = false;

    BeginSection("Screen Area");

    editFinished |= DrawMonitorDropdown(state);
    ImGui::SameLine();
    if (ImGui::Button("Center##screen")) {
        area.centerX = state.desktopWidth / 2;
        area.centerY = state.desktopHeight / 2;
        editFinished = true;
    }
    ImGui::SameLine();
    ImGui::Checkbox("Show outline on screen", &state.showScreenOutline);

    std::vector<Area> monitorOutlines;
    for (const Monitor& monitor : state.monitors)
        monitorOutlines.push_back(monitor.area);
    editFinished |= AreaPreview("##screenPreview", area, state.desktopWidth,
                                state.desktopHeight, screenPreviewHeight, "px",
                                0.0f, 0.0f, monitorOutlines, nullptr);

    if (ImGui::BeginTable("screenInputs", 4,
                          ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextColumn();
        editFinished |= NumberInput("Width", &area.width, "px", "%.0f") ==
                        InputResult::Finished;
        ImGui::TableNextColumn();
        editFinished |= NumberInput("Height", &area.height, "px", "%.0f") ==
                        InputResult::Finished;
        ImGui::TableNextColumn();
        editFinished |= NumberInput("X", &area.centerX, "px", "%.0f") ==
                        InputResult::Finished;
        ImGui::TableNextColumn();
        editFinished |= NumberInput("Y", &area.centerY, "px", "%.0f") ==
                        InputResult::Finished;
        ImGui::EndTable();
    }

    ImGui::TextDisabled("Aspect ratio %.4f    Desktop %.0f x %.0f px",
                        area.width / area.height, state.desktopWidth,
                        state.desktopHeight);

    EndSection();
    return editFinished;
}

bool DrawTrackpadSection(AppState& state, bool& heightWasEdited) {
    BeginSection("Trackpad Area");

    float fingerX = 0.0f, fingerY = 0.0f;
    const bool fingerDown = state.backend->GetFingerPosition(fingerX, fingerY);
    const ImVec2 finger = {fingerX, fingerY};

    const Area& screenArea = state.settings.screenArea;
    const bool editFinished = TrackpadAreaEditor(
        state.settings.trackpadArea, state.settings.rotation,
        state.lockAspectRatio, state.trackpad, state.backend->GetProblem(),
        "Lock aspect ratio to screen area",
        screenArea.width / screenArea.height, fingerDown ? &finger : nullptr,
        trackpadPreviewHeight, heightWasEdited);

    EndSection();
    return editFinished;
}

// Absolute tracking button. It applies immediately, Apply is only for the
// areas.
void DrawToggles(AppState& state) {
    const bool tracking = state.settings.enabled;
    if (ToggleButton(tracking ? "Absolute tracking: On###tracking"
                              : "Absolute tracking: Off###tracking",
                     tracking, state, hotkeyToggleTracking, 180.0f))
        SetTracking(state, !tracking);
}

void DrawFooter(AppState& state) {
    ImGui::Separator();

    DrawToggles(state);

    const bool hasUnappliedChanges = !(state.settings == state.appliedSettings);
    const bool hasUnsavedChanges = HasUnsavedAreas(state);
    ImGui::SameLine();
    if (hasUnappliedChanges)
        ImGui::TextColored(warningColor, "Unapplied changes");
    else if (hasUnsavedChanges)
        ImGui::TextColored(warningColor, "Unsaved changes");
    else
        ImGui::TextDisabled("%s", state.statusMessage.c_str());

    const float buttonsWidth =
        buttonWidth * 2 + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SameLine();
    ImGui::SetCursorPosX(
        ImGui::GetCursorPosX() +
        std::max(0.0f, ImGui::GetContentRegionAvail().x - buttonsWidth));

    ImGui::BeginDisabled(!hasUnsavedChanges);
    if (ImGui::Button("Save", ImVec2(buttonWidth, 0)))
        SaveToDisk(state);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Applies the areas and keeps them for next time");

    ImGui::SameLine();
    ImGui::BeginDisabled(!hasUnappliedChanges);
    PushAccentButton();
    if (ImGui::Button("Apply", ImVec2(buttonWidth, 0)))
        ApplySettings(state);
    PopAccentButton();
    ImGui::EndDisabled();
}

void DrawSettingsWindow(AppState& state) {
    if (!state.showSettings) {
        state.hotkeys.rebinding = -1;
        return;
    }

    constexpr float settingsWidth = 520.0f;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(
        ImVec2(settingsWidth, 0), ImVec2(settingsWidth, viewport->WorkSize.y));
    if (!ImGui::Begin("Settings", &state.showSettings,
                      ImGuiWindowFlags_AlwaysAutoResize |
                          ImGuiWindowFlags_NoCollapse |
                          ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::End();
        return;
    }

    BeginSection("Tracking");
    DrawToggles(state);
    ImGui::TextWrapped("Touching the trackpad moves the cursor. Click to draw, "
                       "or set a draw key in TrackNote's "
                       "Settings, on the Trackpad tab, and use relative mode.");
    EndSection();

    BeginSection("Hotkeys");
    ImGui::TextDisabled("Hotkeys work while this app's window is focused.");
    DrawHotkeyEditor(state.hotkeys);
    EndSection();

    ImGui::End();
}

} // namespace

void InitState(AppState& state, TrackingBackend* backend,
               std::vector<Monitor> monitors) {
    state.backend = backend;
    state.trackpad = backend->GetTrackpadInfo();

    if (monitors.empty())
        monitors.push_back({"Fallback", {960.0f, 540.0f, 1920.0f, 1080.0f}});

    float left = monitors[0].area.centerX - monitors[0].area.width / 2;
    float top = monitors[0].area.centerY - monitors[0].area.height / 2;
    float right = left;
    float bottom = top;
    for (const Monitor& monitor : monitors) {
        left = std::min(left, monitor.area.centerX - monitor.area.width / 2);
        top = std::min(top, monitor.area.centerY - monitor.area.height / 2);
        right = std::max(right, monitor.area.centerX + monitor.area.width / 2);
        bottom =
            std::max(bottom, monitor.area.centerY + monitor.area.height / 2);
    }
    for (Monitor& monitor : monitors) {
        monitor.area.centerX -= left;
        monitor.area.centerY -= top;
    }
    state.monitors = std::move(monitors);
    state.desktopWidth = right - left;
    state.desktopHeight = bottom - top;
    state.desktopLeft = left;
    state.desktopTop = top;

    // Same order as HotkeyId
    state.hotkeys.map.Add("Toggle absolute tracking",
                          ImGuiMod_Ctrl | ImGuiKey_T);
    state.hotkeys.map.Add("Toggle screen outline", ImGuiMod_Ctrl | ImGuiKey_O);
    state.hotkeys.map.Add("Open settings", ImGuiMod_Ctrl | ImGuiKey_Comma);

    // The saved areas and hotkeys over the defaults. Tracking still starts off
    ResetToDefaults(state);
    LoadSaved(state);
    state.backend->ApplySettings(SettingsForBackend(state, state.settings));
    state.appliedSettings = state.settings;
}

void ApplyStyle() {
    // TrackNote's fonts, colors and spacing, on top of the light style like
    // TrackNote's main
    ImGui::StyleColorsLight();
    fonts = LoadTheme();
    ImGui::GetStyle().Colors[ImGuiCol_MenuBarBg] =
        ImGui::ColorConvertU32ToFloat4(Palette::HeaderBg);
}

void DrawUI(AppState& state) {
    // currently gui filling whole window, can be made into a pane for rest of
    // app later.
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::Begin("Main", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_MenuBar |
                     ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);

    HandleHotkeys(state);
    DrawMenuBar(state);

    const float footerHeight = ImGui::GetFrameHeightWithSpacing() +
                               ImGui::GetStyle().ItemSpacing.y + 1.0f;
    ImGui::BeginChild("Content", ImVec2(0, -footerHeight));

    bool heightWasEdited = false;
    bool editFinished = DrawScreenSection(state);
    editFinished |= DrawTrackpadSection(state, heightWasEdited);

    ImGui::EndChild();

    if (editFinished)
        FixInvalidValues(state, heightWasEdited);

    DrawFooter(state);

    ImGui::End();

    DrawSettingsWindow(state);
    SaveChangedHotkeys(state);
}
