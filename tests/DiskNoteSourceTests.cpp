// Finding notes on disk, and favorites and owners
// surviving a restart

#include "./Check.hpp"
#include "library/Library.hpp"
#include "model/DiskNoteSource.hpp"

#include <fstream>

namespace fs = std::filesystem;

static void WriteFile(const fs::path& path, const std::string& bytes) {
    std::ofstream(path, std::ios::binary) << bytes;
}

static fs::path MakeLibrary() {
    fs::path root = fs::temp_directory_path() / "tracknote-disk-test";
    fs::remove_all(root);
    fs::create_directories(root / "Courses" / "CS 307");
    fs::create_directories(root / ".hidden");

    const std::string note("NKRT", 4); // TRKN magic, little endian
    WriteFile(root / "Ideas.trkn", note);
    WriteFile(root / "Courses" / "Calc.trkn", note);
    WriteFile(root / "Courses" / "CS 307" / "Lecture 1.trkn", note);
    WriteFile(root / ".hidden" / "Secret.trkn", note);
    WriteFile(root / "Courses" / "readme.txt", note);
    WriteFile(root / "Courses" / "Broken.trkn", "not a note");
    return root;
}

static void TestFindsNotesAndFolders() {
    fs::path root = MakeLibrary();
    DiskNoteSource source(root);
    Library library;
    library.Load(source);

    CHECK(library.Query({}).size() == 3);
    CHECK(library.FindNote("Courses/CS 307/Lecture 1.trkn") != nullptr);
    CHECK(library.FindNote("Courses/Calc.trkn")->title == "Calc");
    CHECK(library.FindNote("Ideas.trkn")->folderId.empty());

    auto path = library.FolderPath("Courses/CS 307");
    CHECK(path.size() == 2 && path[0]->name == "Courses");
    CHECK(library.CountNotes("Courses") == 2);
    CHECK(library.FindFolder(".hidden") == nullptr);
    CHECK(library.FindNote("Ideas.trkn")->editedAt > 0);
    fs::remove_all(root);
}

static void TestCreatesFilesOnDisk() {
    fs::path root = MakeLibrary();
    DiskNoteSource source(root);
    Library library;
    library.Load(source);

    std::string folder = library.CreateFolder("Physics", "Courses");
    CHECK(folder == "Courses/Physics");
    CHECK(fs::is_directory(root / "Courses" / "Physics"));

    std::string first = library.CreateNote(folder, 100);
    std::string second = library.CreateNote(folder, 100);
    CHECK(first == "Courses/Physics/Untitled Note.trkn");
    CHECK(second == "Courses/Physics/Untitled Note 2.trkn");
    CHECK(DiskNoteSource::IsNoteFile(root / first));
    fs::remove_all(root);
}

static void TestInfoSurvivesRestart() {
    fs::path root = MakeLibrary();
    {
        DiskNoteSource source(root);
        Library library;
        library.Load(source);
        library.ToggleFavorite("Courses/Calc.trkn");
        library.MarkOpened("Ideas.trkn", 1234);
    }

    DiskNoteSource source(root);
    Library library;
    library.Load(source);
    CHECK(library.FindNote("Courses/Calc.trkn")->favorite);
    CHECK(!library.FindNote("Ideas.trkn")->favorite);
    CHECK(library.FindNote("Ideas.trkn")->openedAt == 1234);
    CHECK(!library.IsShared(*library.FindNote("Ideas.trkn")));
    fs::remove_all(root);
}

static void TestMissingFolderIsEmpty() {
    DiskNoteSource source(fs::temp_directory_path() / "tracknote-missing");
    Library library;
    library.Load(source);
    CHECK(library.Query({}).empty());
}

int main() {
    TestFindsNotesAndFolders();
    TestCreatesFilesOnDisk();
    TestInfoSurvivesRestart();
    TestMissingFolderIsEmpty();
    return CheckResult("DiskNoteSourceTests");
}
