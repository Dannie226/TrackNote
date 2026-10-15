#pragma once

#include "./App.hpp"

#include "imgui.h"

/*
 * Marks where the tool will write. Call right after the canvas item so
 * hover refers to the canvas. The system cursor is hidden while the cue
 * shows, so the cue is the only pointer on the canvas
 */
void DrawCanvasCue(const EditorUi& ui, ImVec2 min, ImVec2 max);

/*
 * The Trackpad and Cue checkboxes at the right end of the toolbar row.
 * T and Space also toggle them, unless a text field is taking the keys
 */
void DrawCueToggle(EditorUi& ui);
