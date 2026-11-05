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
 * Reads the session token out of a successful login response. The body is
 * JSON with a string field "token", e.g. {"token":"3f9a..."}. The token has
 * to be an opaque id: 16 to 512 characters of A-Z a-z 0-9 and -._~+/=.
 * Anything else is refused, because the token goes straight into a header.
 * Returns false, leaving token empty, if there isn't a usable one
 */
bool ParseLoginResponse(const std::string& body, std::string& token);

/*
 * Signs out. The token is wiped here right away, and the server is told to
 * revoke it in the background so a slow or missing connection can't hold up
 * the UI. If that request fails the token is already gone locally
 */
void EndSession(Session& session);

/*
 * Starts signing in with a providers account. Not implemented,
 * does nothing rn
 */
void AuthenticateWithProvider(OAuthProvider provider);
