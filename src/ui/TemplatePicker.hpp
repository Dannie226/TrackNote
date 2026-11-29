#pragma once

#include "editor/Canvas.hpp"
#include "templates/Templates.hpp"

#include <map>
#include <string>
#include <vector>

struct App;

// The New Note window and the Save as Template dialog. Templates are
// read when the window opens, so one saved from the editor shows the
// next time
struct TemplatesUi {
    std::vector<Template> templates;
    std::map<std::string, Canvas> previews; // by template id
    std::map<std::string, PageBackground> backgrounds;
    std::string error;
    bool reload = false;  // after a rename or delete
    std::string renaming; // the id of the one being renamed
    bool focusName = false;
    std::string deleting; // the id of the one asking to be sure
    char name[128] = "";  // being typed, to save or rename
    // Line counts picked on the tiles, kept while the app is open
    std::map<std::string, int> lines;
    std::string saved;    // the last template saved from the editor
    double savedUntil = 0;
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

/*
 * Asks for a name and saves the note's pages and background as a
 * template. Open and draw it at the same place, like the picker
 */
void OpenSaveTemplate(App& app, const std::string& title);
void DrawSaveTemplate(App& app, const NoteSummary& note,
                      const UndoTree& tree);
