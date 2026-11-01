#pragma once

#include "ui/Theme.hpp"

#include <string>

/*
 * Draws Markdown wrapped at width with its top left at pos, at a body
 * font size of size, and returns the height it takes. With a null draw
 * list it only measures
 */
float DrawMarkdown(ImDrawList* draw, const Fonts& fonts, ImVec2 pos,
                   float width, float size, const std::string& text);
