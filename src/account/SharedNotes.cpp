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

bool ParseOwnNotes(const std::string& body, std::vector<std::string>& out,
                   NoteCopySources* copySources) {
    std::vector<std::string> files;
    NoteCopySources sources;
    try {
        json reply = json::parse(body);
        for (const json& entry : reply.at("notes")) {
            if (!entry.value("is_owner", false)) {
                continue;
            }
            const auto& file = files.emplace_back(
                entry.at("file_name").get<std::string>());
            auto copy = entry.find("copy_info");
            if (!copySources || copy == entry.end() || !copy->is_object()) {
                continue;
            }
            auto originalFile = copy->find("file_name");
            auto originalOwner = copy->find("owner");
            if (originalFile == copy->end() || !originalFile->is_string() ||
                originalOwner == copy->end() || !originalOwner->is_string()) {
                continue;
            }
            NoteCopyInfo source{originalFile->get<std::string>(),
                                originalOwner->get<std::string>(), {}};
            auto copyTime = copy->find("copy_time");
            if (copyTime != copy->end() && copyTime->is_string()) {
                const auto& timestamp = copyTime->get_ref<const std::string&>();
                if (timestamp.size() >= 20 && timestamp[10] == 'T' &&
                    timestamp != "0001-01-01T00:00:00Z") {
                    source.copyTime = timestamp;
                }
            }
            if (!source.fileName.empty() && !source.owner.empty() &&
                source.owner != entry.value("owner", "")) {
                sources.emplace(file, std::move(source));
            }
        }
    } catch (const json::exception&) {
        return false;
    }
    out = std::move(files);
    if (copySources) {
        *copySources = std::move(sources);
    }
    return true;
}

std::string FetchSharedNotes(const ServerClient& server,
                             std::vector<NoteSummary>& out,
                             std::vector<std::string>* own,
                             NoteCopySources* copySources) {
    ServerResponse response;
    std::string error =
        RequestError(server.get("/notes/list_accessible", response), response);
    if (error.empty() && (!ParseSharedNotes(response.body, out) ||
                          (own && !ParseOwnNotes(response.body, *own, copySources)))) {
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

std::string FetchSharedNote(const ServerClient& server, const NoteSummary& note,
                            std::string& bytes) {
    std::string file = SharedNoteFile(note);
    if (file.empty()) {
        return "That note isn't on the server";
    }
    ServerResponse response;
    std::string error = RequestError(
        server.get("/notes/get_shared/" + EscapePathPart(note.owner.id) + "/" +
                       EscapePathPart(file),
                   response),
        response);
    if (error.empty()) {
        bytes = std::move(response.body);
    }
    return error;
}
