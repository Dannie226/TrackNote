// The example plugins in plugins/examples, run against a real canvas
// through the app's plugin host. The working ones draw, and each broken-*
// one fails for its own reason

#include "./Check.hpp"
#include "Camera.hpp"
#include "editor/Canvas.hpp"
#include "plugins/CanvasPluginHost.hpp"
#include "plugins/PluginRuntime.hpp"

#include <filesystem>
#include <map>
#include <string>

// Short time limits, since broken-load-timeout uses up its whole limit
// every time the examples load
static PluginLimits Fast() {
    PluginLimits limits;
    limits.loadMilliseconds = 200;
    limits.callMilliseconds = 100;
    return limits;
}

/*
 * A note open in the editor, with the example plugins loaded
 */
struct Editor {
    Canvas canvas;
    Camera camera = Camera(Vector2(100, 200), Vector2(800, 600));
    bool noteOpen = true;
    CanvasPluginHost host{
        [this] { return noteOpen ? &canvas : nullptr; },
        [this]() -> const Camera* { return noteOpen ? &camera : nullptr; }};
    PluginRuntime runtime{host, Fast()};

    Editor() { runtime.LoadFolder(TRACKNOTE_EXAMPLE_PLUGINS); }

    size_t Strokes() const { return canvas.GetStrokes().size(); }
    bool Run(const char* name, const char* plugin = "shape-stamps") {
        return runtime.RunCommand(plugin, name);
    }
    // The plugin in that folder of plugins/examples
    PluginInfo Info(const std::string& folder) const {
        for (const PluginInfo& info : runtime.Plugins()) {
            if (std::filesystem::u8path(info.folder).filename().u8string() ==
                folder) {
                return info;
            }
        }
        std::fprintf(stderr, "  no example folder %s\n", folder.c_str());
        return {};
    }
    bool Logged(PluginLogLevel level, const std::string& part) const {
        for (const PluginLogEntry& entry : host.Entries()) {
            if (entry.level == level &&
                entry.message.find(part) != std::string::npos) {
                return true;
            }
        }
        return false;
    }
};

static void TestWorkingPluginsLoad() {
    Editor editor;
    for (const char* folder : {"geometry-utils", "shape-stamps"}) {
        PluginInfo info = editor.Info(folder);
        CHECK(info.running);
        CHECK(info.warnings.empty());
        for (const std::string& problem : info.problems) {
            std::fprintf(stderr, "  %s: %s\n", folder, problem.c_str());
        }
    }
    size_t stamps = 0;
    for (const PluginCommand& command : editor.runtime.Commands()) {
        stamps += command.pluginId == "shape-stamps";
    }
    CHECK(stamps == 5);
    CHECK(editor.Logged(PluginLogLevel::Info, "ready"));
}

static bool HasProblem(const PluginInfo& info, const std::string& part) {
    for (const std::string& problem : info.problems) {
        if (problem.find(part) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// Each broken-* folder, and the problem it's there to show. Adding a
// broken example without listing it here fails the test
static void TestEachBrokenPluginFailsForItsReason() {
    const std::map<std::string, std::vector<std::string>> expected = {
        // plugin.json
        {"broken-no-manifest", {"No plugin.json"}},
        {"broken-bad-json", {"Invalid JSON"}},
        {"broken-missing-fields",
         {"Missing \"name\"", "\"version\" must be a string"}},
        {"broken-bad-values",
         {"\"id\"", "\"version\"", "\"main\"", "\"homepage\""}},
        {"broken-api-too-new", {"Update TrackNote"}},
        // Dependencies
        {"broken-duplicate-a", {"also has the id \"broken-duplicate\""}},
        {"broken-duplicate-b", {"also has the id \"broken-duplicate\""}},
        {"broken-missing-dependency",
         {"Needs \"not-installed\", which isn't installed"}},
        {"broken-wrong-version",
         {"Needs \"geometry-utils\" >=2.0.0, but version 1.0.0"}},
        {"broken-loop-a", {"dependency loop"}},
        {"broken-loop-b", {"dependency loop"}},
        {"broken-needs-broken",
         {"Needs \"broken-lua-error\", which failed to load"}},
        // Lua
        {"broken-lua-error", {"main.lua:4:", "attempt to index a nil value"}},
        {"broken-missing-main", {"can't find start.lua"}},
        {"broken-sandbox", {"global 'io'"}},
        {"broken-load-timeout", {"ran longer than 200 ms"}},
        {"broken-out-of-memory", {"Used more than 32 MB of memory"}},
    };

    Editor editor;
    for (const auto& [folder, parts] : expected) {
        PluginInfo info = editor.Info(folder);
        CHECK(!info.running);
        for (const std::string& part : parts) {
            if (!HasProblem(info, part)) {
                std::fprintf(stderr, "  %s doesn't say: %s\n", folder.c_str(),
                             part.c_str());
                CHECK(false);
            }
        }
    }
    CHECK(!editor.Info("broken-missing-fields").warnings.empty());

    // Every broken example is listed above, or is broken-command
    for (const PluginInfo& info : editor.runtime.Plugins()) {
        std::string folder =
            std::filesystem::u8path(info.folder).filename().u8string();
        if (folder.rfind("broken-", 0) == 0 && folder != "broken-command" &&
            !expected.count(folder)) {
            std::fprintf(stderr, "  %s isn't checked\n", folder.c_str());
            CHECK(false);
        }
    }
}

// broken-command loads, and only fails when its commands run
static void TestBrokenCommands() {
    Editor editor;
    CHECK(editor.Info("broken-command").running);

    // An error is counted, and the plugin keeps running
    CHECK(!editor.Run("Throw an error", "broken-command"));
    CHECK(editor.host.ErrorCount("broken-command") == 1);
    CHECK(editor.host.LastError("broken-command").find("always fails") !=
          std::string::npos);
    CHECK(editor.Info("broken-command").running);

    // Running too long turns it off
    CHECK(!editor.Run("Run forever", "broken-command"));
    PluginInfo info = editor.Info("broken-command");
    CHECK(!info.running);
    CHECK(HasProblem(info, "ran longer than 100 ms"));
}

static void TestEachCommandIsOneUndoStep() {
    struct Stamp {
        const char* command;
        size_t strokes;
    };
    const Stamp stamps[] = {{"Stamp a star", 1},
                            {"Draw a hexagon", 1},
                            {"Draw a spiral", 1},
                            {"Draw a target", 3}};
    Editor editor;
    for (const Stamp& stamp : stamps) {
        size_t before = editor.Strokes();
        CHECK(editor.Run(stamp.command));
        CHECK(editor.Strokes() == before + stamp.strokes);
        editor.canvas.Undo();
        CHECK(editor.Strokes() == before);
        editor.canvas.Redo();
        CHECK(editor.Strokes() == before + stamp.strokes);
    }
    CHECK(editor.host.Entries().size() == 1); // only "ready", no errors
}

static void TestStampsGoInTheMiddleOfTheView() {
    Editor editor;
    CHECK(editor.Run("Stamp a star"));
    const Stroke& star = editor.canvas.GetStrokes().back();
    CHECK(star.shape.has_value());
    if (star.shape) {
        CHECK(star.shape->kind == ShapeKind::Star);
        CHECK(star.shape->x == 100 && star.shape->y == 200);
        CHECK(star.shape->filled);
        CHECK(star.shape->fillColor.r == 0xFA); // palette.gold
    }

    CHECK(editor.Run("Draw a hexagon"));
    const Stroke& hexagon = editor.canvas.GetStrokes().back();
    CHECK(hexagon.input.size() == 7); // 6 corners, closed
    CHECK(hexagon.input.front().x == hexagon.input.back().x);
    CHECK(hexagon.color.b == 0xEB); // palette.blue
}

static void TestOutlineTheSelection() {
    Editor editor;
    CHECK(!editor.Run("Outline the selection"));
    CHECK(editor.Logged(PluginLogLevel::Error, "select something"));
    CHECK(!editor.canvas.CanUndo()); // the failed command added nothing

    // Lasso around the hexagon
    CHECK(editor.Run("Draw a hexagon"));
    Canvas& canvas = editor.canvas;
    canvas.beginSelect({0, 100});
    canvas.dragSelect({200, 100});
    canvas.dragSelect({200, 300});
    canvas.dragSelect({0, 300});
    canvas.dragSelect({0, 100});
    canvas.endSelect();
    Rect bounds;
    CHECK(canvas.selectionBounds(bounds));

    CHECK(editor.Run("Outline the selection"));
    const Stroke& outline = canvas.GetStrokes().back();
    CHECK(outline.tool == Tool::Highlighter);
    CHECK(outline.input.size() == 5);
    CHECK(outline.input[0].x == bounds.x0 - 12);
    CHECK(outline.input[0].y == bounds.y0 - 12);
}

static void TestHiddenLayerAndNoNote() {
    Editor editor;
    editor.canvas.layers()[0].visible = false;
    CHECK(!editor.Run("Draw a hexagon"));
    CHECK(editor.Logged(PluginLogLevel::Error, "layer is hidden"));
    CHECK(editor.Strokes() == 0);

    editor.canvas.layers()[0].visible = true;
    editor.noteOpen = false;
    CHECK(!editor.Run("Draw a hexagon"));
    CHECK(editor.Logged(PluginLogLevel::Error, "open a note first"));
    CHECK(editor.Strokes() == 0);

    // Errors don't turn a plugin off, so it still works once a note is open
    editor.noteOpen = true;
    CHECK(editor.Run("Draw a hexagon"));
    CHECK(editor.Strokes() == 1);
}

// The installed plugins screen flags running plugins by these counts
static void TestErrorsAreCountedPerPlugin() {
    Editor editor;
    CanvasPluginHost& host = editor.host;
    CHECK(host.ErrorCount("shape-stamps") == 0);
    CHECK(host.LastError("shape-stamps").empty());

    CHECK(!editor.Run("Outline the selection"));
    editor.noteOpen = false;
    CHECK(!editor.Run("Draw a hexagon"));
    CHECK(host.ErrorCount("shape-stamps") == 2);
    CHECK(host.LastError("shape-stamps").find("open a note first") !=
          std::string::npos);
    CHECK(host.ErrorCount("geometry-utils") == 0);

    // A plugin that keeps working isn't turned off by its errors
    editor.noteOpen = true;
    CHECK(editor.Run("Draw a hexagon"));
    CHECK(host.ErrorCount("shape-stamps") == 2);
    CHECK(editor.Info("shape-stamps").running);

    // Counts outlive the log, which keeps only its newest entries
    for (size_t i = 0; i < CanvasPluginHost::kMaxLogEntries; i++) {
        host.Log("other", PluginLogLevel::Info, "filler");
    }
    CHECK(host.ErrorCount("shape-stamps") == 2);

    host.ClearLog();
    CHECK(host.ErrorCount("shape-stamps") == 0);
    CHECK(host.Entries().empty());
}

int main() {
    TestWorkingPluginsLoad();
    TestEachBrokenPluginFailsForItsReason();
    TestBrokenCommands();
    TestErrorsAreCountedPerPlugin();
    TestEachCommandIsOneUndoStep();
    TestStampsGoInTheMiddleOfTheView();
    TestOutlineTheSelection();
    TestHiddenLayerAndNoNote();
    return CheckResult("ExamplePluginsTests");
}
