#pragma once

#include "abstrack/Launcher.hpp"
#include "editor/Canvas.hpp"
#include "files/export/ExportController.hpp"
#include "files/import/ImportController.hpp"
#include "input/InputManager.h"
#include "library/Library.hpp"
#include "market/PluginListing.hpp"
#include "server/Server.hpp"
#include "tools/ColorOptions.hpp"
#include "ui/ShareDialog.hpp"
#include "ui/Shortcuts.hpp"
#include "ui/Theme.hpp"

#include <cstdint>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <string>

enum class Screen : uint8_t { Library, Editor, Marketplace, Settings };

// Notes shared with the user, as the server last listed them
struct SharedFetch {
    std::vector<NoteSummary> notes;
    std::string error;
};

struct LibraryUi {
    LibraryQuery query;
    char search[128] = "";
    bool grid = true;
    char newFolderName[64] = "";
    bool newFolderError = false;
    char notesFolder[512] = "";
    std::string notesFolderError;
    bool refreshShared = true; // ask the server for Shared with Me again
    std::future<SharedFetch> sharedFetch;
    std::string sharedError;
};

// The text box being typed in, if index isn't -1
struct TextEdit {
    std::string noteId;
    int page = 0;
    int index = -1;
    int selected = -1;    // picked with Select, or under the Text tool
    int resizing = 0;     // the selected box's side being dragged, -1 or 1
    int pressed = -1;     // the box the Text tool is down on, on this page
    bool dragged = false; // that press moved the box, so it isn't edited
    TextBox before;       // the box when the edit or drag began, for undo
    char buffer[4096] = "";
    bool focus = false;      // give the field the keyboard next frame
    bool caretToEnd = false; // put the caret after the text when it opens
    int serial = 0;          // counts edits, for the field's id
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
    ShareUi sharing;
    TextEdit textEdit;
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
    double pageToastUntil = 0;    // show "Page N of M" until this time
    int stripPage = -1; // page the previews were scrolled to last frame
    bool quickView = false; // every page at once
    char jumpTo[8] = "";    // a page number typed in quick view
    bool readMode = false;  // the pad only reads: one finger drags the view
    std::string jumpError;

};

// Plugins are a backlog story, so installs only last until exit
struct PluginFetch {
    std::vector<PluginListing> listings;
    std::string error;
};

struct MarketplaceUi {
    char search[128] = "";
    int category = 0;
    std::map<std::string, bool> installed; // by plugin id
    // Samples until the server's list comes, asked for once per run
    std::vector<PluginListing> listings = SampleListings();
    bool fromServer = false;
    bool asked = false;
    std::future<PluginFetch> fetch;
    std::string error;
};

// What the server said about the account
struct AccountFetch {
    std::string email;
    bool hasPassword = true;
    std::string error;
};

// Account settings. Changes are checked here, then sent once the app
// signs in to the server
struct AccountUi {
    std::string email; // empty until the server sends the account
    bool hasPassword = true;
    bool refresh = true; // ask the server for the account again
    std::future<AccountFetch> fetch;
    std::string loadError;
    char currentPassword[64] = "";
    char newPassword[64] = "";
    char confirmPassword[64] = "";
    std::string passwordStatus;
    bool passwordError = false;
    std::future<std::string> passwordSending; // why it failed, if it did
    char deleteConfirm[128] = ""; // the email, typed again
    std::string deleteStatus;
    bool deleteError = false;
    std::future<std::string> deleteSending; // why it failed, if it did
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
    AccountUi accountUi;

    // Requests to the server, empty until the app signs in
    ServerClient server;

    // Mouse and trackpad strokes, from every backend main adds
    InputManager input;

    // The absolute tracking app, opened from the editor
    TrackingAppLauncher trackingApp;

    int64_t now = 0; // unix seconds, refreshed every frame

    /*
     * The account's email once the server sent it, else the notes' user
     */
    std::string UserName() const;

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
     * Draws the whole window for this frame
     */
    void Frame();
};

void DrawLibraryScreen(App& app);
void DrawEditorScreen(App& app);
void DrawMarketplaceScreen(App& app);
void DrawSidebar(App& app, float width);
void DrawSettingsScreen(App& app);

/*
 * Asks the server for the account once signed in, and fills accountUi
 * when it answers. Called every frame
 */
void UpdateAccount(App& app);
