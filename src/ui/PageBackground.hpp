#pragma once

#include "editor/Canvas.hpp"
#include "model/Note.hpp"

#include "imgui.h"

#include <functional>

const char* BackgroundName(PageBackground background);

/*
 * The page: white, or near black in the dark theme
 */
ImU32 PaperColor();

/*
 * Ink as it shows on the page. On a dark page, black and white ink and
 * the grays close to them trade places, so they stay readable. Colored
 * ink stays as it is, and the note keeps the color it was drawn with
 */
Color ShownInk(Color ink, bool darkPage);

/*
 * Rules, a grid or dots over the part of the note in `world`. `at` turns
 * a note point into a screen one and `scale` is screen pixels per note
 * unit, so the editor, quick view and template previews share it
 */
void DrawPageBackground(ImDrawList* draw, PageBackground background, Rect world,
                        float scale,
                        const std::function<ImVec2(float, float)>& at);
