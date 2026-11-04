#include "account/Sharing.hpp"

#include "Check.hpp"

static void TestAddShare() {
    std::vector<Share> shares;
    CHECK(AddShare(shares, "  Alex@Purdue.edu ", Role::Editor,
                   "pedro@purdue.edu")
              .empty());
    CHECK(shares.size() == 1);
    CHECK(shares[0].email == "alex@purdue.edu");
    CHECK(shares[0].role == Role::Editor);
}

static void TestRefused() {
    std::vector<Share> shares;
    CHECK(AddShare(shares, "not an email", Role::Viewer, "pedro@purdue.edu") ==
          "Enter a valid email");
    CHECK(AddShare(shares, "PEDRO@purdue.edu", Role::Viewer,
                   "pedro@purdue.edu") == "You already own this note");
    CHECK(AddShare(shares, "alex@purdue.edu", Role::Owner,
                   "pedro@purdue.edu") == "A note has one owner");
    CHECK(shares.empty());
}

static void TestChangeRole() {
    std::vector<Share> shares;
    AddShare(shares, "alex@purdue.edu", Role::Viewer, "pedro@purdue.edu");

    CHECK(AddShare(shares, "alex@purdue.edu", Role::Viewer,
                   "pedro@purdue.edu") == "alex@purdue.edu already can view");

    // Sharing again with another level changes it instead of adding one
    CHECK(AddShare(shares, "ALEX@purdue.edu", Role::Editor,
                   "pedro@purdue.edu")
              .empty());
    CHECK(shares.size() == 1 && shares[0].role == Role::Editor);
    CHECK(AddShare(shares, "alex@purdue.edu", Role::Editor,
                   "pedro@purdue.edu") == "alex@purdue.edu already can edit");
}

// Until the server returns the account's email, the owner's is empty
static void TestNoOwnerEmail() {
    std::vector<Share> shares;
    CHECK(AddShare(shares, "alex@purdue.edu", Role::Viewer, "").empty());
    CHECK(shares.size() == 1);
}

static void TestRoleNames() {
    CHECK(std::string(RoleName(Role::Viewer)) == "Can view");
    CHECK(std::string(RoleName(Role::Editor)) == "Can edit");
    CHECK(std::string(RoleName(Role::Owner)) == "Owner");
}

int main() {
    TestAddShare();
    TestRefused();
    TestChangeRole();
    TestNoOwnerEmail();
    TestRoleNames();
    return CheckResult("SharingTests");
}
