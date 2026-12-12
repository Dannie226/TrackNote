#pragma once

#include "abstrack/Launcher.hpp"
#include "account/Collaboration.hpp"
#include "auth/Auth.hpp"
#include "auth/CollaborationSession.hpp"
#include "auth/ProviderLogin.hpp"
#include "docs/highlight.hpp"
#include "editor/Autosave.hpp"
#include "editor/Canvas.hpp"
#include "editor/Overlay.hpp"
#include "editor/SaveRules.hpp"
#include "editor/ViewZoom.hpp"
#include "files/export/ExportController.hpp"
#include "files/import/ImportController.hpp"
#include "input/InputManager.h"
#include "library/Library.hpp"
#include "market/PluginListing.hpp"
#include "plugins/CanvasPluginHost.hpp"
#include "plugins/PluginImporter.hpp"
#include "plugins/PluginRuntime.hpp"
#include "recovery/RecoveryStore.hpp"
#include "recovery/RestoreRules.hpp"
#include "server/Server.hpp"
#include "settings/AppSettings.hpp"
#include "settings/SettingsFile.hpp"
#include "templates/Templates.hpp"
#include "tools/ColorOptions.hpp"
#include "ui/CommentsUi.hpp"
#include "ui/ShareDialog.hpp"
#include "ui/Shortcuts.hpp"
#include "ui/TemplatePicker.hpp"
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
    Settings,
    Account, // profile, password and account deletion
};

// The tabs on the Settings screen, in the order they're shown
enum class SettingsTab : uint8_t {
    Saving,
    Shortcuts,
    Trackpad,
    Appearance,
    Phone
};

struct SettingsUi {
    SettingsTab tab = SettingsTab::Saving; // the tab that's showing
    bool jump = false; // select tab next frame, set by OpenSettings
};

// Asking whether to save before the editor goes back to the library
// (with the setting on) or before the app closes
enum class SavePromptReason : uint8_t { None, Library, Quit };

struct SavePromptUi {
    SavePromptReason reason = SavePromptReason::None; // None: not showing
    std::vector<std::string> noteIds; // the unsaved notes it asks about
    // After Save: shared notes still to send, one at a time, and the one
    // being sent now
    std::vector<std::string> uploads;
    std::string uploading;
    bool saving = false;
    std::string error; // why some notes weren't saved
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
    // The same with black drawn white, for the dark theme's card
    uint32_t providerIconsWhite[static_cast<int>(OAuthProvider::Count)] = {};
    uint32_t logoWhite = 0;
    bool iconsLoaded = false;
};

// Notes shared with the user and the user's own cloud notes, as the
// server last listed them
struct SharedFetch {
    std::vector<NoteSummary> notes;
    std::vector<std::string> ownFiles;
    NoteCopySources copySources;
    std::string error;
};

struct CopyUi {
    enum class Kind { Local, Owned, Shared, Public } kind = Kind::Local;
    enum class Destination {
        Local,
        Cloud,
        Both
    } destination = Destination::Local;
    struct Result {
        std::string error;
        std::string localFile;
        std::string bytes;
        bool cloudCreated = false;
    };
    bool open = false;
    bool cloudNotice = false;
    std::string sourceId, file, folder;
    char name[256] = "";
    char publicLink[512] = "";
    std::string error, notice;
    std::future<Result> task;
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
    // fractions of the pad. Set in the Settings window's Trackpad tab
    Area trackpadArea = {0.5f, 0.5f, 1.0f, 1.0f};
    float trackpadRotation = 0.0f;
    bool trackpadAreaLocked = false; // keeps the canvas's aspect ratio
    abstrack::HotkeyEditor shortcuts = MakeShortcuts();
    // The floating Settings window, with the Settings screen's tabs
    bool showSettings = false;
    bool settingsCollapsed = false; // as of the last frame it was drawn
    bool focusSettings = false;     // uncollapse and focus it next frame
    SettingsUi settingsWindow;      // its tab, apart from the screen's
    float headerWidth = 0.0f;       // right-aligned header buttons, last frame
    // The bars keep their full layout in a narrow window and scroll
    // instead. They end at barsRight, the window's edge or past it to fit
    // what the rows needed last frame (barsNeed), with this gap between
    // the left and right groups
    static constexpr float kBarsGap = 32.0f;
    float barsRight = 0.0f;
    float barsNeed = 0.0f;
    bool showHistory = false; // the undo tree window
    ShareUi sharing;
    TextEdit textEdit;
    char newTag[64] = "";
    bool renaming = false; // the title is a text field
    char titleEdit[128] = "";
    std::string renameError;
    std::string saveError;  // why the last save failed, if it did
    bool autosaved = false; // the last save to disk was an autosave
    // A save to the cloud the server hasn't answered yet, and how the
    // last one for cloudNoteId went
    std::future<std::string> cloudSaving;
    std::string cloudNoteId;
    SharedRef<UndoTree::Node> cloudChange; // the change that was sent
    NoteVersion cloudSending;              // the whole version that was sent
    std::string cloudError;
    bool cloudSaved = false;
    // The upload in flight, or the last one, was started by cloud autosave
    bool cloudAutosaving = false;
    // Autosave follows the open note: when it should be saved to this
    // device and to the cloud (see AutosaveTimer and App::UpdateAutosave)
    std::string autosaveNoteId;
    AutosaveTimer localAutosave;
    AutosaveTimer cloudAutosave;
    NoteVersion cloudVersion; // autosaveNoteId as of its last upload
    // When the open note's recovery copy is written, the same way
    AutosaveTimer recoveryTimer;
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
    // Where jumps like a zoom to a selection left the view, for Previous
    // view. Cleared when another note opens
    ViewHistory viewHistory;
    Canvas cueCanvas; // cue mode strokes, cleared when cue mode ends
    // The screen overlay is up and reading the input, so the note under
    // it doesn't draw too
    bool inputToOverlay = false;
    std::optional<InputPoint> lastTouch; // canvas coordinates

    ScreenRect canvasRect; // where the canvas was drawn this frame
    ExportController exporter;
    char exportPath[512] = "";
    ImportController importer;
    char importPath[512] = "";

    CommentUi comments; // placing, reading and listing comments

    bool showLayers = false; // the Pages and layers window

    bool showPluginCommands = false; // the Plugin commands window
    char pluginFilter[64] = "";
    std::string pluginError;   // why the last plugin command failed
    double pageToastUntil = 0; // show "Page N of M" until this time
    int stripPage = -1;        // page the previews were scrolled to last frame
    bool quickView = false;    // every page at once
    char jumpTo[8] = "";       // a page number typed in quick view
    bool readMode = false;     // the pad only reads: one finger drags the view
    bool mousePanning = false; // a middle button drag is moving the view
    // When a finger was last on the touchpad, ImGui seconds. The pad's own
    // scroll comes in as wheel turns too, so the wheel waits after it
    double padTouchedAt = -1.0;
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
    std::vector<std::pair<size_t, std::string>> manuals;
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

// The see-through layer over the screen (ScreenOverlay). Its drawing is
// in screen pixels and stays until it's cleared or the app closes
struct OverlayUi : OverlayState {
    // Why the overlay's key only works in TrackNote, empty when it works
    // in every app. Set by ScreenOverlay
    std::string keyProblem;
    // How the last Save as note went, shown under the toolbar
    std::string saveMessage;
    bool saveFailed = false;
    std::string savedNoteId; // the note it made, to open it from there
    // Relative mode: whether the pointer was drawing last frame, and where
    bool pressing = false;
    InputPoint lastPoint = {0, 0};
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

// What the phone touchpad listens on, for the Phone tab in settings. main
// fills it in once the listener starts. Not available where there's no
// phone input (only Linux has it so far), or when the port was taken
struct PhoneLink {
    bool available = false;
    std::string error; // why it isn't available, shown in place of the code
    std::string token; // the pairing code
    uint16_t port = 0;
    std::function<bool()> connected; // a phone is paired right now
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
    // Writes settings changed since the last write
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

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
    AppSettings settings;
    SettingsUi settingsUi;
    SavePromptUi savePrompt;
    bool quitting = false; // the main loop ends after this frame
    bool drawIntro = false;

    /*
     * Recovery copies of unsaved notes, with crash recovery on, and the
     * version each of this run's copies was written at. Copies left by a
     * crash aren't listed, so closing normally only deletes this run's
     */
    RecoveryStore recovery;
    std::map<std::string, NoteVersion> recoveryWritten;
    double recoveryRetryAt = 0.0; // steady seconds, after a failed write
    std::string recoveryError;    // why the last copy couldn't be written

    /*
     * Copies a crash left behind, read at launch and offered back by the
     * recovery prompt until each is restored or discarded. Until then
     * they're held: never written over, so Later (which hides the prompt)
     * leaves them to be offered again next launch
     */
    std::vector<RecoveryCopy> recoveryOffered;
    std::set<std::string> recoveryHeld;
    bool recoveryLater = false;
    std::string restoreError;

    // The settings file (settings.json in the user's TrackNote folder),
    // empty when there's no folder to put it in
    std::string settingsPath;
    SavedSettings writtenSettings;  // as of the last read or write
    double settingsWrittenAt = 0.0; // steady clock seconds, last write
    std::string settingsError;      // why the file couldn't be read or written

    // What the Settings screen shows, ready to compare or write
    SavedSettings CurrentSettings() const;
    // Fills the settings and shortcuts in from the file, if there is one
    void LoadSettings();
    /*
     * Writes the settings when they've changed since the last write, at
     * most every half second while they keep changing (like dragging the
     * trackpad area), or straight away when now is set
     */
    void SaveSettings(bool now = false);

    // Requests to the server, empty until the app signs in
    ServerClient server;
    uint64_t sessionGeneration = 0;
    // A shared note on its way, opened once it's read
    std::future<NoteDownload> download;
    std::string downloadError;

    // Mouse and trackpad strokes, from every backend main adds
    InputManager input;

    // Address and pairing code of the phone touchpad, shown in settings
    PhoneLink phoneLink;

    // The absolute tracking app, opened from the editor
    TrackingAppLauncher trackingApp;
    OverlayUi overlayUi;

    TemplateStore templates{TemplatesFolder()};
    TemplatesUi templatesUi;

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
    void BindCollaborationChanges();
    void UnbindCollaborationChanges();
    void EndEditorCollaboration(bool exitNote);
    void UpdateEditorCollaboration();

    /*
     * Removes a note from this device, and what's open of it. A copy in
     * the cloud stays. False if it couldn't be removed
     */
    bool DeleteLocalNote(const std::string& id);

    std::string MoveNote(const std::string& id, const std::string& folderId);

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
    // Writes one note's tree to its source. False, with error set, if it
    // can't
    bool SaveNote(const std::string& id, std::string& error);

    /*
     * Saves the overlay's drawing as a new note in the folder the library
     * shows, titled with the date and time, and keeps the drawing on the
     * overlay. False, with overlayUi.saveMessage saying why, if it can't
     */
    bool SaveOverlayAsNote();

    /*
     * Makes a note from the template in the folder the library shows,
     * named after it, and opens it. False if it can't be made
     */
    bool NewNoteFromTemplate(const Template& t);

    /*
     * Saves the open note to the cloud in the background, once signed in.
     * The user's own notes are saved on disk first, so a failed upload
     * keeps the local copy. A note shared with them goes back to its
     * owner's account. False, with editorUi.cloudError set, if it
     * couldn't start
     */
    bool SaveOpenNoteToCloud();
    bool SaveNoteToCloud(const std::string& id); // any open canvas

    // Notes with changes that aren't saved, that the user could save
    std::vector<std::string> UnsavedNotes();
    // What SaveRules needs to know about a note and the app
    NoteSaveState SaveStateOf(const std::string& id);
    SaveSetup CurrentSaveSetup() const;
    /*
     * The editor's way back to the library. With the open note unsaved
     * and local autosave on, it's saved now. Otherwise, with
     * promptOnExitToLibrary on, the save prompt asks first
     */
    void LeaveEditor();
    void CloseEditor(); // goes to the library without asking
    /*
     * Closing the window. Quits straight away when nothing is unsaved,
     * after the open note is autosaved if that's on, and asks otherwise
     */
    void RequestQuit();
    /*
     * Called every frame after autosave. Writes a recovery copy of the
     * open note once the user stops editing, and of any other unsaved
     * note straight away, since nothing is changing it. Deletes the copy
     * of a note that's saved, thrown away or deleted, and every copy when
     * crash recovery is turned off
     */
    void UpdateRecovery();
    bool NeedsRecoveryCopy(const std::string& id, const Canvas& canvas) const;
    bool WriteRecoveryCopy(const std::string& id);

    // How recoveryOffered[index] can be restored, as the app is now
    RestoreKind HowToRestoreCopy(size_t index);
    /*
     * Loads the copy as unsaved changes, into its note or a new one, and
     * opens it. The copy is kept until the note is saved or thrown away,
     * like any of this run's. False, with restoreError set, if it can't
     */
    bool RestoreCopy(size_t index);
    void DiscardCopy(size_t index);
    void KeepCopiesForLater();

    // The save prompt's buttons
    void SaveFromPrompt();
    void DiscardFromPrompt();
    void CancelPrompt();
    // Called every frame. Sends the prompt's shared notes one at a time
    // and finishes once they're all answered
    void UpdateSavePrompt();

    /*
     * Called every frame. Points the autosave timers at the open note,
     * starting them over when another note opens, and tells them about
     * its changes and whether the user is in the middle of something
     */
    void UpdateAutosave();

    /*
     * Whether the open note should be autosaved now, with the setting on.
     * This device: the user's own notes, once there's a notes folder to
     * save in. The cloud: once signed in, for notes they can change, when
     * the note differs from its last upload
     */
    bool LocalAutosaveDue() const;
    bool CloudAutosaveDue(); // Library has no const FindNote

    /*
     * Called every frame after UpdateAutosave. Saves the open note to
     * this device when LocalAutosaveDue, the same way the Save button
     * does. A failed save shows in the editor like one from the button
     * and is tried again after AutosaveTimer::kRetryDelay
     */
    void RunAutosave();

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
     * Before the notes change folder, which closes every open note: each
     * one with unsaved changes gets a recovery copy, and the restore
     * prompt offers them all back, so switching never loses work
     */
    void KeepUnsavedNotes();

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

/*
 * The canvas's visible layers, bottom first, as camera sees them in a
 * canvasSize area whose top-left is min. Used by the screen overlay too.
 * On a dark page, black and white ink are shown swapped (see ShownInk)
 */
void DrawStrokes(ImDrawList* draw, ImVec2 min, const Camera& camera,
                 Vector2 canvasSize, const Canvas& canvas,
                 bool darkPage = false);

/*
 * A page fitted between min and max: its background, strokes, and a bar
 * where each text box is. canvasSize is the part of the note it shows
 */
void DrawPagePreview(ImDrawList* draw, ImVec2 min, ImVec2 max, const Page& page,
                     Vector2 canvasSize,
                     PageBackground background = PageBackground::Blank);
void DrawMarketplaceScreen(App& app);
void DrawPluginsScreen(App& app);

void DrawManualScreen(App& app);
bool DrawIntroManual(App& app, ManualUi& introManual);

/*
 * How many plugins need a look: running ones that have logged errors,
 * and ones that aren't running. Shown on the sidebar
 */
int PluginsNeedingAttention(const App& app);
// The save prompt, over whatever screen is showing (see SavePromptUi)
void DrawSavePrompt(App& app);
// Offers back the copies a crash left (see App::recoveryOffered), once
// past the login screen
void DrawRecoveryPrompt(App& app);
/*
 * Leaves the text box being typed in, as one undo step. Typed text is
 * only in the note once this runs, so it comes before a save
 */
void StopEditingText(EditorUi& ui);

// The part of the window beside the sidebar, where a screen draws
struct ContentArea {
    ImVec2 origin; // top-left
    float width;
};

/*
 * Draws the sidebar on the side the Appearance tab picked, full or as a
 * strip of icons when collapsed, and returns the rest of the window
 */
ContentArea DrawSidebar(App& app);
void DrawAccountScreen(App& app);

/*
 * The Settings screen: one tab per kind of setting. The editor shows the
 * same tabs in a floating window, so only one is open for all of them
 */
void DrawSettingsScreen(App& app);

// Shows the Settings screen with tab selected
void OpenSettings(App& app, SettingsTab tab);

/*
 * The editor's floating Settings window. Its Trackpad tab also has the
 * trackpad area, since that takes the open canvas's shape
 */
void DrawSettingsWindow(App& app);

/*
 * Opens the editor's Settings window on tab, expanded and in front. Closes
 * it instead when it's already open, expanded and showing tab, so a
 * button or key that opens a tab also closes it
 */
void ToggleSettingsWindow(EditorUi& ui, SettingsTab tab);

// True while the editor's Settings window is open on tab
bool SettingsWindowShows(const EditorUi& ui, SettingsTab tab);

// Autosave, and when to ask about unsaved changes
void DrawSavingSettings(App& app);
// The editor's keys, with a Change and Clear button for each
void DrawShortcutSettings(App& app);
// The draw key in relative mode, for the absolute tracking app
void DrawTrackpadSettings(App& app);
// Theme, accent, UI scale and layout, applied as they're picked
void DrawAppearanceSettings(App& app);

/*
 * Asks the server for the account once signed in, and fills accountUi
 * when it answers. Called every frame
 */
void UpdateAccount(App& app);
