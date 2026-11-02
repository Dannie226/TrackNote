#pragma once
#include <utility>
#include <vector>

using Polyline = std::vector<std::pair<float, float>>;

// Draws strokes into a 28 by 28 picture: white ink on black, centered
std::vector<unsigned char> RenderGlyph(const std::vector<Polyline>& strokes);