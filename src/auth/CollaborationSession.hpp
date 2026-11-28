#pragma once

#include "account/CollaborationProtocol.hpp"
#include "auth/DuplexStream.hpp"

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

class Session;

// Owns one note's connection. Poll and Submit are called on the UI thread.
class CollaborationSession {
public:
    CollaborationSession(const std::string& serverUrl, Session& session,
                         const std::string& file, const std::string& owner);
    explicit CollaborationSession(std::unique_ptr<CollaborationStream> stream);
    bool Submit(const std::string& payload);
    // Returns true when the ordered set changed. reset is set if the saved
    // replay base must advance; process it before the next poll.
    bool Poll(bool& reset);
    bool HasThrough(uint64_t count) const { return protocol.HasThrough(count); }
    std::vector<std::string> Ordered() const;
    std::vector<std::string> Confirmed() const;
    size_t SavedChunkCount() const { return savedChunks.size(); }
    void DropSavedChunks() { savedChunks.clear(); }
    bool HasPending() const { return protocol.HasPending(); }
    bool Connected() const { return stream->Connected(); }
    bool Finished() const { return stream->Finished(); }
    std::string Error() const;
    void Cancel() { stream->Cancel(); }

private:
    CollaborationProtocol protocol;
    std::unique_ptr<CollaborationStream> stream;
    std::deque<std::string> incoming;
    std::vector<std::string> savedChunks;
    std::string error;
    std::string chunkNamespace;
    uint64_t nextChunkId = 0;
};
