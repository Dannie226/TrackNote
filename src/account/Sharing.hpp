#pragma once

#include "server/Server.hpp"

#include <cstdint>
#include <string>
#include <vector>

// The levels in the note permissions table
enum class Role : uint8_t { Viewer, Editor, Owner };

const char* RoleName(Role role);

struct Share {
    std::string email;
    Role role = Role::Viewer;
};

/*
 * Gives email the role on a note, or changes the role if they already
 * have one. Emails are compared ignoring case. Returns why it can't,
 * or empty if it worked. Whether the email has an account is up to
 * the server
 */
std::string AddShare(std::vector<Share>& shares, const std::string& email,
                     Role role, const std::string& ownerEmail);

/*
 * Tell the server who a note is shared with. noteName is the note's file
 * name, the one it's uploaded under. Each returns why it failed, or empty
 * if the server took it. The server doesn't say when an email has no
 * account, so that fails like any other refusal
 */
std::string SendShare(const ServerClient& server, const std::string& noteName,
                      const Share& share);
std::string SendRoleChange(const ServerClient& server,
                           const std::string& noteName, const Share& share);
std::string SendUnshare(const ServerClient& server, const std::string& noteName,
                        const std::string& email);

/*
 * Reads the server's list of who a note is shared with, the owner left
 * out. Returns false if the body isn't that list
 */
bool ParseSharedWith(const std::string& body, std::vector<Share>& out);

/*
 * Asks the server for it. Only the owner can. Returns why it failed, or
 * empty if it worked
 */
std::string FetchSharedWith(const ServerClient& server,
                            const std::string& noteName,
                            std::vector<Share>& out);

/*
 * Whether anyone with the link can view a note, and the id in that link
 */
struct PublicState {
    bool isPublic = false;
    std::string id; // empty unless isPublic
};

/*
 * Asks the server if the owner's note is public. The server answers a
 * note that isn't with an error status, so any status but 200 means not
 * public. Returns why it failed only if the server couldn't be reached
 * or sent an id that can't go in a link
 */
std::string FetchPublicState(const ServerClient& server,
                             const std::string& noteName, PublicState& out);

/*
 * Makes the note public and reads back its new id, or makes it private.
 * The note has to be saved to the cloud first. Returns why it failed, or
 * empty with out set to the note's new state
 */
std::string SendPublish(const ServerClient& server, const std::string& noteName,
                        PublicState& out);
std::string SendUnpublish(const ServerClient& server,
                          const std::string& noteName, PublicState& out);

/*
 * The web viewer's page for a public note, which opens without an account
 */
std::string PublicNoteLink(const std::string& id);
