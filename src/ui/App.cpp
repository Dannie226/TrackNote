#include "./App.hpp"

#include "account/CloudNotes.hpp"
#include "account/Collaboration.hpp"
#include "account/CollaborationEvents.hpp"
#include "account/SharedNotes.hpp"
#include "auth/Wipe.hpp"
#include "file/NoteFile.hpp"
#include "model/DiskNoteSource.hpp"
#include "plugins/PluginPaths.hpp"

#include "imgui.h"
#include "settings/AppPaths.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "ml/TextIndex.h"

// The TrackNote server, which the paths in ServerClient go after. The same
// address auth/Auth.cpp logs in to
static const std::string kServerUrl = "https://tracknoteapp.com";

App::App(const std::string& notesFolder)
    : fonts(LoadTheme()), now(std::time(nullptr)),
      pluginHost([this] { return OpenCanvas(); },
                 [this]() -> const Camera* {
                     // The camera only shows the note it was fitted to
                     bool shown =
                         OpenCanvas() && editorUi.cameraNoteId == openNoteId;
                     return shown ? &editorUi.camera : nullptr;
                 }),
      plugins(pluginHost) {
    recovery = RecoveryStore(RecoveryFolder());
    // Opens the notes folder used last time, if there was one
    LoadSettings();
    // A folder given when TrackNote starts wins over the remembered one
    if (!notesFolder.empty()) {
        UseNotesFolder(notesFolder);
    }
    if (libraryUi.notesFolder[0] == '\0') {
        UseSampleNotes();
    }
    LoadPlugins();
    // Before anything is written this run, so these are all a crash's.
    // Kept even with crash recovery off: they're the user's work
    recoveryOffered = recovery.List();
    for (const RecoveryCopy& copy : recoveryOffered) {
        recoveryHeld.insert(copy.noteId);
    }
}

App::~App() {
    // Closing normally, every note was saved or thrown away at the save
    // prompt, so this run's copies aren't needed. A crash never gets here,
    // which leaves them to be offered back on the next launch
    for (const auto& written : recoveryWritten) {
        recovery.Remove(written.first);
    }
    SaveSettings(true);
}

SavedSettings App::CurrentSettings() const {
    SavedSettings current;
    current.app = settings;
    current.drawKey = static_cast<int>(editorUi.drawKey);
    current.trackpadArea = editorUi.trackpadArea;
    current.trackpadRotation = editorUi.trackpadRotation;
    current.trackpadAreaLocked = editorUi.trackpadAreaLocked;
    current.shortcuts = ChordsByName(editorUi.shortcuts.map);
    current.notesFolder = libraryUi.notesFolder;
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
            // One that's gone, like an unplugged drive, shows why in the
            // library, and the sample notes open instead
            if (!loaded.notesFolder.empty()) {
                UseNotesFolder(loaded.notesFolder);
            }
        } else {
            settingsError = "Your settings file couldn't be read, so the "
                            "defaults are used. Changing a setting replaces "
                            "it";
        }
    }

    std::string introFile = AppDataFolder() + "/intro";
    drawIntro = !std::filesystem::exists(introFile);

    std::ofstream(introFile) << "";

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
    std::filesystem::create_directories(std::filesystem::u8path(pluginsFolder),
                                        error);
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

    KeepUnsavedNotes();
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
    // Force nul-terminator
    snprintf(libraryUi.notesFolder, sizeof(libraryUi.notesFolder) - 1, "%s",
             path.c_str());
    libraryUi.notesFolder[sizeof(libraryUi.notesFolder) - 1] = '\0';
    return true;
}

void App::KeepUnsavedNotes() {
    // Copies kept for later may be restorable in the new folder, so the
    // prompt offers them again
    recoveryLater = false;
    if (editorUi.canvases.empty()) {
        return;
    }
    StopEditingText(editorUi);
    // Copies of notes saved since are done with. The rest stop being this
    // run's, so closing TrackNote normally won't delete them
    for (const auto& written : recoveryWritten) {
        auto canvas = editorUi.canvases.find(written.first);
        if (canvas == editorUi.canvases.end() || canvas->second.IsSaved()) {
            recovery.Remove(written.first);
        }
    }
    recoveryWritten.clear();
    // Written even with crash recovery off: it's the only copy of the
    // changes. A crash's copy still waiting (held) is already on disk
    for (const auto& [id, canvas] : editorUi.canvases) {
        if (!canvas.IsSaved() && recoveryHeld.count(id) == 0) {
            WriteRecoveryCopy(id);
        }
    }
    recoveryWritten.clear(); // WriteRecoveryCopy lists them again
    // Offered back now, and again if the folder they're from is opened
    recoveryOffered = recovery.List();
    recoveryHeld.clear();
    for (const RecoveryCopy& copy : recoveryOffered) {
        recoveryHeld.insert(copy.noteId);
    }
}

void App::UseSampleNotes() {
    KeepUnsavedNotes();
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
    ++sessionGeneration;
    server = SignedIn(session);
    accountUi.loginName = loginUi.username;
    accountUi.refresh = true;
    libraryUi.refreshShared = true;
    screen = Screen::Library;
    return true;
}

void App::LogOut() {
    CloseCollaboration();
    editorUi.collaborationOwned = false;
    editorUi.collaborationRejoin.clear();
    providerLogin.Stop();
    EndSession(session);
    // Don't leave typed passwords or the last user's details behind
    Wipe(accountUi.currentPassword, sizeof(accountUi.currentPassword));
    Wipe(accountUi.newPassword, sizeof(accountUi.newPassword));
    Wipe(accountUi.confirmPassword, sizeof(accountUi.confirmPassword));
    Wipe(accountUi.emailPassword, sizeof(accountUi.emailPassword));
    accountUi = AccountUi{};
    ++sessionGeneration;
    libraryUi.copying.open = false;
    libraryUi.copying.notice.clear();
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

void App::CloseCollaboration() {
    UnbindCollaborationChanges();
    if (auto* canvas = OpenCanvas())
        canvas->UseCollaborationIds(false);
    editorUi.collaboration.reset();
    editorUi.collaborationBase.reset();
    editorUi.collaborationShown.clear();
    editorUi.collaborationSavedChunks = 0;
    editorUi.collaborationResetPending = false;
    editorUi.collaborationInitialized = false;
    editorUi.collaborationLeaving = false;
    editorUi.collaborationReplayNeeded = false;
}

void App::ConnectCollaboration() {
    auto& ui = editorUi;
    ui.collaboration = std::make_unique<CollaborationSession>(
        kServerUrl, session, ui.collaborationFile, ui.collaborationOwner);
    BindCollaborationChanges();
}

void App::UnbindCollaborationChanges() {
    if (Canvas* canvas = OpenCanvas()) {
        canvas->GetTree().SetChangeObserver({});
        canvas->Comments().SetChangeObserver({});
        canvas->SetStructureObserver({});
    }
}

void App::BindCollaborationChanges() {
    Canvas* canvas = OpenCanvas();
    if (!canvas || !editorUi.collaboration)
        return;
    canvas->UseCollaborationIds(true);
    const auto* note = library.FindNote(openNoteId);
    if (!note || note->viewOnly)
        return;
    auto send = [this](auto makePayload) {
        if (!editorUi.collaboration || !editorUi.collaborationError.empty())
            return;
        try {
            if (!editorUi.collaboration->Submit(makePayload())) {
                editorUi.collaborationError = editorUi.collaboration->Error();
                if (editorUi.collaborationError.empty())
                    editorUi.collaborationError =
                        "The collaboration connection closed";
            } else {
                editorUi.collaborationReplayNeeded = true;
            }
        } catch (const std::exception&) {
            editorUi.collaborationError =
                "Couldn't encode the collaboration update";
        }
    };
    canvas->GetTree().SetChangeObserver(
        [send, canvas](UndoTree::ChangeKind kind, const Action& action) {
            send([&] { return EncodeHistoryChange(kind, action, canvas); });
        });
    canvas->Comments().SetChangeObserver(
        [send, canvas](const CommentBoard::Change& change) {
            // Deleting the page itself accounts for its comments on every
            // client.
            if (change.kind != CommentBoard::Change::Kind::PageDeleted)
                send([&] { return EncodeCommentChange(change, canvas); });
        });
    canvas->SetStructureObserver([send](const Canvas::StructureChange& change) {
        send([&] { return EncodeStructureChange(change); });
    });
}

void App::BeginCollaboration() {
    EditorUi& ui = editorUi;
    const NoteSummary* note = library.FindNote(openNoteId);
    if (!note || !server.Ready() || ui.collaboration || ui.collaborationBusy())
        return;
    bool shared = library.IsOnServer(openNoteId);
    ui.collaborationFile =
        shared ? SharedNoteFile(*note) : library.CloudFile(openNoteId);
    ui.collaborationOwner = shared ? note->owner.id : accountUi.email;
    ui.collaborationError.clear();
    if (ui.collaborationFile.empty() || ui.collaborationOwner.empty()) {
        ui.collaborationError = "A cloud note and account email are required";
        return;
    }
    ui.collaborationOwned = !shared;
    if (!shared &&
        (!OpenCanvas() || !OpenCanvas()->IsSaved() || ui.cloudSaving.valid())) {
        ui.collaborationError =
            "Save your changes to the cloud before starting collaboration";
        ui.collaborationOwned = false;
        return;
    }
    ui.collaborationDownload = std::async(
        std::launch::async,
        [client = server, file = ui.collaborationFile, note = *note, shared] {
            std::pair<std::string, std::string> result;
            result.first = shared ? FetchSharedNote(client, note, result.second)
                                  : FetchOwnNote(client, file, result.second);
            return result;
        });
}

void App::EndEditorCollaboration(bool exitNote) {
    EditorUi& ui = editorUi;
    if (ui.collaborationBusy())
        return;
    if (!ui.collaborationOwned) {
        if (ui.collaboration && ui.collaboration->Connected() &&
            ui.collaborationError.empty() && ui.collaboration->HasPending()) {
            ui.collaborationLeaving = true;
            ui.collaborationLeaveToLibrary = exitNote;
            ui.collaborationDeadline =
                std::chrono::steady_clock::now() + std::chrono::seconds(15);
            return;
        }
        if (exitNote && ui.collaboration)
            ui.collaborationRejoin.insert(openNoteId);
        else
            ui.collaborationRejoin.erase(openNoteId);
        CloseCollaboration();
        if (exitNote)
            LeaveEditor();

        return;
    }
    ui.collaborationEnding = true;
    ui.collaborationExit = exitNote;
    ui.collaborationTask = std::async(
        std::launch::async, [client = server, file = ui.collaborationFile] {
            return EndCollaboration(client, file);
        });
}

void App::UpdateEditorCollaboration() {
    EditorUi& ui = editorUi;
    using namespace std::chrono_literals;
    if (ui.collaborationDownload.valid() &&
        ui.collaborationDownload.wait_for(0s) == std::future_status::ready) {
        auto [error, bytes] = ui.collaborationDownload.get();
        if (screen != Screen::Editor || !server.Ready())
            return;
        ui.collaborationBase = std::make_unique<Canvas>();
        NoteSummary note;
        std::vector<Comment> comments;
        if (error.empty() &&
            !ReadNoteBytes(bytes, note, &ui.collaborationBase->GetTree(),
                           &comments))
            error = "Couldn't read the cloud note for collaboration";
        if (!error.empty()) {
            ui.collaborationError = std::move(error);
            ui.collaborationBase.reset();
            ui.collaborationOwned = false;
        } else {
            ui.collaborationBase->Replay();
            ui.collaborationBase->Comments().Load(std::move(comments));
            ui.collaborationBase->InitializeCollaborationLayout();
            ui.collaborationBase->MarkSaved();
            if (ui.collaborationOwned) {
                ui.collaborationStarting = true;
                ui.collaborationTask =
                    std::async(std::launch::async,
                               [client = server, file = ui.collaborationFile] {
                                   return StartCollaboration(client, file);
                               });
            } else
                ConnectCollaboration();
        }
    }
    if (ui.collaborationTask.valid() &&
        ui.collaborationTask.wait_for(std::chrono::seconds(0)) ==
            std::future_status::ready) {
        ui.collaborationError = ui.collaborationTask.get();
        if (ui.collaborationStarting) {
            ui.collaborationStarting = false;
            if (ui.collaborationError.empty() && screen == Screen::Editor &&
                server.Ready())
                ConnectCollaboration();
            else
                ui.collaborationOwned = false;
        } else if (ui.collaborationEnding) {
            ui.collaborationEnding = false;
            if (ui.collaborationError.empty()) {
                if (ui.collaborationExit && OpenCanvas() &&
                    !OpenCanvas()->IsSaved() && ui.collaborationBase) {
                    Canvas saved;
                    auto chunks = ui.collaboration
                                      ? ui.collaboration->Confirmed()
                                      : std::vector<std::string>{};
                    chunks.resize(
                        std::min(chunks.size(), ui.collaborationSavedChunks));
                    if (ReplayCollaboration(*ui.collaborationBase, chunks,
                                            saved)) {
                        saved.MarkSaved();
                        OpenCanvas()->CopyDocumentFrom(saved);
                    }
                }
                CloseCollaboration();
                ui.collaborationOwned = false;
                if (ui.collaborationExit)
                    CloseEditor();
            } else {
                ui.saveError =
                    "Couldn't end collaboration: " + ui.collaborationError;
                ui.collaborationError.clear();
            }
            ui.collaborationExit = false;
        }
    }
    bool moreMessages = false;
    if (ui.collaboration && ui.collaborationBase &&
        ui.collaborationError.empty()) {
        bool reset = false;
        int processed = 0;
        for (; processed < 256 && ui.collaboration->Poll(reset); ++processed) {
            ui.collaborationReplayNeeded = true;
            if (reset) {
                ui.collaborationSavedChunks =
                    ui.collaboration->SavedChunkCount();
                ui.collaborationResetPending = true;
            }
        }
        moreMessages = processed == 256;
        if (!moreMessages && !ui.collaboration->Error().empty())
            ui.collaborationError = ui.collaboration->Error();
        Canvas* canvas = OpenCanvas();
        bool initialize =
            !ui.collaborationInitialized && ui.collaboration->Connected();
        if (canvas &&
            (initialize || ui.collaborationReplayNeeded ||
             ui.collaborationResetPending) &&
            !canvas->HasUnfinishedEdit() && ui.textEdit.index < 0 &&
            ui.textEdit.resizing == 0 && ui.textEdit.pressed < 0) {
            auto ordered = ui.collaboration->Ordered();
            ui.collaborationReplayNeeded = false;
            if (initialize || ordered != ui.collaborationShown ||
                ui.collaborationResetPending) {
                Canvas replayed;
                std::vector<std::string> savedEvents;
                std::vector<std::string> savedPrefix(
                    ordered.begin(),
                    ordered.begin() +
                        std::min(ordered.size(), ui.collaborationSavedChunks));
                if (!savedPrefix.empty() && !ui.collaborationBusy() &&
                    savedPrefix.size() == ui.collaboration->SavedChunkCount()) {
                    auto checkpoint = std::make_unique<Canvas>();
                    if (ReassembleCollaborationEvents(savedPrefix, savedEvents,
                                                      true) &&
                        ReplayCollaboration(*ui.collaborationBase, savedPrefix,
                                            *checkpoint)) {
                        checkpoint->MarkSaved();
                        ui.collaborationBase = std::move(checkpoint);
                        ui.collaboration->DropSavedChunks();
                        ui.collaborationSavedChunks = 0;
                        ordered.erase(ordered.begin(),
                                      ordered.begin() + savedPrefix.size());
                        savedPrefix.clear();
                    }
                }
                if (ReassembleCollaborationEvents(savedPrefix, savedEvents) &&
                    ReplayCollaboration(*ui.collaborationBase, ordered,
                                        replayed, savedEvents.size())) {
                    canvas->CopyDocumentFrom(replayed, true);
                    ui.textEdit.selected = -1;
                    ui.collaborationShown = std::move(ordered);
                    ui.collaborationInitialized = true;
                    ui.collaborationResetPending = false;
                } else {
                    ui.collaborationError =
                        "Couldn't apply the collaboration updates";
                    ui.collaboration->Cancel();
                }
            }
        }
    }
    if (ui.collaborationLeaving) {
        if (ui.collaboration && !ui.collaboration->HasPending()) {
            ui.collaborationLeaving = false;
            EndEditorCollaboration(ui.collaborationLeaveToLibrary);
        } else if (!ui.collaboration || ui.collaboration->Finished() ||
                   !ui.collaborationError.empty() ||
                   std::chrono::steady_clock::now() >=
                       ui.collaborationDeadline) {
            ui.collaborationLeaving = false;
            ui.collaborationError =
                "Some edits weren't confirmed before leaving. "
                "Your local changes are still open.";
        }
    }
    UpdateCollaborationSave();
    if (ui.collaboration && ui.collaboration->Finished() &&
        ui.collaborationError.empty() && !ui.collaborationEnding &&
        !moreMessages) {
        ui.collaborationError = ui.collaboration->Error();
        if (ui.collaborationError.empty())
            ui.collaborationError = "Collaboration connection closed";
    }
}

bool App::SaveCollaboration(bool end, bool exit) {
    auto& ui = editorUi;
    if (!ui.collaborationOwned || ui.collaborationBusy() || !ui.collaboration ||
        !ui.collaboration->Connected() || !ui.collaborationError.empty() ||
        !ui.collaborationInitialized)
        return false;
    if (auto* canvas = OpenCanvas()) {
        canvas->EndStroke();
        canvas->EndShape();
        canvas->EndErase();
    }
    ui.saveError.clear();
    ui.collaborationSaveClient = server;
    ui.collaborationSaveAndEnd = end;
    ui.collaborationSaveAndExit = exit;
    ui.collaborationSave = EditorUi::CollaborationSave::DrainLocal;
    ui.collaborationDeadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(15);
    return true;
}

void App::FinishCollaborationSave(std::string error) {
    auto& ui = editorUi;
    ui.collaborationSave = EditorUi::CollaborationSave::Idle;
    if (ui.collaboration && ui.collaboration->SavedChunkCount())
        ui.collaborationResetPending = true;
    ui.saveError = std::move(error);
    bool end = ui.collaborationSaveAndEnd;
    bool exit = ui.collaborationSaveAndExit;
    ui.collaborationSaveAndEnd = ui.collaborationSaveAndExit = false;
    ui.collaborationSaveSnapshot.reset();
    if (ui.saveError.empty() && end && screen == Screen::Editor &&
        ui.collaborationOwned)
        EndEditorCollaboration(exit);
}

void App::UpdateCollaborationSave() {
    auto& ui = editorUi;
    using Save = EditorUi::CollaborationSave;
    using namespace std::chrono_literals;
    if (ui.collaborationSave == Save::Idle)
        return;
    const bool connected = ui.collaboration && ui.collaboration->Connected() &&
                           ui.collaborationError.empty();
    bool expired = std::chrono::steady_clock::now() >= ui.collaborationDeadline;
    if (ui.collaborationSave == Save::DrainLocal) {
        if (!connected || expired) {
            FinishCollaborationSave(
                "Couldn't confirm local collaboration edits");
        } else if (!ui.collaboration->HasPending()) {
            ui.collaborationSave = Save::Pause;
            ui.collaborationPauseCount = std::make_shared<uint64_t>(0);
            ui.collaborationPauseTask =
                std::async(std::launch::async,
                           [client = server, file = ui.collaborationFile,
                            count = ui.collaborationPauseCount] {
                               return PauseCollaboration(client, file, *count);
                           });
        }
        return;
    }
    if (ui.collaborationSave == Save::Upload) {
        if (ui.collaborationUploadTask.wait_for(0s) !=
            std::future_status::ready)
            return;
        auto result = ui.collaborationUploadTask.get();
        if (result.uploaded && ui.collaborationSaveSnapshot && OpenCanvas() &&
            screen == Screen::Editor) {
            auto& snapshot = *ui.collaborationSaveSnapshot;
            if (!library.SaveContent(openNoteId, snapshot.GetTree(),
                                     snapshot.Comments().All(), now) &&
                result.error.empty())
                result.error =
                    "Couldn't save the collaboration snapshot to disk";
            ui.collaborationSavedChunks = ui.collaborationSaveBoundary;
            ui.collaborationResetPending = true;
        }
        FinishCollaborationSave(std::move(result.error));
        return;
    }
    if (ui.collaborationPauseTask.valid()) {
        if (ui.collaborationPauseTask.wait_for(0s) != std::future_status::ready)
            return;
        auto error = ui.collaborationPauseTask.get();
        if (!error.empty()) {
            FinishCollaborationSave(std::move(error));
            return;
        }
        ui.collaborationSave = Save::DrainServer;
        ui.collaborationDeadline = std::chrono::steady_clock::now() + 15s;
        expired = false;
    }
    if (connected && !expired &&
        !ui.collaboration->HasThrough(*ui.collaborationPauseCount))
        return;

    std::string bytes, error;
    auto snapshot = std::make_unique<Canvas>();
    if (!connected ||
        !ui.collaboration->HasThrough(*ui.collaborationPauseCount)) {
        error = "Couldn't receive every update while collaboration was paused";
    } else {
        const auto* note = library.FindNote(openNoteId);
        auto confirmed = ui.collaboration->Confirmed();
        std::vector<std::string> complete;
        if (!ReassembleCollaborationEvents(confirmed, complete, true)) {
            error = "An update was still arriving. Try saving again.";
        } else if (!note || !ReplayCollaboration(*ui.collaborationBase,
                                                 confirmed, *snapshot)) {
            error = "Couldn't build the collaboration snapshot";
        } else {
            snapshot->CaptureLayout();
            if (!WriteNoteBytes(*note, snapshot->GetTree(),
                                snapshot->Comments().All(), bytes))
                error = "Couldn't write the collaboration snapshot";
            ui.collaborationSaveBoundary = confirmed.size();
        }
    }
    ui.collaborationSave = Save::Upload;
    ui.collaborationSaveSnapshot =
        error.empty() ? std::move(snapshot) : nullptr;
    // Keep the authenticated client used for pause even if the editor closes.
    ui.collaborationUploadTask = std::async(
        std::launch::async,
        [client = ui.collaborationSaveClient, file = ui.collaborationFile,
         bytes = std::move(bytes), error = std::move(error)]() mutable {
            return UploadAndResumeCollaboration(client, file, bytes,
                                                std::move(error));
        });
}

void App::LogInWith(OAuthProvider provider, OidcIntent intent) {
    // Making an account also answers with a session, so both sign in
    providerLogin.Start(provider, intent, loginUi.error);
}

void App::PollProviderLogin() {
    bool signedIn = false;
    std::string message;
    if (!providerLogin.Finished(session, signedIn, message))
        return;
    loginUi.error = message;
    if (signedIn) {
        // The same setup as a password login, so sharing and the account
        // screen work for provider accounts too
        ++sessionGeneration;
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
            download =
                std::async(std::launch::async, [server = server, id,
                                                file = library.CloudFile(id)] {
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
            download =
                std::async(std::launch::async, [server = server, note = *note] {
                    NoteDownload result;
                    result.id = note.id;
                    result.error = FetchSharedNote(server, note, result.bytes);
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
    if (editorUi.collaborationRejoin.erase(id))
        BeginCollaboration();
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

std::string App::MoveNote(const std::string& id, const std::string& folderId) {

    std::string newId = library.MoveNote(id, folderId);

    if (newId.empty() || newId == id) {

        return newId;
    }

    auto node = editorUi.canvases.extract(id);

    if (!node.empty()) {

        node.key() = newId;
        editorUi.canvases.insert(std::move(node));
    }

    editorUi.importer.RenameNote(id, newId);

    if (editorUi.cameraNoteId == id) {

        editorUi.cameraNoteId = newId;
    }

    if (openNoteId == id) {

        openNoteId = newId;
    }

    editorUi.sharing.shares.erase(id);
    editorUi.sharing.publicState.erase(id);

    if (editorUi.cloudNoteId == id) {

        editorUi.cloudNoteId.clear();
    }

    textindex::MoveNote(id, newId);
    return newId;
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
    ui.cloudDelete = std::async(std::launch::async, [server = server, file] {
        return DeleteCloudNote(server, file);
    });
    return true;
}

void App::FinishCloudDelete() {
    LibraryUi& ui = libraryUi;
    if (!ui.cloudDelete.valid() || ui.cloudDelete.wait_for(std::chrono::seconds(
                                       0)) != std::future_status::ready) {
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
    if (editorUi.collaboration)
        return SaveCollaboration();
    if (editorUi.collaborationBusy()) {
        editorUi.saveError = "Collaboration is busy";
        return false;
    }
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
    canvas->second.CaptureLayout();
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

bool App::SaveOpenNoteToCloud() { return SaveNoteToCloud(openNoteId); }

bool App::SaveNoteToCloud(const std::string& id) {
    EditorUi& ui = editorUi;
    if (ui.collaboration)
        return SaveCollaboration();
    if (ui.collaborationBusy()) {
        ui.cloudError = "Collaboration is busy";
        return false;
    }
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
    canvas->second.CaptureLayout();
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
    ui.cloudSaving =
        std::async(std::launch::async, [server = server, name, owner,
                                        bytes = std::move(bytes)] {
            return owner.empty() ? UploadNote(server, name, bytes)
                                 : UploadSharedNote(server, owner, name, bytes);
        });
    return true;
}

void App::FinishCloudSave() {
    EditorUi& ui = editorUi;
    if (!ui.cloudSaving.valid() || ui.cloudSaving.wait_for(std::chrono::seconds(
                                       0)) != std::future_status::ready) {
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
    // The interval from the Saving tab. Recovery copies keep the default,
    // so a long interval still protects the work in between
    ui.localAutosave.SetDelay(settings.autosaveDelay);
    ui.cloudAutosave.SetDelay(settings.autosaveDelay);
    // A note that was just opened is as it is on disk and in the cloud,
    // so only changes made after this get saved
    if (ui.autosaveNoteId != openNoteId) {
        ui.autosaveNoteId = openNoteId;
        ui.localAutosave.Reset(time, version);
        ui.cloudAutosave.Reset(time, version);
        ui.recoveryTimer.Reset(time, version);
        // Unsaved changes kept from before, or restored from a recovery
        // copy, aren't in the cloud yet
        ui.cloudVersion = canvas->second.IsSaved() ? version : NoteVersion();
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
    ui.recoveryTimer.Update(time, version, busy);
}

bool App::NeedsRecoveryCopy(const std::string& id, const Canvas& canvas) const {
    // A held copy is a crash's, so writing over it would lose it
    auto written = recoveryWritten.find(id);
    return ::NeedsRecoveryCopy(
        VersionOf(canvas), canvas.IsSaved(), recoveryHeld.count(id) > 0,
        written == recoveryWritten.end() ? nullptr : &written->second);
}

bool App::WriteRecoveryCopy(const std::string& id) {
    auto canvas = editorUi.canvases.find(id);
    const NoteSummary* note = library.FindNote(id);
    if (canvas == editorUi.canvases.end() || !note) {
        return false;
    }
    RecoveryCopy copy;
    copy.noteId = id;
    copy.title = note->title;
    copy.shared = library.IsOnServer(id);
    copy.ownerId = note->owner.id;
    copy.notesFolder = libraryUi.notesFolder;
    copy.savedAt = now;
    // Pages and layers are written from the layout, like a save
    canvas->second.CaptureLayout();
    if (!WriteNoteBytes(*note, canvas->second.GetTree(),
                        canvas->second.Comments().All(), copy.bytes) ||
        !recovery.Write(copy)) {
        recoveryError = "Couldn't write a recovery copy of \"" + note->title +
                        "\". Trying again soon";
        return false;
    }
    recoveryWritten[id] = VersionOf(canvas->second);
    recoveryError.clear();
    return true;
}

void App::UpdateRecovery() {
    EditorUi& ui = editorUi;
    // Saved (by hand, autosave or an upload), thrown away or deleted:
    // the copy isn't needed. Undoing back to the saved change counts too
    for (auto it = recoveryWritten.begin(); it != recoveryWritten.end();) {
        auto canvas = ui.canvases.find(it->first);
        if (!settings.crashRecovery || canvas == ui.canvases.end() ||
            canvas->second.IsSaved()) {
            recovery.Remove(it->first);
            it = recoveryWritten.erase(it);
        } else {
            ++it;
        }
    }
    if (!settings.crashRecovery || recovery.Folder().empty()) {
        return;
    }
    double time = SteadySeconds();
    // The open note waits until the user stops, like autosave
    auto open = ui.canvases.find(openNoteId);
    if (ui.autosaveNoteId == openNoteId && open != ui.canvases.end() &&
        ui.recoveryTimer.Due(time,
                             NeedsRecoveryCopy(openNoteId, open->second))) {
        ui.recoveryTimer.Started();
        ui.recoveryTimer.Finished(time, WriteRecoveryCopy(openNoteId));
    }
    // A note left before its copy was written isn't changing, so it's
    // written now
    if (time < recoveryRetryAt) {
        return;
    }
    for (const auto& [id, canvas] : ui.canvases) {
        if (id != openNoteId && NeedsRecoveryCopy(id, canvas) &&
            !WriteRecoveryCopy(id)) {
            recoveryRetryAt = time + AutosaveTimer::kRetryDelay;
            break;
        }
    }
}

void App::RunAutosave() {
    EditorUi& ui = editorUi;
    // The save prompt decides, so Don't save isn't undone by autosave. A
    // collaboration saves through its own session, which an upload or a
    // write to disk would get in the way of
    if (savePrompt.reason != SavePromptReason::None || ui.collaboration) {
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

NoteSaveState App::SaveStateOf(const std::string& id) {
    NoteSaveState state;
    state.id = id;
    auto canvas = editorUi.canvases.find(id);
    const NoteSummary* note = library.FindNote(id);
    if (canvas == editorUi.canvases.end() || !note) {
        return state; // nothing open, so nothing to save
    }
    state.unsaved = !canvas->second.IsSaved();
    state.shared = library.IsOnServer(id);
    state.viewOnly = note->viewOnly;
    return state;
}

SaveSetup App::CurrentSaveSetup() const {
    SaveSetup setup;
    setup.settings = settings;
    setup.hasNotesFolder = libraryUi.notesFolder[0] != '\0';
    setup.signedIn = server.Ready();
    return setup;
}

bool App::LocalAutosaveDue() const {
    const EditorUi& ui = editorUi;
    auto canvas = ui.canvases.find(openNoteId);
    NoteSaveState note;
    note.shared = library.IsOnServer(openNoteId);
    if (ui.autosaveNoteId != openNoteId || canvas == ui.canvases.end() ||
        !LocalAutosaveApplies(note, CurrentSaveSetup())) {
        return false;
    }
    return ui.localAutosave.Due(SteadySeconds(), !canvas->second.IsSaved());
}

bool App::CloudAutosaveDue() {
    const EditorUi& ui = editorUi;
    auto canvas = ui.canvases.find(openNoteId);
    if (ui.autosaveNoteId != openNoteId || canvas == ui.canvases.end() ||
        !library.FindNote(openNoteId) || ui.cloudSaving.valid() ||
        !CloudAutosaveApplies(SaveStateOf(openNoteId), CurrentSaveSetup())) {
        return false;
    }
    return ui.cloudAutosave.Due(SteadySeconds(),
                                VersionOf(canvas->second) != ui.cloudVersion);
}

std::vector<std::string> App::UnsavedNotes() {
    std::vector<NoteSaveState> notes;
    for (const auto& entry : editorUi.canvases) {
        notes.push_back(SaveStateOf(entry.first));
    }
    return NotesToAsk(notes);
}

void App::CloseEditor() {
    editorUi.exporter.Cancel();
    editorUi.importer.Cancel();
    editorUi.comments.Reset();
    editorUi.textEdit = {};
    screen = Screen::Library;
}

void App::LeaveEditor() {
    StopEditingText(editorUi);
    SaveSetup setup = CurrentSaveSetup();
    LeaveAction action = ActionOnLeave(SaveStateOf(openNoteId), setup);
    // Local autosave would save it in a few seconds anyway, so it's saved
    // now, before another note opens
    if (action == LeaveAction::SaveThenLeave) {
        if (SaveOpenNote()) {
            editorUi.autosaved = true;
            action = LeaveAction::Leave;
        } else {
            action = ActionAfterFailedSave(setup);
        }
    }
    if (action == LeaveAction::Leave) {
        CloseEditor();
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
    NoteSaveState open = SaveStateOf(openNoteId);
    if (open.unsaved && LocalAutosaveApplies(open, CurrentSaveSetup()) &&
        SaveOpenNote()) {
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
    std::vector<NoteSaveState> notes;
    for (const std::string& id : prompt.noteIds) {
        notes.push_back(SaveStateOf(id));
    }
    prompt.noteIds = NotesToAsk(notes);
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

RestoreKind App::HowToRestoreCopy(size_t index) {
    const RecoveryCopy& copy = recoveryOffered[index];
    RestoreContext context;
    context.notesFolder = libraryUi.notesFolder;
    context.signedIn = server.Ready();
    // The same kind of note as the copy: a shared note isn't restored into
    // the user's own note with the same id, or the other way round
    const NoteSummary* note = library.FindNote(copy.noteId);
    context.noteExists = note && library.IsOnServer(copy.noteId) == copy.shared;
    context.viewOnly = context.noteExists && note->viewOnly;
    std::error_code error;
    context.copyFolderExists =
        !copy.notesFolder.empty() &&
        std::filesystem::is_directory(std::filesystem::u8path(copy.notesFolder),
                                      error);
    return HowToRestore(copy, context);
}

bool App::RestoreCopy(size_t index) {
    if (index >= recoveryOffered.size()) {
        return false;
    }
    RecoveryCopy copy = recoveryOffered[index];
    RestoreKind kind = HowToRestoreCopy(index);
    if (!CanRestore(kind)) {
        restoreError = RestoreProblem(kind);
        return false;
    }
    // Its notes folder first. Switching lists the copies again, so this
    // one is found again by its note, then restored from there
    if (kind == RestoreKind::SwitchFolder) {
        bool opened = true;
        if (copy.notesFolder.empty()) {
            UseSampleNotes();
        } else {
            opened = UseNotesFolder(copy.notesFolder);
        }
        if (!opened) {
            restoreError = "Couldn't open " + copy.notesFolder;
            return false;
        }
        for (size_t i = 0; i < recoveryOffered.size(); i++) {
            if (recoveryOffered[i].noteId == copy.noteId &&
                HowToRestoreCopy(i) != RestoreKind::SwitchFolder) {
                return RestoreCopy(i);
            }
        }
        restoreError = "Couldn't find the copy of \"" + copy.title +
                       "\" after opening its folder";
        return false;
    }

    std::string id = copy.noteId;
    if (kind == RestoreKind::AsNewNote) {
        id = library.CreateNote("", now);
        if (id.empty()) {
            restoreError = "Couldn't make a new note to restore it into";
            return false;
        }
        std::string renamed =
            library.RenameNote(id, copy.title + " (recovered)");
        if (!renamed.empty()) {
            id = renamed;
        }
    }

    // Replaces anything open for the note: the copy is newer than what
    // was loaded from disk
    editorUi.canvases.erase(id);
    Canvas& canvas = editorUi.canvases[id];
    NoteSummary read;
    std::vector<Comment> comments;
    if (!ReadNoteBytes(copy.bytes, read, &canvas.GetTree(), &comments)) {
        editorUi.canvases.erase(id);
        restoreError = "The copy of \"" + copy.title + "\" couldn't be read";
        return false;
    }
    canvas.Replay();
    canvas.Comments().Load(std::move(comments));
    // Not marked saved: the changes are only in the copy until the user
    // saves them
    if (kind == RestoreKind::AsNewNote) {
        for (const std::string& tag : read.tags) {
            library.AddTag(id, tag);
        }
    }

    // From here it's one of this run's copies, deleted once the note is
    // saved or thrown away. A new note's copy goes under its own id
    recoveryHeld.erase(copy.noteId);
    recoveryOffered.erase(recoveryOffered.begin() + index);
    if (id != copy.noteId) {
        recovery.Remove(copy.noteId);
        WriteRecoveryCopy(id);
    } else {
        recoveryWritten[id] = VersionOf(canvas);
    }
    restoreError.clear();
    OpenNote(id);
    return true;
}

void App::DiscardCopy(size_t index) {
    if (index >= recoveryOffered.size()) {
        return;
    }
    recovery.Remove(recoveryOffered[index].noteId);
    recoveryHeld.erase(recoveryOffered[index].noteId);
    recoveryOffered.erase(recoveryOffered.begin() + index);
    restoreError.clear();
}

void App::KeepCopiesForLater() {
    recoveryLater = true;
    restoreError.clear();
}

bool App::RenameOpenNote(const std::string& title) {
    if (editorUi.collaboration || editorUi.collaborationBusy())
        return false;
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

static ManualUi intro;

void App::Frame() {
    now = std::time(nullptr);
    UpdateAccount(*this);
    FinishCloudSave();
    UpdateSavePrompt();
    UpdateEditorCollaboration();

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
    // The app's own full window stays square
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar();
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
        DrawEditorScreen(*this);
        break;
    case Screen::Marketplace:
        DrawMarketplaceScreen(*this);
        break;
    case Screen::Plugins:
        DrawPluginsScreen(*this);
        break;
    case Screen::Manual:
        DrawManualScreen(*this);
        break;
    case Screen::Settings:
        DrawSettingsScreen(*this);
        break;
    case Screen::Account:
        DrawAccountScreen(*this);
        break;
    }

    if (drawIntro && screen != Screen::Login) {
        drawIntro = DrawIntroManual(*this, intro);
    }

    ImGui::End();
    DrawSavePrompt(*this);
    DrawRecoveryPrompt(*this);

    // The overlay's key, from TrackNote's own window, when the OS can't
    // watch it in every app. When it can, the OS takes the key first
    if (!overlayUi.keyProblem.empty() &&
        abstrack::HotkeyPressed(editorUi.shortcuts, kShortcutOverlay)) {
        overlayUi.Toggle();
    }

    // After drawing, so this frame's changes count
    UpdateAutosave();
    RunAutosave();
    UpdateRecovery(); // after autosave, so a note it just saved isn't copied

    // Settings and shortcuts can change on any screen, or in the editor's
    // Settings window
    SaveSettings();
}
