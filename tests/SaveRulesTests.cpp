// What happens to unsaved changes when the user leaves a note for the
// library or closes the app: autosave takes care of them, the save prompt
// asks, or there's nothing to ask about

#include "./Check.hpp"
#include "editor/SaveRules.hpp"

static NoteSaveState OwnNote(const std::string& id, bool unsaved) {
    NoteSaveState note;
    note.id = id;
    note.unsaved = unsaved;
    return note;
}

static NoteSaveState SharedNote(const std::string& id, bool unsaved,
                                bool viewOnly) {
    NoteSaveState note = OwnNote(id, unsaved);
    note.shared = true;
    note.viewOnly = viewOnly;
    return note;
}

// Signed in with a notes folder, autosave off and the prompt on
static SaveSetup Asking() {
    SaveSetup setup;
    setup.hasNotesFolder = true;
    setup.signedIn = true;
    setup.settings.autosaveLocal = false;
    setup.settings.autosaveCloud = false;
    setup.settings.promptOnExitToLibrary = true;
    return setup;
}

static void TestSavedNoteLeavesWithoutAsking() {
    CHECK(ActionOnLeave(OwnNote("a", false), Asking()) == LeaveAction::Leave);
}

static void TestUnsavedNoteAsks() {
    CHECK(ActionOnLeave(OwnNote("a", true), Asking()) == LeaveAction::Ask);
    CHECK(ActionOnLeave(SharedNote("s", true, false), Asking()) ==
          LeaveAction::Ask);
}

// With the setting off, leaving doesn't ask and the changes stay unsaved
static void TestPromptSettingOff() {
    SaveSetup setup = Asking();
    setup.settings.promptOnExitToLibrary = false;
    CHECK(ActionOnLeave(OwnNote("a", true), setup) == LeaveAction::Leave);
}

// A view-only note can't be saved, so there's nothing to ask about
static void TestViewOnlyNeverAsks() {
    NoteSaveState note = SharedNote("s", true, true);
    CHECK(!CanSave(note));
    CHECK(ActionOnLeave(note, Asking()) == LeaveAction::Leave);
}

// Local autosave saves the note now instead of asking
static void TestLocalAutosaveSavesOnLeave() {
    SaveSetup setup = Asking();
    setup.settings.autosaveLocal = true;
    CHECK(ActionOnLeave(OwnNote("a", true), setup) ==
          LeaveAction::SaveThenLeave);
    // A shared note has no copy on disk, so local autosave doesn't cover it
    CHECK(ActionOnLeave(SharedNote("s", true, false), setup) ==
          LeaveAction::Ask);
    // Sample notes have no folder to be saved in
    setup.hasNotesFolder = false;
    CHECK(ActionOnLeave(OwnNote("a", true), setup) == LeaveAction::Ask);
}

// If that save fails, the prompt asks, when it's on
static void TestFailedAutosaveAsks() {
    SaveSetup setup = Asking();
    CHECK(ActionAfterFailedSave(setup) == LeaveAction::Ask);
    setup.settings.promptOnExitToLibrary = false;
    CHECK(ActionAfterFailedSave(setup) == LeaveAction::Leave);
}

// Cloud autosave keeps sending from the library, so leaving doesn't ask
static void TestCloudAutosaveLeaves() {
    SaveSetup setup = Asking();
    setup.settings.autosaveCloud = true;
    CHECK(ActionOnLeave(OwnNote("a", true), setup) == LeaveAction::Leave);
    CHECK(ActionOnLeave(SharedNote("s", true, false), setup) ==
          LeaveAction::Leave);
    // Signed out, nothing would send it
    setup.signedIn = false;
    CHECK(ActionOnLeave(OwnNote("a", true), setup) == LeaveAction::Ask);
}

static void TestWhichAutosaveApplies() {
    SaveSetup setup = Asking();
    setup.settings.autosaveLocal = true;
    setup.settings.autosaveCloud = true;
    CHECK(LocalAutosaveApplies(OwnNote("a", true), setup));
    CHECK(!LocalAutosaveApplies(SharedNote("s", true, false), setup));
    CHECK(CloudAutosaveApplies(OwnNote("a", true), setup));
    CHECK(CloudAutosaveApplies(SharedNote("s", true, false), setup));
    CHECK(!CloudAutosaveApplies(SharedNote("s", true, true), setup));
    // The user's own notes are saved to disk on the way to the cloud
    setup.hasNotesFolder = false;
    CHECK(!CloudAutosaveApplies(OwnNote("a", true), setup));
    CHECK(CloudAutosaveApplies(SharedNote("s", true, false), setup));
    // Off is off
    setup = Asking();
    CHECK(!LocalAutosaveApplies(OwnNote("a", true), setup));
    CHECK(!CloudAutosaveApplies(OwnNote("a", true), setup));
}

// Closing the app asks about every unsaved note it can save, in order
static void TestQuitListsUnsavedNotes() {
    std::vector<std::string> ids = NotesToAsk({
        OwnNote("saved", false),
        OwnNote("draft", true),
        SharedNote("view", true, true),
        SharedNote("team", true, false),
    });
    CHECK(ids == std::vector<std::string>({"draft", "team"}));
    CHECK(NotesToAsk({OwnNote("saved", false)}).empty());
    CHECK(NotesToAsk({}).empty());
}

// After Save, the notes that saved drop off, so Save again only tries the
// ones that failed
static void TestSavedNotesDropOff() {
    std::vector<std::string> ids = NotesToAsk({
        OwnNote("draft", false), // saved
        OwnNote("sample", true), // couldn't be saved
        SharedNote("team", false, false), // sent
    });
    CHECK(ids == std::vector<std::string>({"sample"}));
}

int main() {
    TestSavedNoteLeavesWithoutAsking();
    TestUnsavedNoteAsks();
    TestPromptSettingOff();
    TestViewOnlyNeverAsks();
    TestLocalAutosaveSavesOnLeave();
    TestFailedAutosaveAsks();
    TestCloudAutosaveLeaves();
    TestWhichAutosaveApplies();
    TestQuitListsUnsavedNotes();
    TestSavedNotesDropOff();
    return CheckResult("SaveRulesTests");
}
