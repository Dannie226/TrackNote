#pragma once

#include "editor/Canvas.hpp"

/*
 * The note's undo tree, one row per change. Branches made by drawing
 * after an undo get their own column and stay visible. Clicking a row
 * jumps the note to that change
 */
void DrawUndoHistory(Canvas& canvas, bool& open);
