#pragma once

#include "abstrack/Launcher.hpp"
#include "account/Collaboration.hpp"
#include "auth/Auth.hpp"
#include "auth/CollaborationSession.hpp"
#include "auth/ProviderLogin.hpp"
#include "docs/highlight.hpp"
#include "editor/Canvas.hpp"
#include "files/export/ExportController.hpp"
#include "files/import/ImportController.hpp"
#include "input/InputManager.h"
#include "library/Library.hpp"
#include "market/PluginListing.hpp"
#include "plugins/CanvasPluginHost.hpp"
#include "plugins/PluginImporter.hpp"
#include "plugins/PluginRuntime.hpp"
#include "server/Server.hpp"
#include "tools/ColorOptions.hpp"
#include "ui/CommentsUi.hpp"
#include "ui/ShareDialog.hpp"
#include "ui/Shortcuts.hpp"
#include "ui/Theme.hpp"

#include <cstdint>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

enum class Screen : uint8_t {
    Login,
    Library,
    Editor,
    Marketplace,
    Plugins,
    Manual,
    Settings
};

struct LoginUi {
    char username[64] = "";
    char password[64] = "";
    std::string error;
    std::string notice; // good news, like "confirmation email sent"
    bool registering =
        false; // the card creates an account instead of logging in
    // provider icons loaded on the first frame. 0 if a
    // logo couldn't be loaded.
    uint32_t providerIcons[static_cast<int>(OAuthProvider::Count)] = {};
    uint32_t logo = 0; // the TrackNote wordmark, 0 if it couldn't be loaded
    bool iconsLoaded = false;
};

// Notes shared with the user and the user's own cloud notes, as the
// server last listed them
struct SharedFetch {
    std::vector<NoteSummary> notes;
    std::vector<std::string> ownFiles;
    std::string error;
};

struct CopyUi {
    enum class Kind { Local, Owned, Shared, Public } kind = Kind::Local;
    bool open = false;
    bool cloudNotice = false;
    std::string sourceId, file, owner, folder;
    char name[256] = "";
    char publicLink[512] = "";
    std::string error, notice;
    std::future<std::string> task;
    uint64_t session = 0;
};

struct LibraryUi {
    CopyUi copying;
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

    // The note the delete dialog asks about, and whether it's about its
    // cloud copy. openDeleteDialog opens it next frame
    std::string deleteNoteId;
    bool deleteFromCloud = false;
    bool openDeleteDialog = false;
    // A cloud delete the server hasn't answered, by the note's name there
    std::future<std::string> cloudDelete;
    std::string cloudDeleteFile;
    std::string deleteError;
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
    // The collaboration connection is scoped to the open editor.
    std::unique_ptr<CollaborationSession> collaboration;
    std::unique_ptr<Canvas> collaborationBase;
    std::vector<std::string> collaborationShown;
    size_t collaborationSavedChunks = 0;
    bool collaborationResetPending = false;
    bool collaborationInitialized = false;
    bool collaborationReplayNeeded = false;
    std::future<std::pair<std::string, std::string>> collaborationDownload;
    enum class CollaborationSave {
        Idle,
        DrainLocal,
        Pause,
        DrainServer,
        Upload
    };
    CollaborationSave collaborationSave = CollaborationSave::Idle;
    std::future<std::string> collaborationPauseTask;
    std::future<CollaborationUpload> collaborationUploadTask;
    ServerClient collaborationSaveClient;
    std::unique_ptr<Canvas> collaborationSaveSnapshot;
    size_t collaborationSaveBoundary = 0;
    std::shared_ptr<uint64_t> collaborationPauseCount;
    std::chrono::steady_clock::time_point collaborationDeadline;
    bool collaborationSaveAndEnd = false;
    bool collaborationSaveAndExit = false;
    bool collaborationLeaving = false;
    bool collaborationLeaveToLibrary = false;
    bool collaborationBusy() const {
        return collaborationTask.valid() || collaborationDownload.valid() ||
               collaborationLeaving ||
               collaborationSave != CollaborationSave::Idle;
    }
    std::future<std::string> collaborationTask;
    std::string collaborationFile;
    std::string collaborationOwner;
    std::string collaborationError;
    bool collaborationOwned = false;
    bool collaborationStarting = false;
    bool collaborationEnding = false;
    bool collaborationExit = false;
    bool collaborationConfirmExit = false;
    std::set<std::string> collaborationRejoin;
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
    // A save to the cloud the server hasn't answered yet, and how the
    // last one for cloudNoteId went
    std::future<std::string> cloudSaving;
    std::string cloudNoteId;
    SharedRef<UndoTree::Node> cloudChange; // the change that was sent
    std::string cloudError;
    bool cloudSaved = false;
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

    CommentUi comments; // placing, reading and listing comments

    bool showLayers = true; // the Pages and layers window

    bool showPluginCommands = false; // the Plugin commands window
    char pluginFilter[64] = "";
    std::string pluginError;   // why the last plugin command failed
    double pageToastUntil = 0; // show "Page N of M" until this time
    int stripPage = -1;        // page the previews were scrolled to last frame
    bool quickView = false;    // every page at once
    char jumpTo[8] = "";       // a page number typed in quick view
    bool readMode = false;     // the pad only reads: one finger drags the view
    bool mousePanning = false; // a middle button drag is moving the view
    std::string jumpError;
};

struct PluginDownload {
    DownloadedPlugin plugin;
    std::string error;
};

struct PluginFetch {
    std::vector<PluginListing> listings;
    std::string error;
};

struct MarketplaceUi {
    char search[128] = "";
    int category = 0;
    // Listings marked installed without a download step only last until
    // exit. Installed plugins are real, in App::plugins
    std::map<std::string, bool> installed; // by plugin id
    // Samples until the server's list comes, asked for once per run
    std::vector<PluginListing> listings = SampleListings();
    bool fromServer = false;
    bool asked = false;
    std::future<PluginFetch> fetch;
    std::string error;
    // A plugin download the server hasn't finished
    std::future<PluginDownload> downloading;
    std::string downloadingId;

    /*
     * Where the download step plugs in. Given a plugin's id from the
     * listing, it downloads the plugin and fills in download (the bytes
     * and the listing's id, version and SHA-256, see DownloadedPlugin),
     * or returns false with why it failed. It keeps nothing on failure,
     * so a failed or partial download is simply dropped. The app then
     * checks the download, installs it and loads it (App::ImportPlugin).
     * The server's plugins don't use it, they're downloaded with
     * DownloadPlugin (market/PluginTransfer.hpp). Without it, Get only
     * marks a sample listing installed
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
    // A plugin being shared on the market, and how the last share went
    std::future<std::string> sharing;
    std::string sharingId;
    std::string shareMessage;
    bool shareFailed = false;
};

struct ManualUi {
    enum LineType { Header1, Header2, Header3, NormalText };

    struct LineEntry {
        LineType type;
        std::string_view line;
    };

    std::vector<LineEntry> lines;
    std::string text;
    std::vector<size_t> suffixArray;
    std::vector<size_t> searchIndices;
    size_t searchLen;
    char searchBuf[256];
    size_t searchIndex = 0;
    bool shouldScroll = false;
    bool shouldFocusSearch = false;
    std::vector<std::string> manuals;
    std::string manualName;

    TextHighlighter highlighter;
    //     std::vector<LineEntry> lines;
    //     std::string text;
    //     std::vector<size_t> suffixArray;
    //     TextHighlighter highlighter;

    ManualUi() { memset(searchBuf, 0, sizeof(searchBuf)); }

    void Clear() {
        lines.clear();
        text.clear();
        suffixArray.clear();
        searchIndices.clear();
        searchLen = 0;
        memset(searchBuf, 0, sizeof(searchBuf));
        searchIndex = 0;
        shouldScroll = false;
        shouldFocusSearch = false;
        manualName.clear();
        highlighter.Clear();
    }

    void ClearManualDirectory() { manuals.clear(); }
};

// What the server said about the account
struct AccountFetch {
    std::string email;
    bool hasPassword = true;
    std::string error;
};

// A shared note's file, downloaded to open it
struct NoteDownload {
    std::string id;
    std::string bytes;
    std::string error;
    bool own = false; // the user's own cloud note, saved on this device
};

// Account settings. Changes are checked here, then sent once the app
// signs in to the server
// How a step of changing the email went
struct EmailChange {
    enum Step { Nothing, CodeSent, EmailChanged, LoginChanged };
    Step reached = Nothing;
    std::string error; // why the next step failed, if it did
};

struct AccountUi {
    std::string email; // empty until the server sends the account
    // What was typed to log in, shown until the server sends the account so
    // the name doesn't fall back to the device's user
    std::string loginName;
    bool hasPassword = true;
    bool refresh = true; // ask the server for the account again
    std::future<AccountFetch> fetch;
    std::string loadError;
    // Changing the email: a code is sent to the new one, then pasted here
    // with the password, which changes the login to it too
    char newEmail[128] = "";
    char emailCode[512] = ""; // the server's codes are 342 characters
    char emailPassword[64] = "";
    bool emailCodeSent = false;
    // The email changed but the login didn't, so only that is tried again
    bool loginBehind = false;
    std::string changedEmail;
    std::string emailStatus;
    bool emailError = false;
    std::future<EmailChange> emailSending;
    char currentPassword[64] = "";
    char newPassword[64] = "";
    char confirmPassword[64] = "";
    std::string passwordStatus;
    bool passwordError = false;
    std::future<std::string> passwordSending; // why it failed, if it did
    char deleteConfirm[128] = "";             // the email, typed again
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

    Screen screen = Screen::Login;
    std::string openNoteId;
    LoginUi loginUi;
    Session session;
    ProviderLogin providerLogin; // "Continue with ..." sign-in, if running
    LibraryUi libraryUi;
    EditorUi editorUi;
    MarketplaceUi marketplaceUi;
    PluginsUi pluginsUi;
    ManualUi manualUi;
    AccountUi accountUi;

    // Requests to the server, empty until the app signs in
    ServerClient server;
    uint64_t sessionGeneration = 0;
    // A shared note on its way, opened once it's read
    std::future<NoteDownload> download;
    std::string downloadError;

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
     * The account's email once the server sent it, else the notes' user
     */
    std::string UserName() const;

    /*
     * The first open in a session reads the note from its source. After
     * that the canvas stays in memory, so undo reaches past saves until
     * the app closes. A shared note is downloaded first, and opens once
     * the library has read it
     */
    void OpenNote(const std::string& id);
    void BeginCollaboration();
    void ConnectCollaboration();
    void CloseCollaboration();
    bool SaveCollaboration(bool end = false, bool exit = false);
    void UpdateCollaborationSave();
    void FinishCollaborationSave(std::string error);
    void LeaveEditor();
    void BindCollaborationChanges();
    void UnbindCollaborationChanges();
    void EndEditorCollaboration(bool exitNote);
    void UpdateEditorCollaboration();

    /*
     * Removes a note from this device, and what's open of it. A copy in
     * the cloud stays. False if it couldn't be removed
     */
    bool DeleteLocalNote(const std::string& id);

    /*
     * Deletes the user's cloud copy of a note in the background. The
     * note on this device stays. False, with libraryUi.deleteError set,
     * if it couldn't start
     */
    bool DeleteCloudCopy(const std::string& id);

    /*
     * Called every frame in the library. Shows how the cloud delete went
     * once the server answers
     */
    void FinishCloudDelete();

    /*
     * Writes the open note's tree to its source. Returns false, with
     * editorUi.saveError set, if it can't
     */
    bool SaveOpenNote();

    /*
     * Saves the open note to the cloud in the background, once signed in.
     * The user's own notes are saved on disk first, so a failed upload
     * keeps the local copy. A note shared with them goes back to its
     * owner's account. False, with editorUi.cloudError set, if it
     * couldn't start
     */
    bool SaveOpenNoteToCloud();

    /*
     * Called every frame in the editor. Shows how the upload went once
     * the server answers
     */
    void FinishCloudSave();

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
     * Creates an account from the login fields. On success loginUi.notice
     * says what to do next and the card goes back to logging in. Returns
     * false, with loginUi.error set, if it can't
     */
    bool Register();

    /*
     * Currently goes to library if both fields are filled. Returns false,
     * with loginUi.error set, if they aren't
     */
    bool LogIn();

    /*
     * Wipes the session, asks the server to revoke it in the background,
     * and returns to the login screen. Frame() also calls this if a request
     * got a 401, with loginUi.error saying the session expired
     */
    void LogOut();

    /*
     * Starts signing in, or making an account, with a provider's account
     * in the browser. The login screen shows how it's going and has a
     * cancel button. Only Google is on the server so far, the others
     * show an error
     */
    void LogInWith(OAuthProvider provider, OidcIntent intent);

    /*
     * Called every frame on the login screen. Goes to the library once a
     * provider sign-in has set the session, or shows why it failed
     */
    void PollProviderLogin();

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

void DrawLoginScreen(App& app);
void DrawLibraryScreen(App& app);
void DrawEditorScreen(App& app);
void DrawMarketplaceScreen(App& app);
void DrawPluginsScreen(App& app);
void DrawManualScreen(App& app);

/*
 * How many plugins need a look: running ones that have logged errors,
 * and ones that aren't running. Shown on the sidebar
 */
int PluginsNeedingAttention(const App& app);
void DrawSidebar(App& app, float width);
void DrawSettingsScreen(App& app);

/*
 * Asks the server for the account once signed in, and fills accountUi
 * when it answers. Called every frame
 */
void UpdateAccount(App& app);
