#pragma once

#include "editor/Canvas.hpp"

#include <string>
#include <vector>

/*
 * Writes the strokes as a one page vector PDF. One canvas pixel is one
 * PDF point, so the page is as large as the canvas was. Returns the
 * whole file as bytes
 */
std::string BuildPdf(const std::vector<Stroke>& strokes, float width,
                     float height);

/*
 * Saves BuildPdf to a file. Returns false if the size isn't positive
 * or the file can't be written
 */
bool ExportPdf(const std::vector<Stroke>& strokes, float width, float height,
               const std::string& path);
