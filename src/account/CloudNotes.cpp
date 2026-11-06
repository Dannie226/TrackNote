#include "account/CloudNotes.hpp"

#include <nlohmann/json.hpp>

#include <cctype>
#include <vector>

// Header values end at a line break, so a name with one can't be sent
static bool FitsInHeader(const std::string& value) {
    return !value.empty() &&
           value.find_first_of("\r\n") == std::string::npos;
}

// It comes back as base64url text, which goes in a header
std::string FetchUploadToken(const ServerClient& server, std::string& token) {
    ServerResponse response;
    std::string error = RequestError(
        server.post("/upload/upload_token", "", response), response);
    if (!error.empty()) {
        return error;
    }
    for (unsigned char c : response.body) {
        if (!std::isalnum(c) && c != '-' && c != '_') {
            return "The server's upload token couldn't be read";
        }
    }
    if (response.body.empty()) {
        return "The server's upload token couldn't be read";
    }
    token = response.body;
    return "";
}

static std::string Upload(const ServerClient& server, const std::string& path,
                          const std::string& name, const std::string& bytes,
                          std::vector<std::string> headers) {
    if (!server.postWithHeaders) {
        return "Sign in to save notes to the cloud";
    }
    if (!FitsInHeader(name)) {
        return "That note's name can't be sent to the server";
    }
    std::string token;
    std::string error = FetchUploadToken(server, token);
    if (!error.empty()) {
        return error;
    }
    headers.push_back("x-track-note-upload-token: " + token);
    headers.push_back("x-track-note-file-name: " + name);
    ServerResponse response;
    return RequestError(server.postWithHeaders(path, bytes, headers, response),
                        response);
}

std::string UploadNote(const ServerClient& server, const std::string& name,
                       const std::string& bytes) {
    return Upload(server, "/notes/upload", name, bytes, {});
}

std::string FetchOwnNote(const ServerClient& server, const std::string& name,
                         std::string& bytes) {
    if (!server.Ready()) {
        return "Sign in to download notes from the cloud";
    }
    ServerResponse response;
    std::string error = RequestError(
        server.get("/notes/get_note/" + EscapePathPart(name), response),
        response);
    if (error.empty()) {
        bytes = std::move(response.body);
    }
    return error;
}

std::string DeleteCloudNote(const ServerClient& server,
                            const std::string& name) {
    if (!server.Ready()) {
        return "Sign in to delete notes from the cloud";
    }
    ServerResponse response;
    std::string body = nlohmann::json{{"file_name", name}}.dump();
    return RequestError(server.post("/notes/delete", body, response),
                        response);
}

std::string UploadSharedNote(const ServerClient& server,
                             const std::string& ownerEmail,
                             const std::string& name,
                             const std::string& bytes) {
    // The server unescapes the owner, but not the file name
    return Upload(server, "/notes/upload_shared", name, bytes,
                  {"x-track-note-owner-email: " + EscapePathPart(ownerEmail)});
}
