#pragma once

#include "ui/Theme.hpp"

#include <string>

/*
 * Draws Markdown wrapped at width with its top left at pos, at a body
 * font size of size, and returns its size, as wide as its widest line.
 * With a null draw list it only measures
 */
ImVec2 DrawMarkdown(ImDrawList* draw, const Fonts& fonts, ImVec2 pos,
                    float width, float size, const std::string& text);
