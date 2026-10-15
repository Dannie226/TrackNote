#include "abstrack/ui/Gui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#define IMGUI_DEFINE_MATH_OPERATORS // lets ImVec2 use + - * /
#include "imgui.h"

#include "abstrack/ui/AreaEditor.hpp"

using namespace abstrack;

namespace {

constexpr float minScreenAreaSize       = 50.0f;  // px
constexpr float buttonWidth             = 90.0f;
constexpr float screenPreviewHeight     = 180.0f;
constexpr float trackpadPreviewHeight   = 160.0f;
const ImVec4    toggleOnColor           = { 0.20f, 0.52f, 0.30f, 1.0f };
const ImVec4    toggleOnHoveredColor    = { 0.25f, 0.62f, 0.36f, 1.0f };

// Bindable actions, in the order InitState adds them
enum HotkeyId { hotkeyToggleTracking, hotkeyTogglePressToDraw, hotkeyToggleOutline, hotkeyOpenSettings };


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

void FixInvalidValues(AppState& state, bool keepHeight)
{
    const Area& screenArea = state.settings.screenArea;
    KeepAreaInBounds(state.settings.screenArea, state.desktopWidth, state.desktopHeight, minScreenAreaSize);
    FixTrackpadArea(state.settings.trackpadArea, state.settings.rotation,
                    state.lockAspectRatio ? screenArea.width / screenArea.height : 0.0f, state.trackpad, keepHeight);
}

void ResetToDefaults(AppState& state)
{
    state.settings.screenArea   = FullDesktop(state);
    state.settings.trackpadArea = { 0.5f, 0.5f, 1.0f, 1.0f };
    state.settings.rotation     = 0.0f;
    state.lockAspectRatio       = false;
}

// The GUI keeps the screen area relative to the desktop's top-left, the backend needs OS coordinates
TrackingSettings SettingsForBackend(const AppState& state, TrackingSettings settings)
{
    settings.screenArea.centerX += state.desktopLeft;
    settings.screenArea.centerY += state.desktopTop;
    settings.desktopArea = { state.desktopLeft + state.desktopWidth / 2, state.desktopTop + state.desktopHeight / 2,
                             state.desktopWidth, state.desktopHeight };
    return settings;
}

void ApplySettings(AppState& state)
{
    state.backend->ApplySettings(SettingsForBackend(state, state.settings));
    state.appliedSettings = state.settings;
    state.statusMessage   = "Applied";
}

// Tracking on/off and press-to-draw take effect straight away, without also applying other pending edits
void ApplyToggles(AppState& state)
{
    state.appliedSettings.enabled      = state.settings.enabled;
    state.appliedSettings.requirePress = state.settings.requirePress;
    state.backend->ApplySettings(SettingsForBackend(state, state.appliedSettings));
}

void SetTracking(AppState& state, bool enabled)
{
    state.settings.enabled = enabled;
    ApplyToggles(state);
}

void SetRequirePress(AppState& state, bool requirePress)
{
    state.settings.requirePress = requirePress;
    ApplyToggles(state);
}

void RunHotkey(AppState& state, int id)
{
    switch (id)
    {
    case hotkeyToggleTracking:    SetTracking(state, !state.settings.enabled); break;
    case hotkeyTogglePressToDraw: SetRequirePress(state, !state.settings.requirePress); break;
    case hotkeyToggleOutline:     state.showScreenOutline = !state.showScreenOutline; break;
    case hotkeyOpenSettings:      state.showSettings = !state.showSettings; break;
    }
}

// Hotkeys work while the app's window is focused, but not while typing in a field or picking a new key
void HandleHotkeys(AppState& state)
{
    if (state.rebindingHotkey >= 0 || ImGui::GetIO().WantTextInput)
        return;
    const std::vector<Hotkey>& hotkeys = state.hotkeys.All();
    for (size_t i = 0; i < hotkeys.size(); ++i)
        if (hotkeys[i].chord != 0 && ImGui::IsKeyChordPressed(hotkeys[i].chord))
            RunHotkey(state, static_cast<int>(i));
}

// e.g. "Ctrl+Shift+T". ImGui already swaps Cmd and Ctrl on macOS, only the names differ.
std::string ChordName(int chord)
{
    if (chord == 0)
        return "Unbound";
    const bool mac = ImGui::GetIO().ConfigMacOSXBehaviors;
    std::string name;
    if (chord & ImGuiMod_Ctrl)
        name += mac ? "Cmd+" : "Ctrl+";
    if (chord & ImGuiMod_Shift)
        name += "Shift+";
    if (chord & ImGuiMod_Alt)
        name += mac ? "Option+" : "Alt+";
    if (chord & ImGuiMod_Super)
        name += mac ? "Ctrl+" : "Super+";
    name += ImGui::GetKeyName(static_cast<ImGuiKey>(chord & ~ImGuiMod_Mask_));
    return name;
}

// The key pressed this frame plus the held modifiers, or 0. Modifiers alone don't count.
int PressedChord()
{
    for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_GamepadStart; ++key)
    {
        if (key == ImGuiKey_Escape || (key >= ImGuiKey_LeftCtrl && key <= ImGuiKey_RightSuper))
            continue;
        if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(key), false))
            return key | ImGui::GetIO().KeyMods;
    }
    return 0;
}

// Button that stays highlighted while on. Shows the action's hotkey on hover.
bool ToggleButton(const char* label, bool on, const AppState& state, int hotkey, float width = 0.0f)
{
    if (on)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, toggleOnColor);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, toggleOnHoveredColor);
    }
    const bool clicked = ImGui::Button(label, ImVec2(width, 0));
    if (on)
        ImGui::PopStyleColor(2);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Hotkey: %s", ChordName(state.hotkeys.Get(hotkey).chord).c_str());
    return clicked;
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

    if (ImGui::BeginMenu("Settings"))
    {
        auto shortcut = [&](int hotkey) {
            static std::string text; // MenuItem only reads it during the call
            text = state.hotkeys.Get(hotkey).chord ? ChordName(state.hotkeys.Get(hotkey).chord) : "";
            return text.c_str();
        };
        if (ImGui::MenuItem("Absolute tracking", shortcut(hotkeyToggleTracking), state.settings.enabled))
            SetTracking(state, !state.settings.enabled);
        if (ImGui::MenuItem("Press trackpad to draw", shortcut(hotkeyTogglePressToDraw), state.settings.requirePress))
            SetRequirePress(state, !state.settings.requirePress);
        if (ImGui::MenuItem("Show screen outline", shortcut(hotkeyToggleOutline), state.showScreenOutline))
            state.showScreenOutline = !state.showScreenOutline;
        ImGui::Separator();
        if (ImGui::MenuItem("Settings && hotkeys...", shortcut(hotkeyOpenSettings)))
            state.showSettings = true;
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
    ImGui::SameLine();
    ImGui::Checkbox("Show outline on screen", &state.showScreenOutline);

    std::vector<Area> monitorOutlines;
    for (const Monitor& monitor : state.monitors)
        monitorOutlines.push_back(monitor.area);
    editFinished |= AreaPreview("##screenPreview", area, state.desktopWidth, state.desktopHeight,
                                screenPreviewHeight, "px", 0.0f, 0.0f, monitorOutlines, nullptr);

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
    BeginSection("Trackpad Area");

    float fingerX = 0.0f, fingerY = 0.0f;
    const bool fingerDown = state.backend->GetFingerPosition(fingerX, fingerY);
    const ImVec2 finger = { fingerX, fingerY };

    const Area& screenArea = state.settings.screenArea;
    const bool editFinished = TrackpadAreaEditor(
        state.settings.trackpadArea, state.settings.rotation, state.lockAspectRatio, state.trackpad,
        state.backend->GetProblem(), "Lock aspect ratio to screen area", screenArea.width / screenArea.height,
        fingerDown ? &finger : nullptr, trackpadPreviewHeight, heightWasEdited);

    EndSection();
    return editFinished;
}

// Absolute tracking and press-to-draw buttons. They apply immediately, Apply is only for the areas.
void DrawToggles(AppState& state)
{
    const bool tracking = state.settings.enabled;
    if (ToggleButton(tracking ? "Absolute tracking: On###tracking" : "Absolute tracking: Off###tracking", tracking,
                     state, hotkeyToggleTracking, 180.0f))
        SetTracking(state, !tracking);
    ImGui::SameLine();
    const bool pressToDraw = state.settings.requirePress;
    if (ToggleButton(pressToDraw ? "Press to draw: On###press" : "Press to draw: Off###press", pressToDraw,
                     state, hotkeyTogglePressToDraw, 150.0f))
        SetRequirePress(state, !pressToDraw);
}

void DrawFooter(AppState& state)
{
    ImGui::Separator();

    DrawToggles(state);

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

// Waits for a key combination for state.rebindingHotkey. Opened by DrawHotkeyTable.
void DrawRebindPopup(AppState& state)
{
    if (!ImGui::BeginPopupModal("Set hotkey", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return;

    const int id = state.rebindingHotkey;
    bool done = id < 0;
    if (!done)
    {
        const Hotkey& hotkey = state.hotkeys.Get(id);
        ImGui::Text("Press the new key for \"%s\"", hotkey.name.c_str());
        ImGui::TextDisabled("Hold Ctrl, Shift or Alt for a combination. Esc cancels.");

        // Skip the frame it opened, the key that opened it (Enter/Space) would be taken as the new hotkey
        const int chord = ImGui::IsWindowAppearing() ? 0 : PressedChord();
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        {
            done = true;
        }
        else if (chord != 0)
        {
            const std::string name = hotkey.name; // Bind may move things around, copy first
            const int unbound = state.hotkeys.Bind(id, chord);
            if (unbound >= 0)
                state.hotkeyNotice = "\"" + name + "\" now uses " + ChordName(chord) + ". It was taken from \"" +
                                     state.hotkeys.Get(unbound).name + "\", which is now unbound.";
            else
                state.hotkeyNotice = "\"" + name + "\" now uses " + ChordName(chord) + ".";
            done = true;
        }

        // Kept out of keyboard navigation so Enter/Space can be bound
        ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
        if (ImGui::Button("Cancel", ImVec2(buttonWidth, 0)))
            done = true;
        ImGui::PopItemFlag();
    }

    if (done)
    {
        state.rebindingHotkey = -1;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void DrawHotkeyTable(AppState& state)
{
    bool openRebind = false;
    if (ImGui::BeginTable("hotkeys", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("Hotkey", ImGuiTableColumnFlags_WidthStretch, 1.5f);
        ImGui::TableSetupColumn("##buttons", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableHeadersRow();

        const std::vector<Hotkey>& hotkeys = state.hotkeys.All();
        for (size_t i = 0; i < hotkeys.size(); ++i)
        {
            const int id = static_cast<int>(i);
            ImGui::PushID(id);
            ImGui::TableNextRow();

            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(hotkeys[i].name.c_str());

            ImGui::TableNextColumn();
            if (hotkeys[i].chord != 0)
                ImGui::TextUnformatted(ChordName(hotkeys[i].chord).c_str());
            else
                ImGui::TextDisabled("Unbound");

            ImGui::TableNextColumn();
            if (ImGui::SmallButton("Change"))
            {
                state.rebindingHotkey = id;
                openRebind = true;
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(hotkeys[i].chord == 0);
            if (ImGui::SmallButton("Clear"))
            {
                state.hotkeys.Unbind(id);
                state.hotkeyNotice = "\"" + hotkeys[i].name + "\" is now unbound.";
            }
            ImGui::EndDisabled();

            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    // Outside the table's ID scope so the popup's ID matches
    if (openRebind)
        ImGui::OpenPopup("Set hotkey");
    DrawRebindPopup(state);
}

void DrawSettingsWindow(AppState& state)
{
    if (!state.showSettings)
    {
        state.rebindingHotkey = -1;
        return;
    }

    constexpr float settingsWidth = 520.0f;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(settingsWidth, 0), ImVec2(settingsWidth, viewport->WorkSize.y));
    if (!ImGui::Begin("Settings", &state.showSettings,
                      ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse |
                      ImGuiWindowFlags_NoSavedSettings))
    {
        ImGui::End();
        return;
    }

    BeginSection("Tracking");
    DrawToggles(state);
    ImGui::TextWrapped(state.settings.requirePress ?"Press to draw is on: the trackpad has to be clicked down to draw. "
                                     "Touching only moves the cursor."
                                   : "Press to draw is off: touching the trackpad draws, as if the mouse "
                                     "button were held while your finger is down.");
    EndSection();

    BeginSection("Hotkeys");
    ImGui::TextDisabled("Hotkeys work while this app's window is focused.");
    DrawHotkeyTable(state);
    if (!state.hotkeyNotice.empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, warningColor);
        ImGui::TextWrapped("%s", state.hotkeyNotice.c_str());
        ImGui::PopStyleColor();
    }
    if (ImGui::Button("Reset hotkeys"))
    {
        state.hotkeys.ResetToDefaults();
        state.hotkeyNotice = "Hotkeys reset to their defaults.";
    }
    EndSection();

    ImGui::End();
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
    state.desktopLeft   = left;
    state.desktopTop    = top;

    ResetToDefaults(state);
    state.backend->ApplySettings(SettingsForBackend(state, state.settings));
    state.appliedSettings = state.settings;

    // Same order as HotkeyId
    state.hotkeys.Add("Toggle absolute tracking", ImGuiMod_Ctrl | ImGuiKey_T);
    state.hotkeys.Add("Toggle press to draw", ImGuiMod_Ctrl | ImGuiKey_D);
    state.hotkeys.Add("Toggle screen outline", ImGuiMod_Ctrl | ImGuiKey_O);
    state.hotkeys.Add("Open settings", ImGuiMod_Ctrl | ImGuiKey_Comma);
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

    HandleHotkeys(state);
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

    DrawSettingsWindow(state);
}
