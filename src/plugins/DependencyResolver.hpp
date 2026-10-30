#pragma once

#include "plugins/PluginManifest.hpp"

#include <map>
#include <string>
#include <vector>

struct LoadPlan {
    // Indexes into the manifests given, each after everything it needs.
    // Ties go in id order, so the same plugins always load the same way
    std::vector<size_t> order;
    // Index to why that plugin can't load, for every plugin not in order
    std::map<size_t, std::string> failed;
};

/*
 * Works out which installed plugins can load, and in what order.
 * The manifests should already pass ValidateManifest.
 * A plugin can't load when:
 *   - another plugin has the same id (all copies fail, since which one
 *     was meant isn't knowable)
 *   - a dependency isn't installed, or its version is outside the range
 *   - it's part of a dependency loop
 *   - a dependency can't load for any of these reasons
 * Every other plugin still loads
 */
LoadPlan ResolveLoadOrder(const std::vector<PluginManifest>& manifests);
