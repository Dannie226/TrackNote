#include "account/SharedNotes.hpp"
#include "editor/Canvas.hpp"
#include "file/NoteFile.hpp"
#include "library/Library.hpp"

#include "Check.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>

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

// Only Editor can change a note, so anything else opens view only
static void TestViewOnly() {
    std::vector<NoteSummary> notes;
    CHECK(ParseSharedNotes(kReply, notes) && notes.size() == 2);
    if (notes.size() == 2) {
        CHECK(notes[0].viewOnly);  // Viewer
        CHECK(!notes[1].viewOnly); // Editor
    }
    CHECK(ParseSharedNotes(
        R"({"notes": [{"file_name": "A.trkn", "owner": "a@purdue.edu",)"
        R"( "permission": "Unknown", "is_owner": false}]})",
        notes));
    CHECK(notes.size() == 1 && notes[0].viewOnly);
}

static void TestFetchNote() {
    std::vector<NoteSummary> notes;
    ParseSharedNotes(kReply, notes);
    if (notes.empty()) {
        CHECK(false);
        return;
    }
    std::string path;
    std::string bytes;
    // The owner and the file name each stay one part of the path
    CHECK(FetchSharedNote(FakeServer(true, {200, "file bytes"}, &path),
                          notes[0], bytes)
              .empty());
    CHECK(path ==
          "/notes/get_shared/alex%40purdue.edu/Chem%2FLab%20Notes.trkn");
    CHECK(bytes == "file bytes");

    bytes.clear();
    CHECK(FetchSharedNote(FakeServer(true, {500, ""}, &path), notes[0],
                          bytes) == "The server couldn't do that (500)");
    CHECK(bytes.empty());

    // A note from disk isn't on the server
    NoteSummary local;
    local.id = "Physics.trkn";
    local.owner = {"local:Pedro", "Pedro"};
    CHECK(!FetchSharedNote(FakeServer(true, {200, ""}, &path), local, bytes)
               .empty());
}

// A downloaded note reads the same as the file it came from
static void TestReadNoteBytes() {
    NoteSummary note;
    note.tags = {"chem", "lab"};
    note.owner = {"alex@purdue.edu", "alex@purdue.edu"};
    Canvas canvas;
    Comment comment;
    comment.id = 1;
    comment.author = note.owner;
    comment.text = "Check step 3";
    std::filesystem::path file =
        std::filesystem::temp_directory_path() / "SharedNotesTests.trkn";
    CHECK(WriteNoteFile(file.string(), note, canvas.GetTree(), {comment}));
    std::ifstream in(file, std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(in)),
                      std::istreambuf_iterator<char>());
    in.close();
    std::filesystem::remove(file);

    NoteSummary read;
    Canvas loaded;
    std::vector<Comment> comments;
    CHECK(ReadNoteBytes(bytes, read, &loaded.GetTree(), &comments));
    CHECK(read.tags == note.tags);
    CHECK(read.owner.id == "alex@purdue.edu");
    // The owner's comments come with the note
    CHECK(comments.size() == 1 && comments[0].text == "Check step 3");
}

// What an upload sends reads back as the same note
static void TestWriteNoteBytes() {
    NoteSummary note;
    note.tags = {"calc"};
    note.owner = {"local:Pedro", "Pedro"};
    Canvas canvas;
    Comment comment;
    comment.id = 1;
    comment.author = note.owner;
    comment.text = "Redo this";
    std::string bytes;
    CHECK(WriteNoteBytes(note, canvas.GetTree(), {comment}, bytes));
    CHECK(!bytes.empty());

    NoteSummary read;
    Canvas loaded;
    std::vector<Comment> comments;
    CHECK(ReadNoteBytes(bytes, read, &loaded.GetTree(), &comments));
    CHECK(read.tags == note.tags);
    CHECK(read.owner.id == "local:Pedro");
    CHECK(comments.size() == 1 && comments[0].text == "Redo this");
}

static void TestSharedNoteFile() {
    NoteSummary note;
    note.owner.id = "alex@purdue.edu";
    note.id = "server:alex@purdue.edu/Chem/Lab Notes.trkn";
    CHECK(SharedNoteFile(note) == "Chem/Lab Notes.trkn");
    note.id = "Chem/Lab Notes.trkn"; // a note on disk
    CHECK(SharedNoteFile(note).empty());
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

    // Nothing about a shared note is written on this device
    CHECK(library.RenameNote(id, "Renamed").empty());
    CHECK(!library.SaveContent(id, UndoTree(), {}, 1'760'000'100));
    CHECK(library.AddTag(id, "chem"));
    CHECK(library.FindNote(id)->tags.size() == 1);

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
    TestViewOnly();
    TestFetchNote();
    TestReadNoteBytes();
    TestWriteNoteBytes();
    TestSharedNoteFile();
    TestFetch();
    TestLibraryShowsThem();
    return CheckResult("SharedNotesTests");
}
