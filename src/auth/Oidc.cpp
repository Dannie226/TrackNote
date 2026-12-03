#include "auth/Oidc.hpp"

#include "auth/Wipe.hpp"

#include <openssl/rand.h>

#include <cctype>
#include <limits>
#include <string>
#include <utility>

namespace {

const char* const kServer = "https://tracknoteapp.com/account/oidc/";

// Longest session id accepted from the server. Today it's 24 bytes, which
// is 32 characters encoded
constexpr size_t kMaxSessionId = 512;

std::string Trim(const std::string& s) {
    const char* space = " \t\r\n";
    size_t start = s.find_first_not_of(space);
    if (start == std::string::npos)
        return "";
    size_t end = s.find_last_not_of(space);
    return s.substr(start, end - start + 1);
}

bool IsBase64UrlChar(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_';
}

// The start of every sign-in URL each provider is allowed to send the
// browser to. Ends in '/' so "accounts.google.com.evil.com" doesn't pass
const char* SignInPrefix(OAuthProvider provider) {
    switch (provider) {
    case OAuthProvider::Google:
        return "https://accounts.google.com/";
    default:
        return nullptr;
    }
}

const char* ProviderPath(OAuthProvider provider) {
    switch (provider) {
    case OAuthProvider::Google:
        return "google";
    default:
        return nullptr; // the server only has Google so far
    }
}

} // namespace

bool SecureRandomBytes(uint8_t* buf, size_t n) {
    if (n == 0)
        return true;
    if (n > static_cast<size_t>(std::numeric_limits<int>::max()))
        return false;
    // OpenSSL's CSPRNG, seeded from the operating system. 1 is success
    return RAND_bytes(buf, static_cast<int>(n)) == 1;
}

std::string Base64UrlEncode(const uint8_t* data, size_t n) {
    static const char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    out.reserve((n + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 3 <= n; i += 3) {
        uint32_t v = (uint32_t(data[i]) << 16) | (uint32_t(data[i + 1]) << 8) |
                     data[i + 2];
        out += kAlphabet[(v >> 18) & 63];
        out += kAlphabet[(v >> 12) & 63];
        out += kAlphabet[(v >> 6) & 63];
        out += kAlphabet[v & 63];
    }
    size_t left = n - i;
    if (left == 1) {
        uint32_t v = uint32_t(data[i]) << 16;
        out += kAlphabet[(v >> 18) & 63];
        out += kAlphabet[(v >> 12) & 63];
        out += "==";
    } else if (left == 2) {
        uint32_t v = (uint32_t(data[i]) << 16) | (uint32_t(data[i + 1]) << 8);
        out += kAlphabet[(v >> 18) & 63];
        out += kAlphabet[(v >> 12) & 63];
        out += kAlphabet[(v >> 6) & 63];
        out += '=';
    }
    return out;
}

bool MakeWaitNonce(std::string& nonce) {
    uint8_t bytes[kWaitNonceBytes];
    bool ok = SecureRandomBytes(bytes, sizeof(bytes));
    if (ok)
        nonce = Base64UrlEncode(bytes, sizeof(bytes));
    Wipe(bytes, sizeof(bytes));
    return ok;
}

OidcEndpoints EndpointsFor(OAuthProvider provider, OidcIntent intent) {
    const char* path = ProviderPath(provider);
    if (!path)
        return {};
    std::string base = std::string(kServer) + path;
    OidcEndpoints e;
    if (intent == OidcIntent::SignUp) {
        e.start = base + "/create/create";
        e.startIsPost = true;
        e.wait = base + "/create/wait";
    } else {
        e.start = base + "/verify/verify";
        e.startIsPost = false;
        e.wait = base + "/verify/wait";
    }
    return e;
}

std::string WithWaitNonce(const std::string& url, const std::string& nonce) {
    std::string out = url;
    out += url.find('?') == std::string::npos ? '?' : '&';
    out += "oidc_wait_nonce=";
    for (char c : nonce) {
        if (c == '=') {
            out += "%3D";
        } else {
            out += c;
        }
    }
    return out;
}

bool ParseProviderUrl(OAuthProvider provider, const std::string& body,
                      std::string& url) {
    const char* prefix = SignInPrefix(provider);
    if (!prefix)
        return false;
    std::string trimmed = Trim(body);
    if (trimmed.compare(0, std::char_traits<char>::length(prefix), prefix) !=
        0) {
        return false;
    }
    for (char c : trimmed) {
        unsigned char u = static_cast<unsigned char>(c);
        if (u <= 32 || u >= 127)
            return false; // spaces, controls, non-ASCII
    }
    url = trimmed;
    return true;
}

bool ParseSessionId(const std::string& body, std::string& sessionId) {
    std::string trimmed = Trim(body);
    if (trimmed.empty() || trimmed.size() > kMaxSessionId) {
        Wipe(trimmed);
        return false;
    }
    // Padding only at the end, at most two
    size_t data = trimmed.find_last_not_of('=');
    if (data == std::string::npos || trimmed.size() - data - 1 > 2) {
        Wipe(trimmed);
        return false;
    }
    for (size_t i = 0; i <= data; ++i) {
        if (!IsBase64UrlChar(trimmed[i])) {
            Wipe(trimmed);
            return false;
        }
    }
    Wipe(sessionId);
    sessionId = std::move(trimmed);
    return true;
}
