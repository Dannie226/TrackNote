#pragma once

#include "auth/Http.hpp"
#include "auth/Session.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

// different providers oa
enum class OAuthProvider : uint8_t { Google, Microsoft, Apple, Count };

/*
 * The functions below take the raw credentials from the login form.
 * Each one wipes `password` once it has been sent, and writes what the
 * user should be told to `message`. They know nothing about screens
 */

/*
 * Unused. Checks the fields client side, then sends them to the server.
 * Returns false, with message set, if they're bad or the server refuses.
 * On true, message says a confirmation email was sent
 */
bool RegisterAccount(const char* username, char* password, size_t passwordSize,
                     std::string& message);

/*
 * Sends the credentials and stores the session token on success.
 * Returns false, with message set, if the login didn't go through
 */
bool Authenticate(const char* username, char* password, size_t passwordSize,
                  Session& session, std::string& message);

/*
 * Starts signing in with a providers account. Not implemented,
 * does nothing rn
 */
void AuthenticateWithProvider(OAuthProvider provider);
