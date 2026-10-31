#pragma once

#include "abstrack/Launcher.hpp"
#include "editor/Canvas.hpp"
#include "files/export/ExportController.hpp"
#include "files/import/ImportController.hpp"
#include "input/InputManager.h"
#include "library/Library.hpp"
#include "tools/ColorOptions.hpp"
#include "ui/Shortcuts.hpp"
#include "ui/Theme.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

enum class Screen : uint8_t { Login, Library, Editor, Marketplace };

// different providers oa
enum class OAuthProvider : uint8_t { Google, Microsoft, Apple, Count };

struct LoginUi {
    char username[64] = "";
    char password[64] = "";
    std::string error;
    // provider icons loaded on the first frame. 0 if a
    // logo couldn't be loaded.
    uint32_t providerIcons[static_cast<int>(OAuthProvider::Count)] = {};
    uint32_t logo = 0; // the TrackNote wordmark, 0 if it couldn't be loaded
    bool iconsLoaded = false;
};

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
    double pageToastUntil = 0;    // show "Page N of M" until this time
    int stripPage = -1; // page the previews were scrolled to last frame

};

// Plugins are a backlog story, so installs only last until exit
struct MarketplaceUi {
    char search[128] = "";
    int category = 0;
    std::map<std::string, bool> installed; // by plugin id
};

/*
 * The signed-in user's session token. Kept in memory only, wiped when
 * cleared. Safe to use from the autosave thread as well as the UI thread
 */
class Session {
public:
    Session() = default;
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    bool Active() const;

    // Takes the token (wiping any previous one). An empty token clears
    void Set(std::string&& token);

    // Wipes the token. The server still has to invalidate it on logout
    void Clear();

    // Appends "Authorization: Bearer <token>" to out. False if signed out.
    // Builds the header here so the token never has to be copied around
    bool AuthHeader(std::string& out) const;

private:
    mutable std::mutex mutex_;
    std::string token_;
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

    Screen screen = Screen::Login;
    std::string openNoteId;
    LoginUi loginUi;
    Session session;
    LibraryUi libraryUi;
    EditorUi editorUi;
    MarketplaceUi marketplaceUi;

    // Mouse and trackpad strokes, from every backend main adds
    InputManager input;

    // The absolute tracking app, opened from the editor
    TrackingAppLauncher trackingApp;

    int64_t now = 0; // unix seconds, refreshed every frame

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
     * Unused
     */
    bool Register();

    /*
     * Currently goes to library if both fields are filled. Returns false,
     * with loginUi.error set, if they aren't
     */
    bool LogIn();

    /*
     * Wipes the session and returns to the login screen
     */
    void LogOut();

    /*
     * Starts signing in with a providers account. Not implemented 
     * buttons do nothing rn
     */
    void LogInWith(OAuthProvider provider);

    /*
     * Draws the whole window for this frame
     */
    void Frame();
};

struct HttpResponse {
    long status = 0;
    std::string body;
    std::string error;
};

// GET and POST over https only. They return false, with out.error set, if
// the request couldn't be completed. True means the server answered, so
// check out.status. POST sends body as given and doesn't copy it
// Pass a session to send its token as a bearer header
bool HttpsGet(const std::string& url, HttpResponse& out, const Session* session = nullptr);
bool HttpsPost(const std::string& url, const std::string& body, HttpResponse& out,
               const Session* session = nullptr);

void DrawLoginScreen(App& app);
void DrawLibraryScreen(App& app);
void DrawEditorScreen(App& app);
void DrawMarketplaceScreen(App& app);
void DrawSidebar(App& app, float width);
