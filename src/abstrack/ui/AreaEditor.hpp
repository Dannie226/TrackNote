#pragma once
// Widgets for editing an Area. Shared by the absolute tracking app (screen and
// trackpad areas) and TrackNote's trackpad area window, where the screen area
// is always the canvas.
#include <vector>

#include "imgui.h"

#include "abstrack/tracking/Tracking.hpp"

namespace abstrack {

constexpr float minTrackpadAreaFraction = 0.05f; // 5% of the trackpad
const ImVec4 warningColor = {0.71f, 0.33f, 0.04f,
                             1.0f}; // dark amber, readable on light backgrounds

// Trackpad size in mm if known, otherwise 100 x 100 so values read as % of the
// trackpad
float TrackpadWidth(const TrackpadInfo& trackpad);
float TrackpadHeight(const TrackpadInfo& trackpad);
const char* TrackpadUnit(const TrackpadInfo& trackpad);

// Keeps an area inside [0, maxWidth] x [0, maxHeight]
void KeepAreaInBounds(Area& area, float maxWidth, float maxHeight,
                      float minSize);

// After an edit: keeps the trackpad area on the pad and the rotation in 0-360.
// lockedAspectRatio > 0 also gives the area that shape (width / height, in real
// size).
void FixTrackpadArea(Area& area, float& rotation, float lockedAspectRatio,
                     const TrackpadInfo& trackpad, bool keepHeight);

enum class InputResult { Unchanged, Typing, Finished };

InputResult NumberInput(const char* label, float* value, const char* unit,
                        const char* format);

// Draws the full bounds, optional outlines (monitors) and the area itself,
// scaled to fit. Drag the area to move it, drag a corner to resize it, click
// empty space to move it there. Returns true when a drag finishes.
bool AreaPreview(const char* id, Area& area, float fullWidth, float fullHeight,
                 float previewHeight, const char* unit, float rotationDegrees,
                 float lockedAspectRatio, const std::vector<Area>& outlines,
                 const ImVec2* fingerPosition);

// Everything for the trackpad area: what was detected, Full area / Center /
// lock aspect ratio, the preview with the finger on it, and size, position and
// rotation boxes. area is in fractions of the trackpad. targetAspectRatio is
// the shape of what the area maps onto, used while lockAspectRatio is on.
// finger is 0 to 1 across the trackpad, nullptr when nothing touches. Returns
// true when an edit finished, heightWasEdited is set when that was the height
// box.
bool TrackpadAreaEditor(Area& area, float& rotation, bool& lockAspectRatio,
                        const TrackpadInfo& trackpad, const char* problem,
                        const char* lockLabel, float targetAspectRatio,
                        const ImVec2* finger, float previewHeight,
                        bool& heightWasEdited);

} // namespace abstrack
