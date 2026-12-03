#include "auth/CollaborationSession.hpp"

#include <algorithm>
#include <iterator>
#include <random>

namespace {
std::string ChunkNamespace() {
    std::random_device random;
    return std::to_string(random()) + "-" + std::to_string(random()) + "-" +
           std::to_string(random()) + "-" + std::to_string(random());
}
std::string Hex(const std::string& text, size_t offset, size_t size) {
    static const char digits[] = "0123456789abcdef";
    std::string result;
    result.reserve(size * 2);
    for (size_t i = offset; i < offset + size; ++i) {
        auto c = static_cast<unsigned char>(text[i]);
        result.push_back(digits[c >> 4]);
        result.push_back(digits[c & 15]);
    }
    return result;
}
} // namespace

CollaborationSession::CollaborationSession(const std::string& serverUrl,
                                           Session& session,
                                           const std::string& file,
                                           const std::string& owner)
    : stream(std::make_unique<DuplexStream>(
          serverUrl + "/notes/collab/join", session,
          CollaborationProtocol::JoinRequest(file, owner))),
      chunkNamespace(ChunkNamespace()) {}

CollaborationSession::CollaborationSession(
    std::unique_ptr<CollaborationStream> value)
    : stream(std::move(value)), chunkNamespace(ChunkNamespace()) {}

bool CollaborationSession::Submit(const std::string& payload) {
    if (stream->Finished() || !error.empty())
        return false;
    // Hex chunks are ASCII and stay below the server's per-line scanner limit.
    if (payload.size() > 16 * 1024 * 1024) {
        error = "The collaboration update exceeds 16 MiB";
        return false;
    }
    constexpr size_t chunkSize = 3000;
    const size_t count =
        std::max<size_t>(1, (payload.size() + chunkSize - 1) / chunkSize);
    const std::string id = chunkNamespace + "-" + std::to_string(nextChunkId++);
    for (size_t i = 0; i < count; ++i) {
        size_t start = i * chunkSize;
        size_t size = std::min(chunkSize, payload.size() - start);
        std::string part = "{\"version\":1,\"chunk_id\":\"" + id +
                           "\",\"index\":" + std::to_string(i) +
                           ",\"count\":" + std::to_string(count) +
                           ",\"data\":\"" + Hex(payload, start, size) + "\"}";
        if (!stream->Send(protocol.AddLocal(part))) {
            error = "The collaboration connection is closed";
            return false;
        }
    }
    return true;
}

bool CollaborationSession::Poll(bool& reset) {
    reset = false;
    for (auto& line : stream->TakeLines())
        incoming.push_back(std::move(line));
    if (incoming.empty() || !error.empty())
        return false;
    auto result = protocol.Receive(incoming.front());
    incoming.pop_front();
    if (result == CollaborationProtocol::Result::Invalid) {
        error = protocol.Error();
        stream->Cancel();
        return false;
    }
    reset = result == CollaborationProtocol::Result::Reset;
    if (reset) {
        const auto& saved = protocol.LastReset();
        savedChunks.insert(savedChunks.end(), saved.begin(), saved.end());
    }
    return true;
}

std::string CollaborationSession::Error() const {
    return error.empty() ? stream->Error() : error;
}

std::vector<std::string> CollaborationSession::Ordered() const {
    auto result = savedChunks;
    auto current = protocol.Ordered();
    result.insert(result.end(), std::make_move_iterator(current.begin()),
                  std::make_move_iterator(current.end()));
    return result;
}

std::vector<std::string> CollaborationSession::Confirmed() const {
    auto result = savedChunks;
    auto current = protocol.Confirmed();
    result.insert(result.end(), std::make_move_iterator(current.begin()),
                  std::make_move_iterator(current.end()));
    return result;
}
