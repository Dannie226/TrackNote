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
    return SaveNote(openNoteId, editorUi.saveError);
}

bool App::SaveNote(const std::string& id, std::string& error) {
    auto canvas = editorUi.canvases.find(id);
    if (canvas == editorUi.canvases.end()) {
        error = "The note isn't open";
        return false;
    }
    canvas->second.EndErase();
    if (!library.SaveContent(id, canvas->second.GetTree(),
                             canvas->second.Comments().All(), now)) {
        error = libraryUi.notesFolder[0] == '\0'
                    ? "Sample notes can't be saved. Choose a notes folder "
                      "in the library"
                    : "Couldn't write the note file";
        return false;
    }
    canvas->second.MarkSaved();
    error.clear();
    return true;
}

bool App::SaveOpenNoteToCloud() { return SaveNoteToCloud(openNoteId); }

bool App::SaveNoteToCloud(const std::string& id) {
    EditorUi& ui = editorUi;
    // One at a time, so the answer goes with the right note
    if (ui.cloudSaving.valid()) {
        return false;
    }
    ui.cloudError.clear();
    ui.cloudSaved = false;
    ui.cloudAutosaving = false; // RunAutosave sets it after this
    ui.cloudNoteId = id;
    auto canvas = ui.canvases.find(id);
    const NoteSummary* note = library.FindNote(id);
    if (canvas == ui.canvases.end() || !note) {
        return false;
    }
    if (!server.Ready()) {
        ui.cloudError = "Sign in to save notes to the cloud";
        return false;
    }
    bool shared = library.IsOnServer(id);
    if (shared && note->viewOnly) {
        ui.cloudError = "The owner shared this note for viewing";
        return false;
    }
    if (!shared) {
        // The open note's save shows in the editor too
        std::string error;
        bool saved = SaveNote(id, error);
        if (id == openNoteId) {
            ui.saveError = error;
        }
        if (!saved) {
            ui.cloudError = error;
            return false;
        }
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
    // The save prompt decides, so Don't save isn't undone by autosave
    if (savePrompt.reason != SavePromptReason::None) {
        return;
    }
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

std::vector<std::string> App::UnsavedNotes() {
    std::vector<std::string> ids;
    for (const auto& [id, canvas] : editorUi.canvases) {
        const NoteSummary* note = library.FindNote(id);
        if (!note || canvas.IsSaved() ||
            (library.IsOnServer(id) && note->viewOnly)) {
            continue;
        }
        ids.push_back(id);
    }
    return ids;
}

void App::CloseEditor() {
    editorUi.exporter.Cancel();
    editorUi.importer.Cancel();
    editorUi.comments.Reset();
    screen = Screen::Library;
}

void App::LeaveEditor() {
    StopEditingText(editorUi);
    auto canvas = editorUi.canvases.find(openNoteId);
    const NoteSummary* note = library.FindNote(openNoteId);
    bool shared = library.IsOnServer(openNoteId);
    if (canvas == editorUi.canvases.end() || !note ||
        canvas->second.IsSaved() || (shared && note->viewOnly)) {
        CloseEditor();
        return;
    }
    // Autosave would save it in a few seconds anyway. To this device it's
    // saved now, so it's saved before another note opens. The cloud
    // upload carries on from the library, like it would have
    bool hasFolder = libraryUi.notesFolder[0] != '\0';
    if (!shared && hasFolder && settings.autosaveLocal) {
        if (SaveOpenNote()) {
            editorUi.autosaved = true;
            CloseEditor();
            return;
        }
    } else if (settings.autosaveCloud && server.Ready() &&
               (shared || hasFolder)) {
        CloseEditor();
        return;
    }
    if (!settings.promptOnExitToLibrary) {
        CloseEditor(); // the changes stay, unsaved, for when it opens again
        return;
    }
    savePrompt = SavePromptUi();
    savePrompt.reason = SavePromptReason::Library;
    savePrompt.noteIds = {openNoteId};
}

void App::RequestQuit() {
    if (savePrompt.saving) {
        return; // already saving for the prompt that's open
    }
    StopEditingText(editorUi);
    // Local autosave would save the open note in a few seconds, so it
    // doesn't need asking about
    auto canvas = editorUi.canvases.find(openNoteId);
    if (settings.autosaveLocal && canvas != editorUi.canvases.end() &&
        !canvas->second.IsSaved() && !library.IsOnServer(openNoteId) &&
        libraryUi.notesFolder[0] != '\0' && SaveOpenNote()) {
        editorUi.autosaved = true;
    }
    std::vector<std::string> unsaved = UnsavedNotes();
    if (unsaved.empty()) {
        quitting = true;
        return;
    }
    savePrompt = SavePromptUi();
    savePrompt.reason = SavePromptReason::Quit;
    savePrompt.noteIds = std::move(unsaved);
}

static void AddSaveError(App& app, const std::string& id,
                         const std::string& error) {
    const NoteSummary* note = app.library.FindNote(id);
    std::string& out = app.savePrompt.error;
    if (!out.empty()) {
        out += "\n";
    }
    out += (note ? note->title : id) + ": " +
           (error.empty() ? "Couldn't save it" : error);
}

void App::SaveFromPrompt() {
    SavePromptUi& prompt = savePrompt;
    if (prompt.saving) {
        return;
    }
    prompt.error.clear();
    prompt.uploads.clear();
    prompt.uploading.clear();
    for (const std::string& id : prompt.noteIds) {
        // A shared note's only copy is the owner's, so saving sends it
        if (library.IsOnServer(id)) {
            prompt.uploads.push_back(id);
            continue;
        }
        std::string error;
        if (!SaveNote(id, error)) {
            AddSaveError(*this, id, error);
        } else if (id == openNoteId) {
            editorUi.saveError.clear();
            editorUi.autosaved = false;
        }
    }
    // UpdateSavePrompt finishes, after any uploads
    prompt.saving = true;
}

void App::UpdateSavePrompt() {
    SavePromptUi& prompt = savePrompt;
    if (!prompt.saving || editorUi.cloudSaving.valid()) {
        return;
    }
    // FinishCloudSave has the answer for the note that was being sent
    if (!prompt.uploading.empty()) {
        if (!editorUi.cloudSaved) {
            AddSaveError(*this, prompt.uploading, editorUi.cloudError);
        }
        prompt.uploading.clear();
    }
    if (!prompt.uploads.empty()) {
        std::string id = prompt.uploads.front();
        prompt.uploads.erase(prompt.uploads.begin());
        if (SaveNoteToCloud(id)) {
            prompt.uploading = id;
        } else {
            AddSaveError(*this, id, editorUi.cloudError);
        }
        return;
    }
    prompt.saving = false;
    // Saved notes leave the list, so Save again only tries the rest
    std::vector<std::string>& ids = prompt.noteIds;
    ids.erase(std::remove_if(ids.begin(), ids.end(),
                             [this](const std::string& id) {
                                 auto canvas = editorUi.canvases.find(id);
                                 return canvas == editorUi.canvases.end() ||
                                        canvas->second.IsSaved();
                             }),
              ids.end());
    if (!prompt.noteIds.empty()) {
        return; // the error says why
    }
    SavePromptReason reason = prompt.reason;
    prompt = SavePromptUi();
    if (reason == SavePromptReason::Library) {
        CloseEditor();
    } else if (reason == SavePromptReason::Quit) {
        quitting = true;
    }
}

void App::DiscardFromPrompt() {
    SavePromptUi& prompt = savePrompt;
    if (prompt.saving) {
        return;
    }
    SavePromptReason reason = prompt.reason;
    prompt = SavePromptUi();
    if (reason == SavePromptReason::Library) {
        // Back to how it was saved: the note loads again when it opens
        editorUi.canvases.erase(openNoteId);
        editorUi.saveError.clear();
        editorUi.autosaved = false;
        CloseEditor();
    } else if (reason == SavePromptReason::Quit) {
        quitting = true;
    }
}

void App::CancelPrompt() {
    if (!savePrompt.saving) {
        savePrompt = SavePromptUi();
    }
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
    UpdateSavePrompt();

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
    DrawSavePrompt(*this);

    // After drawing, so this frame's changes count
    UpdateAutosave();
    RunAutosave();

    // Settings and shortcuts can change on any screen, or in the editor's
    // Settings window
    SaveSettings();
}
