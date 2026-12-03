// What a recovery copy left by a crash can be restored into, and when a
// note needs its recovery copy written while editing

#include "./Check.hpp"
#include "editor/SaveRules.hpp"
#include "recovery/RestoreRules.hpp"

#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

static RecoveryCopy OwnCopy(const std::string& folder) {
    RecoveryCopy copy;
    copy.noteId = "Week 3.tnote";
    copy.title = "Week 3";
    copy.notesFolder = folder;
    copy.bytes = "note";
    return copy;
}

static RecoveryCopy SharedCopy() {
    RecoveryCopy copy = OwnCopy("C:/Notes");
    copy.shared = true;
    copy.ownerId = "owner";
    return copy;
}

static RestoreContext Context(const std::string& folder, bool exists) {
    RestoreContext context;
    context.notesFolder = folder;
    context.signedIn = true;
    context.noteExists = exists;
    return context;
}

// The note is still in the folder the copy was written from
static void TestIntoOwnNote() {
    RestoreKind kind =
        HowToRestore(OwnCopy("C:/Notes"), Context("C:/Notes", true));
    CHECK(kind == RestoreKind::IntoNote);
    CHECK(CanRestore(kind));
    CHECK(std::string(RestoreProblem(kind)).empty());
    // Signing in only matters for shared notes
    RestoreContext signedOut = Context("C:/Notes", true);
    signedOut.signedIn = false;
    CHECK(HowToRestore(OwnCopy("C:/Notes"), signedOut) ==
          RestoreKind::IntoNote);
}

// A deleted note comes back as a new one, as long as there's a folder
static void TestDeletedNote() {
    RestoreKind kind =
        HowToRestore(OwnCopy("C:/Notes"), Context("C:/Notes", false));
    CHECK(kind == RestoreKind::AsNewNote);
    CHECK(CanRestore(kind));
    // A sample note: written with no folder, and none open now
    kind = HowToRestore(OwnCopy(""), Context("", false));
    CHECK(kind == RestoreKind::NoFolder);
    CHECK(!CanRestore(kind));
    CHECK(!std::string(RestoreProblem(kind)).empty());
    // A sample note that's still there
    CHECK(HowToRestore(OwnCopy(""), Context("", true)) ==
          RestoreKind::IntoNote);
}

// Ids are only unique within a folder, so another folder's copy waits
// A folder that's gone can't be opened, so the copy waits
static void TestOtherFolder() {
    RestoreKind kind =
        HowToRestore(OwnCopy("C:/Notes"), Context("D:/Other", true));
    CHECK(kind == RestoreKind::OtherFolder);
    CHECK(!CanRestore(kind));
    CHECK(!std::string(RestoreProblem(kind)).empty());
    // Not if the sample notes are open instead, like at a launch that
    // didn't open the folder: it's still another folder
    CHECK(HowToRestore(OwnCopy("C:/Notes"), Context("", true)) ==
          RestoreKind::OtherFolder);
}

/*
 * Another folder that's still there is opened first, then the copy goes
 * in: what happens when TrackNote starts on the sample notes but the
 * copy is from the user's own folder
 */
static void TestSwitchFolder() {
    RestoreContext context = Context("", true);
    context.copyFolderExists = true;
    RestoreKind kind = HowToRestore(OwnCopy("C:/Notes"), context);
    CHECK(kind == RestoreKind::SwitchFolder);
    CHECK(CanRestore(kind));
    CHECK(std::string(RestoreProblem(kind)).empty());

    context.notesFolder = "D:/Other";
    CHECK(HowToRestore(OwnCopy("C:/Notes"), context) ==
          RestoreKind::SwitchFolder);
    // The sample notes can always be gone back to
    CHECK(HowToRestore(OwnCopy(""), Context("C:/Notes", true)) ==
          RestoreKind::SwitchFolder);
    // Once it's the folder that's open, the copy goes straight in
    context.notesFolder = "C:/Notes";
    CHECK(HowToRestore(OwnCopy("C:/Notes"), context) ==
          RestoreKind::IntoNote);
    // Shared notes aren't in a folder, so there's nothing to switch to
    CHECK(HowToRestore(SharedCopy(), Context("D:/Other", true)) ==
          RestoreKind::IntoNote);
}

static void TestSharedNote() {
    CHECK(HowToRestore(SharedCopy(), Context("C:/Notes", true)) ==
          RestoreKind::IntoNote);
    // The folder doesn't matter: the note lives in the owner's account
    CHECK(HowToRestore(SharedCopy(), Context("D:/Other", true)) ==
          RestoreKind::IntoNote);

    RestoreContext context = Context("C:/Notes", true);
    context.signedIn = false;
    CHECK(HowToRestore(SharedCopy(), context) == RestoreKind::SignInFirst);

    // Never restored as a new note: the changes belong in the owner's
    CHECK(HowToRestore(SharedCopy(), Context("C:/Notes", false)) ==
          RestoreKind::NotShared);

    context = Context("C:/Notes", true);
    context.viewOnly = true;
    CHECK(HowToRestore(SharedCopy(), context) == RestoreKind::ViewOnly);

    for (RestoreKind kind : {RestoreKind::SignInFirst, RestoreKind::NotShared,
                             RestoreKind::ViewOnly}) {
        CHECK(!CanRestore(kind));
        CHECK(!std::string(RestoreProblem(kind)).empty());
    }
}

// However the path was typed, the same folder matches
static void TestSameFolder() {
    CHECK(SameFolder("", ""));
    CHECK(!SameFolder("", "C:/Notes"));
    CHECK(!SameFolder("C:/Notes", ""));
    // Folders that aren't there are compared by their paths
    CHECK(SameFolder("C:/No Such Notes", "C:/No Such Notes/"));
    CHECK(SameFolder("C:/No Such Notes", "C:/Elsewhere/../No Such Notes"));
    CHECK(!SameFolder("C:/No Such Notes", "C:/No Such Notes 2"));
#ifdef _WIN32
    CHECK(SameFolder("C:/No Such Notes", "C:\\No Such Notes"));
#endif

    // Real folders are asked about, which also ignores case on Windows
    fs::path dir = fs::temp_directory_path() / "tracknote-restore-tests";
    std::error_code error;
    fs::create_directories(dir / "Notes", error);
    fs::create_directories(dir / "Other", error);
    std::string notes = (dir / "Notes").u8string();
    CHECK(SameFolder(notes, notes + "/"));
    CHECK(SameFolder(notes, (dir / "Other" / ".." / "Notes").u8string()));
    CHECK(!SameFolder(notes, (dir / "Other").u8string()));
#ifdef _WIN32
    CHECK(SameFolder(notes, (dir / "NOTES").u8string()));
#endif
}

// Versions told apart by their comment revision
static NoteVersion Version(uint64_t n) { return {{}, n}; }

static void TestNeedsRecoveryCopy() {
    NoteVersion now = Version(2);
    NoteVersion older = Version(1);
    // Unsaved with no copy yet, or changed since its copy
    CHECK(NeedsRecoveryCopy(now, false, false, nullptr));
    CHECK(NeedsRecoveryCopy(now, false, false, &older));
    // Its copy is already this version
    CHECK(!NeedsRecoveryCopy(now, false, false, &now));
    // Saved: nothing to recover
    CHECK(!NeedsRecoveryCopy(now, true, false, nullptr));
    CHECK(!NeedsRecoveryCopy(now, true, false, &older));
    // Held: the crash's copy is still waiting, so it's never written over
    CHECK(!NeedsRecoveryCopy(now, false, true, nullptr));
    CHECK(!NeedsRecoveryCopy(now, false, true, &older));
}

int main() {
    TestIntoOwnNote();
    TestDeletedNote();
    TestOtherFolder();
    TestSwitchFolder();
    TestSharedNote();
    TestSameFolder();
    TestNeedsRecoveryCopy();
    return CheckResult("RestoreRulesTests");
}
