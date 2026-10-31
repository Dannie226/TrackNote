#include "./App.hpp"

#include "model/DiskNoteSource.hpp"

#include "imgui.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <curl/curl.h>
#include <memory>
#include <regex>
#include <sstream>
#include <string>

namespace {

// Zeroes memory in a way the compiler can't optimize away
void Wipe(void* p, size_t n) {
    if (!p || n == 0) return;
#if defined(__GLIBC__) || defined(__OpenBSD__) || defined(__FreeBSD__)
    explicit_bzero(p, n);
#else
    volatile unsigned char* v = static_cast<volatile unsigned char*>(p);
    while (n--) *v++ = 0;
#endif
}

void Wipe(std::string& s) {
    if (!s.empty()) Wipe(s.data(), s.size());
    s.clear();
}

struct CurlDeleter {
    void operator()(CURL* c) const {
        if (c) curl_easy_cleanup(c);
    }
};
using CurlPtr = std::unique_ptr<CURL, CurlDeleter>;

size_t WriteCb(char* ptr, size_t size, size_t nmemb, void* userdata) {
    constexpr size_t kMaxResponse = 64 * 1024;  // don't let a bad server eat memory
    auto* out = static_cast<std::string*>(userdata);
    size_t n = size * nmemb;
    if (out->size() + n > kMaxResponse) return 0;  // abort transfer
    out->append(ptr, n);
    return n;
}

// Appends the escaped field straight onto `out`, wiping libcurl's temporary
// copy before freeing it. Appending (instead of returning a string) avoids
// leaving an unwiped temporary std::string holding the escaped value
bool AppendEscapedAndWipe(CURL* curl, const char* s, std::string& out) {
    char* esc = curl_easy_escape(curl, s, 0);
    if (!esc) return false;
    out.append(esc);
    Wipe(esc, std::strlen(esc));
    curl_free(esc);
    return true;
}

bool CurlReady() {
    // We do it here as a static to make it thread safe
    // so curl is only initialized once
    static const bool ok = (curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK);
    return ok;
}

void SetHttpsOptions(CURL* curl, const std::string& url, std::string* response) {
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, response);
 
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
#else
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS, static_cast<long>(CURLPROTO_HTTPS));
#endif
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_SSLVERSION, static_cast<long>(CURL_SSLVERSION_TLSv1_2));
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 7L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "TrackNote");
}

bool HttpsRequest(const std::string& url, const std::string* postBody, const Session* session,
                  HttpResponse& out) {
    out = {};
    if (!CurlReady()) {
        out.error = "Could not initialize networking";
        return false;
    }
    CurlPtr curl(curl_easy_init());
    if (!curl) {
        out.error = "Could not initialize networking";
        return false;
    }

    SetHttpsOptions(curl.get(), url, &out.body);
    if (postBody) {
        curl_easy_setopt(curl.get(), CURLOPT_POST, 1L);
        curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDS, postBody->c_str());
        curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDSIZE, static_cast<long>(postBody->size()));
    } else {
        curl_easy_setopt(curl.get(), CURLOPT_HTTPGET, 1L);
    }

    // The header list isn't copied by libcurl, so it has to outlive the
    // request. Each node holds a copy of the token that gets wiped after
    curl_slist* headers = nullptr;
    if (session) {
        std::string header;
        if (session->AuthHeader(header)) {
            headers = curl_slist_append(headers, header.c_str());
        }
        Wipe(header);
        if (headers) curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers);
    }

    CURLcode rc = curl_easy_perform(curl.get());

    for (curl_slist* node = headers; node; node = node->next) {
        Wipe(node->data, std::strlen(node->data));
    }
    curl_slist_free_all(headers);

    if (rc != CURLE_OK) {
        Wipe(out.body);
        out.error = (rc == CURLE_OPERATION_TIMEDOUT)
            ? "Connection timed out"
            : "Could not connect to the server";
        return false;
    }
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &out.status);
    return true;
}

// Pulls the session token out of a successful login response.
// TODO: the server's response format isn't decided yet. Fill this in to
// read the token (JSON field, header, whatever it ends up being) into
// `token`. Return false if the response has no usable token, and LogIn
// will fail instead of signing in without a session. Until then it
// accepts the response and leaves `token` empty, so the session stays
// signed out
bool ParseLoginResponse(const std::string& body, std::string& token) {
    (void)body;
    token.clear();
    return true;
}

bool PostCredentials(const std::string& url, const char* username, char* password, size_t passwordSize, HttpResponse& out, std::string& error) {
    out = {};

    CurlPtr curl(CurlReady() ? curl_easy_init() : nullptr);
    if (!curl) {
        Wipe(password, passwordSize);
        error = "Could not initialize networking";
        return false;
    }

    // Build the body, then wipe the UI password right away. The body is
    // reserved up front (63 chars * 3 for each escaped field plus labels fits
    // well under 512) so it never reallocates and leaves stale copies behind
    std::string body;
    body.reserve(512);
    body += "username=";
    bool ok = AppendEscapedAndWipe(curl.get(), username, body);
    body += "&password=";
    ok = AppendEscapedAndWipe(curl.get(), password, body) && ok;
    Wipe(password, passwordSize);

    if (!ok) {
        Wipe(body);
        error = "Could not encode the request";
        return false;
    }

    bool sent = HttpsRequest(url, &body, nullptr, out);
    Wipe(body);
    if (!sent) {
        error = out.error;
        return false;
    }
    return true;
}

}  // namespace

bool HttpsGet(const std::string& url, HttpResponse& out, const Session* session) {
    return HttpsRequest(url, nullptr, session, out);
}

bool HttpsPost(const std::string& url, const std::string& body, HttpResponse& out,
               const Session* session) {
    return HttpsRequest(url, &body, session, out);
}

Session::~Session() { Clear(); }

bool Session::Active() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return !token_.empty();
}

void Session::Set(std::string&& token) {
    std::lock_guard<std::mutex> lock(mutex_);
    Wipe(token_);
    token_ = std::move(token);
}

void Session::Clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    Wipe(token_);
}

bool Session::AuthHeader(std::string& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (token_.empty()) return false;
    out = "Authorization: Bearer ";
    out += token_;
    return true;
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
    static const std::regex pattern(
        R"(^[A-Za-z0-9._%+-]+@[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)*\.[A-Za-z]{2,}$)");
    const int password_length = static_cast<int>(std::strlen(loginUi.password));

    // Collect every problem so the user sees them all at once
    std::string problems;
    auto addProblem = [&problems](const std::string& msg) {
        if (!problems.empty()) problems += ". ";
        problems += msg;
    };

    if (!std::regex_match(loginUi.username, pattern)) {
        addProblem("Invalid Email");
    }

    if (password_length < 15 || password_length > 64) {
        addProblem("Invalid password length (15 to 64 characters)");
    }

    for (int i = 0; i < password_length; ++i) {
        unsigned char c = static_cast<unsigned char>(loginUi.password[i]);
        if (c < 32 || c > 126) {
            addProblem("Invalid character, ASCII 32 to 126 inclusive only");
            break;
        }
    }

    if (!problems.empty()) {
        loginUi.error = problems;
        return false;
    }

    int complexity = 4; // TODO: Password complexity given by zxcvbn
    if (complexity < 1) {
        loginUi.error = "Password is too simple, complexity " + std::to_string(complexity) + " < 1";
        return false;
    }

    HttpResponse response;
    std::string url = "";
    if (!PostCredentials(url, loginUi.username, loginUi.password, sizeof(loginUi.password), response, loginUi.error)) {
        return false;
    }

    // TODO: Parse response.body, possibly session token when an account is made
    Wipe(response.body);

    long status = response.status;
    if (status == 400 || status == 409 || status == 422) {
        loginUi.error = "Couldn't create account. Check account details.";
        return false;
    }
    if (status != 200 && status != 201) {
        loginUi.error = "Registration failed. Server error (" + std::to_string(status) + ")";
        return false;
    }

    loginUi.error.clear();
    loginUi.error = "Sent confirmation email if an account doesn't exist";
    return true;
}

// no login management yet so any two non-empty inputs gets "logged in"
// TODO: needs actual logic for logging in and authenticating
bool App::LogIn() {
    if (loginUi.username[0] == '\0' || loginUi.password[0] == '\0') {
        loginUi.error.clear();
        screen = Screen::Library;
        return true;
    }

    const std::string url = "";  // Must be https
    HttpResponse response;
    if (!PostCredentials(url, loginUi.username, loginUi.password, sizeof(loginUi.password), response, loginUi.error)) {
        return false;
    }

    if (response.status == 401 || response.status == 403) {
        Wipe(response.body);
        loginUi.error = "Incorrect username or password";
        return false;
    }
    if (response.status != 200) {
        Wipe(response.body);
        loginUi.error = "Login failed (server error " + std::to_string(response.status) + ")";
        return false;
    }

    // Server must validate arbitrary input
    std::string token;
    bool parsed = ParseLoginResponse(response.body, token);
    Wipe(response.body);
    if (!parsed) {
        Wipe(token);
        loginUi.error = "Login failed (unexpected server response)";
        return false;
    }
    session.Set(std::move(token));

    loginUi.error.clear();
    screen = Screen::Library;
    return true;
}
void App::LogOut() {
    session.Clear();
    loginUi.error.clear();
    screen = Screen::Login;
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
