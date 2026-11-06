#include "./Account.hpp"

#include <nlohmann/json.hpp>

#include <cctype>
#include <utility>

using json = nlohmann::json;

bool IsValidEmail(const std::string& email) {
    size_t at = email.find('@');
    if (at == 0 || at == std::string::npos ||
        email.find('@', at + 1) != std::string::npos ||
        email.find_first_of(" \t") != std::string::npos) {
        return false;
    }
    size_t dot = email.find('.', at + 1);
    return dot != std::string::npos && dot > at + 1 &&
           email.back() != '.';
}

std::string FirstName(const std::string& name) {
    size_t at = name.find('@');
    return name.substr(0, at != std::string::npos ? at : name.find(' '));
}

std::string PasswordError(const std::string& current, const std::string& next,
                          const std::string& confirm) {
    if (current.empty()) {
        return "Enter your current password";
    }
    if (next.size() < kMinPasswordLength) {
        return "The new password needs at least " +
               std::to_string(kMinPasswordLength) + " characters";
    }
    if (next != confirm) {
        return "The new passwords don't match";
    }
    if (next == current) {
        return "The new password is the same as the current one";
    }
    return "";
}

bool ParseAccountInfo(const std::string& body, AccountInfo& out) {
    AccountInfo info;
    try {
        json reply = json::parse(body);
        info.email = reply.at("email").get<std::string>();
        info.hasPassword = reply.at("has_password").get<bool>();
    } catch (const json::exception&) {
        return false;
    }
    out = std::move(info);
    return true;
}

std::string FetchAccountInfo(const ServerClient& server, AccountInfo& out) {
    ServerResponse response;
    std::string error =
        RequestError(server.get("/account/get_info", response), response);
    if (error.empty() && !ParseAccountInfo(response.body, out)) {
        error = "The server's account info couldn't be read";
    }
    return error;
}

std::string SendPasswordChange(const ServerClient& server,
                               const std::string& current,
                               const std::string& next) {
    json body = {{"current_password", current}, {"new_password", next}};
    ServerResponse response;
    bool reached = server.post("/account/change_password", body.dump(),
                               response);
    // The server doesn't say why it refused, and a wrong current password
    // is the likely reason
    if (reached && response.status != 200) {
        return "Couldn't change it. Check your current password";
    }
    return RequestError(reached, response);
}

std::string RequestAccountDeletion(const ServerClient& server) {
    ServerResponse response;
    bool reached = server.post("/account/delete", "", response);
    // The server keeps one link per account for about 10 minutes, so
    // asking again in that time fails
    if (reached && response.status != 200) {
        return "Couldn't send the email. If you already asked, use the "
               "link in that email";
    }
    return RequestError(reached, response);
}

std::string RequestEmailChange(const ServerClient& server,
                               const std::string& newEmail) {
    json body = {{"new_email", newEmail}};
    ServerResponse response;
    bool reached =
        server.post("/account/request_email_update", body.dump(), response);
    // The server doesn't say why, and an address that's already used is
    // the likely reason
    if (reached && response.status != 200) {
        return "Couldn't send a code to that email. It may already have "
               "an account";
    }
    return RequestError(reached, response);
}

std::string ConfirmEmailChange(const ServerClient& server,
                               const std::string& code) {
    json body = {{"token", code}};
    ServerResponse response;
    bool reached = server.post("/account/update_email", body.dump(), response);
    if (reached && response.status != 200) {
        return "That code didn't work. Check it, or send a new one if it's "
               "been over 10 minutes";
    }
    return RequestError(reached, response);
}

std::string SendUsernameChange(const ServerClient& server,
                               const std::string& newUsername,
                               const std::string& password) {
    json body = {{"new_username", newUsername}, {"password", password}};
    ServerResponse response;
    bool reached =
        server.post("/account/update_username", body.dump(), response);
    if (reached && response.status != 200) {
        return "Couldn't change your login. Check your current password";
    }
    return RequestError(reached, response);
}

static std::string Lower(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

std::string NewEmailError(const std::string& current,
                          const std::string& next) {
    if (!IsValidEmail(next)) {
        return "Enter a valid email";
    }
    if (Lower(next) == Lower(current)) {
        return "That's already your email";
    }
    return "";
}

std::string TrimCode(const std::string& code) {
    std::string out;
    for (char c : code) {
        if (!std::isspace(static_cast<unsigned char>(c))) {
            out += c;
        }
    }
    return out;
}
