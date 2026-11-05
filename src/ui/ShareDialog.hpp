#pragma once

#include "account/Sharing.hpp"

#include <future>
#include <map>
#include <string>
#include <vector>

struct App;
struct NoteSummary;

struct ShareUi {
    // Who each note is shared with, by note id. Kept until exit, since
    // the server can't list them yet
    std::map<std::string, std::vector<Share>> shares;
    // A change the server hasn't answered, and the list to go back to if
    // it's refused
    std::future<std::string> sending;
    std::string sendingNote;
    std::vector<Share> before;
    char email[128] = "";
    Role role = Role::Viewer;
    std::string error;
    bool focusEmail = false;
};

/*
 * The editor's Share button and the dialog it opens. Only the owner
 * can share a note
 */
void DrawShareButton(App& app, const NoteSummary& note);
