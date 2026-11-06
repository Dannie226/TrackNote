#pragma once

#include "server/Server.hpp"

#include <string>

/*
 * Saves a note file's bytes to the user's account under name, the note's
 * path in the notes folder like "Courses/Calc 1.trkn". The sharing
 * requests use the same name. A note already there is replaced. Returns
 * why it failed, or empty if it worked
 */
std::string UploadNote(const ServerClient& server, const std::string& name,
                       const std::string& bytes);

/*
 * The same for a note someone shared with the user. Only works for
 * editors, the server refuses viewers
 */
std::string UploadSharedNote(const ServerClient& server,
                             const std::string& ownerEmail,
                             const std::string& name,
                             const std::string& bytes);
