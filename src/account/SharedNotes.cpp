#include "./SharedNotes.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <string>
#include <utility>

using json = nlohmann::json;

bool ParseSharedNotes(const std::string& body, std::vector<NoteSummary>& out) {
    std::vector<NoteSummary> notes;
    try {
        json reply = json::parse(body);
        for (const json& entry : reply.at("notes")) {
            if (entry.value("is_owner", false)) {
                continue;
            }
            std::string file = entry.at("file_name").get<std::string>();
            std::string owner = entry.at("owner").get<std::string>();
            NoteSummary note;
            // Prefixed so it can't match a note on disk
            note.id = "server:" + owner + "/" + file;
            note.title = std::filesystem::path(file).stem().string();
            // Not every account has a display name, so the email is shown
            note.owner = {owner, owner};
            // Anything but Editor is read only, so an unknown level can't
            // make edits the server would refuse
            note.viewOnly = entry.value("permission", "") != "Editor";
            notes.push_back(std::move(note));
        }
    } catch (const json::exception&) {
        return false;
    }
    out = std::move(notes);
    return true;
}

bool ParseOwnNotes(const std::string& body, std::vector<std::string>& out) {
    std::vector<std::string> files;
    try {
        json reply = json::parse(body);
        for (const json& entry : reply.at("notes")) {
            if (entry.value("is_owner", false)) {
                files.push_back(entry.at("file_name").get<std::string>());
            }
        }
    } catch (const json::exception&) {
        return false;
    }
    out = std::move(files);
    return true;
}

std::string FetchSharedNotes(const ServerClient& server,
                             std::vector<NoteSummary>& out,
                             std::vector<std::string>* own) {
    ServerResponse response;
    std::string error =
        RequestError(server.get("/notes/list_accessible", response), response);
    if (error.empty() && (!ParseSharedNotes(response.body, out) ||
                          (own && !ParseOwnNotes(response.body, *own)))) {
        error = "The server's note list couldn't be read";
    }
    return error;
}

std::string SharedNoteFile(const NoteSummary& note) {
    // The id is "server:" then the owner, a /, and the file name
    std::string prefix = "server:" + note.owner.id + "/";
    if (note.id.rfind(prefix, 0) != 0) {
        return "";
    }
    return note.id.substr(prefix.size());
}

std::string FetchSharedNote(const ServerClient& server,
                            const NoteSummary& note, std::string& bytes) {
    std::string file = SharedNoteFile(note);
    if (file.empty()) {
        return "That note isn't on the server";
    }
    ServerResponse response;
    std::string error = RequestError(
        server.get("/notes/get_shared/" + EscapePathPart(note.owner.id) +
                       "/" + EscapePathPart(file),
                   response),
        response);
    if (error.empty()) {
        bytes = std::move(response.body);
    }
    return error;
}
