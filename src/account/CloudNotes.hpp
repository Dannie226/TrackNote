#pragma once

#include "server/Server.hpp"

#include <string>

/*
 * Every upload needs a token from the server first, used once and good
 * for 5 minutes. Returns why it failed, or empty with token set
 */
std::string FetchUploadToken(const ServerClient& server, std::string& token);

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

/*
 * Downloads one of the user's own notes from the cloud, as the note
 * file's bytes. Returns why it failed, or empty if it worked
 */
std::string FetchOwnNote(const ServerClient& server, const std::string& name,
                         std::string& bytes);

/*
 * Deletes one of the user's own notes from the cloud. The server also
 * drops who it's shared with and its public link. Returns why it
 * failed, or empty if it worked
 */
std::string DeleteCloudNote(const ServerClient& server,
                            const std::string& name);
