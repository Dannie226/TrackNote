#include "account/Account.hpp"

#include "Check.hpp"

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

int main() {
    TestValidEmail();
    TestFirstName();
    TestPasswordError();
    return CheckResult("AccountTests");
}
