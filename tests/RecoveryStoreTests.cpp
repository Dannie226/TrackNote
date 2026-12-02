// Recovery copies on disk: written, replaced, listed back and deleted,
// with half written or damaged ones never offered

#include "./Check.hpp"
#include "file/NoteFile.hpp"
#include "recovery/RecoveryStore.hpp"
#include "settings/SettingsFile.hpp"

#include <chrono>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

// A new empty folder for each test, deleted by the next run
static std::string TestFolder(const char* name) {
    fs::path dir = fs::temp_directory_path() / "tracknote-recovery-tests" / name;
    std::error_code error;
    fs::remove_all(dir, error);
    return dir.u8string();
}

static RecoveryCopy Copy(const std::string& id, int64_t savedAt) {
    RecoveryCopy copy;
    copy.noteId = id;
    copy.title = "Title of " + id;
    copy.notesFolder = "C:/Notes";
    copy.savedAt = savedAt;
    copy.bytes = "note bytes for " + id;
    return copy;
}

static void TestWriteAndList() {
    RecoveryStore store(TestFolder("write"));
    CHECK(store.List().empty());
    RecoveryCopy copy = Copy("Physics/Week 3.tnote", 100);
    copy.shared = true;
    copy.ownerId = "owner-1";
    CHECK(store.Write(copy));
    CHECK(store.Has(copy.noteId));

    std::vector<RecoveryCopy> copies = store.List();
    CHECK(copies.size() == 1);
    if (copies.size() == 1) {
        CHECK(copies[0].noteId == copy.noteId);
        CHECK(copies[0].title == copy.title);
        CHECK(copies[0].shared);
        CHECK(copies[0].ownerId == "owner-1");
        CHECK(copies[0].notesFolder == "C:/Notes");
        CHECK(copies[0].savedAt == 100);
        CHECK(copies[0].bytes == copy.bytes);
    }
}

// A note has one copy, the newest
static void TestWriteReplaces() {
    RecoveryStore store(TestFolder("replace"));
    RecoveryCopy copy = Copy("a", 1);
    CHECK(store.Write(copy));
    copy.bytes = "newer";
    copy.savedAt = 2;
    CHECK(store.Write(copy));
    std::vector<RecoveryCopy> copies = store.List();
    CHECK(copies.size() == 1);
    CHECK(!copies.empty() && copies[0].bytes == "newer");
}

static void TestRemove() {
    RecoveryStore store(TestFolder("remove"));
    CHECK(store.Write(Copy("a", 1)));
    CHECK(store.Write(Copy("b", 2)));
    store.Remove("a");
    CHECK(!store.Has("a"));
    CHECK(store.Has("b"));
    std::vector<RecoveryCopy> copies = store.List();
    CHECK(copies.size() == 1 && copies[0].noteId == "b");
    store.Remove("never written"); // nothing to delete is fine
    store.Remove("b");
    CHECK(store.List().empty());
}

static void TestOldestFirst() {
    RecoveryStore store(TestFolder("order"));
    CHECK(store.Write(Copy("late", 30)));
    CHECK(store.Write(Copy("early", 10)));
    CHECK(store.Write(Copy("middle", 20)));
    std::vector<RecoveryCopy> copies = store.List();
    CHECK(copies.size() == 3);
    if (copies.size() == 3) {
        CHECK(copies[0].noteId == "early");
        CHECK(copies[1].noteId == "middle");
        CHECK(copies[2].noteId == "late");
    }
}

// Cut off part way, or not TrackNote's: skipped rather than offered
static void TestBrokenCopiesSkipped() {
    std::string folder = TestFolder("broken");
    RecoveryStore store(folder);
    CHECK(store.Write(Copy("good", 1)));
    CHECK(store.Write(Copy("no note", 2)));
    CHECK(store.Write(Copy("bad info", 3)));
    for (const fs::directory_entry& entry : fs::directory_iterator(folder)) {
        std::string text;
        ReadTextFile(entry.path().u8string(), text);
        // The crash came between the note and its description
        if (entry.path().extension() == ".note" &&
            text == "note bytes for no note") {
            fs::remove(entry.path());
        }
        if (entry.path().extension() == ".json" &&
            text.find("\"bad info\"") != std::string::npos) {
            WriteTextFile(entry.path().u8string(), "{ not json");
        }
    }
    WriteTextFile((fs::u8path(folder) / "stray.json").u8string(),
                  "{\"noteId\": \"stray\"}");
    std::vector<RecoveryCopy> copies = store.List();
    CHECK(copies.size() == 1 && copies[0].noteId == "good");
}

// With no TrackNote folder there's nowhere to keep copies
static void TestNoFolder() {
    RecoveryStore store;
    CHECK(!store.Write(Copy("a", 1)));
    CHECK(!store.Has("a"));
    CHECK(store.List().empty());
    store.Remove("a");
}

// The bytes are a real note file, so they read back as the note
static void TestNoteBytesRoundTrip() {
    UndoTree tree;
    NoteSummary note;
    note.id = "lecture";
    note.title = "Lecture";
    note.tags = {"physics"};
    std::vector<Comment> comments;
    RecoveryCopy copy = Copy(note.id, 5);
    CHECK(WriteNoteBytes(note, tree, comments, copy.bytes));
    // Note files are binary, so nothing may be changed on the way
    copy.bytes += std::string("\0\r\n\xff", 4);
    RecoveryStore store(TestFolder("bytes"));
    CHECK(store.Write(copy));
    std::vector<RecoveryCopy> copies = store.List();
    CHECK(copies.size() == 1 && copies[0].bytes == copy.bytes);
    if (copies.size() == 1) {
        std::string bytes = copies[0].bytes;
        bytes.resize(bytes.size() - 4);
        NoteSummary read;
        CHECK(ReadNoteBytes(bytes, read));
        CHECK(read.tags == note.tags);
    }
}

int main() {
    TestWriteAndList();
    TestWriteReplaces();
    TestRemove();
    TestOldestFirst();
    TestBrokenCopiesSkipped();
    TestNoFolder();
    TestNoteBytesRoundTrip();
    return CheckResult("RecoveryStoreTests");
}
