#include "auth/Auth.hpp"

#include "auth/Wipe.hpp"

#include <curl/curl.h>

#include <cstring>
#include <memory>
#include <regex>
#include <string>
#include <utility>

namespace {

struct CurlDeleter {
    void operator()(CURL* c) const {
        if (c) curl_easy_cleanup(c);
    }
};
using CurlPtr = std::unique_ptr<CURL, CurlDeleter>;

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

    bool sent = HttpsPost(url, body, out);
    Wipe(body);
    if (!sent) {
        error = out.error;
        return false;
    }
    return true;
}

}  // namespace

// TODO: Actually make this link to something
bool RegisterAccount(const char* username, char* password, size_t passwordSize,
                     std::string& message) {
    if (username[0] == '\0' || password[0] == '\0') {
        message = "Enter a username and password";
        return false;
    }

    // Client side field check
    static const std::regex pattern(
        R"(^[A-Za-z0-9._%+-]+@[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)*\.[A-Za-z]{2,}$)");
    const int password_length = static_cast<int>(std::strlen(password));

    // Collect every problem so the user sees them all at once
    std::string problems;
    auto addProblem = [&problems](const std::string& msg) {
        if (!problems.empty()) problems += ". ";
        problems += msg;
    };

    if (!std::regex_match(username, pattern)) {
        addProblem("Invalid Email");
    }

    if (password_length < 15 || password_length > 64) {
        addProblem("Invalid password length (15 to 64 characters)");
    }

    for (int i = 0; i < password_length; ++i) {
        unsigned char c = static_cast<unsigned char>(password[i]);
        if (c < 32 || c > 126) {
            addProblem("Invalid character, ASCII 32 to 126 inclusive only");
            break;
        }
    }

    if (!problems.empty()) {
        message = problems;
        return false;
    }

    int complexity = 4; // TODO: Password complexity given by zxcvbn
    if (complexity < 1) {
        message = "Password is too simple, complexity " + std::to_string(complexity) + " < 1";
        return false;
    }

    HttpResponse response;
    std::string url = "";
    if (!PostCredentials(url, username, password, passwordSize, response, message)) {
        return false;
    }

    // TODO: Parse response.body, possibly session token when an account is made
    Wipe(response.body);

    long status = response.status;
    if (status == 400 || status == 409 || status == 422) {
        message = "Couldn't create account. Check account details.";
        return false;
    }
    if (status != 200 && status != 201) {
        message = "Registration failed. Server error (" + std::to_string(status) + ")";
        return false;
    }

    message = "Sent confirmation email if an account doesn't exist";
    return true;
}

// TODO: needs actual logic for logging in and authenticating
bool Authenticate(const char* username, char* password, size_t passwordSize,
                  Session& session, std::string& message) {
    const std::string url = "";  // Must be https
    HttpResponse response;
    if (!PostCredentials(url, username, password, passwordSize, response, message)) {
        return false;
    }

    if (response.status == 401 || response.status == 403) {
        Wipe(response.body);
        message = "Incorrect username or password";
        return false;
    }
    if (response.status != 200) {
        Wipe(response.body);
        message = "Login failed (server error " + std::to_string(response.status) + ")";
        return false;
    }

    // Server must validate arbitrary input
    std::string token;
    bool parsed = ParseLoginResponse(response.body, token);
    Wipe(response.body);
    if (!parsed) {
        Wipe(token);
        message = "Login failed (unexpected server response)";
        return false;
    }
    session.Set(std::move(token));

    message.clear();
    return true;
}

// TODO: OAuth login method
void AuthenticateWithProvider(OAuthProvider provider) {
    (void)provider;
}
