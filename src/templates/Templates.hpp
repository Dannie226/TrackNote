#pragma once

#include "editor/Canvas.hpp"
#include "model/Note.hpp"

#include <string>
#include <vector>

/*
 * A note to start new notes from. The user's are note files in the
 * templates folder, named by the file, so a template keeps everything a
 * note does. Its preview is drawn from its pages
 */
struct Template {
    std::string id; // the file's name in the templates folder
    std::string name;
    std::string category;
};

inline constexpr const char* kMyTemplates = "My Templates";

/*
 * "templates" in the user's TrackNote folder, next to plugins and
 * settings. Empty when there's no such folder
 */
std::string TemplatesFolder();

class TemplateStore {
public:
    explicit TemplateStore(std::string folder) : folder(std::move(folder)) {}

    /*
     * The user's templates, A to Z ignoring case
     */
    std::vector<Template> List() const;

    /*
     * Fills a new canvas with the template's pages, and the note with
     * what the template's file stores. False if it can't be read
     */
    bool Load(const Template& t, NoteSummary& note, Canvas& canvas) const;

    /*
     * Saves a note's content as a template. Returns it, or one with an
     * empty id if the name is blank, taken or can't be a file name
     */
    Template Save(const std::string& name, const NoteSummary& note,
                  const UndoTree& tree);

private:
    std::string folder;
};
