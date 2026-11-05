#include "auth/Auth.hpp"

#include "auth/Wipe.hpp"

#include <curl/curl.h>

#include <cstring>
#include <memory>
#include <regex>
#include <string>
#include <thread>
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

bool ParseLoginResponse(const std::string& body, std::string& token) {
    token.clear();
    const std::string key = "\"token\"";
    size_t at = body.find(key);
    if (at == std::string::npos) return false;
    at += key.size();
    auto skipSpace = [&] {
        while (at < body.size() && (body[at] == ' ' || body[at] == '\t' ||
                                    body[at] == '\n' || body[at] == '\r')) {
            ++at;
        }
    };
    skipSpace();
    if (at >= body.size() || body[at] != ':') return false;
    ++at;
    skipSpace();
    if (at >= body.size() || body[at] != '"') return false;
    ++at;

    size_t end = body.find('"', at);
    if (end == std::string::npos) return false;
    size_t length = end - at;
    if (length < 16 || length > 512) return false;
    for (size_t i = at; i < end; ++i) {
        char c = body[i];
        bool allowed = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                       (c >= '0' && c <= '9') || std::strchr("-._~+/=", c);
        if (!allowed) return false; // also stops escapes and control chars
    }
    token.assign(body, at, length);
    return true;
}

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
    // A new login never keeps an old token. The server issues a fresh id
    session.Clear();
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

void EndSession(Session& session) {
    std::string token = session.Release();
    if (token.empty()) return;

    // The request gets its own Session holding the token, since this one is
    // already signed out. The thread wipes everything when it's done
    std::thread([token = std::move(token)]() mutable {
        const std::string url = "";  // Must be https
        Session revoking;
        revoking.Set(std::move(token));
        Wipe(token);
        HttpResponse response;
        HttpsPost(url, "", response, &revoking);
        Wipe(response.body);
    }).detach();
}

// TODO: OAuth login method
void AuthenticateWithProvider(OAuthProvider provider) {
    (void)provider;
}
