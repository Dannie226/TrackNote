// The example plugins in plugins/examples, run against a real canvas
// through the app's plugin host

#include "./Check.hpp"
#include "Camera.hpp"
#include "editor/Canvas.hpp"
#include "plugins/CanvasPluginHost.hpp"
#include "plugins/PluginRuntime.hpp"

#include <string>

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
    PluginRuntime runtime{host};

    Editor() { runtime.LoadFolder(TRACKNOTE_EXAMPLE_PLUGINS); }

    size_t Strokes() const { return canvas.GetStrokes().size(); }
    bool Run(const char* name) {
        return runtime.RunCommand("shape-stamps", name);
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

static void TestBothPluginsLoad() {
    Editor editor;
    std::vector<PluginInfo> plugins = editor.runtime.Plugins();
    CHECK(plugins.size() == 2);
    for (const PluginInfo& info : plugins) {
        CHECK(info.running);
        CHECK(info.warnings.empty());
        for (const std::string& problem : info.problems) {
            std::fprintf(stderr, "  %s: %s\n", info.folder.c_str(),
                         problem.c_str());
        }
    }
    CHECK(editor.runtime.Commands().size() == 5);
    CHECK(editor.Logged(PluginLogLevel::Info, "ready"));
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

int main() {
    TestBothPluginsLoad();
    TestEachCommandIsOneUndoStep();
    TestStampsGoInTheMiddleOfTheView();
    TestOutlineTheSelection();
    TestHiddenLayerAndNoNote();
    return CheckResult("ExamplePluginsTests");
}
