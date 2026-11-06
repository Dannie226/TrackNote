// One plugin's Lua sandbox: what's taken away, the time and memory
// limits, require, and the tracknote functions

#include "./Check.hpp"
#include "./PluginTestHelpers.hpp"
#include "plugins/LuaPlugin.hpp"

#include <chrono>
#include <memory>

// Short limits so the tests that hit them finish quickly
static PluginLimits Fast() {
    PluginLimits limits;
    limits.memoryBytes = 8 * 1024 * 1024;
    limits.loadMilliseconds = 200;
    limits.callMilliseconds = 100;
    return limits;
}

static PluginManifest Manifest() {
    PluginManifest manifest;
    manifest.id = "test-plugin";
    manifest.name = "Test";
    manifest.version = "1.2.3";
    manifest.apiVersion = 1;
    return manifest;
}

static bool Has(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

/*
 * Writes main.lua into a new plugin folder and loads it
 */
struct Sandbox {
    TempFolder folder;
    FakeHost host;
    std::unique_ptr<LuaPlugin> plugin;
    bool loaded = false;

    explicit Sandbox(const std::string& main,
                     PluginManifest manifest = Manifest(),
                     PluginLimits limits = Fast()) {
        folder.Write("plugin/main.lua", main);
        plugin = std::make_unique<LuaPlugin>(manifest, folder.Path("plugin"),
                                             host, limits);
        loaded = plugin->Load({});
    }

    const std::string& Problem() const { return plugin->Problem(); }
};

static void TestRunsMainAndLogs() {
    Sandbox box(R"(
        tracknote.log("hello", 42, true, nil)
        print("from print")
        assert(tracknote.id == "test-plugin")
        assert(tracknote.version == "1.2.3")
        assert(tracknote.apiVersion == 1)
    )");
    CHECK(box.loaded);
    CHECK(box.host.Logged("hello 42 true nil"));
    CHECK(box.host.Logged("from print"));
    CHECK(!box.plugin->IsDisabled());
}

static void TestDangerousFunctionsAreGone() {
    Sandbox box(R"(
        assert(io == nil, "io")
        assert(package == nil, "package")
        assert(debug == nil, "debug")
        assert(dofile == nil, "dofile")
        assert(loadfile == nil, "loadfile")
        assert(collectgarbage == nil, "collectgarbage")
        assert(string.dump == nil, "string.dump")
        assert(os.execute == nil and os.remove == nil and os.rename == nil
               and os.getenv == nil and os.exit == nil and os.tmpname == nil,
               "os")
        assert(type(os.time()) == "number" and type(os.clock()) == "number")
        assert(math.sqrt(16) == 4 and ("a"):upper() == "A")
        assert(table.concat({1, 2}, ",") == "1,2" and utf8.char(72) == "H")
        assert(coroutine.wrap(function() return 7 end)() == 7)
    )");
    CHECK(box.loaded);
    if (!box.loaded) {
        std::fprintf(stderr, "  %s\n", box.Problem().c_str());
    }
}

static void TestLoadIsTextOnly() {
    Sandbox box(R"(
        -- Refused for being bytecode at all, not for being broken bytecode
        local f, err = load("\27Lua\84\0")
        assert(f == nil and err:find("mode is 't'"), err)
        assert(load("return 1 + 1")() == 2)
        local env = {x = 5}
        assert(load("return x", "chunk", "t", env)() == 5)
        -- reader functions aren't allowed, only strings
        assert(not pcall(load, function() return nil end))
    )");
    CHECK(box.loaded);
    if (!box.loaded) {
        std::fprintf(stderr, "  %s\n", box.Problem().c_str());
    }
}

static void TestErrorInMainTurnsItOff() {
    Sandbox box("local x = nil\nx.y = 1\n");
    CHECK(!box.loaded);
    CHECK(box.plugin->IsDisabled());
    CHECK(Has(box.Problem(), "main.lua:2:"));
}

static void TestMainMustReturnATable() {
    Sandbox box("return 5");
    CHECK(!box.loaded);
    CHECK(Has(box.Problem(), "must return a table"));
}

static void TestEndlessLoopsAreStopped() {
    const char* loops[] = {
        "while true do end",
        // pcall can't catch its way past the limit
        "while true do pcall(function() while true do end end) end",
        "coroutine.wrap(function() while true do end end)()",
        "local function f() return f() end f()", // a tail call never ends
    };
    for (const char* main : loops) {
        auto start = std::chrono::steady_clock::now();
        Sandbox box(main);
        auto took = std::chrono::steady_clock::now() - start;
        CHECK(!box.loaded);
        CHECK(box.plugin->IsDisabled());
        CHECK(Has(box.Problem(), "ran longer than 200 ms"));
        CHECK(took < std::chrono::seconds(2));
    }
}

static void TestMemoryLimit() {
    const char* hogs[] = {
        "local t = {} for i = 1, 1e7 do t[i] = ('x'):rep(100) .. i end",
        "local s = ('x'):rep(1e9)",
    };
    for (const char* main : hogs) {
        Sandbox box(main);
        CHECK(!box.loaded);
        CHECK(box.plugin->IsDisabled());
        CHECK(Has(box.Problem(), "Used more than 8 MB of memory"));
    }
}

static void TestCommands() {
    Sandbox box(R"(
        local count = 0
        tracknote.commands.register("Count", function()
            count = count + 1
            tracknote.log("count", count)
        end)
        tracknote.commands.register("Broken", function() error("oops") end)
        tracknote.commands.register("Spin", function() while true do end end)
    )");
    CHECK(box.loaded);
    LuaPlugin& plugin = *box.plugin;
    CHECK((plugin.Commands() ==
           std::vector<std::string>{"Count", "Broken", "Spin"}));

    CHECK(plugin.RunCommand("Count"));
    CHECK(plugin.RunCommand("Count"));
    CHECK(box.host.Logged("count 2"));

    // An error is reported, but the plugin keeps running
    CHECK(!plugin.RunCommand("Broken"));
    CHECK(box.host.Errored("\"Broken\" failed"));
    CHECK(box.host.Errored("oops"));
    CHECK(!plugin.IsDisabled());
    CHECK(plugin.RunCommand("Count"));

    CHECK(!plugin.RunCommand("Missing"));
    CHECK(box.host.Errored("No command named \"Missing\""));

    // Running too long turns it off
    CHECK(!plugin.RunCommand("Spin"));
    CHECK(plugin.IsDisabled());
    CHECK(Has(plugin.Problem(), "ran longer than 100 ms"));
    CHECK(!plugin.RunCommand("Count"));
}

static void TestRegisteringCommands() {
    Sandbox box(R"(
        local function fn() end
        tracknote.commands.register("A", fn)
        assert(not pcall(tracknote.commands.register, "A", fn), "duplicate")
        assert(not pcall(tracknote.commands.register, "", fn), "empty")
        assert(not pcall(tracknote.commands.register, "B", 5), "not a function")
        assert(not pcall(tracknote.commands.register, ("x"):rep(65), fn),
               "too long")
        assert(not pcall(tracknote.commands.register, "a\0b", fn), "nul")
        tracknote.commands.register("Later", function()
            tracknote.commands.register("Too late", fn)
        end)
    )");
    CHECK(box.loaded);
    if (!box.loaded) {
        std::fprintf(stderr, "  %s\n", box.Problem().c_str());
    }
    CHECK(box.plugin->Commands().size() == 2);
    CHECK(!box.plugin->RunCommand("Later"));
    CHECK(box.host.Errored("only be registered while the plugin loads"));
}

static void TestRequire() {
    TempFolder folder;
    folder.Write("plugin/stars.lua",
                 "loads = (loads or 0) + 1\nreturn {points = 5}");
    folder.Write("plugin/lib/util.lua",
                 "return {double = function(x) return x * 2 end}");
    folder.Write("plugin/nothing.lua", "local x = 1");
    folder.Write("plugin/main.lua", R"(
        local stars = require("stars")
        assert(require("stars") == stars and stars.points == 5)
        assert(loads == 1, "a module runs once")
        assert(require("lib.util").double(4) == 8)
        assert(require("nothing") == true)
        for _, bad in ipairs({"../x", "/etc/passwd", "lib/util", "a..b", "",
                              ".x", "C:x", "lib\\util"}) do
            local ok, err = pcall(require, bad)
            assert(not ok and err:find("module names"), bad)
        end
        local ok, err = pcall(require, "missing")
        assert(not ok and err:find("can't find missing.lua"), err)
    )");
    FakeHost host;
    LuaPlugin plugin(Manifest(), folder.Path("plugin"), host, Fast());
    CHECK(plugin.Load({}));
    if (plugin.IsDisabled()) {
        std::fprintf(stderr, "  %s\n", plugin.Problem().c_str());
    }
}

static void TestRequireLoopsAndRetries() {
    TempFolder folder;
    folder.Write("plugin/a.lua", "require('b') return {}");
    folder.Write("plugin/b.lua", "require('a') return {}");
    folder.Write("plugin/flaky.lua",
                 "if not ready then error('not yet') end return {}");
    folder.Write("plugin/main.lua", R"(
        -- A module that failed can be required again
        assert(not pcall(require, "flaky"))
        ready = true
        assert(require("flaky"))
        require("a")
    )");
    FakeHost host;
    LuaPlugin plugin(Manifest(), folder.Path("plugin"), host, Fast());
    CHECK(!plugin.Load({}));
    CHECK(Has(plugin.Problem(), "loop"));
    CHECK(!Has(plugin.Problem(), "flaky"));
}

static void TestFilesStayInsideThePlugin() {
    TempFolder folder;
    folder.Write("outside.lua", "return {}");
    folder.Write("plugin/main.lua", "return {}");

    // The manifest check refuses this, but loading checks again
    PluginManifest manifest = Manifest();
    manifest.main = "../outside.lua";
    FakeHost host;
    LuaPlugin plugin(manifest, folder.Path("plugin"), host, Fast());
    CHECK(!plugin.Load({}));
    CHECK(Has(plugin.Problem(), "outside the plugin's folder"));

    // A link in the folder can't lead out of it either. Making links
    // needs extra rights on Windows, so this part may not run
    std::error_code error;
    std::filesystem::create_symlink(folder.Path("outside.lua"),
                                    folder.Path("plugin/link.lua"), error);
    if (!error) {
        folder.Write("plugin/uses-link.lua", "require('link')");
        PluginManifest linked = Manifest();
        linked.main = "uses-link.lua";
        LuaPlugin viaLink(linked, folder.Path("plugin"), host, Fast());
        CHECK(!viaLink.Load({}));
        CHECK(Has(viaLink.Problem(), "outside the plugin's folder"));
    } else {
        std::printf("  (skipped the link check: can't make links here)\n");
    }
}

static void TestAddStroke() {
    Sandbox box(R"(
        tracknote.commands.register("Draw", function()
            tracknote.canvas.addStroke{
                points = {{0, 0}, {10, 5}, {x = 20, y = 10}},
                tool = "highlighter", width = 8, color = "#FF8800",
                opacity = 0.5,
            }
            tracknote.canvas.addStroke{points = {{1, 2}}}
        end)
    )");
    CHECK(box.plugin->RunCommand("Draw"));
    CHECK(box.host.strokes.size() == 2);
    if (box.host.strokes.size() == 2) {
        const FakeStroke& first = box.host.strokes[0];
        CHECK(first.tool == Tool::Highlighter);
        CHECK(first.width == 8);
        CHECK(first.points.size() == 3);
        CHECK(first.points[2].x == 20 && first.points[2].y == 10);
        CHECK(first.color.r == 0xFF && first.color.g == 0x88 &&
              first.color.b == 0x00 && first.color.a == 128);

        const FakeStroke& plain = box.host.strokes[1];
        CHECK(plain.tool == Tool::Pen);
        CHECK(plain.width == 2);
        CHECK(plain.color.r == 0 && plain.color.a == 255);
    }
}

static void TestAddStrokeChecksItsInput() {
    Sandbox box(R"(
        local function try(t)
            local ok, err = pcall(tracknote.canvas.addStroke, t)
            assert(not ok)
            tracknote.log(err)
        end
        tracknote.commands.register("Bad", function()
            try{points = {{0, 0}}, widht = 3}
            try{points = {}}
            try{points = {{0, 0 / 0}}}
            try{points = {{0, math.huge}}}
            try{points = {{"a", 1}}}
            try{points = {{0, 0}}, tool = "eraser"}
            try{points = {{0, 0}}, width = 0}
            try{points = {{0, 0}}, color = "red"}
            try{points = {{0, 0}}, color = 0x1000000}
            try{points = "nope"}
        end)
    )");
    CHECK(box.plugin->RunCommand("Bad"));
    FakeHost& host = box.host;
    CHECK(host.Logged("unknown field widht"));
    CHECK(host.Logged("needs 1 to 10000 points"));
    CHECK(host.Logged("point 1 is too far away"));
    CHECK(host.Logged("point 1 needs numbers"));
    CHECK(host.Logged("\"tool\" must be one of \"pen\", \"pencil\""));
    CHECK(host.Logged("\"width\" must be a number from 0.1 to 500"));
    CHECK(host.Logged("\"color\" must be a color"));
    CHECK(host.Logged("\"points\" must be a list of points"));
    CHECK(host.infos.size() == 10);
    CHECK(host.strokes.empty());
}

static void TestNoNoteOpen() {
    Sandbox box(R"(
        tracknote.commands.register("Draw", function()
            tracknote.canvas.addStroke{points = {{0, 0}}}
        end)
    )");
    box.host.noteOpen = false;
    CHECK(!box.plugin->RunCommand("Draw"));
    CHECK(box.host.Errored("no note is open"));
    CHECK(!box.plugin->IsDisabled());
}

static void TestAddShape() {
    Sandbox box(R"(
        tracknote.commands.register("Shapes", function()
            tracknote.canvas.addShape{
                kind = "star", x = 10, y = 20, width = 50, points = 6,
                filled = true, fillColor = 0x00FF00, rotation = 45,
            }
            tracknote.canvas.addShape{kind = "circle", x = 0, y = 0,
                                      width = 30, height = 99}
            local canvas = tracknote.canvas
            assert(not pcall(canvas.addShape, {x = 0, y = 0}), "no kind")
            assert(not pcall(canvas.addShape, {kind = "hexagon", x = 0, y = 0}))
            assert(not pcall(canvas.addShape, {kind = "polygon", x = 0, y = 0,
                                               points = 2.5}))
            assert(not pcall(canvas.addShape, {kind = "square", y = 0}), "no x")
            assert(not pcall(canvas.addShape, {kind = "square", x = 0, y = 0,
                                               filled = "yes"}))
        end)
    )");
    CHECK(box.plugin->RunCommand("Shapes"));
    if (!box.host.errors.empty()) {
        std::fprintf(stderr, "  %s\n", box.host.errors[0].c_str());
    }
    CHECK(box.host.shapes.size() == 2);
    if (box.host.shapes.size() == 2) {
        const ShapeParams& star = box.host.shapes[0];
        CHECK(star.kind == ShapeKind::Star);
        CHECK(star.x == 10 && star.y == 20);
        CHECK(star.points == 6);
        CHECK(star.rotation == 45);
        CHECK(star.filled);
        CHECK(star.fillColor.g == 0xFF && star.fillColor.r == 0);
        CHECK(star.height == 100); // the default

        const ShapeParams& circle = box.host.shapes[1];
        CHECK(circle.kind == ShapeKind::Circle);
        CHECK(circle.width == 30 && circle.height == 30); // kept round
    }
}

static void TestSelectionAndViewCenter() {
    Sandbox box(R"(
        tracknote.commands.register("Read", function()
            local b = tracknote.canvas.selectionBounds()
            if b then
                tracknote.log("bounds", b.x0, b.y0, b.x1, b.y1)
            else
                tracknote.log("no selection")
            end
            tracknote.log("center", tracknote.canvas.viewCenter())
        end)
    )");
    CHECK(box.plugin->RunCommand("Read"));
    CHECK(box.host.Logged("no selection"));
    CHECK(box.host.Logged("center 50.0 60.0"));
    box.host.selection = PluginRect{1, 2, 3, 4};
    CHECK(box.plugin->RunCommand("Read"));
    CHECK(box.host.Logged("bounds 1.0 2.0 3.0 4.0"));
}

int main() {
    TestRunsMainAndLogs();
    TestDangerousFunctionsAreGone();
    TestLoadIsTextOnly();
    TestErrorInMainTurnsItOff();
    TestMainMustReturnATable();
    TestEndlessLoopsAreStopped();
    TestMemoryLimit();
    TestCommands();
    TestRegisteringCommands();
    TestRequire();
    TestRequireLoopsAndRetries();
    TestFilesStayInsideThePlugin();
    TestAddStroke();
    TestAddStrokeChecksItsInput();
    TestNoNoteOpen();
    TestAddShape();
    TestSelectionAndViewCenter();
    return CheckResult("PluginSandboxTests");
}
