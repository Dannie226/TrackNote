#pragma once

#include "./App.hpp"

#include "imgui.h"

/*
 * Marks where the tool will write. Call right after the canvas item so
 * hover refers to the canvas. The system cursor is hidden while the cue
 * shows, so the cue is the only pointer on the canvas
 */
void DrawCanvasCue(const EditorUi& ui, ImVec2 min, ImVec2 max);
