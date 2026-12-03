#pragma once

#include "model/Note.hpp"
#include "server/Server.hpp"

#include <string>
#include <vector>

/*
 * The notes shared with the signed-in user, from the server's list of
 * every note they can access. Each is a library note owned by whoever
 * shared it. The user's own notes are left out, since the library has
 * them from disk. Returns false if the body isn't that list
 */
bool ParseSharedNotes(const std::string& body, std::vector<NoteSummary>& out);

/*
 * The names of the user's own notes in the cloud, from the same list.
 * Returns false if the body isn't that list
 */
bool ParseOwnNotes(const std::string& body, std::vector<std::string>& out,
                   NoteCopySources* copySources = nullptr);

/*
 * Asks the server for them, and the user's own notes too when own is
 * given. Returns why it failed, or empty if it worked
 */
std::string FetchSharedNotes(const ServerClient& server,
                             std::vector<NoteSummary>& out,
                             std::vector<std::string>* own = nullptr,
                             NoteCopySources* copySources = nullptr);

/*
 * The note's file name on the owner's account, or empty if it isn't a
 * note from that list
 */
std::string SharedNoteFile(const NoteSummary& note);

/*
 * Downloads a note from that list, as the note file's bytes. Returns why
 * it failed, or empty if it worked
 */
std::string FetchSharedNote(const ServerClient& server, const NoteSummary& note,
                            std::string& bytes);
