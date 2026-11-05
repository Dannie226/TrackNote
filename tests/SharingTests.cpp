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

// Keeps what was sent and answers with status, or isn't reached at all
struct FakeServer {
    std::string path;
    std::string body;
    long status = 200;
    bool reached = true;

    ServerClient Client() {
        ServerClient server;
        server.post = [this](const std::string& p, const std::string& b,
                             ServerResponse& out) {
            path = p;
            body = b;
            out.status = status;
            return reached;
        };
        return server;
    }
};

static void TestSendShare() {
    FakeServer fake;
    ServerClient server = fake.Client();

    CHECK(SendShare(server, "Physics.trkn",
                    {"alex@purdue.edu", Role::Editor})
              .empty());
    CHECK(fake.path == "/notes/share");
    CHECK(fake.body == R"({"note_name":"Physics.trkn",)"
                       R"("permission_level":"Editor",)"
                       R"("share_email":"alex@purdue.edu"})");

    CHECK(SendRoleChange(server, "Physics.trkn",
                         {"alex@purdue.edu", Role::Viewer})
              .empty());
    CHECK(fake.path == "/notes/update_share");
    CHECK(fake.body.find(R"("permission_level":"Viewer")") !=
          std::string::npos);

    CHECK(SendUnshare(server, "Physics.trkn", "alex@purdue.edu").empty());
    CHECK(fake.path == "/notes/unshare");
    CHECK(fake.body == R"({"note_name":"Physics.trkn",)"
                       R"("share_email":"alex@purdue.edu"})");
}

static void TestSendRefused() {
    FakeServer fake;
    ServerClient server = fake.Client();
    Share share = {"nobody@purdue.edu", Role::Viewer};

    // An email with no account is refused like anything else
    fake.status = 500;
    CHECK(SendShare(server, "Physics.trkn", share) ==
          "The server couldn't do that (500)");
    fake.reached = false;
    CHECK(SendShare(server, "Physics.trkn", share) ==
          "Couldn't reach the server");
}

int main() {
    TestAddShare();
    TestRefused();
    TestChangeRole();
    TestNoOwnerEmail();
    TestRoleNames();
    TestSendShare();
    TestSendRefused();
    return CheckResult("SharingTests");
}
