#include "account/Collaboration.hpp"
#include "account/CloudNotes.hpp"

#include <charconv>
#include <nlohmann/json.hpp>

namespace {
std::string Post(const ServerClient& server, const char* path,
                 const std::string& name, ServerResponse& response) {
    if (!server.post)
        return "Sign in to collaborate";
    if (name.empty())
        return "The note has no cloud name";
    const std::string body = nlohmann::json{{"file_name", name}}.dump();
    return RequestError(server.post(path, body, response), response);
}
} // namespace

std::string StartCollaboration(const ServerClient& server,
                               const std::string& name) {
    ServerResponse response;
    return Post(server, "/notes/collab/start", name, response);
}

std::string EndCollaboration(const ServerClient& server,
                             const std::string& name) {
    ServerResponse response;
    return Post(server, "/notes/collab/end", name, response);
}

std::string PauseCollaboration(const ServerClient& server,
                               const std::string& name, uint64_t& updateCount) {
    ServerResponse response;
    std::string error = Post(server, "/notes/collab/pause", name, response);
    if (!error.empty())
        return error;
    uint64_t count = 0;
    const char* begin = response.body.data();
    const char* end = begin + response.body.size();
    auto parsed = std::from_chars(begin, end, count);
    if (begin == end || parsed.ec != std::errc{} || parsed.ptr != end) {
        std::string resumeError = ResumeCollaboration(server, name);
        std::string message =
            "The server's collaboration update count couldn't be read";
        if (!resumeError.empty())
            message += "; couldn't resume updates: " + resumeError;
        return message;
    }
    updateCount = count;
    return {};
}

std::string ResumeCollaboration(const ServerClient& server,
                                const std::string& name) {
    ServerResponse response;
    return Post(server, "/notes/collab/resume", name, response);
}

CollaborationUpload UploadAndResumeCollaboration(const ServerClient& server,
                                                 const std::string& file,
                                                 const std::string& bytes,
                                                 std::string error) {
    CollaborationUpload result;
    if (error.empty()) {
        error = UploadCollaborationNote(server, file, bytes);
        result.uploaded = error.empty();
    }
    auto resumeError = ResumeCollaboration(server, file);
    if (!resumeError.empty()) {
        if (!error.empty())
            error += ". ";
        error += "Couldn't resume collaboration: " + resumeError;
    }
    result.error = std::move(error);
    return result;
}
