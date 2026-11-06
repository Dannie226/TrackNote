#include "account/CloudNotes.hpp"

#include <cctype>
#include <vector>

// Header values end at a line break, so a name with one can't be sent
static bool FitsInHeader(const std::string& value) {
    return !value.empty() &&
           value.find_first_of("\r\n") == std::string::npos;
}

// Each upload needs a token from the server first, used once and good
// for 5 minutes. It comes back as base64url text
static std::string FetchUploadToken(const ServerClient& server,
                                    std::string& token) {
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

std::string UploadSharedNote(const ServerClient& server,
                             const std::string& ownerEmail,
                             const std::string& name,
                             const std::string& bytes) {
    // The server unescapes the owner, but not the file name
    return Upload(server, "/notes/upload_shared", name, bytes,
                  {"x-track-note-owner-email: " + EscapePathPart(ownerEmail)});
}
