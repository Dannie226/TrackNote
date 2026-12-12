// Library display, sorting, and folders

#include "./Check.hpp"
#include "library/Library.hpp"

#include "./MockSource.hpp"

static const int64_t kNow = 1'760'000'000;

static std::vector<std::string> Titles(const Library& library,
                                       const LibraryQuery& query) {
    std::vector<std::string> out;
    for (const NoteSummary* note : library.Query(query)) {
        out.push_back(note->title);
    }
    return out;
}

static void TestFolderShowsSubfolders() {
    MockNoteSource source(kNow);
    Library library;
    library.Load(source);

    LibraryQuery query;
    CHECK(library.Query(query).size() == 12);

    // CS 307 holds 3 notes and its Labs subfolder holds 2 more
    query.folderId = "f-cs307";
    CHECK(library.Query(query).size() == 5);
    CHECK(library.CountNotes("f-courses") == 8);
}

static void TestBreadcrumbPath() {
    MockNoteSource source(kNow);
    Library library;
    library.Load(source);

    auto path = library.FolderPath("f-cs307-labs");
    CHECK(path.size() == 3);
    CHECK(path[0]->name == "Courses" && path[2]->name == "Labs");
    CHECK(library.FolderPath("").empty());

    auto children = library.ChildFolders("f-courses");
    CHECK(children.size() == 3 && children[0]->name == "Calculus");
}

static void TestSearchIgnoresCase() {
    MockNoteSource source(kNow);
    Library library;
    library.Load(source);

    LibraryQuery query;
    query.search = "database";
    CHECK(library.Query(query).size() == 4);

    query.search = "math"; // only a tag matches
    CHECK(Titles(library, query) ==
          std::vector<std::string>{"Calculus IV - Triple Integrals"});
}

static void TestSortKeys() {
    MockNoteSource source(kNow);
    Library library;
    library.Load(source);

    LibraryQuery query;
    query.folderId = "f-cs307-labs";
    query.sortKey = SortKey::Name;
    CHECK(Titles(library, query) ==
          (std::vector<std::string>{"CS 307 - Database Schemas LAB",
                                    "CS 307 - Database Schemas PSO"}));

    query.reversed = true;
    CHECK(Titles(library, query).front() == "CS 307 - Database Schemas PSO");

    query = {};
    query.sortKey = SortKey::Edited;
    CHECK(Titles(library, query).front() == "Organic Chemistry II Synthesis");

    query.sortKey = SortKey::Created;
    CHECK(Titles(library, query).front() == "Trackpad Research Log");

    query.sortKey = SortKey::Tag;
    CHECK(library.Query(query).front()->tags.front() == "Art");
}

static void TestCreateFolderAndNote() {
    MockNoteSource source(kNow);
    Library library;
    library.Load(source);

    std::string id = library.CreateFolder("Physics", "f-courses");
    CHECK(!id.empty());
    CHECK(library.CreateFolder("physics", "f-courses").empty());
    CHECK(library.CreateFolder("   ", "").empty());

    std::string noteId = library.CreateNote(id, kNow);
    LibraryQuery query;
    query.folderId = id;
    CHECK(library.Query(query).size() == 1);

    library.MarkOpened(noteId, kNow + 5);
    CHECK(library.FindNote(noteId)->openedAt == kNow + 5);
}

static void TestFavorites() {
    MockNoteSource source(kNow);
    Library library;
    library.Load(source);

    LibraryQuery query;
    query.view = LibraryView::Favorites;
    CHECK(library.Query(query).size() == 3);

    library.ToggleFavorite("n12");
    CHECK(library.FindNote("n12")->favorite);
    CHECK(library.Query(query).size() == 4);

    library.ToggleFavorite("n12");
    library.ToggleFavorite("n1");
    CHECK(library.Query(query).size() == 2);

    // Favorites still respect the folder and search
    query.folderId = "f-cs307";
    CHECK(Titles(library, query) ==
          std::vector<std::string>{"CS 307 - System Architecture"});
    library.ToggleFavorite("missing"); // no crash
}

static void TestOwnership() {
    MockNoteSource source(kNow);
    Library library;
    library.Load(source);

    CHECK(library.GetCurrentUser().name == "Alice Smith");
    CHECK(!library.IsShared(*library.FindNote("n1")));
    CHECK(library.IsShared(*library.FindNote("n2")));
    CHECK(library.FindNote("n2")->owner.name == "Bob Jones");

    LibraryQuery query;
    query.view = LibraryView::Shared;
    CHECK(library.Query(query).size() == 3);

    // New notes belong to the current user
    std::string id = library.CreateNote("", kNow);
    CHECK(!library.IsShared(*library.FindNote(id)));
    CHECK(library.Query(query).size() == 3);
}

static void TestRecent() {
    MockNoteSource source(kNow);
    Library library;
    library.Load(source);

    LibraryQuery query;
    query.view = LibraryView::Recent;
    query.now = kNow;
    CHECK(library.Query(query).size() == 5); // edited in the last week

    query.now = kNow + 365 * 24 * 60 * 60;
    CHECK(library.Query(query).empty());

    std::string id = library.CreateNote("", query.now);
    CHECK(library.Query(query).size() == 1 &&
          library.Query(query)[0]->id == id);
}

static void TestAllTags() {
    MockNoteSource source(kNow);
    Library library;
    library.Load(source);

    std::vector<std::string> tags = library.AllTags();
    CHECK(tags.size() == 8);
    CHECK(tags.front() == "Art");
    CHECK(tags[1] == "Calculus"); // before "CS 307" when case is ignored
    CHECK(tags.back() == "STEM");
}

int main() {
    TestFolderShowsSubfolders();
    TestBreadcrumbPath();
    TestSearchIgnoresCase();
    TestSortKeys();
    TestCreateFolderAndNote();
    TestFavorites();
    TestOwnership();
    TestRecent();
    TestAllTags();
    return CheckResult("LibraryTests");
}
