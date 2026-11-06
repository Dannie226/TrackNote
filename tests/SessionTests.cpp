// Session id handling and checking an id from the server

#include "./Check.hpp"
#include "auth/Auth.hpp"
#include "auth/Session.hpp"

#include <string>

static void TestSessionLifecycle() {
    Session session;
    CHECK(!session.Active());
    std::string header;
    CHECK(!session.AuthHeader(header));

    session.Set("abcdefghijklmnop1234");
    CHECK(session.Active());
    CHECK(session.AuthHeader(header));
    CHECK(header == "Cookie: TrackNote_SessionID=abcdefghijklmnop1234");

    // A new login replaces the old token
    session.Set("zzzzzzzzzzzzzzzzzzzz");
    CHECK(session.AuthHeader(header));
    CHECK(header == "Cookie: TrackNote_SessionID=zzzzzzzzzzzzzzzzzzzz");

    session.Clear();
    CHECK(!session.Active());
    CHECK(!session.TakeExpired()); // logging out isn't an expiry
}

static void TestExpire() {
    Session session;
    session.Expire(); // signed out already, so nothing was rejected
    CHECK(!session.TakeExpired());

    session.Set("abcdefghijklmnop1234");
    session.Expire();
    CHECK(!session.Active());
    CHECK(session.TakeExpired());
    CHECK(!session.TakeExpired()); // reported once

    session.Set("abcdefghijklmnop1234");
    session.Expire();
    session.Set("zzzzzzzzzzzzzzzzzzzz"); // logging in again clears it
    CHECK(!session.TakeExpired());
}

static void TestIsValidSessionId() {
    // What the server sends: 24 random bytes as unpadded base64url
    CHECK(IsValidSessionId("Zm9vYmFyYmF6cXV4MTIzNDU2Nzg5MGFi"));
    CHECK(IsValidSessionId("3f9a-B_c.d~e+f/g=hijk"));

    CHECK(!IsValidSessionId(""));
    CHECK(!IsValidSessionId("short"));
    CHECK(!IsValidSessionId(std::string(513, 'a')));
    CHECK(IsValidSessionId(std::string(512, 'a')));
    // Header injection and anything else that isn't an opaque id
    CHECK(!IsValidSessionId("abcdefghijklmnop\r\nX: y"));
    CHECK(!IsValidSessionId("abcdefghijk mnop"));
    CHECK(!IsValidSessionId("abcdefghijklmnop;Path=/"));
    CHECK(!IsValidSessionId("abcdefghijklmnop\"x"));
    CHECK(!IsValidSessionId(std::string("abcdefghijklmnop\0x", 18)));
}

int main() {
    TestSessionLifecycle();
    TestExpire();
    TestIsValidSessionId();
    return CheckResult("SessionTests");
}
