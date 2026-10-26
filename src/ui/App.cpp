#include "./App.hpp"

#include "model/DiskNoteSource.hpp"

#include "imgui.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <curl/curl.h>
#include <regex>
#include <sstream>

void Wipe(std::string &s) {
    if (!s.empty()) Wipe(s.data(), s.size());
    s.clear();
}

App::App(const std::string& notesFolder)
    : fonts(LoadTheme()), now(std::time(nullptr)) {
    if (notesFolder.empty() || !UseNotesFolder(notesFolder)) {
        UseSampleNotes();
    }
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
    libraryUi.notesFolder[0] = '\0';
}


// TODO: Actually make this link to something
bool App::Register() {

    if (loginUi.username[0] == '\0' || loginUi.password[0] == '\0') {
        loginUi.error = "Enter a username and password";
        return false;
    }

    // Client side field check
    std::regex pattern(R"(^[A-Za-z0-9._%+-]+@[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)*\.[A-Za-z]{2,}$)");
    int password_length = std::strlen(loginUi.password);
    if (!std::regex_match(loginUi.username, pattern)) {
        loginUi.error = "Invalid Email";
        if (password_length < 15 || password_length > 64) {
            loginUi.error += ". Invalid password length (15 to 64 characters)";
        }
        return false;
    }
    if (password_length < 15 || password_length > 64) {
        loginUi.error = "Invalid password length (15 to 64 characters)";
        return false;
    }
    int complexity = 4; // TODO: Password complexity given by zxcvbn
    if (complexity < 1) {
        loginUi.error = "Password is too simple, complexity " + std::to_string(complexity) + " < 1";
        return false;
    }

    // TODO: Move network code from LogIn here
}

// no login management yet so any two non-empty inputs gets "logged in"
// TODO: needs actual logic for logging in and authenticating
bool App::LogIn() {
    if (loginUi.username[0] == '\0' || loginUi.password[0] == '\0') {
        loginUi.error = "Enter a username and password";
        return false;
    }

    // TODO: Make the curl init happen once on app start, this inits every login
    /* https://curl.se/libcurl/c/http-post.html */
    CurlPtr curl(curl_easy_init());
    CURLcode result = curl_global_init(CURL_GLOBAL_ALL);
    if (!curl) {
        loginUi.error = "Could not connect to the internet";
        return false;
    }

    if (curl) {
        std::ostringstream oss;
        oss << "username=" << loginUi.username << "&password=" << loginUi.password;
        std::string body = oss.str();
        Wipe(loginUi.password, sizeof(loginUi.password));

        const std::string url = ""; // Must be https
        std::string response;

        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl.get(), CURLOPT_POST, 1L);
        curl_easy_setopt(curl.get(), CURLOPT_COPYPOSTFIELDS, body.c_str());

        // Keep TLS
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);

        curl_easy_setopt(curl.get(), CURLOPT_PROTOCOLS_STR, "https");
        curl_easy_setopt(curl.get(), CURLOPT_FOLLOWLOCATION, 0L);
        curl_easy_setopt(curl.get(), CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(curl.get(), CURLOPT_SSL_VERIFYHOST, 2L);
        curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 15L);
        curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 7L);
        curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);

        CURLcode rc = curl_easy_perform(curl.get());

        Wipe(body, sizeof(body));

        /* TODO: If a user sends arbitrary input then there will be unexpected behaviour that must be handled in the server */
    }

    

    // The password isnt needed after this, so it doesn't stay in memory
    std::fill(std::begin(loginUi.password), std::end(loginUi.password), '\0');
    loginUi.error.clear();
    screen = Screen::Library;
    return false;
}

// TODO: OAuth login method
void App::LogInWith(OAuthProvider provider) {
    (void)provider;
}

void App::OpenNote(const std::string& id) {
    library.MarkOpened(id, now);
    openNoteId = id;
    screen = Screen::Editor;

    auto [it, added] = editorUi.canvases.try_emplace(id);
    if (added) {
        Canvas& canvas = it->second;
        if (library.LoadContent(id, canvas.GetTree())) {
            canvas.Replay();
        }
        canvas.MarkSaved();
    }
}

bool App::SaveOpenNote() {
    auto canvas = editorUi.canvases.find(openNoteId);
    if (canvas == editorUi.canvases.end()) {
        return false;
    }
    canvas->second.EndErase();
    if (!library.SaveContent(openNoteId, canvas->second.GetTree(), now)) {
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
    }

    ImGui::End();
}
