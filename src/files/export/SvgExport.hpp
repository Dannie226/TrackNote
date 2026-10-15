#pragma once

#include "editor/Canvas.hpp"

#include <string>
#include <vector>

/*
 * Writes the strokes as an SVG made of real vector paths. One canvas
 * pixel is one SVG user unit, so the image is as large as the canvas
 * was. Returns the whole file as text
 */
std::string BuildSvg(const std::vector<Stroke>& strokes, float width,
                     float height);

/*
 * Saves BuildSvg to a file. Returns false if the size isn't positive
 * or the file can't be written
 */
bool ExportSvg(const std::vector<Stroke>& strokes, float width, float height,
               const std::string& path);
