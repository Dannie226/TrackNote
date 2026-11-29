#pragma once

#include "editor/Canvas.hpp"
#include "model/Note.hpp"

#include <string>
#include <vector>

/*
 * A note to start new notes from. The user's are note files in the
 * templates folder, named by the file, so a template keeps everything a
 * note does. Built-in ones are drawn in code and can't be changed. Its
 * preview is drawn from its pages
 */
struct Template {
    std::string id; // the file's name, or a built-in's name
    std::string name;
    std::string category;
    bool builtIn = false;
    // Ruled lines in the notes area, for the built-ins that have one, like
    // Cornell notes. 0 for the rest
    int lines = 0;
};

inline constexpr const char* kMyTemplates = "My Templates";
inline constexpr int kMinLines = 4;
inline constexpr int kMaxLines = 40;

/*
 * "templates" in the user's TrackNote folder, next to plugins and
 * settings. Empty when there's no such folder
 */
std::string TemplatesFolder();

class TemplateStore {
public:
    explicit TemplateStore(std::string folder) : folder(std::move(folder)) {}

    /*
     * The built-in templates, then the user's A to Z ignoring case
     */
    std::vector<Template> List() const;

    /*
     * Fills a new canvas with the template's pages, and the note with
     * what the template's file stores. False if it can't be read
     */
    bool Load(const Template& t, NoteSummary& note, Canvas& canvas) const;

    /*
     * Saves a note's content as a template. Returns it, or one with an
     * empty id if the name is blank, taken (built-in names too) or can't
     * be a file name
     */
    Template Save(const std::string& name, const NoteSummary& note,
                  const UndoTree& tree);

    /*
     * Only the user's own templates. Notes made from one keep their own
     * copy of it. Rename takes the same names Save does
     */
    bool Rename(Template& t, const std::string& name);
    bool Delete(const Template& t);

private:
    std::string folder;
};
