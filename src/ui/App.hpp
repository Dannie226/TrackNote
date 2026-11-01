#pragma once

#include "abstrack/Launcher.hpp"
#include "editor/Canvas.hpp"
#include "files/export/ExportController.hpp"
#include "files/import/ImportController.hpp"
#include "input/InputManager.h"
#include "library/Library.hpp"
#include "plugins/CanvasPluginHost.hpp"
#include "plugins/PluginImporter.hpp"
#include "plugins/PluginRuntime.hpp"
#include "tools/ColorOptions.hpp"
#include "ui/Shortcuts.hpp"
#include "ui/Theme.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

enum class Screen : uint8_t { Library, Editor, Marketplace, Plugins };

struct LibraryUi {
    LibraryQuery query;
    char search[128] = "";
    bool grid = true;
    char newFolderName[64] = "";
    bool newFolderError = false;
    char notesFolder[512] = "";
    std::string notesFolderError;
};

// What the editor toolbar controls
struct EditorUi {
    Tool tool = Tool::Pen;
    Color color = Color(0x1F2937);
    float width = 4.0f;
    bool showCue = false;  // cue mode: practice in red, nothing is kept
    bool trackpad = false; // absolute drawing mode: the pad maps to the canvas
    // Part of the pad that maps onto the canvas in absolute mode, as
    // fractions of the pad. Set in the trackpad area window
    Area trackpadArea = {0.5f, 0.5f, 1.0f, 1.0f};
    float trackpadRotation = 0.0f;
    bool trackpadAreaLocked = false; // keeps the canvas's aspect ratio
    bool showTrackpadArea = false;
    bool trackpadAreaCollapsed = false; // as of the last frame it was drawn
    bool expandTrackpadArea = false;    // uncollapse and focus it next frame
    abstrack::HotkeyEditor shortcuts = MakeShortcuts();
    bool showShortcuts = false;
    float headerWidth = 0.0f; // right-aligned header buttons, last frame
    bool showHistory = false; // the undo tree window
    char newTag[64] = "";
    bool renaming = false; // the title is a text field
    char titleEdit[128] = "";
    std::string renameError;
    std::string saveError; // why the last save failed, if it did
    DrawKeyMode drawKey = DrawKeyMode::Off;
    bool drawKeyOn = false; // toggle mode: drawing until the next press
    bool shapeTool = false;
    bool selectTool = false; // moves imported images instead of drawing
    bool showShapes = false;
    ShapeParams shape = {ShapeKind::Rectangle, 200.0f, 200.0f};
    bool shapeColor = false;   // off draws the border in the ink color
    bool placingShape = false; // the shape follows the mouse until a click
    RecentColors recentColors;
    std::map<std::string, Canvas> canvases; // by note id, kept until exit
    Camera camera = Camera(Vector2(), Vector2(1.0, 1.0));
    // The note the camera is showing and the canvas size it was fitted
    // to, so it only resets when the note changes and keeps its zoom
    // when the canvas is resized
    std::string cameraNoteId;
    Vector2 cameraCanvas = Vector2(0, 0);
    Canvas cueCanvas; // cue mode strokes, cleared when cue mode ends
    std::optional<InputPoint> lastTouch; // canvas coordinates

    ScreenRect canvasRect; // where the canvas was drawn this frame
    ExportController exporter;
    char exportPath[512] = "";
    ImportController importer;
    char importPath[512] = "";

    bool showLayers = true;       // the Pages and layers window

    bool showPluginCommands = false; // the Plugin commands window
    char pluginFilter[64] = "";
    std::string pluginError; // why the last plugin command failed
    double pageToastUntil = 0;    // show "Page N of M" until this time
    int stripPage = -1; // page the previews were scrolled to last frame

};

struct MarketplaceUi {
    char search[128] = "";
    int category = 0;
    // The catalog is still a mock with no server, so its installs only
    // last until exit. Installed plugins are real, in App::plugins
    std::map<std::string, bool> installed; // by catalog id

    /*
     * Where the download step plugs in. Given a plugin's id from the
     * listing, it downloads the plugin and fills in download (the bytes
     * and the listing's id, version and SHA-256, see DownloadedPlugin),
     * or returns false with why it failed. It keeps nothing on failure,
     * so a failed or partial download is simply dropped. The app then
     * checks the download, installs it and loads it (App::ImportPlugin).
     * Empty until the server is connected, and Get only marks the mock
     * plugin installed
     */
    std::function<bool(const std::string& id, DownloadedPlugin& download,
                       std::string& error)>
        fetchPlugin;

    // Why the last install failed, shown on the marketplace screen.
    // Nothing was installed. Empty when there's nothing to show
    std::string installError;
    // The plugin installed, but it isn't running, and why
    std::string installWarning;
};

// The installed plugins screen
struct PluginsUi {
    bool attentionOnly = false; // only plugins with errors or problems
    std::string folderError;    // why Open folder didn't work
};

/*
 * State shared by every screen. Each screen is drawn by its own
 * function so screens stay independent of each other
 */
struct App {
    /*
     * An empty folder shows the sample notes
     */
    explicit App(const std::string& notesFolder);

    Fonts fonts;
    std::unique_ptr<NoteSource> source;
    Library library;

    Screen screen = Screen::Library;
    std::string openNoteId;
    LibraryUi libraryUi;
    EditorUi editorUi;
    MarketplaceUi marketplaceUi;
    PluginsUi pluginsUi;

    // Mouse and trackpad strokes, from every backend main adds
    InputManager input;

    // The absolute tracking app, opened from the editor
    TrackingAppLauncher trackingApp;

    int64_t now = 0; // unix seconds, refreshed every frame

    // Installed plugins, loaded from pluginsFolder (PluginFormat.md).
    // The host comes first so it outlives the runtime that uses it
    std::string pluginsFolder;
    CanvasPluginHost pluginHost;
    PluginRuntime plugins;
    std::set<std::string> installedPluginIds; // of the plugins in the folder

    /*
     * The first open in a session reads the note from its source. After
     * that the canvas stays in memory, so undo reaches past saves until
     * the app closes
     */
    void OpenNote(const std::string& id);

    /*
     * Writes the open note's tree to its source. Returns false, with
     * editorUi.saveError set, if it can't
     */
    bool SaveOpenNote();

    /*
     * Renames the open note and moves what's keyed by its id. Returns
     * false, with editorUi.renameError set, if the title can't be used
     */
    bool RenameOpenNote(const std::string& title);

    /*
     * Returns false and keeps the current notes if the folder
     * doesn't exist
     */
    bool UseNotesFolder(const std::string& path);
    void UseSampleNotes();

    /*
     * Unloads the plugins and loads them again from the plugins folder,
     * making the folder if it's missing
     */
    void LoadPlugins();

    /*
     * Installs a plugin the marketplace downloaded, and loads it, so it
     * works straight away without Reload. The download is checked first
     * (PluginIntegrity.hpp): a corrupted, tampered or invalid one is
     * discarded and nothing is installed. Returns false, with
     * marketplaceUi.installError set, when that happens or the plugin is
     * already installed. Returns true once it's installed, even if it
     * then can't run, say because a plugin it needs isn't installed:
     * marketplaceUi.installWarning says why, and the Installed Plugins
     * screen shows it too
     */
    bool ImportPlugin(const DownloadedPlugin& download);

    // True when a plugin with this id is in the plugins folder, running
    // or not. Updated by LoadPlugins
    bool HasPlugin(const std::string& id) const;

    // The open note's canvas, or null when no note is open
    Canvas* OpenCanvas();

    /*
     * Draws the whole window for this frame
     */
    void Frame();
};

void DrawLibraryScreen(App& app);
void DrawEditorScreen(App& app);
void DrawMarketplaceScreen(App& app);
void DrawPluginsScreen(App& app);

/*
 * How many plugins need a look: running ones that have logged errors,
 * and ones that aren't running. Shown on the sidebar
 */
int PluginsNeedingAttention(const App& app);
void DrawSidebar(App& app, float width);
