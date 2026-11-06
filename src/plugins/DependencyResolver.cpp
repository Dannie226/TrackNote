#include "plugins/DependencyResolver.hpp"
#include "plugins/Version.hpp"

#include <deque>
#include <set>

namespace {

std::string Quoted(const std::string& text) { return "\"" + text + "\""; }

/*
 * The shortest dependency loop from start back to itself, through the
 * plugins in candidates, as indexes starting and ending with start.
 * Empty when start isn't in a loop
 */
std::vector<size_t> FindLoop(size_t start,
                             const std::vector<std::vector<size_t>>& needs,
                             const std::set<size_t>& candidates) {
    std::map<size_t, size_t> cameFrom;
    std::deque<size_t> queue = {start};
    while (!queue.empty()) {
        size_t at = queue.front();
        queue.pop_front();
        for (size_t next : needs[at]) {
            if (!candidates.count(next)) {
                continue;
            }
            if (next == start) {
                std::vector<size_t> loop = {start};
                for (size_t step = at; step != start; step = cameFrom[step]) {
                    loop.insert(loop.begin() + 1, step);
                }
                loop.push_back(start);
                return loop;
            }
            if (!cameFrom.count(next)) {
                cameFrom[next] = at;
                queue.push_back(next);
            }
        }
    }
    return {};
}

} // namespace

LoadPlan ResolveLoadOrder(const std::vector<PluginManifest>& manifests) {
    LoadPlan plan;
    const size_t count = manifests.size();

    std::map<std::string, std::vector<size_t>> byId;
    for (size_t i = 0; i < count; i++) {
        byId[manifests[i].id].push_back(i);
    }
    for (const auto& [id, copies] : byId) {
        if (copies.size() > 1) {
            for (size_t i : copies) {
                plan.failed[i] =
                    "Another installed plugin also has the id " + Quoted(id);
            }
        }
    }

    // Missing dependencies and versions out of range. A dependency with a
    // duplicate id is left to the next pass, which reports it can't load
    for (size_t i = 0; i < count; i++) {
        if (plan.failed.count(i)) {
            continue;
        }
        for (const auto& [id, rangeText] : manifests[i].dependencies) {
            auto found = byId.find(id);
            if (found == byId.end()) {
                plan.failed[i] = "Needs " + Quoted(id) +
                                 ", which isn't installed";
                break;
            }
            if (found->second.size() > 1) {
                continue;
            }
            const PluginManifest& dependency = manifests[found->second[0]];
            VersionRange range;
            Version version;
            if (!ParseVersionRange(rangeText, range) ||
                !ParseVersion(dependency.version, version)) {
                plan.failed[i] = "Can't read the version of " + Quoted(id) +
                                 " it needs";
                break;
            }
            if (!range.Matches(version)) {
                plan.failed[i] = "Needs " + Quoted(id) + " " + rangeText +
                                 ", but version " + dependency.version +
                                 " is installed";
                break;
            }
        }
    }

    // A plugin can't load when something it needs can't. Repeats until
    // nothing changes, so failures pass down chains of any length
    bool changed = true;
    while (changed) {
        changed = false;
        for (size_t i = 0; i < count; i++) {
            if (plan.failed.count(i)) {
                continue;
            }
            for (const auto& entry : manifests[i].dependencies) {
                size_t dependency = byId[entry.first][0];
                if (plan.failed.count(dependency)) {
                    plan.failed[i] =
                        "Needs " + Quoted(entry.first) + ", which can't load";
                    changed = true;
                    break;
                }
            }
        }
    }

    // Every dependency left has exactly one copy, which hasn't failed
    std::vector<std::vector<size_t>> needs(count);
    std::vector<std::vector<size_t>> neededBy(count);
    std::vector<size_t> waitingOn(count, 0);
    for (size_t i = 0; i < count; i++) {
        if (plan.failed.count(i)) {
            continue;
        }
        for (const auto& entry : manifests[i].dependencies) {
            size_t dependency = byId[entry.first][0];
            needs[i].push_back(dependency);
            neededBy[dependency].push_back(i);
            waitingOn[i]++;
        }
    }

    // Load whatever has nothing left to wait on, lowest id first
    std::set<std::pair<std::string, size_t>> ready;
    for (size_t i = 0; i < count; i++) {
        if (!plan.failed.count(i) && waitingOn[i] == 0) {
            ready.insert({manifests[i].id, i});
        }
    }
    while (!ready.empty()) {
        size_t i = ready.begin()->second;
        ready.erase(ready.begin());
        plan.order.push_back(i);
        for (size_t dependent : neededBy[i]) {
            if (--waitingOn[dependent] == 0) {
                ready.insert({manifests[dependent].id, dependent});
            }
        }
    }

    // Anything still waiting is in a loop, or needs something that is
    std::set<size_t> stuck;
    for (size_t i = 0; i < count; i++) {
        if (!plan.failed.count(i) && waitingOn[i] > 0) {
            stuck.insert(i);
        }
    }
    std::map<size_t, std::string> reasons;
    for (size_t i : stuck) {
        std::vector<size_t> loop = FindLoop(i, needs, stuck);
        if (loop.empty()) {
            continue;
        }
        std::string path;
        for (size_t step : loop) {
            path += (path.empty() ? "" : " -> ") + manifests[step].id;
        }
        reasons[i] = "Part of a dependency loop: " + path;
    }
    for (size_t i : stuck) {
        if (reasons.count(i)) {
            continue;
        }
        for (size_t dependency : needs[i]) {
            if (stuck.count(dependency)) {
                reasons[i] = "Needs " + Quoted(manifests[dependency].id) +
                             ", which can't load";
                break;
            }
        }
    }
    plan.failed.insert(reasons.begin(), reasons.end());
    return plan;
}
