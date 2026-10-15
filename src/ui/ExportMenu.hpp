#pragma once

#include "files/export/ExportController.hpp"

#include <cstddef>
#include <string>
#include <vector>

/*
 * The Export button, a box for the folder to save in, the PDF, SVG and
 * PNG choices, and the result of the last export. Files are named after
 * the title. An empty box saves in defaultFolder, which may be empty
 * for the current one. Takes no app state so any screen with a canvas
 * can use it
 */
void DrawExportMenu(ExportController& exporter, const std::string& title,
                    const std::string& defaultFolder,
                    const std::vector<Stroke>& strokes,
                    const ScreenRect& canvas, char* pathBuffer,
                    size_t pathBufferSize);
