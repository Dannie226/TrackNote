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

static void TestParseSharedWith() {
    std::vector<Share> shares;
    std::string body =
        R"({"people":[{"email":"alex@purdue.edu","permission":"Editor"},)"
        R"({"email":"sam@purdue.edu","permission":"Viewer"}]})";
    CHECK(ParseSharedWith(body, shares));
    CHECK(shares.size() == 2);
    CHECK(shares[0].email == "alex@purdue.edu");
    CHECK(shares[0].role == Role::Editor);
    CHECK(shares[1].role == Role::Viewer);

    // A level the app doesn't know is left out
    CHECK(ParseSharedWith(
        R"({"people":[{"email":"a@purdue.edu","permission":"Unknown"}]})",
        shares));
    CHECK(shares.empty());

    // A bad reply keeps the last list
    shares = {{"alex@purdue.edu", Role::Viewer}};
    CHECK(!ParseSharedWith("", shares));
    CHECK(!ParseSharedWith(R"({"people":[{"email":"a@purdue.edu"}]})",
                           shares));
    CHECK(shares.size() == 1);
}

static void TestFetchSharedWith() {
    std::string asked;
    long status = 200;
    ServerClient server;
    server.get = [&](const std::string& path, ServerResponse& out) {
        asked = path;
        out.status = status;
        out.body = R"({"people":[]})";
        return true;
    };

    std::vector<Share> shares = {{"alex@purdue.edu", Role::Viewer}};
    CHECK(FetchSharedWith(server, "Physics.trkn", shares).empty());
    CHECK(asked == "/notes/shared_with/Physics.trkn");
    CHECK(shares.empty());

    // A note in a folder keeps its / inside the one path part
    CHECK(FetchSharedWith(server, "Classes/Lab 1.trkn", shares).empty());
    CHECK(asked == "/notes/shared_with/Classes%2FLab%201.trkn");

    status = 500;
    CHECK(FetchSharedWith(server, "Physics.trkn", shares) ==
          "The server couldn't do that (500)");
}

// Answers GET /notes/public_id with status and body, and keeps the posts
struct FakePublicServer {
    std::vector<std::string> asked;
    std::string body = "abc_DEF-123";
    long getStatus = 200;
    long postStatus = 200;

    ServerClient Client() {
        ServerClient server;
        server.get = [this](const std::string& p, ServerResponse& out) {
            asked.push_back("GET " + p);
            out.status = getStatus;
            out.body = body;
            return true;
        };
        server.post = [this](const std::string& p, const std::string& b,
                             ServerResponse& out) {
            asked.push_back("POST " + p + " " + b);
            out.status = postStatus;
            return true;
        };
        return server;
    }
};

static void TestFetchPublicState() {
    FakePublicServer fake;
    ServerClient server = fake.Client();
    PublicState state;

    CHECK(FetchPublicState(server, "Classes/Lab 1.trkn", state).empty());
    CHECK(fake.asked.back() == "GET /notes/public_id/Classes%2FLab%201.trkn");
    CHECK(state.isPublic && state.id == "abc_DEF-123");

    // The server answers a private note with an error
    fake.getStatus = 500;
    CHECK(FetchPublicState(server, "Physics.trkn", state).empty());
    CHECK(!state.isPublic && state.id.empty());

    // An id that can't go in a link keeps the last state
    fake.getStatus = 200;
    fake.body = "abc/../def";
    state = {true, "old"};
    CHECK(FetchPublicState(server, "Physics.trkn", state) ==
          "The server's public link couldn't be read");
    CHECK(state.id == "old");

    ServerClient offline;
    offline.get = [](const std::string&, ServerResponse&) { return false; };
    CHECK(FetchPublicState(offline, "Physics.trkn", state) ==
          "Couldn't reach the server");
}

static void TestPublish() {
    FakePublicServer fake;
    ServerClient server = fake.Client();
    PublicState state;

    CHECK(SendPublish(server, "Physics.trkn", state).empty());
    CHECK(fake.asked.size() == 2);
    CHECK(fake.asked[0] ==
          R"(POST /notes/publish {"note_name":"Physics.trkn"})");
    CHECK(fake.asked[1] == "GET /notes/public_id/Physics.trkn");
    CHECK(state.isPublic && state.id == "abc_DEF-123");
    CHECK(PublicNoteLink(state.id) ==
          "https://tracknoteapp.com/public/abc_DEF-123");

    CHECK(SendUnpublish(server, "Physics.trkn", state).empty());
    CHECK(fake.asked.back() ==
          R"(POST /notes/unpublish {"note_name":"Physics.trkn"})");
    CHECK(!state.isPublic && state.id.empty());

    // A note that was never uploaded is refused, and the state stays
    fake.postStatus = 500;
    CHECK(SendPublish(server, "Physics.trkn", state) ==
          "The server couldn't do that (500). Save the note to the cloud "
          "first");
    CHECK(!state.isPublic);
    state = {true, "abc"};
    CHECK(SendUnpublish(server, "Physics.trkn", state) ==
          "The server couldn't do that (500)");
    CHECK(state.isPublic && state.id == "abc");

    // Published, but the id can't be read back
    fake.postStatus = 200;
    fake.getStatus = 500;
    state = {};
    CHECK(SendPublish(server, "Physics.trkn", state) ==
          "The note was made public, but its link couldn't be found");
}

int main() {
    TestAddShare();
    TestRefused();
    TestChangeRole();
    TestNoOwnerEmail();
    TestRoleNames();
    TestSendShare();
    TestSendRefused();
    TestParseSharedWith();
    TestFetchSharedWith();
    TestFetchPublicState();
    TestPublish();
    return CheckResult("SharingTests");
}
