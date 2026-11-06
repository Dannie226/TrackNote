#pragma once

#include "auth/Auth.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

/*
 * Plain helpers for signing in with a provider (OpenID Connect). No
 * networking here, so the tests can link it without curl.
 *
 * The flow, as the server does it:
 *   1. The app makes a wait nonce and sends it to the start endpoint
 *   2. The server answers with the provider's sign-in URL
 *   3. The app opens that URL in the browser, and calls the wait
 *      endpoint with the same nonce. That call blocks until the user
 *      finishes signing in, then answers with the session id
 */

// Bytes in a wait nonce, before encoding
constexpr size_t kWaitNonceBytes = 32;

/*
 * Fills buf with secure random bytes from OpenSSL's RAND_bytes, as the
 * server side asked for. False if it couldn't, in which case buf must
 * not be used. Never std::random_device or rand(): some MinGW builds of
 * random_device are deterministic
 */
bool SecureRandomBytes(uint8_t* buf, size_t n);

/*
 * Base64 with the URL safe alphabet ('-' and '_') and '=' padding.
 * Matches Go's base64.URLEncoding, which the server uses
 */
std::string Base64UrlEncode(const uint8_t* data, size_t n);

/*
 * A new oidc_wait_nonce: 32 secure random bytes, base64url encoded with
 * padding (44 characters). False if there was no secure random source
 */
bool MakeWaitNonce(std::string& nonce);

// Whether the account is being made, or an existing one signs in
enum class OidcIntent : uint8_t { SignUp, LogIn };

/*
 * The server's endpoints for one provider. Empty strings when the
 * server doesn't support the provider yet
 */
struct OidcEndpoints {
    std::string start; // answers with the provider's sign-in URL
    bool startIsPost = false;
    std::string wait; // blocks until sign-in finishes, answers the session
};

OidcEndpoints EndpointsFor(OAuthProvider provider, OidcIntent intent);

/*
 * url with "?oidc_wait_nonce=<nonce>" added. '=' is sent as %3D, the
 * only character in a base64url nonce that needs escaping
 */
std::string WithWaitNonce(const std::string& url, const std::string& nonce);

/*
 * Checks the sign-in URL the server sent before it's opened in the
 * browser: https, on the provider's own sign-in host, and no spaces or
 * control characters. Writes the trimmed URL to url
 */
bool ParseProviderUrl(OAuthProvider provider, const std::string& body,
                      std::string& url);

/*
 * Reads the session id from the wait endpoint's answer: base64url
 * characters only, trimmed. False when it's empty (the server answers
 * with nothing when it doesn't know the nonce) or isn't base64url
 */
bool ParseSessionId(const std::string& body, std::string& sessionId);
