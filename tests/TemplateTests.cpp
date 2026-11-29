// Templates: the built-in ones, saving, renaming and deleting the
// user's, making notes from them, and page backgrounds in the note file

#include "./Check.hpp"
#include "file/NoteFile.hpp"
#include "library/Library.hpp"
#include "model/DiskNoteSource.hpp"
#include "templates/Templates.hpp"

#include <filesystem>

namespace fs = std::filesystem;

static fs::path FreshFolder(const char* name) {
    fs::path path = fs::temp_directory_path() / name;
    fs::remove_all(path);
    return path;
}

static int StrokeCount(const Canvas& canvas) {
    int count = 0;
    for (int i = 0; i < canvas.pageCount(); i++) {
        for (const Layer& layer : canvas.page(i).layers) {
            count += static_cast<int>(layer.strokes.size());
        }
    }
    return count;
}

static const Template* Find(const std::vector<Template>& list,
                            const std::string& name) {
    for (const Template& t : list) {
        if (t.name == name) {
            return &t;
        }
    }
    return nullptr;
}

// A note with a background and a stroke, saved as a template
static Template SaveSample(TemplateStore& store, const std::string& name) {
    NoteSummary note;
    note.background = PageBackground::Grid;
    Canvas canvas;
    canvas.AddStroke(Tool::Pen, Color(0, 0, 0), 3, {{10, 10}, {200, 80}});
    return store.Save(name, note, canvas.GetTree());
}

// Built-in ones come first by category, with their backgrounds, and
// Cornell and meeting notes come with their sections
static void TestBuiltIns() {
    TemplateStore store(FreshFolder("tracknote-templates-none").string());
    std::vector<Template> list = store.List();
    CHECK(list.size() == 6);
    CHECK(list[0].name == "Blank" && list[0].builtIn);
    CHECK(list[0].category == "Basic");
    CHECK(list[4].name == "Cornell Notes");
    CHECK(list[4].category == "Structured");

    NoteSummary note;
    Canvas grid;
    CHECK(store.Load(*Find(list, "Grid"), note, grid));
    CHECK(note.background == PageBackground::Grid);
    CHECK(StrokeCount(grid) == 0);

    Canvas cornell;
    CHECK(store.Load(*Find(list, "Cornell Notes"), note, cornell));
    CHECK(note.background == PageBackground::Lined);
    CHECK(StrokeCount(cornell) == 3);
    CHECK(cornell.page(0).textBoxes.size() == 4);

    Canvas meeting;
    CHECK(store.Load(*Find(list, "Meeting Notes"), note, meeting));
    CHECK(meeting.page(0).textBoxes.size() == 6);

    Canvas unknown;
    CHECK(!store.Load({"Nope", "Nope", "Basic", true}, note, unknown));
}

// The y of the Cornell summary heading, the last text box
static float SummaryY(const Canvas& canvas) {
    return canvas.page(0).textBoxes.back().y;
}

// Cornell notes can have more or fewer lines between the two rules. The
// summary moves down with them, and counts out of range are clamped
static void TestCornellLineCount() {
    TemplateStore store(FreshFolder("tracknote-templates-lines").string());
    Template cornell = *Find(store.List(), "Cornell Notes");
    CHECK(cornell.lines == 14);
    CHECK(Find(store.List(), "Grid")->lines == 0);

    NoteSummary note;
    Canvas standard;
    store.Load(cornell, note, standard);
    CHECK(SummaryY(standard) == 64 + 32 * 15 + 8);

    cornell.lines = 25;
    Canvas longer;
    store.Load(cornell, note, longer);
    CHECK(SummaryY(longer) == 64 + 32 * 26 + 8);
    CHECK(StrokeCount(longer) == 3);

    cornell.lines = 1000;
    Canvas most;
    store.Load(cornell, note, most);
    CHECK(SummaryY(most) == 64 + 32 * (kMaxLines + 1) + 8);
    cornell.lines = 0;
    Canvas fewest;
    store.Load(cornell, note, fewest);
    CHECK(SummaryY(fewest) == 64 + 32 * (kMinLines + 1) + 8);
}

// A note made from Cornell notes keeps its sections and headings once
// it's saved and opened again
static void TestBuiltInSurvivesSaving() {
    fs::path folder = FreshFolder("tracknote-templates-cornell");
    TemplateStore store(folder.string());
    NoteSummary note;
    Canvas cornell;
    store.Load(*Find(store.List(), "Cornell Notes"), note, cornell);
    Template saved = store.Save("My Cornell", note, cornell.GetTree());

    NoteSummary read;
    Canvas reopened;
    CHECK(store.Load(saved, read, reopened));
    CHECK(read.background == PageBackground::Lined);
    CHECK(StrokeCount(reopened) == 3);
    CHECK(reopened.page(0).textBoxes.size() == 4);
    CHECK(reopened.page(0).textBoxes[0].text == "# Title");
    fs::remove_all(folder);
}

// A saved template is listed under My Templates and loads with its
// strokes and background. Names follow the rules note titles do
static void TestSaveAndLoad() {
    fs::path folder = FreshFolder("tracknote-templates-save");
    TemplateStore store(folder.string());
    Template saved = SaveSample(store, "  Lab Report ");
    CHECK(saved.id == "Lab Report.trkn");
    CHECK(saved.name == "Lab Report");
    CHECK(saved.category == kMyTemplates && !saved.builtIn);
    CHECK(fs::exists(folder / "Lab Report.trkn"));

    std::vector<Template> list = store.List();
    CHECK(list.size() == 7);
    CHECK(list.back().name == "Lab Report");

    NoteSummary note;
    Canvas canvas;
    CHECK(store.Load(list.back(), note, canvas));
    CHECK(note.background == PageBackground::Grid);
    CHECK(StrokeCount(canvas) == 1);

    // Taken ignoring case, built-in, blank, or not a file name
    CHECK(SaveSample(store, "lab report").id.empty());
    CHECK(SaveSample(store, "Lined").id.empty());
    CHECK(SaveSample(store, "   ").id.empty());
    CHECK(SaveSample(store, "a/b").id.empty());
    CHECK(SaveSample(store, ".hidden").id.empty());
    CHECK(store.List().size() == 7);

    // No user folder, so nowhere to save
    TemplateStore nowhere("");
    CHECK(SaveSample(nowhere, "Anything").id.empty());
    fs::remove_all(folder);
}

// Only the user's own can be renamed or deleted, and a name can't be
// taken twice
static void TestRenameAndDelete() {
    fs::path folder = FreshFolder("tracknote-templates-rename");
    TemplateStore store(folder.string());
    Template t = SaveSample(store, "Physics");
    SaveSample(store, "Chemistry");

    CHECK(!store.Rename(t, "chemistry"));
    CHECK(!store.Rename(t, "Dotted"));
    CHECK(!store.Rename(t, ""));
    CHECK(store.Rename(t, "Physics Lab"));
    CHECK(t.name == "Physics Lab" && t.id == "Physics Lab.trkn");
    CHECK(Find(store.List(), "Physics") == nullptr);
    CHECK(Find(store.List(), "Physics Lab") != nullptr);

    Template blank = store.List()[0];
    CHECK(!store.Rename(blank, "Empty"));
    CHECK(!store.Delete(blank));

    CHECK(store.Delete(t));
    CHECK(Find(store.List(), "Physics Lab") == nullptr);
    CHECK(store.List().size() == 7);
    fs::remove_all(folder);
}

// The way the New Note window makes a note: the template's pages and
// background go into a new note. Editing the note leaves the template
// alone, and deleting the template leaves the note
static void TestNoteFromTemplate() {
    fs::path folder = FreshFolder("tracknote-templates-from");
    fs::path notes = FreshFolder("tracknote-templates-notes");
    fs::create_directories(notes);
    TemplateStore store(folder.string());
    Template t = SaveSample(store, "Graph Paper");

    DiskNoteSource source(notes);
    Library library;
    library.Load(source);
    std::string id = library.CreateNote("", 100);
    NoteSummary stored;
    Canvas canvas;
    CHECK(store.Load(t, stored, canvas));
    library.SetBackground(id, stored.background);
    CHECK(library.SaveContent(id, canvas.GetTree(), {}, 100));

    canvas.AddStroke(Tool::Pen, Color(255, 0, 0), 2, {{0, 0}, {50, 50}});
    CHECK(library.SaveContent(id, canvas.GetTree(), {}, 200));

    NoteSummary again;
    Canvas templateAgain;
    CHECK(store.Load(t, again, templateAgain));
    CHECK(StrokeCount(templateAgain) == 1);

    CHECK(store.Delete(t));
    Library reopened;
    reopened.Load(source);
    const NoteSummary* note = reopened.FindNote(id);
    CHECK(note && note->background == PageBackground::Grid);
    Canvas opened;
    std::vector<Comment> comments;
    CHECK(reopened.LoadContent(id, opened.GetTree(), comments));
    opened.Replay();
    CHECK(StrokeCount(opened) == 2);
    fs::remove_all(folder);
    fs::remove_all(notes);
}

// Each background survives saving and reopening, even when only the
// library's summary is read. A note without one is blank
static void TestBackgroundInNoteFile() {
    fs::path path = fs::temp_directory_path() / "TemplateTests.trkn";
    for (PageBackground background :
         {PageBackground::Blank, PageBackground::Lined, PageBackground::Grid,
          PageBackground::Dotted}) {
        NoteSummary note;
        note.background = background;
        CHECK(WriteNoteFile(path.string(), note, UndoTree()));
        NoteSummary read;
        read.background = PageBackground::Dotted;
        if (background == PageBackground::Dotted) {
            read.background = PageBackground::Blank;
        }
        CHECK(ReadNoteFile(path.string(), read));
        CHECK(read.background == background);
    }
    fs::remove(path);
}

// Changing it in the editor is saved right away, like tags
static void TestSetBackgroundSaves() {
    fs::path notes = FreshFolder("tracknote-templates-set");
    fs::create_directories(notes);
    DiskNoteSource source(notes);
    Library library;
    library.Load(source);
    std::string id = library.CreateNote("", 100);
    library.SetBackground(id, PageBackground::Dotted);

    Library reopened;
    reopened.Load(source);
    const NoteSummary* note = reopened.FindNote(id);
    CHECK(note && note->background == PageBackground::Dotted);
    fs::remove_all(notes);
}

int main() {
    TestBuiltIns();
    TestBuiltInSurvivesSaving();
    TestCornellLineCount();
    TestSaveAndLoad();
    TestRenameAndDelete();
    TestNoteFromTemplate();
    TestBackgroundInNoteFile();
    TestSetBackgroundSaves();
    return CheckResult("TemplateTests");
}
