#pragma once

#include "account/CollaborationLog.hpp"

#include <string>
#include <vector>

// State for the newline-delimited join protocol. All calls happen on the
// editor thread; the transport is responsible for sending and receiving.
class CollaborationProtocol {
public:
    enum class Result { Changed, Reset, Invalid };

    static std::string JoinRequest(const std::string& file,
                                   const std::string& owner);
    // Records the edit optimistically and returns its wire message.
    std::string AddLocal(const std::string& data);
    Result Receive(const std::string& line);
    bool HasThrough(uint64_t count) const { return log.HasThrough(count); }
    std::vector<std::string> Ordered() const { return log.Ordered(); }
    const std::vector<std::string>& LastReset() const { return lastReset; }
    std::vector<std::string> Confirmed() const { return log.Confirmed(); }
    bool HasPending() const { return !log.PendingUpdates().empty(); }
    const std::string& Error() const { return error; }

private:
    CollaborationLog log;
    std::vector<std::string> lastReset;
    std::string error;
};
