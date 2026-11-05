#include "account/SharedNotes.hpp"
#include "library/Library.hpp"

#include "Check.hpp"

// What /notes/list_accessible sends: one note the user owns, two shared
static const char* kReply = R"({"notes": [
    {"file_name": "Physics.trkn", "owner": "pedro@purdue.edu",
     "permission": "Owner", "is_owner": true, "is_public": false},
    {"file_name": "Chem/Lab Notes.trkn", "owner": "alex@purdue.edu",
     "permission": "Viewer", "is_owner": false, "is_public": false},
    {"file_name": "Calc.trkn", "owner": "dan@purdue.edu",
     "permission": "Editor", "is_owner": false, "is_public": false}
]})";

// Answers every request with the same response, and keeps the path asked
static ServerClient FakeServer(bool reached, ServerResponse response,
                               std::string* path) {
    ServerClient server;
    server.get = [=](const std::string& p, ServerResponse& out) {
        *path = p;
        out = response;
        return reached;
    };
    server.post = [](const std::string&, const std::string&,
                     ServerResponse&) { return false; };
    return server;
}

static void TestParse() {
    std::vector<NoteSummary> notes;
    CHECK(ParseSharedNotes(kReply, notes));
    CHECK(notes.size() == 2);
    if (notes.size() == 2) {
        CHECK(notes[0].title == "Lab Notes");
        CHECK(notes[0].owner.id == "alex@purdue.edu");
        CHECK(notes[0].owner.name == "alex@purdue.edu");
        CHECK(notes[1].title == "Calc");
        CHECK(notes[0].id != notes[1].id);
    }

    CHECK(ParseSharedNotes(R"({"notes": []})", notes) && notes.empty());
}

static void TestParseRefused() {
    std::vector<NoteSummary> notes = {NoteSummary()};
    CHECK(!ParseSharedNotes("", notes));
    CHECK(!ParseSharedNotes("not json", notes));
    CHECK(!ParseSharedNotes(R"({"files": []})", notes));
    CHECK(!ParseSharedNotes(R"({"notes": [{"owner": 5}]})", notes));
    // A reply that can't be read leaves the last list alone
    CHECK(notes.size() == 1);
}

static void TestFetch() {
    std::string path;
    std::vector<NoteSummary> notes;
    CHECK(FetchSharedNotes(FakeServer(true, {200, kReply}, &path), notes)
              .empty());
    CHECK(path == "/notes/list_accessible");
    CHECK(notes.size() == 2);

    CHECK(FetchSharedNotes(FakeServer(false, {}, &path), notes) ==
          "Couldn't reach the server");
    CHECK(FetchSharedNotes(FakeServer(true, {500, ""}, &path), notes) ==
          "The server couldn't do that (500)");
    CHECK(!FetchSharedNotes(FakeServer(true, {200, "{}"}, &path), notes)
               .empty());
}

static void TestLibraryShowsThem() {
    MockNoteSource source(1'760'000'000);
    Library library;
    library.Load(source);
    LibraryQuery shared;
    shared.view = LibraryView::Shared;
    size_t before = library.Query(shared).size();
    size_t all = library.Query(LibraryQuery()).size();

    std::vector<NoteSummary> notes;
    if (!ParseSharedNotes(kReply, notes) || notes.empty()) {
        CHECK(false);
        return;
    }
    std::string id = notes[0].id;
    library.SetSharedNotes(notes);
    CHECK(library.Query(shared).size() == before + 2);
    CHECK(library.IsOnServer(id));
    CHECK(library.IsShared(*library.FindNote(id)));

    // A new list replaces the old one instead of adding to it
    library.SetSharedNotes(notes);
    CHECK(library.Query(LibraryQuery()).size() == all + 2);
    library.SetSharedNotes({});
    CHECK(library.Query(LibraryQuery()).size() == all);
    CHECK(!library.IsOnServer(id));
}

int main() {
    TestParse();
    TestParseRefused();
    TestFetch();
    TestLibraryShowsThem();
    return CheckResult("SharedNotesTests");
}
