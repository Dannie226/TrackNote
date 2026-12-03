#pragma once

#include "server/Server.hpp"

#include <cstdint>
#include <string>

// These operations are only available to the note's owner.
std::string StartCollaboration(const ServerClient& server,
                               const std::string& name);
std::string EndCollaboration(const ServerClient& server,
                             const std::string& name);
std::string PauseCollaboration(const ServerClient& server,
                               const std::string& name, uint64_t& updateCount);
std::string ResumeCollaboration(const ServerClient& server,
                                const std::string& name);

struct CollaborationUpload {
    bool uploaded = false;
    std::string error;
};

// Completes a successful pause. An earlier drain or snapshot error skips the
// upload, but the server is still resumed.
CollaborationUpload UploadAndResumeCollaboration(const ServerClient& server,
                                                 const std::string& file,
                                                 const std::string& bytes,
                                                 std::string error = {});
