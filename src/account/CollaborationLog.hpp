#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

// Tracks the server's sequence and locally predicted entries for one epoch.
// Payloads are opaque; the caller replays Ordered() when the order changes.
class CollaborationLog {
public:
    struct Pending {
        uint64_t id;
        std::string data;
    };

    // Reserves an optimistic update ID and records the local payload.
    uint64_t AddLocal(std::string data);
    // Incoming updates can be delivered out of serial order.
    bool AddRemote(uint64_t serial, std::string data);
    // Both acknowledge and reserialize carry the original predicted ID.
    bool Confirm(uint64_t predicted, uint64_t serial);
    // Reset's value is the number of updates included in the saved snapshot.
    // The caller must retain the saved state as its new replay base.
    bool Reset(uint64_t count);
    bool HasThrough(uint64_t count) const;
    std::vector<std::string> Ordered() const;
    std::vector<std::string> Confirmed() const;
    const std::vector<Pending>& PendingUpdates() const { return pending; }

private:
    std::map<uint64_t, std::string> confirmed;
    std::vector<Pending> pending;
    uint64_t nextPrediction = 0;
};
