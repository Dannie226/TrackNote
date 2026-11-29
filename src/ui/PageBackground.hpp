#pragma once

#include "editor/Canvas.hpp"
#include "model/Note.hpp"

#include "imgui.h"

#include <functional>

const char* BackgroundName(PageBackground background);

/*
 * Rules, a grid or dots over the part of the note in `world`. `at` turns
 * a note point into a screen one and `scale` is screen pixels per note
 * unit, so the editor, quick view and template previews share it
 */
void DrawPageBackground(ImDrawList* draw, PageBackground background,
                        Rect world, float scale,
                        const std::function<ImVec2(float, float)>& at);
