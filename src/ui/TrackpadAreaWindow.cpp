#include "./TrackpadAreaWindow.hpp"

#include "abstrack/ui/AreaEditor.hpp"

#include "imgui.h"

#include <cfloat>

static float CanvasAspect(const ScreenRect& canvas) {
    return canvas.height > 0 ? canvas.width / canvas.height : 1.0f;
}

void KeepTrackpadAreaShape(EditorUi& ui, const InputManager& input,
                           float canvasWidth, float canvasHeight) {
    if (!ui.trackpadAreaLocked || canvasWidth <= 0 || canvasHeight <= 0) {
        return;
    }
    abstrack::FixTrackpadArea(ui.trackpadArea, ui.trackpadRotation,
                              canvasWidth / canvasHeight, input.trackpad(),
                              false);
}

void DrawTrackpadAreaWindow(EditorUi& ui, const InputManager& input) {
    if (!ui.showTrackpadArea) {
        return;
    }
    // Fixed width so the boxes have room, height fits the contents
    ImGui::SetNextWindowSizeConstraints(ImVec2(640, 0), ImVec2(640, FLT_MAX));
    // Its shortcut was pressed: expand it if collapsed and bring it front
    if (ui.expandTrackpadArea) {
        ImGui::SetNextWindowCollapsed(false);
        ImGui::SetNextWindowFocus();
        ui.expandTrackpadArea = false;
    }
    bool visible = ImGui::Begin("Trackpad area", &ui.showTrackpadArea,
                                ImGuiWindowFlags_AlwaysAutoResize);
    ui.trackpadAreaCollapsed = ImGui::IsWindowCollapsed();
    if (!visible) {
        ImGui::End();
        return;
    }

    ImGui::TextWrapped("In absolute mode this part of the trackpad maps "
                       "onto the whole canvas.");
    if (ui.trackpad) {
        ImGui::TextDisabled(
            "Touching the pad draws. %s switches to relative mode to use "
            "the pad here",
            ShortcutName(ui.shortcuts, kShortcutDrawingMode).c_str());
    }
    ImGui::Separator();

    float x = 0, y = 0;
    bool fingerDown = input.padFinger(x, y);
    ImVec2 finger(x, y);
    float aspect = CanvasAspect(ui.canvasRect);
    TrackpadInfo trackpad = input.trackpad();

    bool heightWasEdited = false;
    if (abstrack::TrackpadAreaEditor(
            ui.trackpadArea, ui.trackpadRotation, ui.trackpadAreaLocked,
            trackpad, nullptr, "Lock aspect ratio to canvas", aspect,
            fingerDown ? &finger : nullptr, 160.0f, heightWasEdited)) {
        abstrack::FixTrackpadArea(ui.trackpadArea, ui.trackpadRotation,
                                  ui.trackpadAreaLocked ? aspect : 0.0f,
                                  trackpad, heightWasEdited);
    }
    ImGui::End();
}
