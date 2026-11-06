#include "account/Account.hpp"

#include "Check.hpp"

#include <string>
#include <vector>

static void TestValidEmail() {
    CHECK(IsValidEmail("pedro@purdue.edu"));
    CHECK(IsValidEmail("a.b@mail.example.com"));

    CHECK(!IsValidEmail(""));
    CHECK(!IsValidEmail("pedro"));
    CHECK(!IsValidEmail("@purdue.edu"));
    CHECK(!IsValidEmail("pedro@"));
    CHECK(!IsValidEmail("pedro@purdue"));
    CHECK(!IsValidEmail("pedro@.edu"));
    CHECK(!IsValidEmail("pedro@purdue."));
    CHECK(!IsValidEmail("pe dro@purdue.edu"));
    CHECK(!IsValidEmail("pedro@@purdue.edu"));
    CHECK(!IsValidEmail("a@b@purdue.edu"));
}

static void TestFirstName() {
    // The server's accounts are named by their email
    CHECK(FirstName("pedro@purdue.edu") == "pedro");
    CHECK(FirstName("pedro.ventura@purdue.edu") == "pedro.ventura");
    // The sample notes' user has a full name
    CHECK(FirstName("Alice Chen") == "Alice");
    CHECK(FirstName("Alice") == "Alice");
    CHECK(FirstName("").empty());
}

static void TestPasswordError() {
    CHECK(PasswordError("oldpassword", "newpassword", "newpassword").empty());

    CHECK(PasswordError("", "newpassword", "newpassword") ==
          "Enter your current password");
    CHECK(PasswordError("oldpassword", "short", "short") ==
          "The new password needs at least 8 characters");
    CHECK(PasswordError("oldpassword", "newpassword", "newpasswork") ==
          "The new passwords don't match");
    CHECK(PasswordError("oldpassword", "oldpassword", "oldpassword") ==
          "The new password is the same as the current one");

    // Exactly the minimum is long enough
    std::string eight(kMinPasswordLength, 'x');
    CHECK(PasswordError("oldpassword", eight, eight).empty());
    std::string seven(kMinPasswordLength - 1, 'x');
    CHECK(!PasswordError("oldpassword", seven, seven).empty());
}

static void TestParseAccountInfo() {
    AccountInfo info;
    CHECK(ParseAccountInfo(
        R"({"email":"pedro@purdue.edu","has_password":true})", info));
    CHECK(info.email == "pedro@purdue.edu");
    CHECK(info.hasPassword);

    // Google accounts have no password
    CHECK(ParseAccountInfo(
        R"({"email":"pedro@gmail.com","has_password":false})", info));
    CHECK(!info.hasPassword);

    CHECK(!ParseAccountInfo("", info));
    CHECK(!ParseAccountInfo(R"({"email":"pedro@purdue.edu"})", info));
    CHECK(!ParseAccountInfo(R"({"email":3,"has_password":true})", info));
}

static void TestFetchAccountInfo() {
    std::string asked;
    long status = 200;
    bool reached = true;
    ServerClient server;
    server.get = [&](const std::string& path, ServerResponse& out) {
        asked = path;
        out.status = status;
        out.body = R"({"email":"pedro@purdue.edu","has_password":true})";
        return reached;
    };

    AccountInfo info;
    CHECK(FetchAccountInfo(server, info).empty());
    CHECK(asked == "/account/get_info");
    CHECK(info.email == "pedro@purdue.edu");

    status = 500;
    CHECK(FetchAccountInfo(server, info) ==
          "The server couldn't do that (500)");
    reached = false;
    CHECK(FetchAccountInfo(server, info) == "Couldn't reach the server");
}

static void TestSendPasswordChange() {
    std::string path;
    std::string body;
    long status = 200;
    bool reached = true;
    ServerClient server;
    server.post = [&](const std::string& p, const std::string& b,
                      ServerResponse& out) {
        path = p;
        body = b;
        out.status = status;
        return reached;
    };

    CHECK(SendPasswordChange(server, "oldpassword", "newpassword").empty());
    CHECK(path == "/account/change_password");
    CHECK(body == R"({"current_password":"oldpassword",)"
                  R"("new_password":"newpassword"})");

    // A wrong password and any other failure look the same from here
    status = 500;
    CHECK(SendPasswordChange(server, "wrong", "newpassword") ==
          "Couldn't change it. Check your current password");
    reached = false;
    CHECK(SendPasswordChange(server, "oldpassword", "newpassword") ==
          "Couldn't reach the server");
}

static void TestRequestAccountDeletion() {
    std::string path;
    std::string body = "unset";
    long status = 200;
    ServerClient server;
    server.post = [&](const std::string& p, const std::string& b,
                      ServerResponse& out) {
        path = p;
        body = b;
        out.status = status;
        return true;
    };

    // The server knows the account from the session, so nothing is sent
    CHECK(RequestAccountDeletion(server).empty());
    CHECK(path == "/account/delete");
    CHECK(body.empty());

    // Like asking twice in a row
    status = 500;
    CHECK(RequestAccountDeletion(server) ==
          "Couldn't send the email. If you already asked, use the link in "
          "that email");
}

static void TestEmailChange() {
    std::vector<std::string> paths;
    std::vector<std::string> bodies;
    long status = 200;
    bool reached = true;
    ServerClient server;
    server.post = [&](const std::string& p, const std::string& b,
                      ServerResponse& out) {
        paths.push_back(p);
        bodies.push_back(b);
        out.status = status;
        return reached;
    };

    CHECK(RequestEmailChange(server, "new@purdue.edu").empty());
    CHECK(ConfirmEmailChange(server, "abc123").empty());
    CHECK(paths.size() == 2);
    CHECK(paths[0] == "/account/request_email_update");
    CHECK(bodies[0] == R"({"new_email":"new@purdue.edu"})");
    CHECK(paths[1] == "/account/update_email");
    CHECK(bodies[1] == R"({"token":"abc123"})");

    status = 500;
    CHECK(!RequestEmailChange(server, "taken@purdue.edu").empty());
    CHECK(ConfirmEmailChange(server, "old") ==
          "That code didn't work. Check it, or send a new one if it's "
          "been over 10 minutes");
    reached = false;
    CHECK(ConfirmEmailChange(server, "abc123") == "Couldn't reach the server");

    // The login is separate on the server, so it changes to the new email
    // with the password
    reached = true;
    status = 200;
    CHECK(SendUsernameChange(server, "new@purdue.edu", "mypassword").empty());
    CHECK(paths.back() == "/account/update_username");
    CHECK(bodies.back() ==
          R"({"new_username":"new@purdue.edu","password":"mypassword"})");
    status = 500;
    CHECK(SendUsernameChange(server, "new@purdue.edu", "wrong") ==
          "Couldn't change your login. Check your current password");
}

static void TestNewEmailError() {
    CHECK(NewEmailError("pedro@purdue.edu", "new@purdue.edu").empty());
    CHECK(NewEmailError("pedro@purdue.edu", "not an email") ==
          "Enter a valid email");
    // Emails ignore case, so this is the same one
    CHECK(NewEmailError("pedro@purdue.edu", "Pedro@Purdue.edu") ==
          "That's already your email");
}

static void TestTrimCode() {
    CHECK(TrimCode("  abc123\n") == "abc123");
    // Wrapped by an email app
    CHECK(TrimCode("\tab c\r\nde") == "abcde");
    // The server's codes are 256 bytes as base64url, 342 characters
    std::string code(342, 'A');
    CHECK(TrimCode(code.substr(0, 76) + "\r\n" + code.substr(76)) == code);
    CHECK(TrimCode(" \n ").empty());
}

int main() {
    TestValidEmail();
    TestFirstName();
    TestPasswordError();
    TestParseAccountInfo();
    TestFetchAccountInfo();
    TestSendPasswordChange();
    TestRequestAccountDeletion();
    TestEmailChange();
    TestNewEmailError();
    TestTrimCode();
    return CheckResult("AccountTests");
}
