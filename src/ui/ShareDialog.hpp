#pragma once

#include "account/Sharing.hpp"

#include <future>
#include <map>
#include <string>
#include <vector>

struct App;
struct NoteSummary;

struct SharesFetch {
    std::vector<Share> shares;
    std::string error;
};

struct PublicFetch {
    PublicState state;
    std::string error;
};

struct ShareUi {
    // Who each note is shared with, by note id. The server's list
    // replaces it each time the dialog opens
    std::map<std::string, std::vector<Share>> shares;
    std::future<SharesFetch> loading;
    std::string loadingNote;
    // A change the server hasn't answered, and the list to go back to if
    // it's refused
    std::future<std::string> sending;
    std::string sendingNote;
    std::vector<Share> before;
    char email[128] = "";
    Role role = Role::Viewer;
    std::string error;
    bool focusEmail = false;

    // Whether each note is public, by note id, asked for each time the
    // dialog opens. A check or a change the server hasn't answered
    std::map<std::string, PublicState> publicState;
    std::future<PublicFetch> publicTask;
    std::string publicNote;
    std::string publicError;
    bool linkCopied = false;
};

/*
 * The editor's Share button and the dialog it opens. Only the owner
 * can share a note
 */
void DrawShareButton(App& app, const NoteSummary& note);
