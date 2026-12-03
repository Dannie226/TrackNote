#define IMGUI_DEFINE_MATH_OPERATORS // lets ImVec2 use + - * /, before the
                                    // header includes imgui.h
#include "abstrack/ui/AreaEditor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "imgui.h"

namespace abstrack {

namespace {

constexpr float pi = 3.14159265f;

// Gives the trackpad area (fractions of the pad) the shape aspectRatio,
// measured in real size
void FitAreaToAspect(Area& area, float aspectRatio,
                     const TrackpadInfo& trackpad, bool keepHeight) {
    const float trackpadWidth = TrackpadWidth(trackpad);
    const float trackpadHeight = TrackpadHeight(trackpad);

    float width = area.width * trackpadWidth;
    float height = area.height * trackpadHeight;
    if (keepHeight)
        width = height * aspectRatio;
    else
        height = width / aspectRatio;

    // Shrink both if it no longer fits on the trackpad
    const float shrink =
        std::min({1.0f, trackpadWidth / width, trackpadHeight / height});
    area.width = width * shrink / trackpadWidth;
    area.height = height * shrink / trackpadHeight;
}

// What the mouse is dragging. Only one thing can be dragged at a time, so one
// copy is enough.
constexpr int dragNothing =
    -1; // 0-3 = a corner (top-left, top-right, bottom-right, bottom-left)
constexpr int dragMove = 4;

struct DragState {
    int mode = dragNothing;
    ImVec2 grabOffset; // mouse position relative to the centre (move) or the
                       // grabbed corner (resize)
    ImVec2 anchor; // corner opposite the one being dragged (stays fixed while
                   // resizing)
};
DragState drag;

// Corner of an area including its rotation. 0 = top-left, 1 = top-right, 2 =
// bottom-right, 3 = bottom-left
ImVec2 AreaCorner(const Area& area, float cosR, float sinR, int corner) {
    const float x = (corner == 1 || corner == 2 ? 0.5f : -0.5f) * area.width;
    const float y = (corner >= 2 ? 0.5f : -0.5f) * area.height;
    return {area.centerX + x * cosR - y * sinR,
            area.centerY + x * sinR + y * cosR};
}

// Turns a direction into the area's own (rotated) directions
ImVec2 ToAreaDirections(ImVec2 v, float cosR, float sinR) {
    return {v.x * cosR + v.y * sinR, -v.x * sinR + v.y * cosR};
}

} // namespace

float TrackpadWidth(const TrackpadInfo& trackpad) {
    return trackpad.widthMm > 0.0f ? trackpad.widthMm : 100.0f;
}
float TrackpadHeight(const TrackpadInfo& trackpad) {
    return trackpad.heightMm > 0.0f ? trackpad.heightMm : 100.0f;
}
const char* TrackpadUnit(const TrackpadInfo& trackpad) {
    return trackpad.widthMm > 0.0f ? "mm" : "%";
}

void KeepAreaInBounds(Area& area, float maxWidth, float maxHeight,
                      float minSize) {
    area.width = std::clamp(area.width, minSize, maxWidth);
    area.height = std::clamp(area.height, minSize, maxHeight);
    area.centerX =
        std::clamp(area.centerX, area.width / 2, maxWidth - area.width / 2);
    area.centerY =
        std::clamp(area.centerY, area.height / 2, maxHeight - area.height / 2);
}

void FixTrackpadArea(Area& area, float& rotation, float lockedAspectRatio,
                     const TrackpadInfo& trackpad, bool keepHeight) {
    if (lockedAspectRatio > 0.0f)
        FitAreaToAspect(area, lockedAspectRatio, trackpad, keepHeight);
    KeepAreaInBounds(area, 1.0f, 1.0f, minTrackpadAreaFraction);

    rotation = std::fmod(rotation, 360.0f);
    if (rotation < 0.0f)
        rotation += 360.0f;
}

InputResult NumberInput(const char* label, float* value, const char* unit,
                        const char* format) {
    ImGui::PushID(label);

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine();

    const float unitWidth =
        ImGui::CalcTextSize(unit).x + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SetNextItemWidth(
        std::max(40.0f, ImGui::GetContentRegionAvail().x - unitWidth));
    const bool changed =
        ImGui::InputFloat("##value", value, 0.0f, 0.0f, format);
    const bool finished = ImGui::IsItemDeactivatedAfterEdit();

    ImGui::SameLine();
    ImGui::TextDisabled("%s", unit);

    ImGui::PopID();

    if (finished)
        return InputResult::Finished;
    return changed ? InputResult::Typing : InputResult::Unchanged;
}

bool AreaPreview(const char* id, Area& area, float fullWidth, float fullHeight,
                 float previewHeight, const char* unit, float rotationDegrees,
                 float lockedAspectRatio, const std::vector<Area>& outlines,
                 const ImVec2* fingerPosition) {
    constexpr float padding = 10.0f;   // px around the bounds
    constexpr float handleSize = 4.0f; // half size of the corner squares, px

    // The whole preview is one invisible button so ImGui handles
    // hover/click/drag for us
    const float canvasWidth = ImGui::GetContentRegionAvail().x;
    const ImVec2 canvasMin = ImGui::GetCursorScreenPos();
    const ImVec2 canvasSize = {canvasWidth, previewHeight};
    ImGui::InvisibleButton(id, canvasSize);
    const bool hovered = ImGui::IsItemHovered();
    const bool active = ImGui::IsItemActive();

    // Scale the bounds to fit, centred in the preview
    const float scale = std::min((canvasSize.x - 2 * padding) / fullWidth,
                                 (canvasSize.y - 2 * padding) / fullHeight);
    const ImVec2 boundsSize = {fullWidth * scale, fullHeight * scale};
    const ImVec2 origin = canvasMin + (canvasSize - boundsSize) * 0.5f;
    auto toScreen = [&](ImVec2 p) { return origin + p * scale; };
    const ImVec2 mouse = (ImGui::GetIO().MousePos - origin) /
                         scale; // in px or mm, like the area

    const float radians = rotationDegrees * pi / 180.0f;
    const float cosR = std::cos(radians);
    const float sinR = std::sin(radians);
    const ImVec2 center = {area.centerX, area.centerY};

    // What's under the mouse: a corner, the area, or nothing
    auto thingUnderMouse = [&]() {
        const float grabRadius = (handleSize + 3.0f) / scale;
        for (int corner = 0; corner < 4; ++corner) {
            const ImVec2 d = mouse - AreaCorner(area, cosR, sinR, corner);
            if (d.x * d.x + d.y * d.y <= grabRadius * grabRadius)
                return corner;
        }
        const ImVec2 local = ToAreaDirections(mouse - center, cosR, sinR);
        if (std::abs(local.x) <= area.width / 2 &&
            std::abs(local.y) <= area.height / 2)
            return dragMove;
        return dragNothing;
    };

    // Start of a drag
    if (ImGui::IsItemActivated()) {
        drag.mode = thingUnderMouse();
        if (drag.mode == dragNothing) {
            // Clicked empty space: jump the area there and keep dragging it
            area.centerX = mouse.x;
            area.centerY = mouse.y;
            drag.mode = dragMove;
        }
        if (drag.mode == dragMove) {
            drag.grabOffset = mouse - ImVec2(area.centerX, area.centerY);
        } else {
            drag.grabOffset = mouse - AreaCorner(area, cosR, sinR, drag.mode);
            drag.anchor = AreaCorner(area, cosR, sinR, (drag.mode + 2) % 4);
        }
    }

    // During a drag
    if (active && drag.mode == dragMove) {
        const ImVec2 newCenter = mouse - drag.grabOffset;
        area.centerX =
            std::clamp(newCenter.x, area.width / 2,
                       std::max(area.width / 2, fullWidth - area.width / 2));
        area.centerY =
            std::clamp(newCenter.y, area.height / 2,
                       std::max(area.height / 2, fullHeight - area.height / 2));
    } else if (active && drag.mode != dragNothing) {
        // Resize: the opposite corner stays put, the dragged corner follows the
        // mouse
        const int corner = drag.mode;
        const float signX = (corner == 1 || corner == 2) ? 1.0f : -1.0f;
        const float signY = (corner >= 2) ? 1.0f : -1.0f;
        const float minSize = 0.05f * std::min(fullWidth, fullHeight);

        const ImVec2 draggedCorner = mouse - drag.grabOffset;
        const ImVec2 local =
            ToAreaDirections(draggedCorner - drag.anchor, cosR, sinR);
        const float width = std::max(minSize, signX * local.x);
        const float height = lockedAspectRatio > 0.0f
                                 ? width / lockedAspectRatio
                                 : std::max(minSize, signY * local.y);

        const float halfX = signX * width / 2;
        const float halfY = signY * height / 2;
        area.centerX = drag.anchor.x + halfX * cosR - halfY * sinR;
        area.centerY = drag.anchor.y + halfX * sinR + halfY * cosR;
        area.width = width;
        area.height = height;
    }

    // Drawing
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->PushClipRect(canvasMin, canvasMin + canvasSize, true);

    const ImU32 outlineColor = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    const ImU32 boundsColor = ImGui::GetColorU32(ImGuiCol_Text, 0.6f);
    // CheckMark is the theme's accent color
    const ImU32 fillColor = ImGui::GetColorU32(ImGuiCol_CheckMark, 0.15f);
    const ImU32 edgeColor = ImGui::GetColorU32(ImGuiCol_CheckMark);
    const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);

    for (size_t i = 0; i < outlines.size(); ++i) {
        const Area& outline = outlines[i];
        const ImVec2 topLeft = {outline.centerX - outline.width / 2,
                                outline.centerY - outline.height / 2};
        drawList->AddRect(
            toScreen(topLeft),
            toScreen(topLeft + ImVec2(outline.width, outline.height)),
            outlineColor);
        char number[8];
        std::snprintf(number, sizeof(number), "%d", static_cast<int>(i) + 1);
        drawList->AddText(toScreen(topLeft) + ImVec2(4, 2), outlineColor,
                          number);
    }
    if (outlines.empty())
        drawList->AddRect(origin, origin + boundsSize, boundsColor);

    ImVec2 corners[4];
    for (int corner = 0; corner < 4; ++corner)
        corners[corner] = toScreen(AreaCorner(area, cosR, sinR, corner));
    drawList->AddQuadFilled(corners[0], corners[1], corners[2], corners[3],
                            fillColor);
    drawList->AddQuad(corners[0], corners[1], corners[2], corners[3], edgeColor,
                      1.5f);

    // Size and aspect ratio in the middle of the area
    char label[64];
    std::snprintf(label, sizeof(label), "%.0f x %.0f %s\n%.4f", area.width,
                  area.height, unit, area.width / area.height);
    const ImVec2 areaCenterOnScreen =
        toScreen(ImVec2(area.centerX, area.centerY));
    drawList->AddText(areaCenterOnScreen - ImGui::CalcTextSize(label) * 0.5f,
                      textColor, label);

    // Corner handles while the mouse is over the preview
    const int highlighted =
        active ? drag.mode : (hovered ? thingUnderMouse() : dragNothing);
    if (hovered || active)
        for (int corner = 0; corner < 4; ++corner)
            drawList->AddRectFilled(
                corners[corner] - ImVec2(handleSize, handleSize),
                corners[corner] + ImVec2(handleSize, handleSize),
                corner == highlighted ? textColor : edgeColor);

    if (fingerPosition)
        drawList->AddCircleFilled(toScreen(*fingerPosition), 4.0f,
                                  ImGui::GetColorU32(warningColor));

    drawList->PopClipRect();

    // Mouse cursor hints
    if (highlighted == 0 || highlighted == 2)
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
    else if (highlighted == 1 || highlighted == 3)
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNESW);
    else if (highlighted == dragMove)
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);

    // End of a drag
    if (ImGui::IsItemDeactivated() && drag.mode != dragNothing) {
        drag.mode = dragNothing;
        return true;
    }
    return false;
}

bool TrackpadAreaEditor(Area& area, float& rotation, bool& lockAspectRatio,
                        const TrackpadInfo& trackpad, const char* problem,
                        const char* lockLabel, float targetAspectRatio,
                        const ImVec2* finger, float previewHeight,
                        bool& heightWasEdited) {
    const float trackpadWidth = TrackpadWidth(trackpad);
    const float trackpadHeight = TrackpadHeight(trackpad);
    const char* unit = TrackpadUnit(trackpad);
    bool editFinished = false;

    if (!trackpad.found)
        ImGui::TextColored(warningColor, "No trackpad detected");
    else if (trackpad.widthMm > 0.0f)
        ImGui::TextDisabled("Trackpad: %.0f x %.0f mm", trackpad.widthMm,
                            trackpad.heightMm);
    else
        ImGui::TextDisabled(
            "Trackpad size unknown, values are in %% of the trackpad");

    if (problem) {
        ImGui::PushStyleColor(ImGuiCol_Text, warningColor);
        ImGui::TextWrapped("%s", problem);
        ImGui::PopStyleColor();
    }

    if (ImGui::Button("Full area")) {
        area = {0.5f, 0.5f, 1.0f, 1.0f};
        editFinished = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Center##trackpad")) {
        area.centerX = 0.5f;
        area.centerY = 0.5f;
        editFinished = true;
    }
    ImGui::SameLine();
    editFinished |= ImGui::Checkbox(lockLabel, &lockAspectRatio);

    // The preview works in mm (or %), the area is stored as fractions
    const Area areaBefore = {
        area.centerX * trackpadWidth, area.centerY * trackpadHeight,
        area.width * trackpadWidth, area.height * trackpadHeight};
    Area areaInUnits = areaBefore;

    const float lockedAspectRatio = lockAspectRatio ? targetAspectRatio : 0.0f;

    ImVec2 fingerInUnits;
    if (finger)
        fingerInUnits = {finger->x * trackpadWidth, finger->y * trackpadHeight};

    editFinished |=
        AreaPreview("##trackpadPreview", areaInUnits, trackpadWidth,
                    trackpadHeight, previewHeight, unit, rotation,
                    lockedAspectRatio, {}, finger ? &fingerInUnits : nullptr);

    // Only write back when the preview changed something, so rounding doesn't
    // cause "unapplied changes"
    if (!(areaInUnits == areaBefore))
        area = {areaInUnits.centerX / trackpadWidth,
                areaInUnits.centerY / trackpadHeight,
                areaInUnits.width / trackpadWidth,
                areaInUnits.height / trackpadHeight};

    // Area is stored as fractions
    auto trackpadInput = [&](const char* label, float& fraction,
                             float fullSize) {
        float value = fraction * fullSize;
        const InputResult result = NumberInput(label, &value, unit, "%.1f");
        if (result != InputResult::Unchanged)
            fraction = value / fullSize;
        return result == InputResult::Finished;
    };

    if (ImGui::BeginTable("trackpadInputs", 5,
                          ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextColumn();
        editFinished |= trackpadInput("Width", area.width, trackpadWidth);
        ImGui::TableNextColumn();
        if (trackpadInput("Height", area.height, trackpadHeight)) {
            editFinished = true;
            heightWasEdited = true;
        }
        ImGui::TableNextColumn();
        editFinished |= trackpadInput("X", area.centerX, trackpadWidth);
        ImGui::TableNextColumn();
        editFinished |= trackpadInput("Y", area.centerY, trackpadHeight);
        ImGui::TableNextColumn();
        editFinished |= NumberInput("Rotation", &rotation, "\xC2\xB0",
                                    "%.1f") == InputResult::Finished;
        ImGui::EndTable();
    }

    ImGui::TextDisabled("Aspect ratio %.4f",
                        (area.width * trackpadWidth) /
                            (area.height * trackpadHeight));

    return editFinished;
}

} // namespace abstrack
