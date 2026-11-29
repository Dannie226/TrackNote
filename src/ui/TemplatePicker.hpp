#pragma once

#include "editor/Canvas.hpp"
#include "templates/Templates.hpp"

#include <map>
#include <string>
#include <vector>

struct App;

// The New Note window. Templates are read when it opens, so one saved
// from the editor shows the next time
struct TemplatesUi {
    std::vector<Template> templates;
    std::map<std::string, Canvas> previews; // by template id
    std::map<std::string, PageBackground> backgrounds;
    std::string error;
};

/*
 * Reads the templates and opens the picker. Call where DrawTemplatePicker
 * is called, since ImGui finds the popup by the ids around it
 */
void OpenTemplatePicker(App& app);

/*
 * Templates by category with a preview of each. Clicking one makes a
 * note from it in the folder the library shows and opens it
 */
void DrawTemplatePicker(App& app);
