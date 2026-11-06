#pragma once

#include "./App.hpp"


class Canvas;

#include "imgui.h"

// Red, so cue mode can't be mistaken for real ink
inline const Color kCueColor = Color(220, 38, 38);

/*
 * The tool's own cursor: a dot the size and shape of the ink, or the
 * selected shape, drawn at `at`. Red in cue mode
 */
void DrawToolCursor(const EditorUi& ui, ImVec2 at, ImVec2 min, ImVec2 max);

/*
 * The drawing mode, the trackpad area button, and the Cue checkbox at the
 * right end of the toolbar.
 * Space and C also switch them, unless a text field is taking the keys.
 * Ending cue mode clears its strokes
 */
void DrawCueToggle(EditorUi& ui, Canvas& note);
