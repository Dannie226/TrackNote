#pragma once

#include "editor/Canvas.hpp"

#include <functional>

/*
 * The note's undo tree, one row per change. Branches made by drawing
 * after an undo get their own column and stay visible. Clicking a row
 * jumps the note to that change, calling beforeJump first
 */
void DrawUndoHistory(Canvas& canvas, bool& open,
                     const std::function<void()>& beforeJump);
