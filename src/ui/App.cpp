#include "./App.hpp"

#include "auth/Wipe.hpp"
#include "account/CloudNotes.hpp"
#include "account/SharedNotes.hpp"
#include "file/NoteFile.hpp"
#include "model/DiskNoteSource.hpp"
#include "plugins/PluginPaths.hpp"

#include "imgui.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <future>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// The TrackNote server, which the paths in ServerClient go after. The same
// address auth/Auth.cpp logs in to
static const std::string kServerUrl = "https://tracknoteapp.com";

App::App(const std::string& notesFolder)
    : fonts(LoadTheme()), now(std::time(nullptr)),
      pluginHost([this] { return OpenCanvas(); },
                 [this]() -> const Camera* {
                     // The camera only shows the note it was fitted to
                     bool shown = OpenCanvas() &&
                                  editorUi.cameraNoteId == openNoteId;
                     return shown ? &editorUi.camera : nullptr;
                 }),
      plugins(pluginHost) {
    if (notesFolder.empty() || !UseNotesFolder(notesFolder)) {
        UseSampleNotes();
    }
    LoadPlugins();
    LoadSettings();
}

App::~App() { SaveSettings(true); }

SavedSettings App::CurrentSettings() const {
    SavedSettings current;
    current.app = settings;
    current.drawKey = static_cast<int>(editorUi.drawKey);
    current.trackpadArea = editorUi.trackpadArea;
    current.trackpadRotation = editorUi.trackpadRotation;
    current.trackpadAreaLocked = editorUi.trackpadAreaLocked;
    current.shortcuts = ChordsByName(editorUi.shortcuts.map);
    return current;
}

void App::LoadSettings() {
    settingsPath = SettingsFilePath("settings.json");
    std::string text;
    if (!settingsPath.empty() && ReadTextFile(settingsPath, text)) {
        SavedSettings loaded = CurrentSettings();
        if (SettingsFromJson(text, loaded)) {
            settings = loaded.app;
            if (loaded.drawKey >= 0 &&
                loaded.drawKey <= static_cast<int>(DrawKeyMode::Toggle)) {
                editorUi.drawKey = static_cast<DrawKeyMode>(loaded.drawKey);
            }
            editorUi.trackpadArea = loaded.trackpadArea;
            editorUi.trackpadRotation = loaded.trackpadRotation;
            editorUi.trackpadAreaLocked = loaded.trackpadAreaLocked;
            ApplyChords(loaded.shortcuts, editorUi.shortcuts.map);
            // The theme first, since the scale puts its colors back
            ApplyTheme(settings.theme, settings.accent);
            SetUiScale(settings.uiScale);
        } else {
            settingsError = "Your settings file couldn't be read, so the "
                            "defaults are used. Changing a setting replaces "
                            "it";
        }
    }
    // Only a change made after this gets written
    writtenSettings = CurrentSettings();
}

static double SteadySeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

void App::SaveSettings(bool now) {
    if (settingsPath.empty()) {
        return;
    }
    SavedSettings current = CurrentSettings();
    if (current == writtenSettings) {
        return;
    }
    double time = SteadySeconds();
    if (!now && time - settingsWrittenAt < 0.5) {
        return;
    }
    settingsWrittenAt = time;
    if (WriteTextFile(settingsPath, SettingsToJson(current))) {
        writtenSettings = current;
        settingsError.clear();
    } else {
        // Tried again with the next change, or in half a second
        settingsError = "Settings couldn't be saved to " + settingsPath;
    }
}

void App::LoadPlugins() {
    pluginHost.ClearLog();
    pluginsFolder = DefaultPluginsFolder();
    if (pluginsFolder.empty()) {
        plugins.Unload();
        installedPluginIds.clear();
        return;
    }
    std::error_code error;
    std::filesystem::create_directories(
        std::filesystem::u8path(pluginsFolder), error);
    plugins.LoadFolder(pluginsFolder);
    // Kept so the marketplace can ask every frame without reading the disk
    installedPluginIds.clear();
    for (const PluginInfo& info : plugins.Plugins()) {
        if (!info.manifest.id.empty()) {
            installedPluginIds.insert(info.manifest.id);
        }
    }
}

bool App::HasPlugin(const std::string& id) const {
    return installedPluginIds.count(id) > 0;
}

bool App::ImportPlugin(const DownloadedPlugin& download) {
    marketplaceUi.installError.clear();
    marketplaceUi.installWarning.clear();

    std::string folder =
        pluginsFolder.empty() ? DefaultPluginsFolder() : pluginsFolder;
    ImportResult result = ::ImportDownloadedPlugin(download, folder);
    if (!result.ok) {
        marketplaceUi.installError = result.error;
        return false;
    }

    // Loading again is what makes it work without the user pressing
    // Reload. It also picks up the plugins that need this one
    LoadPlugins();
    for (const PluginInfo& info : plugins.Plugins()) {
        if (info.manifest.id != result.manifest.id || info.running) {
            continue;
        }
        marketplaceUi.installWarning =
            "\"" + result.manifest.name + "\" is installed but isn't running";
        if (!info.problems.empty()) {
            marketplaceUi.installWarning += ": " + info.problems.front();
        }
    }
    return true;
}

Canvas* App::OpenCanvas() {
    if (openNoteId.empty()) {
        return nullptr;
    }
    auto canvas = editorUi.canvases.find(openNoteId);
    return canvas == editorUi.canvases.end() ? nullptr : &canvas->second;
}

std::string App::UserName() const {
    if (!accountUi.email.empty()) {
        return accountUi.email;
    }
    if (!accountUi.loginName.empty()) {
        return accountUi.loginName;
    }
    return library.GetCurrentUser().name;
}

bool App::UseNotesFolder(const std::string& path) {
    std::error_code error;
    if (!std::filesystem::is_directory(path, error)) {
        libraryUi.notesFolderError = "Not a folder: " + path;
        return false;
    }

    // Load before swapping so the library never points at a freed source
    auto disk = std::make_unique<DiskNoteSource>(path);
    library.Load(*disk);
    source = std::move(disk);
    // Ids are paths inside the folder, so another folder can reuse them
    editorUi.canvases.clear();
    libraryUi.query = {};
    // Loading drops the server's notes, so they're asked for again
    libraryUi.refreshShared = true;
    libraryUi.notesFolderError.clear();
    snprintf(libraryUi.notesFolder, sizeof(libraryUi.notesFolder), "%s",
             path.c_str());
    return true;
}

void App::UseSampleNotes() {
    auto mock = std::make_unique<MockNoteSource>(now);
    library.Load(*mock);
    source = std::move(mock);
    editorUi.canvases.clear();
    libraryUi.query = {};
    libraryUi.refreshShared = true;
    libraryUi.notesFolder[0] = '\0';
}


bool App::Register() {
    loginUi.notice.clear();
    if (!RegisterAccount(loginUi.username, loginUi.password,
                         sizeof(loginUi.password), loginUi.error)) {
        return false;
    }
    // RegisterAccount reports success in the same string as errors
    loginUi.notice = std::move(loginUi.error);
    loginUi.error.clear();
    loginUi.registering = false;
    return true;
}

// Each request sends the session, so they stop working once it's cleared,
// and a refused token signs the user out
// Note files and plugins are bigger than the default 64 KB reply cap and
// can take longer than 15 seconds, so these get more room
static HttpOptions FileOptions() {
    HttpOptions options;
    options.maxResponseBytes = 512u * 1024 * 1024;
    options.timeoutSeconds = 120;
    return options;
}

static ServerClient SignedIn(Session& session) {
    ServerClient server;
    server.get = [&session](const std::string& path, ServerResponse& out) {
        HttpResponse response;
        bool reached =
            HttpsGet(kServerUrl + path, response, &session, FileOptions());
        out = {response.status, std::move(response.body),
               std::move(response.headers)};
        return reached;
    };
    server.postWithHeaders = [&session](const std::string& path,
                                        const std::string& body,
                                        const std::vector<std::string>& headers,
                                        ServerResponse& out) {
        HttpOptions options = FileOptions();
        options.headers = headers;
        HttpResponse response;
        bool reached = HttpsPost(kServerUrl + path, body, response, &session,
                                 "application/octet-stream", options);
        out = {response.status, std::move(response.body),
               std::move(response.headers)};
        return reached;
    };
    server.post = [&session](const std::string& path, const std::string& body,
                             ServerResponse& out) {
        HttpResponse response;
        bool reached = HttpsPost(kServerUrl + path, body, response, &session);
        out = {response.status, std::move(response.body),
               std::move(response.headers)};
        return reached;
    };
    return server;
}

// no login management yet so any two non-empty inputs gets "logged in"
bool App::LogIn() {
    if (loginUi.username[0] == '\0' || loginUi.password[0] == '\0') {
        loginUi.error.clear();
        accountUi.loginName = loginUi.username;
        screen = Screen::Library;
        return true;
    }

    if (!Authenticate(loginUi.username, loginUi.password,
                      sizeof(loginUi.password), session, loginUi.error)) {
        return false;
    }
    server = SignedIn(session);
    accountUi.loginName = loginUi.username;
    accountUi.refresh = true;
    libraryUi.refreshShared = true;
    screen = Screen::Library;
    return true;
}

void App::LogOut() {
    providerLogin.Stop();
    EndSession(session);
    // Don't leave typed passwords or the last user's details behind
    Wipe(accountUi.currentPassword, sizeof(accountUi.currentPassword));
    Wipe(accountUi.newPassword, sizeof(accountUi.newPassword));
    Wipe(accountUi.confirmPassword, sizeof(accountUi.confirmPassword));
    Wipe(accountUi.emailPassword, sizeof(accountUi.emailPassword));
    accountUi = AccountUi{};
    server = {};
    accountUi.email.clear();
    accountUi.hasPassword = true;
    library.SetSharedNotes({});
    library.SetCloudNotes({});
    loginUi.error.clear();
    loginUi.notice.clear();
    loginUi.registering = false;
    screen = Screen::Login;
}

void App::LogInWith(OAuthProvider provider, OidcIntent intent) {
    // Making an account also answers with a session, so both sign in
    providerLogin.Start(provider, intent, loginUi.error);
}

void App::PollProviderLogin() {
    bool signedIn = false;
    std::string message;
    if (!providerLogin.Finished(session, signedIn, message)) return;
    loginUi.error = message;
    if (signedIn) {
        // The same setup as a password login, so sharing and the account
        // screen work for provider accounts too
        server = SignedIn(session);
        accountUi.refresh = true;
        libraryUi.refreshShared = true;
        loginUi.notice.clear();
        loginUi.registering = false;
        screen = Screen::Library;
    }
}

void App::OpenNote(const std::string& id) {
    // The user's own cloud note is saved into the notes folder first,
    // and opens from there like any other
    if (library.IsCloudOnly(id)) {
        if (libraryUi.notesFolder[0] == '\0') {
            downloadError = "Choose a notes folder to download your cloud "
                            "notes into";
            return;
        }
        if (server.Ready() && !download.valid()) {
            downloadError.clear();
            download = std::async(
                std::launch::async,
                [server = server, id, file = library.CloudFile(id)] {
                    NoteDownload result;
                    result.id = id;
                    result.own = true;
                    result.error = FetchOwnNote(server, file, result.bytes);
                    return result;
                });
        }
        return;
    }
    // Only its name is on this device until it's downloaded
    if (library.IsOnServer(id) && editorUi.canvases.count(id) == 0) {
        const NoteSummary* note = library.FindNote(id);
        if (note && server.Ready() && !download.valid()) {
            downloadError.clear();
            download = std::async(std::launch::async,
                                  [server = server, note = *note] {
                                      NoteDownload result;
                                      result.id = note.id;
                                      result.error = FetchSharedNote(
                                          server, note, result.bytes);
                                      return result;
                                  });
        }
        return;
    }
    library.MarkOpened(id, now);
    openNoteId = id;
    // Open threads and drafts belong to the note that was open before
    editorUi.comments.Reset();
    screen = Screen::Editor;

    auto [it, added] = editorUi.canvases.try_emplace(id);
    if (added) {
        Canvas& canvas = it->second;
        std::vector<Comment> comments;
        if (library.LoadContent(id, canvas.GetTree(), comments)) {
            canvas.Replay();
            canvas.Comments().Load(std::move(comments));
        }
        canvas.MarkSaved();
    }
}

bool App::DeleteLocalNote(const std::string& id) {
    if (!library.DeleteNote(id)) {
        return false;
    }
    // Unsaved changes go with it
    editorUi.canvases.erase(id);
    editorUi.sharing.shares.erase(id);
    editorUi.sharing.publicState.erase(id);
    if (openNoteId == id) {
        openNoteId.clear();
    }
    if (editorUi.cloudNoteId == id) {
        editorUi.cloudNoteId.clear();
    }
    return true;
}

bool App::DeleteCloudCopy(const std::string& id) {
    LibraryUi& ui = libraryUi;
    std::string file = library.CloudFile(id);
    if (ui.cloudDelete.valid()) {
        return false; // one at a time, so the answer goes with the right note
    }
    ui.deleteError.clear();
    if (file.empty()) {
        ui.deleteError = "That note isn't in the cloud";
        return false;
    }
    if (!server.Ready()) {
        ui.deleteError = "Sign in to delete notes from the cloud";
        return false;
    }
    ui.cloudDeleteFile = file;
    ui.cloudDelete =
        std::async(std::launch::async, [server = server, file] {
            return DeleteCloudNote(server, file);
        });
    return true;
}

void App::FinishCloudDelete() {
    LibraryUi& ui = libraryUi;
    if (!ui.cloudDelete.valid() ||
        ui.cloudDelete.wait_for(std::chrono::seconds(0)) !=
            std::future_status::ready) {
        return;
    }
    ui.deleteError = ui.cloudDelete.get();
    if (ui.deleteError.empty()) {
        // Its shares and public link went with it on the server
        editorUi.sharing.shares.erase(ui.cloudDeleteFile);
        editorUi.sharing.publicState.erase(ui.cloudDeleteFile);
        library.RemoveCloudFile(ui.cloudDeleteFile);
    } else {
        ui.deleteError = "Couldn't delete it from the cloud: " + ui.deleteError;
    }
    ui.cloudDeleteFile.clear();
}

bool App::SaveOpenNote() {
    auto canvas = editorUi.canvases.find(openNoteId);
    if (canvas == editorUi.canvases.end()) {
        return false;
    }
    canvas->second.EndErase();
    if (!library.SaveContent(openNoteId, canvas->second.GetTree(),
                             canvas->second.Comments().All(), now)) {
        editorUi.saveError = libraryUi.notesFolder[0] == '\0'
                                 ? "Sample notes can't be saved. Choose a "
                                   "notes folder in the library"
                                 : "Couldn't write the note file";
        return false;
    }
    canvas->second.MarkSaved();
    editorUi.saveError.clear();
    return true;
}

// A second note with the same title gets a number. If every title is
// taken the note keeps its "Untitled Note" name. Returns its id
static std::string NameNewNote(Library& library, const std::string& id,
                               const std::string& title) {
    for (int i = 1; i <= 9; i++) {
        std::string tried = i == 1 ? title : title + " " + std::to_string(i);
        std::string renamed = library.RenameNote(id, tried);
        if (!renamed.empty()) {
            return renamed;
        }
    }
    return id;
}

// "Screen Drawing 2026-11-22 15.04". No colon, since titles are file names
static std::string ScreenDrawingTitle(int64_t now) {
    std::time_t time = static_cast<std::time_t>(now);
    char text[64] = "Screen Drawing";
    if (const std::tm* local = std::localtime(&time)) {
        std::strftime(text, sizeof(text), "Screen Drawing %Y-%m-%d %H.%M",
                      local);
    }
    return text;
}

bool App::SaveOverlayAsNote() {
    OverlayUi& ui = overlayUi;
    ui.savedNoteId.clear();
    ui.saveFailed = true;
    if (!ui.HasDrawing()) {
        ui.saveMessage = "Draw something first";
        return false;
    }
    if (libraryUi.notesFolder[0] == '\0') {
        ui.saveMessage = "Choose a notes folder in the library first. The "
                         "sample notes can't be saved";
        return false;
    }
    std::string id = library.CreateNote(libraryUi.query.folderId, now);
    if (id.empty()) {
        ui.saveMessage = "Couldn't make a note in your notes folder";
        return false;
    }
    std::string title = ScreenDrawingTitle(now);
    id = NameNewNote(library, id, title);

    // The editor shows the note's top-left canvas-sized area when it
    // opens, so the screen is fitted into the canvas as last drawn
    Vector2 screen = ui.camera.GetSize();
    Vector2 area = editorUi.cameraCanvas;
    if (area.x <= 0 || area.y <= 0) {
        area = Vector2(1200, screen.x > 0 ? 1200 * screen.y / screen.x : 700);
    }
    Canvas& canvas = editorUi.canvases[id];
    for (const Stroke& stroke : ui.StrokesForNote(screen, area)) {
        canvas.AddStroke(stroke.tool, stroke.color, stroke.width, stroke.input);
    }
    if (!library.SaveContent(id, canvas.GetTree(), canvas.Comments().All(),
                             now)) {
        ui.saveMessage = "Couldn't write the note file";
        return false;
    }
    canvas.MarkSaved();
    const NoteSummary* note = library.FindNote(id);
    ui.saveMessage =
        "Saved as \"" + (note ? note->title : title) + "\" in your library";
    ui.saveFailed = false;
    ui.savedNoteId = id;
    return true;
}

bool App::NewNoteFromTemplate(const Template& t) {
    std::string id = library.CreateNote(libraryUi.query.folderId, now);
    if (id.empty()) {
        return false;
    }
    // A blank note keeps the usual "Untitled Note"
    if (t.builtIn && t.id == "Blank") {
        OpenNote(id);
        return true;
    }
    id = NameNewNote(library, id, t.name);
    // The note gets a copy, so editing it leaves the template as it was
    NoteSummary stored;
    Canvas& canvas = editorUi.canvases[id];
    if (!templates.Load(t, stored, canvas)) {
        DeleteLocalNote(id);
        return false;
    }
    library.SetBackground(id, stored.background);
    // Sample notes can't be saved, so the note opens unsaved instead
    if (library.SaveContent(id, canvas.GetTree(), {}, now)) {
        canvas.MarkSaved();
    }
    OpenNote(id);
    return true;
}

bool App::SaveOpenNoteToCloud() {
    EditorUi& ui = editorUi;
    // One at a time, so the answer goes with the right note
    if (ui.cloudSaving.valid()) {
        return false;
    }
    ui.cloudError.clear();
    ui.cloudSaved = false;
    ui.cloudAutosaving = false; // RunAutosave sets it after this
    ui.cloudNoteId = openNoteId;
    auto canvas = ui.canvases.find(openNoteId);
    const NoteSummary* note = library.FindNote(openNoteId);
    if (canvas == ui.canvases.end() || !note) {
        return false;
    }
    if (!server.Ready()) {
        ui.cloudError = "Sign in to save notes to the cloud";
        return false;
    }
    bool shared = library.IsOnServer(openNoteId);
    if (shared && note->viewOnly) {
        ui.cloudError = "The owner shared this note for viewing";
        return false;
    }
    if (!shared && !SaveOpenNote()) {
        ui.cloudError = ui.saveError;
        return false;
    }
    canvas->second.EndErase();
    std::string bytes;
    if (!WriteNoteBytes(*note, canvas->second.GetTree(),
                        canvas->second.Comments().All(), bytes)) {
        ui.cloudError = "Couldn't write the note to send it";
        return false;
    }
    ui.cloudChange = canvas->second.GetTree().GetCurrent();
    ui.cloudSending = VersionOf(canvas->second);
    std::string name = shared ? SharedNoteFile(*note) : note->id;
    std::string owner = shared ? note->owner.id : "";
    ui.cloudSaving = std::async(
        std::launch::async,
        [server = server, name, owner, bytes = std::move(bytes)] {
            return owner.empty() ? UploadNote(server, name, bytes)
                                 : UploadSharedNote(server, owner, name, bytes);
        });
    return true;
}

void App::FinishCloudSave() {
    EditorUi& ui = editorUi;
    if (!ui.cloudSaving.valid() ||
        ui.cloudSaving.wait_for(std::chrono::seconds(0)) !=
            std::future_status::ready) {
        return;
    }
    ui.cloudError = ui.cloudSaving.get();
    ui.cloudSaved = ui.cloudError.empty();
    // So My Cloud lists it
    if (ui.cloudSaved) {
        libraryUi.refreshShared = true;
    }
    // A shared note has no copy on disk, so the upload is its save. Not if
    // it changed while it was sent
    auto canvas = ui.canvases.find(ui.cloudNoteId);
    if (ui.cloudSaved && canvas != ui.canvases.end() &&
        library.IsOnServer(ui.cloudNoteId) &&
        canvas->second.GetTree().GetCurrent() == ui.cloudChange) {
        canvas->second.MarkSaved();
    }
    // Cloud autosave compares the note with what this upload sent
    if (ui.cloudSaved && ui.cloudNoteId == ui.autosaveNoteId) {
        ui.cloudVersion = ui.cloudSending;
    }
    // Not if another note was opened since, which reset the timer
    if (ui.cloudAutosaving && ui.cloudNoteId == ui.autosaveNoteId) {
        ui.cloudAutosave.Finished(SteadySeconds(), ui.cloudSaved);
    }
    ui.cloudChange = SharedRef<UndoTree::Node>();
    ui.cloudSending = NoteVersion();
}

void App::UpdateAutosave() {
    EditorUi& ui = editorUi;
    auto canvas = ui.canvases.find(openNoteId);
    if (canvas == ui.canvases.end()) {
        ui.autosaveNoteId.clear();
        return;
    }
    double time = SteadySeconds();
    NoteVersion version = VersionOf(canvas->second);
    // A note that was just opened is as it is on disk and in the cloud,
    // so only changes made after this get saved
    if (ui.autosaveNoteId != openNoteId) {
        ui.autosaveNoteId = openNoteId;
        ui.localAutosave.Reset(time, version);
        ui.cloudAutosave.Reset(time, version);
        ui.cloudVersion = version;
        ui.autosaved = false; // that was another note
        return;
    }
    // In the middle of a stroke, a shape, a drag or a text box. Typed text
    // only reaches the note once the box closes
    bool busy = canvas->second.IsDrawing() || canvas->second.IsShaping() ||
                ui.textEdit.index >= 0 ||
                ImGui::IsMouseDown(ImGuiMouseButton_Left);
    ui.localAutosave.Update(time, version, busy);
    ui.cloudAutosave.Update(time, version, busy);
}

void App::RunAutosave() {
    EditorUi& ui = editorUi;
    if (LocalAutosaveDue()) {
        ui.localAutosave.Started();
        bool saved = SaveOpenNote();
        ui.localAutosave.Finished(SteadySeconds(), saved);
        ui.autosaved = saved;
    }
    // The upload runs in the background, so FinishCloudSave tells the
    // timer how it went. A note of your own is saved to disk first, like
    // Save to cloud does
    if (CloudAutosaveDue()) {
        ui.cloudAutosave.Started();
        bool sent = SaveOpenNoteToCloud();
        ui.cloudAutosaving = true; // so the status says it was autosave
        if (!sent) {
            ui.cloudAutosave.Finished(SteadySeconds(), false);
        } else if (!library.IsOnServer(openNoteId)) {
            ui.autosaved = true; // it went to disk on the way
        }
    }
}

bool App::LocalAutosaveDue() const {
    const EditorUi& ui = editorUi;
    auto canvas = ui.canvases.find(openNoteId);
    // A shared note has no copy on disk, and sample notes have no folder
    if (!settings.autosaveLocal || ui.autosaveNoteId != openNoteId ||
        canvas == ui.canvases.end() || library.IsOnServer(openNoteId) ||
        libraryUi.notesFolder[0] == '\0') {
        return false;
    }
    return ui.localAutosave.Due(SteadySeconds(), !canvas->second.IsSaved());
}

bool App::CloudAutosaveDue() {
    const EditorUi& ui = editorUi;
    auto canvas = ui.canvases.find(openNoteId);
    const NoteSummary* note = library.FindNote(openNoteId);
    if (!settings.autosaveCloud || !server.Ready() ||
        ui.autosaveNoteId != openNoteId || canvas == ui.canvases.end() ||
        !note || note->viewOnly || ui.cloudSaving.valid()) {
        return false;
    }
    // A note of your own is saved to disk before it's sent, and sample
    // notes have no folder to save to
    if (!library.IsOnServer(openNoteId) && libraryUi.notesFolder[0] == '\0') {
        return false;
    }
    return ui.cloudAutosave.Due(SteadySeconds(),
                                VersionOf(canvas->second) != ui.cloudVersion);
}

bool App::RenameOpenNote(const std::string& title) {
    std::string id = library.RenameNote(openNoteId, title);
    if (id.empty()) {
        editorUi.renameError =
            "That name is taken, blank, or has / \\ : or a leading dot";
        return false;
    }
    if (id != openNoteId) {
        // Canvases can't be moved, so their map node is re-keyed
        auto node = editorUi.canvases.extract(openNoteId);
        if (!node.empty()) {
            node.key() = id;
            editorUi.canvases.insert(std::move(node));
        }
        editorUi.importer.RenameNote(openNoteId, id);
        if (editorUi.cameraNoteId == openNoteId) {
            editorUi.cameraNoteId = id;
        }
        openNoteId = id;
    }
    editorUi.renameError.clear();
    return true;
}

// The editor lays out its own rows, so the bands behind the title row
// and the toolbar are drawn here, sized from the same style values
static void DrawEditorBands() {
    const ImGuiStyle& style = ImGui::GetStyle();
    ImVec2 pos = ImGui::GetWindowPos();
    float right = pos.x + ImGui::GetWindowWidth();
    float row = ImGui::GetFrameHeight();
    float title = pos.y + style.WindowPadding.y + row + style.ItemSpacing.y / 2;
    float toolbar = title + row + style.ItemSpacing.y;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, ImVec2(right, title), Palette::HeaderBg);
    draw->AddRectFilled(ImVec2(pos.x, title), ImVec2(right, toolbar),
                        Palette::BarBg);
}

void App::Frame() {
    now = std::time(nullptr);
    UpdateAccount(*this);
    FinishCloudSave();

    // A request on any thread may have had its token refused
    if (session.TakeExpired() && screen != Screen::Login) {
        LogOut();
        loginUi.error = "Your session expired. Log in again.";
    }

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    // The library places everything itself, from the window's corner
    bool padded = screen == Screen::Editor;
    if (!padded) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    }
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    if (!padded) {
        ImGui::PopStyleVar();
    }

    switch (screen) {
    case Screen::Login:
        DrawLoginScreen(*this);
        break;
    case Screen::Library:
        DrawLibraryScreen(*this);
        break;
    case Screen::Editor:
        DrawEditorBands();
        DrawEditorScreen(*this);
        break;
    case Screen::Marketplace:
        DrawMarketplaceScreen(*this);
        break;
    case Screen::Plugins:
        DrawPluginsScreen(*this);
        break;
    case Screen::Settings:
        DrawSettingsScreen(*this);
        break;
    case Screen::Account:
        DrawAccountScreen(*this);
        break;
    }

    ImGui::End();

    // The overlay's key, from TrackNote's own window, when the OS can't
    // watch it in every app. When it can, the OS takes the key first
    if (!overlayUi.keyProblem.empty() &&
        abstrack::HotkeyPressed(editorUi.shortcuts, kShortcutOverlay)) {
        overlayUi.Toggle();
    }

    // After drawing, so this frame's changes count
    UpdateAutosave();
    RunAutosave();

    // Settings and shortcuts can change on any screen, or in the editor's
    // Settings window
    SaveSettings();
}
