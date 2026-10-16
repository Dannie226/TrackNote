#pragma once

#include "model/Note.hpp"
#include "undo/Tree.hpp"

#include <string>

/*
 * A note on disk in the TrackNote format. Tags go in the indexing
 * segment, the creation date and owner in the metadata segment, and the
 * strokes and shapes in the undo tree, so the whole history comes back
 * when the note is reopened
 */
bool WriteNoteFile(const std::string& path, const NoteSummary& note,
                   const UndoTree& tree);

/*
 * Fills in the tags, creation date and owner that the file has. The tree
 * is only read when one is given, so the library can skip it. Returns
 * false if the file can't be read as a note
 */
bool ReadNoteFile(const std::string& path, NoteSummary& note,
                  UndoTree* tree = nullptr);
