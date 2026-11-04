#include "./SharedNotes.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>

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
            notes.push_back(std::move(note));
        }
    } catch (const json::exception&) {
        return false;
    }
    out = std::move(notes);
    return true;
}

std::string FetchSharedNotes(const ServerClient& server,
                             std::vector<NoteSummary>& out) {
    ServerResponse response;
    std::string error =
        RequestError(server.get("/notes/list_accessible", response), response);
    if (error.empty() && !ParseSharedNotes(response.body, out)) {
        error = "The server's note list couldn't be read";
    }
    return error;
}
