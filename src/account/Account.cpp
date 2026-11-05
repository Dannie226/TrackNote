#include "./Account.hpp"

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
