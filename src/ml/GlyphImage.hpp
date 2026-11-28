#pragma once
#include <utility>
#include <vector>

using Polyline = std::vector<std::pair<float, float>>;

constexpr int kWordW = 160;   // word pictures are 160 dots wide
constexpr int kWordH = 32;    // and 32 dots tall

// 28 by 28 picture of one letter: white ink on black, centered
std::vector<unsigned char> RenderGlyph(const std::vector<Polyline>& strokes);

// 32 by 160 picture of one word: white ink on black, starting at the left
std::vector<unsigned char> RenderWord(const std::vector<Polyline>& strokes);