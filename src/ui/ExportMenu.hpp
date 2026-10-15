#pragma once

#include "files/export/ExportController.hpp"

#include <string>
#include <vector>

/*
 * The Export button, its PDF, SVG and PNG choices, and the result of the
 * last export. Files are named after the title and saved in the
 * folder, which may be empty for the current one. Takes no app state
 * so any screen with a canvas can use it
 */
void DrawExportMenu(ExportController& exporter, const std::string& title,
                    const std::string& folder,
                    const std::vector<Stroke>& strokes,
                    const ScreenRect& canvas);
