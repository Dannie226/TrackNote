#include "account/SharedNotes.hpp"
#include "editor/Canvas.hpp"
#include "file/NoteFile.hpp"
#include "library/Library.hpp"
#include "model/DiskNoteSource.hpp"

#include "./MockSource.hpp"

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
    server.post = [](const std::string&, const std::string&, ServerResponse&) {
        return false;
    };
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
    CHECK(
        !FetchSharedNotes(FakeServer(true, {200, "{}"}, &path), notes).empty());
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

static void TestParseOwn() {
    std::vector<std::string> files = {"old"};
    CHECK(ParseOwnNotes(kReply, files));
    CHECK(files == std::vector<std::string>{"Physics.trkn"});
    CHECK(!ParseOwnNotes("not json", files));
    CHECK(files == std::vector<std::string>{"Physics.trkn"});

    // One request fills both lists
    ServerClient server;
    server.get = [](const std::string&, ServerResponse& out) {
        out = {200, kReply};
        return true;
    };
    std::vector<NoteSummary> shared;
    std::vector<std::string> own;
    CHECK(FetchSharedNotes(server, shared, &own).empty());
    CHECK(shared.size() == 2 && own.size() == 1);
}

static void TestCopySources() {
    const std::string reply = R"({"notes":[
        {"file_name":"Copy.trkn","owner":"me@example.com","is_owner":true,
         "copy_info":{"file_name":"Courses/Original.trkn","owner":"other@example.com",
                      "copy_time":"2026-12-03T15:04:05.123456Z"}},
        {"file_name":"UnknownTime.trkn","owner":"me@example.com","is_owner":true,
         "copy_info":{"file_name":"Original.trkn","owner":"other@example.com",
                      "copy_time":"0001-01-01T00:00:00Z"}},
        {"file_name":"Self.trkn","owner":"me@example.com","is_owner":true,
         "copy_info":{"file_name":"Original.trkn","owner":"me@example.com"}},
        {"file_name":"Null.trkn","is_owner":true,"copy_info":null},
        {"file_name":"Legacy.trkn","is_owner":true},
        {"file_name":"Shared.trkn","is_owner":false,
         "copy_info":{"file_name":"Original.trkn","owner":"other@example.com"}}
    ]})";

    std::vector<std::string> files;
    NoteCopySources sources;
    CHECK(ParseOwnNotes(reply, files, &sources));
    CHECK(files.size() == 5);
    CHECK(sources.size() == 2);
    const auto unknownTime = sources.find("UnknownTime.trkn");
    CHECK(unknownTime != sources.end() && unknownTime->second.copyTime.empty());
    const auto original = sources.find("Copy.trkn");
    CHECK(original != sources.end());
    if (original != sources.end()) {
        CHECK(original->second.fileName == "Courses/Original.trkn");
        CHECK(original->second.owner == "other@example.com");
        CHECK(original->second.copyTime == "2026-12-03T15:04:05.123456Z");
    }

    MockNoteSource source(1'760'000'000);
    Library library;
    library.Load(source);
    library.SetCloudNotes(files, sources);
    CHECK(library.CopySource("cloud:Copy.trkn"));
    CHECK(!library.CopySource("cloud:Self.trkn"));
    library.SetCloudNotes(files);
    CHECK(!library.CopySource("cloud:Copy.trkn"));
}

static void TestLibraryCloudNotes() {
    MockNoteSource source(1'760'000'000);
    Library library;
    library.Load(source);
    std::string local = library.CreateNote("", 1'760'000'000);
    size_t all = library.Query(LibraryQuery()).size();
    LibraryQuery cloud;
    cloud.view = LibraryView::Cloud;
    LibraryQuery shared;
    shared.view = LibraryView::Shared;
    CHECK(library.Query(cloud).empty());

    // One saved from this device, one only in the cloud
    library.SetCloudNotes({local, "Courses/Physics.trkn"});
    CHECK(library.IsInCloud(local) && !library.IsCloudOnly(local));
    CHECK(library.CloudFile(local) == local);
    std::string onlyId = "cloud:Courses/Physics.trkn";
    const NoteSummary* only = library.FindNote(onlyId);
    CHECK(only && only->title == "Physics");
    // Its folder isn't on this device, so it shows at the top
    CHECK(only && only->folderId.empty());
    CHECK(library.IsCloudOnly(onlyId) && library.IsInCloud(onlyId));
    CHECK(library.CloudFile(onlyId) == "Courses/Physics.trkn");
    CHECK(library.Query(cloud).size() == 2);
    CHECK(library.Query(LibraryQuery()).size() == all + 1);
    // The user's own, so not under Shared with Me
    CHECK(only && !library.IsShared(*only));
    for (const NoteSummary* note : library.Query(shared)) {
        CHECK(note->id != onlyId);
    }

    // Shared notes coming and going leave the cloud ones alone
    std::vector<NoteSummary> notes;
    ParseSharedNotes(kReply, notes);
    library.SetSharedNotes(notes);
    library.SetSharedNotes({});
    CHECK(library.FindNote(onlyId) && library.IsOnServer(onlyId));
    // And shared notes aren't the user's cloud notes
    library.SetSharedNotes(notes);
    CHECK(!library.IsInCloud(notes[0].id));

    // Deleting the local note leaves its cloud copy listed on its own
    CHECK(!library.DeleteNote(onlyId));
    CHECK(library.DeleteNote(local));
    CHECK(!library.FindNote(local));
    CHECK(library.IsCloudOnly("cloud:" + local));

    // Sample notes have no folder to download into
    CHECK(library.SaveCloudCopy(onlyId, "bytes").empty());

    // Deleted from the cloud, it's gone
    library.RemoveCloudFile("Courses/Physics.trkn");
    CHECK(!library.FindNote(onlyId));
    library.SetCloudNotes({});
    CHECK(library.Query(cloud).empty());
}

static void TestDiskCloudNotes() {
    namespace fs = std::filesystem;
    fs::path root = fs::temp_directory_path() / "SharedNotesTests-disk";
    fs::remove_all(root);
    fs::create_directories(root);

    // Ids from the server have to stay inside the notes folder
    CHECK(DiskNoteSource::IsSafeNoteId("A.trkn"));
    CHECK(DiskNoteSource::IsSafeNoteId("Courses/Calc 1.trkn"));
    for (const char* bad :
         {"", ".trkn", "A.txt", "../A.trkn", "a/../A.trkn", "/A.trkn",
          "a//A.trkn", "C:/A.trkn", "a\\A.trkn", ".hidden/A.trkn", "a/.trkn"}) {
        CHECK(!DiskNoteSource::IsSafeNoteId(bad));
    }

    // A note saved on another device, by someone of another name
    NoteSummary saved;
    saved.tags = {"calc"};
    saved.owner = {"local:OtherPC", "OtherPC"};
    Canvas canvas;
    std::string bytes;
    TextBox box{10.0f, 20.0f, 280.0f, 18.0f, ""};
    box.id = canvas.NewTextBoxId();
    TextBox before = box;
    box.text = "Saved drawing text";
    canvas.RecordTextBox(0, before, box);
    Comment savedComment;
    savedComment.id = 42;
    savedComment.text = "Keep this comment";
    savedComment.author = saved.owner;
    CHECK(WriteNoteBytes(saved, canvas.GetTree(), {savedComment}, bytes));

    {
        DiskNoteSource source(root);
        Library library;
        library.Load(source);
        library.SetCloudNotes(
            {"Courses/Calc.trkn"},
            {{"Courses/Calc.trkn", {"Original.trkn", "other@example.com"}}});
        CHECK(library.CopySource("cloud:Courses/Calc.trkn"));
        std::string id =
            library.SaveCloudCopy("cloud:Courses/Calc.trkn", bytes);
        CHECK(id == "Courses/Calc.trkn");
        CHECK(fs::exists(root / "Courses" / "Calc.trkn"));
        const NoteSummary* note = library.FindNote(id);
        // It's the user's now, keeps its tags, and its folder is listed
        CHECK(note && note->owner.id == library.GetCurrentUser().id);
        CHECK(note && note->tags == saved.tags);
        CHECK(library.FindFolder("Courses") != nullptr);
        CHECK(!library.IsCloudOnly("cloud:Courses/Calc.trkn"));
        CHECK(library.IsInCloud(id));
        CHECK(library.CopySource(id));

        // Not over a note that's there, and not with bytes that aren't one
        CHECK(source.AddNoteFile("Courses/Calc.trkn", bytes).id.empty());
        CHECK(source.AddNoteFile("Other.trkn", "not a note").id.empty());
        CHECK(source.AddNoteFile("../Escaped.trkn", bytes).id.empty());
        CHECK(!fs::exists(root.parent_path() / "Escaped.trkn"));

        // Local copying preserves saved content but creates independent
        // metadata.
        auto copied =
            library.CopyLocalNote(id, "Courses/Copy of Calc.trkn", 123456);
        CHECK(copied == "Courses/Copy of Calc.trkn");
        auto copy = library.FindNote(copied);
        CHECK(copy && copy->title == "Copy of Calc");
        CHECK(copy && copy->tags == saved.tags);
        CHECK(copy && copy->createdAt == 123456 && copy->openedAt == 0 &&
              !copy->favorite);
        CHECK(copy && copy->owner.id == library.GetCurrentUser().id);
        CHECK(!library.IsInCloud(copied));
        Canvas loadedCopy;
        std::vector<Comment> copiedComments;
        CHECK(
            library.LoadContent(copied, loadedCopy.GetTree(), copiedComments));
        loadedCopy.Replay();
        CHECK(loadedCopy.CanUndo());
        CHECK(loadedCopy.TextBoxes(0).size() == 1);
        if (!loadedCopy.TextBoxes(0).empty())
            CHECK(loadedCopy.TextBoxes(0)[0].text == "Saved drawing text");
        CHECK(copiedComments.size() == 1 && copiedComments[0].id == 42 &&
              copiedComments[0].text == savedComment.text);
        loadedCopy.Undo();
        CHECK(loadedCopy.TextBoxes(0).empty());
        CHECK(library.CopyLocalNote(id, copied, 1).empty());
        CHECK(library.CopyLocalNote(id, "../Outside.trkn", 1).empty());
        CHECK(library.CopyLocalNote(id, "Missing/Copy.trkn", 1).empty());
        CHECK(library.CopyLocalNote("missing", "Missing.trkn", 1).empty());
        library.SetCloudNotes({"Courses/Calc.trkn", "Taken.trkn"});
        CHECK(library.IsCloudOnly("cloud:Taken.trkn"));
        CHECK(!fs::exists(root / "Taken.trkn"));
        CHECK(library.CopyLocalNote(id, "Taken.trkn", 1).empty());
        CHECK(!fs::exists(root / "Taken.trkn"));
        CHECK(
            library.CopyLocalNote("cloud:Taken.trkn", "Other.trkn", 1).empty());
        {
            std::ofstream corrupt(root / "Broken.trkn");
            corrupt << "not a note";
        }
        NoteSummary broken;
        broken.id = "Broken.trkn";
        CHECK(source.CopyNote(broken, "Copy of Broken.trkn", 1).id.empty());
        CHECK(!fs::exists(root / "Copy of Broken.trkn"));
        CHECK(library.CopyLocalNote(id, "Courses/Custom name.trkn", 2) ==
              "Courses/Custom name.trkn");
        CHECK(library.DeleteNote(copied));
        CHECK(fs::exists(root / id));

        CHECK(library.AddLocalNoteFile("Local copy.trkn", bytes) ==
              "Local copy.trkn");
        CHECK(fs::exists(root / "Local copy.trkn"));
        CHECK(!library.IsInCloud("Local copy.trkn"));
        CHECK(library.AddLocalNoteFile("Local copy.trkn", bytes).empty());

        CHECK(library.AddLocalNoteFile("Both copies.trkn", bytes) ==
              "Both copies.trkn");
        library.SetCloudNotes({"Courses/Calc.trkn", "Both copies.trkn"});
        CHECK(library.IsInCloud("Both copies.trkn"));
        CHECK(!library.IsCloudOnly("Both copies.trkn"));
        CHECK(!library.FindNote("cloud:Both copies.trkn"));

        // Deleting removes the file and lists the cloud copy again
        CHECK(library.DeleteNote(id));
        CHECK(!fs::exists(root / "Courses" / "Calc.trkn"));
        CHECK(library.IsCloudOnly("cloud:Courses/Calc.trkn"));
    }

    // Still owned by the user when the folder is read again
    {
        DiskNoteSource source(root);
        CHECK(!source.AddNoteFile("Again.trkn", bytes).id.empty());
        Library library;
        library.Load(source);
        const NoteSummary* note = library.FindNote("Again.trkn");
        CHECK(note && !library.IsShared(*note));
    }
    fs::remove_all(root);
}

int main() {
    TestParseOwn();
    TestCopySources();
    TestLibraryCloudNotes();
    TestDiskCloudNotes();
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
