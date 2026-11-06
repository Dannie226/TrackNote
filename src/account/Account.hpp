#pragma once

#include "server/Server.hpp"

#include <cstddef>
#include <string>

constexpr size_t kMinPasswordLength = 8;

/*
 * Something before an @ and a dotted domain after it, with no spaces.
 * The server is what knows if the address really exists
 */
bool IsValidEmail(const std::string& email);

/*
 * The name to greet someone by. The server has no display names, so an
 * email gives the part before the @, and a full name its first word
 */
std::string FirstName(const std::string& name);

/*
 * Why the new password can't be used, or empty if it can
 */
std::string PasswordError(const std::string& current, const std::string& next,
                          const std::string& confirm);

// What the server says about the signed-in account
struct AccountInfo {
    std::string email;
    bool hasPassword = false; // false for Google accounts
};

/*
 * Reads the server's account reply. Returns false if the body isn't one
 */
bool ParseAccountInfo(const std::string& body, AccountInfo& out);

/*
 * Asks the server for it. Returns why it failed, or empty if it worked
 */
std::string FetchAccountInfo(const ServerClient& server, AccountInfo& out);

/*
 * Changes the password. Returns why it failed, or empty if it worked
 */
std::string SendPasswordChange(const ServerClient& server,
                               const std::string& current,
                               const std::string& next);

/*
 * Asks the server to delete the account. It emails a link, and the
 * account, its cloud notes and its plugins are only deleted once that's
 * clicked.
 * Returns why it failed, or empty if the email was sent
 */
std::string RequestAccountDeletion(const ServerClient& server);

/*
 * Changing the email takes two steps. The first asks the server to email
 * a code for the new address, and the second sends that code back.
 * The code works for 10 minutes. Google accounts can't change it. It's
 * the email shown on shared notes. Each returns why it failed, or empty
 * if it worked
 */
std::string RequestEmailChange(const ServerClient& server,
                               const std::string& newEmail);
std::string ConfirmEmailChange(const ServerClient& server,
                               const std::string& code);

/*
 * Logging in uses the username, which is separate on the server, so the
 * app changes it to the new email too. Needs the current password.
 * Returns why it failed, or empty if it worked
 */
std::string SendUsernameChange(const ServerClient& server,
                               const std::string& newUsername,
                               const std::string& password);

/*
 * Why the new email can't be used, or empty if it can
 */
std::string NewEmailError(const std::string& current,
                          const std::string& next);

// A pasted code without spaces or line breaks. The code is long, so an
// email app may wrap it
std::string TrimCode(const std::string& code);
