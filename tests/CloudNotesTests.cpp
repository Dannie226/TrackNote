#include "account/CloudNotes.hpp"
#include "account/Collaboration.hpp"

#include "Check.hpp"

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

// A server that hands out one token and keeps what was uploaded
struct FakeCloud {
    bool reached = true;
    long tokenStatus = 200;
    std::string token = "abc-DEF_123";
    long uploadStatus = 200;

    std::vector<std::string> posted; // paths, in order
    std::string uploadPath;
    std::string body;
    std::vector<std::string> headers;

    ServerClient Client() {
        ServerClient server;
        server.get = [](const std::string&, ServerResponse&) { return false; };
        server.post = [this](const std::string& path, const std::string&,
                             ServerResponse& out) {
            posted.push_back(path);
            out = {tokenStatus, token};
            return reached;
        };
        server.postWithHeaders =
            [this](const std::string& path, const std::string& b,
                   const std::vector<std::string>& h, ServerResponse& out) {
                posted.push_back(path);
                uploadPath = path;
                body = b;
                headers = h;
                out = {uploadStatus, ""};
                return reached;
            };
        return server;
    }

    bool HasHeader(const std::string& line) const {
        for (const std::string& h : headers) {
            if (h == line)
                return true;
        }
        return false;
    }
};

static void TestUpload() {
    FakeCloud cloud;
    std::string bytes("note\0bytes", 10); // files aren't text
    CHECK(UploadNote(cloud.Client(), "Courses/Calc 1.trkn", bytes).empty());
    // The token comes first, then the file
    CHECK(cloud.posted.size() == 2);
    CHECK(cloud.posted[0] == "/upload/upload_token");
    CHECK(cloud.uploadPath == "/notes/upload");
    CHECK(cloud.body == bytes);
    CHECK(cloud.HasHeader("x-track-note-upload-token: abc-DEF_123"));
    // The name goes as is, the same one sharing uses
    CHECK(cloud.HasHeader("x-track-note-file-name: Courses/Calc 1.trkn"));
}

static void TestCollaborationRequests() {
    FakeCloud cloud;
    CHECK(
        UploadCollaborationNote(cloud.Client(), "A.trkn", "snapshot").empty());
    CHECK(cloud.uploadPath == "/notes/collab/upload");
    CHECK(cloud.body == "snapshot");

    std::vector<std::string> paths;
    ServerClient server;
    std::string response = "12";
    server.post = [&](const std::string& path, const std::string& body,
                      ServerResponse& out) {
        paths.push_back(path);
        CHECK(nlohmann::json::parse(body)["file_name"] == "A\".trkn");
        out.status = 200;
        out.body = response;
        return true;
    };
    CHECK(StartCollaboration(server, "A\".trkn").empty());
    uint64_t count = 99;
    CHECK(PauseCollaboration(server, "A\".trkn", count).empty());
    CHECK(count == 12);
    CHECK(ResumeCollaboration(server, "A\".trkn").empty());
    CHECK(EndCollaboration(server, "A\".trkn").empty());
    const std::vector<std::string> expected = {
        "/notes/collab/start", "/notes/collab/pause", "/notes/collab/resume",
        "/notes/collab/end"};
    CHECK(paths == expected);
    response = "invalid";
    count = 99;
    CHECK(!PauseCollaboration(server, "A\".trkn", count).empty());
    CHECK(count == 99);
    CHECK(paths.back() == "/notes/collab/resume");
    CHECK(!StartCollaboration({}, "A.trkn").empty());

    FakeCloud saving;
    auto result =
        UploadAndResumeCollaboration(saving.Client(), "A.trkn", "snapshot");
    CHECK(result.uploaded && result.error.empty());
    CHECK((saving.posted == std::vector<std::string>{"/upload/upload_token",
                                                     "/notes/collab/upload",
                                                     "/notes/collab/resume"}));
    saving.posted.clear();
    saving.uploadStatus = 500;
    result =
        UploadAndResumeCollaboration(saving.Client(), "A.trkn", "snapshot");
    CHECK(!result.uploaded && !result.error.empty());
    CHECK(saving.posted.back() == "/notes/collab/resume");
    saving.posted.clear();
    result = UploadAndResumeCollaboration(saving.Client(), "A.trkn", {},
                                          "Missing updates");
    CHECK(!result.uploaded && result.error == "Missing updates");
    CHECK((saving.posted == std::vector<std::string>{"/notes/collab/resume"}));
}

static void TestUploadShared() {
    FakeCloud cloud;
    CHECK(UploadSharedNote(cloud.Client(), "alex+tn@purdue.edu",
                           "Chem/Lab.trkn", "bytes")
              .empty());
    CHECK(cloud.uploadPath == "/notes/upload_shared");
    // The server unescapes the owner, so a + can't turn into a space
    CHECK(cloud.HasHeader("x-track-note-owner-email: alex%2Btn%40purdue.edu"));
    CHECK(cloud.HasHeader("x-track-note-file-name: Chem/Lab.trkn"));
}

static void TestFailures() {
    FakeCloud offline;
    offline.reached = false;
    CHECK(UploadNote(offline.Client(), "A.trkn", "x") ==
          "Couldn't reach the server");
    // Without a token nothing is sent
    CHECK(offline.uploadPath.empty());

    FakeCloud noToken;
    noToken.tokenStatus = 500;
    CHECK(!UploadNote(noToken.Client(), "A.trkn", "x").empty());
    CHECK(noToken.uploadPath.empty());

    // A token that could break the header isn't used
    FakeCloud badToken;
    badToken.token = "abc\r\nx-evil: 1";
    CHECK(!UploadNote(badToken.Client(), "A.trkn", "x").empty());
    CHECK(badToken.uploadPath.empty());
    FakeCloud emptyToken;
    emptyToken.token = "";
    CHECK(!UploadNote(emptyToken.Client(), "A.trkn", "x").empty());

    FakeCloud refused;
    refused.uploadStatus = 500;
    CHECK(!UploadNote(refused.Client(), "A.trkn", "x").empty());

    FakeCloud names;
    CHECK(!UploadNote(names.Client(), "", "x").empty());
    CHECK(!UploadNote(names.Client(), "A\n.trkn", "x").empty());
    CHECK(names.posted.empty());

    // Signed out, the app's client has no upload
    CHECK(!UploadNote(ServerClient(), "A.trkn", "x").empty());
}

// Keeps the last request and answers with status and body
struct FakeServer {
    std::string method, path, body;
    long status = 200;
    std::string reply = "TRKN-bytes";

    ServerClient Client() {
        ServerClient server;
        server.get = [this](const std::string& p, ServerResponse& out) {
            method = "GET";
            path = p;
            out = {status, reply};
            return true;
        };
        server.post = [this](const std::string& p, const std::string& b,
                             ServerResponse& out) {
            method = "POST";
            path = p;
            body = b;
            out = {status, ""};
            return true;
        };
        return server;
    }
};

static void TestFetchOwnNote() {
    FakeServer fake;
    std::string bytes;
    CHECK(FetchOwnNote(fake.Client(), "Classes/Lab 1.trkn", bytes).empty());
    // A note in a folder keeps its / inside the one path part
    CHECK(fake.method == "GET" &&
          fake.path == "/notes/get_note/Classes%2FLab%201.trkn");
    CHECK(bytes == "TRKN-bytes");

    fake.status = 500;
    bytes.clear();
    CHECK(FetchOwnNote(fake.Client(), "A.trkn", bytes) ==
          "The server couldn't do that (500)");
    CHECK(bytes.empty());
    CHECK(!FetchOwnNote(ServerClient(), "A.trkn", bytes).empty());
}

static void TestDeleteCloudNote() {
    FakeServer fake;
    CHECK(DeleteCloudNote(fake.Client(), "Classes/Lab \"1\".trkn").empty());
    CHECK(fake.method == "POST" && fake.path == "/notes/delete");
    // The name goes in JSON, escaped
    CHECK(fake.body == R"({"file_name":"Classes/Lab \"1\".trkn"})");

    fake.status = 500;
    CHECK(DeleteCloudNote(fake.Client(), "A.trkn") ==
          "The server couldn't do that (500)");
    CHECK(DeleteCloudNote(ServerClient(), "A.trkn") ==
          "Sign in to delete notes from the cloud");
}

static void TestCopyNotes() {
    FakeServer fake;
    CHECK(CopyOwnedNote(fake.Client(), "Classes/Lab.trkn",
                        "Classes/Copy of Lab.trkn")
              .empty());
    CHECK(fake.method == "POST" && fake.path == "/notes/copy_owned");
    CHECK(nlohmann::json::parse(fake.body) ==
          (nlohmann::json{{"file_name", "Classes/Lab.trkn"},
                          {"copy_name", "Classes/Copy of Lab.trkn"}}));
    CHECK(CopySharedNote(fake.Client(), "Lab \"1\".trkn", "alex+tn@example.com",
                         "Custom.trkn")
              .empty());
    CHECK(fake.path == "/notes/copy_shared");
    CHECK(nlohmann::json::parse(fake.body) ==
          (nlohmann::json{{"file_name", "Lab \"1\".trkn"},
                          {"owner", "alex+tn@example.com"},
                          {"copy_name", "Custom.trkn"}}));
    CHECK(CopyPublicNote(fake.Client(), "abc-_123", "Copy of Public note.trkn")
              .empty());
    CHECK(fake.path == "/notes/copy_public");
    CHECK(nlohmann::json::parse(fake.body) ==
          (nlohmann::json{{"public_id", "abc-_123"},
                          {"copy_name", "Copy of Public note.trkn"}}));
    fake.status = 500;
    CHECK(!CopyOwnedNote(fake.Client(), "A.trkn", "B.trkn").empty());
    CHECK(
        !CopySharedNote(fake.Client(), "A.trkn", "a@b.com", "B.trkn").empty());
    CHECK(!CopyPublicNote(fake.Client(), "abc", "B.trkn").empty());
    CHECK(!CopyOwnedNote({}, "A.trkn", "B.trkn").empty());
    CHECK(!CopySharedNote({}, "A.trkn", "a@b.com", "B.trkn").empty());
    CHECK(!CopyPublicNote({}, "abc", "B.trkn").empty());
    auto offline = fake.Client();
    offline.post = [](const std::string&, const std::string&, ServerResponse&) {
        return false;
    };
    CHECK(CopyOwnedNote(offline, "A.trkn", "B.trkn") ==
          "Couldn't reach the server");
    CHECK(CopySharedNote(offline, "A.trkn", "a@b.com", "B.trkn") ==
          "Couldn't reach the server");
    CHECK(CopyPublicNote(offline, "abc", "B.trkn") ==
          "Couldn't reach the server");
    CHECK(ParsePublicNoteId(" abc-_123 ") == "abc-_123");
    CHECK(ParsePublicNoteId("https://tracknoteapp.com/public/abc-_123") ==
          "abc-_123");
    for (const char* bad :
         {"", "  ", "https://elsewhere.com/public/abc", "../abc", "abc?x=1",
          "https://tracknoteapp.com/public/"})
        CHECK(ParsePublicNoteId(bad).empty());
}

int main() {
    TestCollaborationRequests();
    TestCopyNotes();
    TestUpload();
    TestUploadShared();
    TestFailures();
    TestFetchOwnNote();
    TestDeleteCloudNote();
    return CheckResult("CloudNotesTests");
}
