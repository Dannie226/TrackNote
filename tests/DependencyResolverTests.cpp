// Which installed plugins can load, and in what order

#include "./Check.hpp"
#include "plugins/DependencyResolver.hpp"

#include <string>

static PluginManifest Plugin(const std::string& id,
                             const std::string& version = "1.0.0") {
    PluginManifest manifest;
    manifest.id = id;
    manifest.name = id;
    manifest.version = version;
    manifest.apiVersion = 1;
    return manifest;
}

static PluginManifest Needs(PluginManifest manifest, const std::string& id,
                            const std::string& range = "*") {
    manifest.dependencies[id] = range;
    return manifest;
}

// The ids in load order, joined with spaces, for easy comparing
static std::string Order(const std::vector<PluginManifest>& plugins,
                         const LoadPlan& plan) {
    std::string ids;
    for (size_t i : plan.order) {
        ids += (ids.empty() ? "" : " ") + plugins[i].id;
    }
    return ids;
}

static bool FailedWith(const LoadPlan& plan, size_t index,
                       const std::string& part) {
    auto found = plan.failed.find(index);
    return found != plan.failed.end() &&
           found->second.find(part) != std::string::npos;
}

static void TestNoPlugins() {
    LoadPlan plan = ResolveLoadOrder({});
    CHECK(plan.order.empty());
    CHECK(plan.failed.empty());
}

static void TestIndependentPluginsLoadInIdOrder() {
    std::vector<PluginManifest> plugins = {Plugin("ccc"), Plugin("aaa"),
                                           Plugin("bbb")};
    LoadPlan plan = ResolveLoadOrder(plugins);
    CHECK(Order(plugins, plan) == "aaa bbb ccc");
    CHECK(plan.failed.empty());
}

static void TestDependenciesLoadFirst() {
    // app-z needs lib-m, which needs base-a... listed backwards
    std::vector<PluginManifest> plugins = {
        Needs(Plugin("app-z"), "lib-m"),
        Needs(Plugin("lib-m"), "base-a"),
        Plugin("base-a"),
    };
    LoadPlan plan = ResolveLoadOrder(plugins);
    CHECK(Order(plugins, plan) == "base-a lib-m app-z");
    CHECK(plan.failed.empty());
}

static void TestSharedDependencyLoadsOnce() {
    std::vector<PluginManifest> plugins = {
        Needs(Needs(Plugin("top"), "left"), "right"),
        Needs(Plugin("left"), "base"),
        Needs(Plugin("right"), "base"),
        Plugin("base"),
    };
    LoadPlan plan = ResolveLoadOrder(plugins);
    CHECK(Order(plugins, plan) == "base left right top");
}

static void TestMissingDependency() {
    std::vector<PluginManifest> plugins = {
        Needs(Plugin("needs-ghost"), "ghost"),
        Plugin("fine"),
    };
    LoadPlan plan = ResolveLoadOrder(plugins);
    CHECK(Order(plugins, plan) == "fine");
    CHECK(FailedWith(plan, 0, "Needs \"ghost\", which isn't installed"));
}

static void TestVersionOutOfRange() {
    std::vector<PluginManifest> plugins = {
        Needs(Plugin("wants-new"), "lib", ">=2.0.0"),
        Needs(Plugin("wants-old"), "lib", "^1.0.0"),
        Plugin("lib", "1.4.0"),
    };
    LoadPlan plan = ResolveLoadOrder(plugins);
    CHECK(Order(plugins, plan) == "lib wants-old");
    CHECK(FailedWith(plan, 0,
                     "Needs \"lib\" >=2.0.0, but version 1.4.0 is installed"));
}

static void TestDuplicateIdsAllFail() {
    std::vector<PluginManifest> plugins = {
        Plugin("twin", "1.0.0"),
        Plugin("twin", "2.0.0"),
        Needs(Plugin("uses-twin"), "twin"),
        Plugin("other"),
    };
    LoadPlan plan = ResolveLoadOrder(plugins);
    CHECK(Order(plugins, plan) == "other");
    CHECK(FailedWith(plan, 0, "also has the id \"twin\""));
    CHECK(FailedWith(plan, 1, "also has the id \"twin\""));
    CHECK(FailedWith(plan, 2, "Needs \"twin\", which can't load"));
}

static void TestFailurePassesDownAChain() {
    std::vector<PluginManifest> plugins = {
        Needs(Plugin("aaa"), "bbb"),
        Needs(Plugin("bbb"), "ccc"),
        Needs(Plugin("ccc"), "missing"),
        Plugin("ddd"),
    };
    LoadPlan plan = ResolveLoadOrder(plugins);
    CHECK(Order(plugins, plan) == "ddd");
    CHECK(FailedWith(plan, 2, "isn't installed"));
    CHECK(FailedWith(plan, 1, "Needs \"ccc\", which can't load"));
    CHECK(FailedWith(plan, 0, "Needs \"bbb\", which can't load"));
}

static void TestLoopsFail() {
    std::vector<PluginManifest> plugins = {
        Needs(Plugin("aaa"), "bbb"),
        Needs(Plugin("bbb"), "ccc"),
        Needs(Plugin("ccc"), "aaa"),
        Needs(Plugin("uses-loop"), "aaa"),
        Plugin("fine"),
    };
    LoadPlan plan = ResolveLoadOrder(plugins);
    CHECK(Order(plugins, plan) == "fine");
    CHECK(FailedWith(plan, 0, "loop: aaa -> bbb -> ccc -> aaa"));
    CHECK(FailedWith(plan, 1, "loop: bbb -> ccc -> aaa -> bbb"));
    CHECK(FailedWith(plan, 2, "loop: ccc -> aaa -> bbb -> ccc"));
    CHECK(FailedWith(plan, 3, "Needs \"aaa\", which can't load"));
}

static void TestTwoPluginLoop() {
    std::vector<PluginManifest> plugins = {
        Needs(Plugin("aaa"), "bbb"),
        Needs(Plugin("bbb"), "aaa"),
    };
    LoadPlan plan = ResolveLoadOrder(plugins);
    CHECK(plan.order.empty());
    CHECK(FailedWith(plan, 0, "loop: aaa -> bbb -> aaa"));
    CHECK(FailedWith(plan, 1, "loop: bbb -> aaa -> bbb"));
}

static void TestEveryPluginIsPlacedOnce() {
    std::vector<PluginManifest> plugins = {
        Needs(Plugin("aaa"), "bbb"),   Needs(Plugin("bbb"), "aaa"),
        Needs(Plugin("ccc"), "ddd"),   Plugin("ddd"),
        Needs(Plugin("eee"), "ghost"), Plugin("fff"),
    };
    LoadPlan plan = ResolveLoadOrder(plugins);
    CHECK(plan.order.size() + plan.failed.size() == plugins.size());
    for (size_t i : plan.order) {
        CHECK(!plan.failed.count(i));
    }
}

int main() {
    TestNoPlugins();
    TestIndependentPluginsLoadInIdOrder();
    TestDependenciesLoadFirst();
    TestSharedDependencyLoadsOnce();
    TestMissingDependency();
    TestVersionOutOfRange();
    TestDuplicateIdsAllFail();
    TestFailurePassesDownAChain();
    TestLoopsFail();
    TestTwoPluginLoop();
    TestEveryPluginIsPlacedOnce();
    return CheckResult("DependencyResolverTests");
}
