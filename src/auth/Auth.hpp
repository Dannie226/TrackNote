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
 * Checks the fields client side, then sends them to the server. The
 * username has to be an email, and is sent as both the username and the
 * email. Returns false, with message set, if they're bad or the server
 * refuses. On true, message says to check the email for a confirmation
 */
bool RegisterAccount(const char* username, char* password, size_t passwordSize,
                     std::string& message);

/*
 * Sends the credentials and stores the session id the server sets as a
 * cookie on success.
 * Returns false, with message set, if the login didn't go through
 */
bool Authenticate(const char* username, char* password, size_t passwordSize,
                  Session& session, std::string& message);

/*
 * Whether a session id from the server is safe to send back: 16 to 512
 * characters of A-Z a-z 0-9 and -._~+/=. Anything else is refused, because
 * the id goes straight into a header
 */
bool IsValidSessionId(const std::string& id);

/*
 * Signs out by wiping the session id. The server has no logout route yet,
 * so it keeps the id until it expires
 */
void EndSession(Session& session);

/*
 * Starts signing in with a providers account. Not implemented,
 * does nothing rn
 */
void AuthenticateWithProvider(OAuthProvider provider);
