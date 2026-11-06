// Loading a plugins folder: load order, plugins using each other, and
// how problems show up

#include "./Check.hpp"
#include "./PluginTestHelpers.hpp"
#include "plugins/PluginRuntime.hpp"

#include <chrono>

static PluginLimits Fast() {
    PluginLimits limits;
    limits.memoryBytes = 8 * 1024 * 1024;
    limits.loadMilliseconds = 200;
    limits.callMilliseconds = 100;
    return limits;
}

static const PluginInfo* Info(const std::vector<PluginInfo>& plugins,
                              const std::string& folderName) {
    for (const PluginInfo& info : plugins) {
        if (std::filesystem::u8path(info.folder).filename().u8string() ==
            folderName) {
            return &info;
        }
    }
    return nullptr;
}

static bool HasProblem(const PluginInfo* info, const std::string& part) {
    if (!info) {
        return false;
    }
    for (const std::string& problem : info->problems) {
        if (problem.find(part) != std::string::npos) {
            return true;
        }
    }
    return false;
}

static void PrintProblems(const std::vector<PluginInfo>& plugins) {
    for (const PluginInfo& info : plugins) {
        for (const std::string& problem : info.problems) {
            std::fprintf(stderr, "  %s: %s\n", info.folder.c_str(),
                         problem.c_str());
        }
    }
}

// "base-z" is used by "app-a", which comes first by name
static void WriteGeometryPlugins(const TempFolder& folder) {
    folder.WritePlugin("base-z", R"(
        tracknote.log("base-z loaded")
        return {
            name = "geo",
            double = function(x) return x * 2 end,
            sum = function(list)
                local total = 0
                for _, v in ipairs(list) do total = total + v end
                return total
            end,
            pair = function() return 1, "two", {three = 3} end,
            nested = {scale = function(x, k) return x * k end},
            fail = function() error("base-z broke") end,
            spin = function() while true do end end,
            echo = function(value) return value end,
        }
    )");
    folder.WritePlugin("app-a", R"(
        local geo = tracknote.plugin("base-z")
        assert(geo.name == "geo")
        assert(geo.double(21) == 42)
        assert(geo.sum({1, 2, 3}) == 6)
        local a, b, c = geo.pair()
        assert(a == 1 and b == "two" and c.three == 3)
        assert(geo.nested.scale(3, 4) == 12)
        assert(geo.echo(0.5) == 0.5 and math.type(geo.echo(3)) == "integer")

        local ok, err = pcall(geo.fail)
        assert(not ok and err:find("base%-z broke"), err)
        ok, err = pcall(geo.echo, function() end)
        assert(not ok and err:find("functions can't be passed"), err)
        local loop = {}
        loop.self = loop
        ok, err = pcall(geo.echo, loop)
        assert(not ok and err:find("contain themselves"), err)
        ok, err = pcall(tracknote.plugin, "other")
        assert(not ok and err:find("dependencies"), err)

        tracknote.commands.register("Spin base", function() geo.spin() end)
        tracknote.log("app-a loaded")
    )",
                       R"({"base-z": "^1.0.0"})");
}

static void TestDependenciesLoadFirstAndShare() {
    TempFolder folder;
    WriteGeometryPlugins(folder);
    FakeHost host;
    PluginRuntime runtime(host, Fast());
    runtime.LoadFolder(folder.Path());

    std::vector<PluginInfo> plugins = runtime.Plugins();
    PrintProblems(plugins);
    CHECK(plugins.size() == 2);
    CHECK(Info(plugins, "app-a") && Info(plugins, "app-a")->running);
    CHECK(Info(plugins, "base-z") && Info(plugins, "base-z")->running);
    CHECK((host.infos ==
           std::vector<std::string>{"base-z loaded", "app-a loaded"}));
}

static void TestCallsShareTheCallersTimeLimit() {
    TempFolder folder;
    WriteGeometryPlugins(folder);
    FakeHost host;
    PluginRuntime runtime(host, Fast());
    runtime.LoadFolder(folder.Path());

    auto start = std::chrono::steady_clock::now();
    CHECK(!runtime.RunCommand("app-a", "Spin base"));
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(1));
    CHECK(host.Errored("ran longer than 100 ms"));

    // base-z ran too long, so it's off. app-a only got an error back
    std::vector<PluginInfo> plugins = runtime.Plugins();
    CHECK(!Info(plugins, "base-z")->running);
    CHECK(HasProblem(Info(plugins, "base-z"), "ran longer"));
}

static void TestProblemsAreReported() {
    TempFolder folder;
    folder.Write("no-manifest/main.lua", "");
    folder.Write("bad-json/plugin.json", "{");
    folder.WritePlugin("Bad_Id", "");
    folder.WritePlugin("needs-ghost", "", R"({"ghost": "*"})");
    folder.WritePlugin("too-old", "", R"({"fine": ">=2.0.0"})");
    folder.WritePlugin("crashes", "error('boom')");
    folder.WritePlugin("needs-crash", "", R"({"crashes": "*"})");
    folder.WritePlugin("fine", "");
    folder.Write("not-a-folder.txt", "ignored");

    FakeHost host;
    PluginRuntime runtime(host, Fast());
    runtime.LoadFolder(folder.Path());
    std::vector<PluginInfo> plugins = runtime.Plugins();

    CHECK(plugins.size() == 8);
    CHECK(HasProblem(Info(plugins, "no-manifest"), "No plugin.json"));
    CHECK(HasProblem(Info(plugins, "bad-json"), "Invalid JSON"));
    CHECK(HasProblem(Info(plugins, "Bad_Id"), "\"id\""));
    CHECK(HasProblem(Info(plugins, "needs-ghost"), "isn't installed"));
    CHECK(HasProblem(Info(plugins, "too-old"), "but version 1.0.0"));
    CHECK(HasProblem(Info(plugins, "crashes"), "boom"));
    CHECK(HasProblem(Info(plugins, "needs-crash"), "failed to load"));
    CHECK(Info(plugins, "fine") && Info(plugins, "fine")->running);
    for (const PluginInfo& info : plugins) {
        CHECK(info.running == info.problems.empty());
    }
}

static void TestCommandsRunAsOneEdit() {
    TempFolder folder;
    folder.WritePlugin("stamps", R"(
        tracknote.commands.register("Two lines", function()
            tracknote.canvas.addStroke{points = {{0, 0}, {10, 0}}}
            tracknote.canvas.addStroke{points = {{0, 5}, {10, 5}}}
        end)
        tracknote.commands.register("Spin", function() while true do end end)
    )");
    FakeHost host;
    PluginRuntime runtime(host, Fast());
    runtime.LoadFolder(folder.Path());

    std::vector<PluginCommand> commands = runtime.Commands();
    CHECK(commands.size() == 2);
    CHECK(commands[0].pluginId == "stamps" && commands[0].name == "Two lines");

    CHECK(runtime.RunCommand("stamps", "Two lines"));
    CHECK(host.strokes.size() == 2);
    CHECK(host.edits == 1);
    CHECK(!host.editing);

    CHECK(!runtime.RunCommand("ghost", "Anything"));
    CHECK(host.Errored("No running plugin"));

    // Turned off plugins lose their commands, and say why
    CHECK(!runtime.RunCommand("stamps", "Spin"));
    CHECK(!host.editing); // EndEdit still ran
    CHECK(runtime.Commands().empty());
    std::vector<PluginInfo> plugins = runtime.Plugins();
    CHECK(!plugins[0].running);
    CHECK(HasProblem(&plugins[0], "ran longer"));
}

static void TestMissingFolderAndReloading() {
    FakeHost host;
    PluginRuntime runtime(host, Fast());
    runtime.LoadFolder("this/folder/does/not/exist");
    CHECK(runtime.Plugins().empty());

    TempFolder folder;
    WriteGeometryPlugins(folder);
    runtime.LoadFolder(folder.Path());
    runtime.LoadFolder(folder.Path());
    CHECK(runtime.Plugins().size() == 2);
    CHECK(runtime.Commands().size() == 1);
    runtime.Unload();
    CHECK(runtime.Plugins().empty());
}

int main() {
    TestDependenciesLoadFirstAndShare();
    TestCallsShareTheCallersTimeLimit();
    TestProblemsAreReported();
    TestCommandsRunAsOneEdit();
    TestMissingFolderAndReloading();
    return CheckResult("PluginRuntimeTests");
}
