// Checks the provider sign-in helpers: the wait nonce, base64url,
// the server's endpoints, and what's accepted from the server

#include "Check.hpp"

#include "auth/Oidc.hpp"

#include <cstdint>
#include <cstring>
#include <set>
#include <string>

static std::string Encode(const char* s) {
    return Base64UrlEncode(reinterpret_cast<const uint8_t*>(s),
                           std::strlen(s));
}

static void TestBase64Vectors() {
    // RFC 4648 section 10
    CHECK(Encode("") == "");
    CHECK(Encode("f") == "Zg==");
    CHECK(Encode("fo") == "Zm8=");
    CHECK(Encode("foo") == "Zm9v");
    CHECK(Encode("foob") == "Zm9vYg==");
    CHECK(Encode("fooba") == "Zm9vYmE=");
    CHECK(Encode("foobar") == "Zm9vYmFy");
}

static void TestBase64UrlAlphabet() {
    // Standard base64 would give "+/8=" and "//8="
    const uint8_t plusSlash[] = {0xfb, 0xff};
    CHECK(Base64UrlEncode(plusSlash, 2) == "-_8=");
    const uint8_t slashes[] = {0xff, 0xff};
    CHECK(Base64UrlEncode(slashes, 2) == "__8=");
    const uint8_t zeros[32] = {};
    // Go: base64.URLEncoding.EncodeToString(make([]byte, 32))
    CHECK(Base64UrlEncode(zeros, 32) ==
          "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=");
}

static void TestSecureRandom() {
    uint8_t a[32] = {};
    uint8_t b[32] = {};
    CHECK(SecureRandomBytes(a, sizeof(a)));
    CHECK(SecureRandomBytes(b, sizeof(b)));
    CHECK(std::memcmp(a, b, sizeof(a)) != 0);
    CHECK(SecureRandomBytes(a, 0));
}

static void TestWaitNonce() {
    std::set<std::string> seen;
    for (int i = 0; i < 100; ++i) {
        std::string nonce;
        CHECK(MakeWaitNonce(nonce));
        // The server checks len == base64.URLEncoding.EncodedLen(32)
        CHECK(nonce.size() == 44);
        CHECK(nonce.back() == '=');
        CHECK(nonce[42] != '=');
        for (size_t c = 0; c < 43; ++c) {
            char ch = nonce[c];
            bool ok = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                      (ch >= '0' && ch <= '9') || ch == '-' || ch == '_';
            CHECK(ok);
        }
        seen.insert(nonce);
    }
    CHECK(seen.size() == 100);
}

static void TestWithWaitNonce() {
    CHECK(WithWaitNonce("https://x.test/wait", "ab-_cd==") ==
          "https://x.test/wait?oidc_wait_nonce=ab-_cd%3D%3D");
    CHECK(WithWaitNonce("https://x.test/wait?a=1", "Zg") ==
          "https://x.test/wait?a=1&oidc_wait_nonce=Zg");
}

static void TestEndpoints() {
    OidcEndpoints up = EndpointsFor(OAuthProvider::Google, OidcIntent::SignUp);
    CHECK(up.start ==
          "https://tracknoteapp.com/account/oidc/google/create/create");
    CHECK(up.startIsPost);
    CHECK(up.wait == "https://tracknoteapp.com/account/oidc/google/create/wait");

    OidcEndpoints in = EndpointsFor(OAuthProvider::Google, OidcIntent::LogIn);
    CHECK(in.start ==
          "https://tracknoteapp.com/account/oidc/google/verify/verify");
    CHECK(!in.startIsPost);
    CHECK(in.wait == "https://tracknoteapp.com/account/oidc/google/verify/wait");

    // Not on the server yet
    CHECK(EndpointsFor(OAuthProvider::Microsoft, OidcIntent::LogIn)
              .start.empty());
    CHECK(EndpointsFor(OAuthProvider::Apple, OidcIntent::SignUp).wait.empty());
}

static void TestProviderUrl() {
    const std::string good =
        "https://accounts.google.com/o/oauth2/auth?client_id=abc&redirect_uri="
        "https%3A%2F%2Ftracknoteapp.com&response_type=code&state=xyz";
    std::string url;
    CHECK(ParseProviderUrl(OAuthProvider::Google, good, url));
    CHECK(url == good);
    CHECK(ParseProviderUrl(OAuthProvider::Google, "  " + good + "\r\n", url));
    CHECK(url == good);

    // Anywhere that isn't Google's sign-in page is refused
    url = "unchanged";
    CHECK(!ParseProviderUrl(OAuthProvider::Google, "", url));
    CHECK(!ParseProviderUrl(OAuthProvider::Google,
                            "http://accounts.google.com/o/oauth2/auth", url));
    CHECK(!ParseProviderUrl(OAuthProvider::Google,
                            "https://accounts.google.com.evil.test/", url));
    CHECK(!ParseProviderUrl(OAuthProvider::Google,
                            "https://evil.test/?https://accounts.google.com/",
                            url));
    CHECK(!ParseProviderUrl(OAuthProvider::Google,
                            "file:///C:/Windows/System32/calc.exe", url));
    CHECK(!ParseProviderUrl(OAuthProvider::Google,
                            "https://accounts.google.com/a b", url));
    CHECK(!ParseProviderUrl(OAuthProvider::Google,
                            "https://accounts.google.com/a\nb", url));
    CHECK(!ParseProviderUrl(OAuthProvider::Google,
                            "https://accounts.google.com/\xc3\xa9", url));
    CHECK(!ParseProviderUrl(OAuthProvider::Microsoft, good, url));
    CHECK(url == "unchanged");
}

static void TestSessionId() {
    std::string id;
    // 24 bytes from the server encode to 32 characters, no padding
    CHECK(ParseSessionId("q83vEjRWeJCrze8SNFZ4kKvN7xI0VniQ", id));
    CHECK(id == "q83vEjRWeJCrze8SNFZ4kKvN7xI0VniQ");
    CHECK(ParseSessionId("Zm9vYg==\n", id));
    CHECK(id == "Zm9vYg==");
    CHECK(ParseSessionId("a-_b", id));

    id = "unchanged";
    // The server answers with nothing when it doesn't know the nonce
    CHECK(!ParseSessionId("", id));
    CHECK(!ParseSessionId(" \r\n", id));
    CHECK(!ParseSessionId("====", id));
    CHECK(!ParseSessionId("Zg===", id));
    CHECK(!ParseSessionId("Zm=9v", id));
    CHECK(!ParseSessionId("ab+/", id));
    CHECK(!ParseSessionId("<html>error</html>", id));
    CHECK(!ParseSessionId(std::string(600, 'a'), id));
    CHECK(id == "unchanged");
}

int main() {
    TestBase64Vectors();
    TestBase64UrlAlphabet();
    TestSecureRandom();
    TestWaitNonce();
    TestWithWaitNonce();
    TestEndpoints();
    TestProviderUrl();
    TestSessionId();
    return CheckResult("OidcTests");
}
