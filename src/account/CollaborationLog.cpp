#include "account/CollaborationLog.hpp"

#include <algorithm>
#include <limits>
#include <utility>

uint64_t CollaborationLog::AddLocal(std::string data) {
    if (!confirmed.empty() && confirmed.rbegin()->first >= nextPrediction &&
        confirmed.rbegin()->first != std::numeric_limits<uint64_t>::max())
        nextPrediction = confirmed.rbegin()->first + 1;
    uint64_t id = nextPrediction++;
    pending.push_back({id, std::move(data)});
    return id;
}

bool CollaborationLog::AddRemote(uint64_t serial, std::string data) {
    auto it = confirmed.find(serial);
    if (it != confirmed.end())
        return it->second == data;
    confirmed.emplace(serial, std::move(data));
    return true;
}

bool CollaborationLog::Confirm(uint64_t predicted, uint64_t serial) {
    auto it = std::find_if(
        pending.begin(), pending.end(),
        [predicted](const Pending& p) { return p.id == predicted; });
    if (it == pending.end() || confirmed.count(serial))
        return false;
    confirmed.emplace(serial, std::move(it->data));
    pending.erase(it);
    return true;
}

bool CollaborationLog::HasThrough(uint64_t count) const {
    if (count > confirmed.size())
        return false;
    uint64_t expected = 0;
    for (const auto& entry : confirmed) {
        if (expected == count)
            break;
        if (entry.first != expected++)
            return false;
    }
    return expected == count;
}

bool CollaborationLog::Reset(uint64_t count) {
    if (!HasThrough(count) || confirmed.size() != count)
        return false;
    confirmed.clear();
    // Existing pending IDs remain in flight and must stay unique.
    nextPrediction = 0;
    for (const Pending& p : pending) {
        if (p.id == std::numeric_limits<uint64_t>::max())
            return false;
        nextPrediction = std::max(nextPrediction, p.id + 1);
    }
    return true;
}

std::vector<std::string> CollaborationLog::Confirmed() const {
    std::vector<std::string> result;
    uint64_t expected = 0;
    for (const auto& entry : confirmed) {
        if (entry.first != expected++)
            break;
        result.push_back(entry.second);
    }
    return result;
}

std::vector<std::string> CollaborationLog::Ordered() const {
    std::vector<std::string> result;
    result.reserve(confirmed.size() + pending.size());
    for (const auto& entry : confirmed)
        result.push_back(entry.second);
    for (const auto& entry : pending)
        result.push_back(entry.data);
    return result;
}
