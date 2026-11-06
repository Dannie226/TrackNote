#pragma once

#include "model/Comment.hpp"
#include "model/Note.hpp"
#include "undo/Tree.hpp"

#include <string>

/*
 * A note on disk in the TrackNote format. Tags go in the indexing
 * segment, the creation date and owner in the metadata segment, and the
 * strokes and shapes in the undo tree, so the whole history comes back
 * when the note is reopened. Comments are kept in the metadata segment
 * after the owner, since they aren't part of the drawing's history.
 * Without comments, the note is written with none
 */
bool WriteNoteFile(const std::string& path, const NoteSummary& note,
                   const UndoTree& tree,
                   const std::vector<Comment>& comments = {});

/*
 * Fills in the tags, creation date and owner that the file has. The tree
 * is only read when one is given, so the library can skip it. Returns
 * false if the file can't be read as a note. Comments are read only
 * when a vector is given. Notes saved before comments existed have none,
 * and a damaged comment block is skipped rather than failing the note
 */
bool ReadNoteFile(const std::string& path, NoteSummary& note,
                  UndoTree* tree = nullptr,
                  std::vector<Comment>* comments = nullptr);

/*
 * The same, for a note file's bytes, like one downloaded from the server
 */
bool ReadNoteBytes(const std::string& bytes, NoteSummary& note,
                   UndoTree* tree = nullptr,
                   std::vector<Comment>* comments = nullptr);

/*
 * Writes the note file into bytes instead, like for an upload. Returns
 * false if it couldn't be written
 */
bool WriteNoteBytes(const NoteSummary& note, const UndoTree& tree,
                    const std::vector<Comment>& comments, std::string& bytes);
