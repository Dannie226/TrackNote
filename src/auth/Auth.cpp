#include "auth/Auth.hpp"

#include "auth/Wipe.hpp"

#include <cstring>
#include <regex>
#include <string>
#include <utility>

namespace {

// The server's base address and the routes under it (server/cmd/server.go
// on the server_auth branch)
constexpr const char* kServerBase = "https://tracknoteapp.com";
constexpr const char* kRegisterPath = "/account/basic/create/new";
constexpr const char* kLoginPath = "/account/basic/verify";

std::string Url(const char* path) { return std::string(kServerBase) + path; }

// Appends `s` as the inside of a JSON string. Quotes, backslashes and
// control characters are escaped, UTF-8 passes through as it is. Writes
// straight onto `out` so no temporary copy of a password is left behind
void AppendJsonEscaped(const char* s, std::string& out) {
    static const char hex[] = "0123456789abcdef";
    for (; *s; ++s) {
        unsigned char c = static_cast<unsigned char>(*s);
        if (c == '"' || c == '\\') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c < 0x20) {
            out += "\\u00";
            out += hex[c >> 4];
            out += hex[c & 0xF];
        } else {
            out += static_cast<char>(c);
        }
    }
}

// Sends {"username":..,"password":..[,"email":..]} as JSON. The UI
// password is wiped as soon as the body is built, whatever happens next
bool PostCredentials(const std::string& url, const char* username,
                     const char* email, char* password, size_t passwordSize,
                     HttpResponse& out, std::string& error) {
    // The body is reserved up front so it never reallocates and leaves stale
    // copies behind. 63 chars per field, each escaping to at most 6, for up
    // to three fields plus the labels, fits well under 2048
    std::string body;
    body.reserve(2048);
    body += "{\"username\":\"";
    AppendJsonEscaped(username, body);
    body += "\",\"password\":\"";
    AppendJsonEscaped(password, body);
    body += '"';
    if (email) {
        body += ",\"email\":\"";
        AppendJsonEscaped(email, body);
        body += '"';
    }
    body += '}';
    Wipe(password, passwordSize);

    bool sent = HttpsPost(url, body, out, nullptr, "application/json");
    Wipe(body);
    if (!sent) {
        error = out.error;
        return false;
    }
    return true;
}

}  // namespace

bool IsValidSessionId(const std::string& id) {
    if (id.size() < 16 || id.size() > 512) return false;
    for (char c : id) {
        bool allowed = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                       (c >= '0' && c <= '9') || std::strchr("-._~+/=", c);
        // A NUL is "allowed" by strchr, which would match the terminator
        if (!allowed || c == '\0') return false;
    }
    return true;
}

bool RegisterAccount(const char* username, char* password, size_t passwordSize,
                     std::string& message) {
    if (username[0] == '\0' || password[0] == '\0') {
        message = "Enter an email and password";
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

    // The account's username is its email, and the server wants the email
    // as its own field for the confirmation message
    HttpResponse response;
    if (!PostCredentials(Url(kRegisterPath), username, username, password,
                         passwordSize, response, message)) {
        return false;
    }
    Wipe(response.body);
    Wipe(response.sessionCookie);

    long status = response.status;
    if (status == 400 || status == 409 || status == 422) {
        message = "Couldn't create account. Check account details.";
        return false;
    }
    // The server answers 500 for every failure, including an email that
    // is already registered
    if (status == 500) {
        message = "Couldn't create account. It may already exist, or the "
                  "server had a problem.";
        return false;
    }
    if (status != 200 && status != 201) {
        message = "Registration failed. Server error (" + std::to_string(status) + ")";
        return false;
    }

    message = "Check your email to confirm your account";
    return true;
}

bool Authenticate(const char* username, char* password, size_t passwordSize,
                  Session& session, std::string& message) {
    // A new login never keeps an old id. The server issues a fresh one
    session.Clear();
    HttpResponse response;
    if (!PostCredentials(Url(kLoginPath), username, nullptr, password,
                         passwordSize, response, message)) {
        return false;
    }
    Wipe(response.body);

    if (response.status == 401 || response.status == 403) {
        Wipe(response.sessionCookie);
        message = "Incorrect username or password";
        return false;
    }
    // The server answers 500 for a wrong password, an unknown account and
    // an account that isn't confirmed yet, so we can't tell them apart
    if (response.status == 500) {
        Wipe(response.sessionCookie);
        message = "Couldn't log in. Check your email and password, and that "
                  "you've confirmed your account.";
        return false;
    }
    if (response.status != 200) {
        Wipe(response.sessionCookie);
        message = "Login failed (server error " + std::to_string(response.status) + ")";
        return false;
    }

    // The session id arrives as the TrackNote_SessionID cookie. Server must
    // validate arbitrary input, and so must we before it goes in a header
    if (!IsValidSessionId(response.sessionCookie)) {
        Wipe(response.sessionCookie);
        message = "Login failed (unexpected server response)";
        return false;
    }
    session.Set(std::move(response.sessionCookie));
    Wipe(response.sessionCookie);

    message.clear();
    return true;
}

void EndSession(Session& session) {
    // TODO: the server has no logout route yet. When it does, send it the
    // session before clearing. Until then the id stays valid on the server
    // until it expires (2 hours without use)
    session.Clear();
}

// TODO: OAuth login method
void AuthenticateWithProvider(OAuthProvider provider) {
    (void)provider;
}
