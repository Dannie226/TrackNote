#include "./Account.hpp"

#include <nlohmann/json.hpp>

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
