#pragma once

#include "files/import/ImportController.hpp"

#include <string>

/*
 * The Import button, a box for the path of the file, and the result of
 * the last import. Takes no app state so any screen with a canvas can
 * use it. Files can also be dropped on the window. A PDF with several
 * pages gets a note page for each, made through `pages`
 */
void DrawImportMenu(ImportController& importer, const std::string& noteId,
                    const ScreenRect& canvas, const PageTarget& pages,
                    char* pathBuffer, size_t pathBufferSize);
