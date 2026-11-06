#include "editor/Canvas.hpp"
#include "file/NoteFile.hpp"

#include "Check.hpp"

#include <filesystem>

// Adds a box the way the editor does: give it an id, then record it
static TextBox& AddBox(Canvas& canvas, int page, const std::string& text) {
    std::vector<TextBox>& boxes = canvas.TextBoxes(page);
    boxes.push_back({10.0f, 20.0f, 280.0f, 18.0f, ""});
    boxes.back().id = canvas.NewTextBoxId();
    TextBox before = boxes.back();
    boxes.back().text = text;
    canvas.RecordTextBox(page, before, boxes.back());
    return boxes.back();
}

static void TestUndoRedo() {
    Canvas canvas;
    TextBox& box = AddBox(canvas, 0, "# Title");
    CHECK(canvas.CanUndo());

    TextBox before = box;
    box.text = "# New title";
    canvas.RecordTextBox(0, before, box);

    std::vector<TextBox>& boxes = canvas.TextBoxes(0);
    canvas.Undo();
    CHECK(boxes.size() == 1 && boxes[0].text == "# Title");

    canvas.Undo();
    CHECK(boxes.empty());

    canvas.Redo();
    canvas.Redo();
    CHECK(boxes.size() == 1 && boxes[0].text == "# New title");
}

static void TestMoveResizeDelete() {
    Canvas canvas;
    TextBox& box = AddBox(canvas, 0, "text");

    TextBox before = box;
    box.x += 50.0f;
    box.width = 100.0f;
    box.fixedWidth = true;
    canvas.RecordTextBox(0, before, box);

    std::vector<TextBox>& boxes = canvas.TextBoxes(0);
    TextBox removed = boxes[0];
    removed.text.clear();
    canvas.RecordTextBox(0, boxes[0], removed);
    boxes.clear();

    canvas.Undo();
    CHECK(boxes.size() == 1 && boxes[0].x == 60.0f &&
          boxes[0].width == 100.0f && boxes[0].fixedWidth);

    canvas.Undo();
    CHECK(boxes.size() == 1 && boxes[0].x == 10.0f && !boxes[0].fixedWidth);
}

static void TestNoChangeRecordsNothing() {
    Canvas canvas;
    TextBox& box = AddBox(canvas, 0, "text");
    canvas.Undo();
    CHECK(!canvas.CanUndo());
    canvas.Redo();

    // A click on a box without moving it
    canvas.RecordTextBox(0, box, box);
    canvas.Undo();
    CHECK(canvas.TextBoxes(0).empty());

    // A new box left empty
    Canvas empty;
    TextBox blank{0.0f, 0.0f, 280.0f, 18.0f, ""};
    blank.id = empty.NewTextBoxId();
    empty.RecordTextBox(0, blank, blank);
    CHECK(!empty.CanUndo());
}

// Boxes come back in order when an earlier one is undone and redone
static void TestOrderKept() {
    Canvas canvas;
    AddBox(canvas, 0, "first");
    AddBox(canvas, 0, "second");

    std::vector<TextBox>& boxes = canvas.TextBoxes(0);
    TextBox removed = boxes[0];
    removed.text.clear();
    canvas.RecordTextBox(0, boxes[0], removed);
    boxes.erase(boxes.begin());

    canvas.Undo();
    CHECK(boxes.size() == 2 && boxes[0].text == "first" &&
          boxes[1].text == "second");
}

static void TestSaveAndLoad() {
    std::filesystem::path path =
        std::filesystem::temp_directory_path() / "TextBoxSaveTests.trkn";

    Canvas canvas;
    std::string markdown = "# Notes\n\n- **bold** and *italic*\n- `code`\n";
    AddBox(canvas, 0, markdown);
    canvas.appendPage();
    TextBox& second = AddBox(canvas, 1, "Page two");
    TextBox before = second;
    second.width = 120.0f;
    second.fixedWidth = true;
    canvas.RecordTextBox(1, before, second);

    NoteSummary note;
    note.id = "note";
    CHECK(WriteNoteFile(path.string(), note, canvas.GetTree()));

    Canvas loaded;
    NoteSummary read;
    CHECK(ReadNoteFile(path.string(), read, &loaded.GetTree()));
    loaded.Replay();

    CHECK(loaded.pageCount() == 2);
    if (loaded.pageCount() == 2) {
        const std::vector<TextBox>& first = loaded.TextBoxes(0);
        const std::vector<TextBox>& last = loaded.TextBoxes(1);
        CHECK(first.size() == 1 && first[0].text == markdown &&
              first[0].x == 10.0f && first[0].size == 18.0f);
        CHECK(last.size() == 1 && last[0].width == 120.0f &&
              last[0].fixedWidth);

        // The history comes back too, so undo works after reopening
        loaded.Undo();
        CHECK(last.size() == 1 && !last[0].fixedWidth);
    }

    std::filesystem::remove(path);
}

int main() {
    TestUndoRedo();
    TestMoveResizeDelete();
    TestNoChangeRecordsNothing();
    TestOrderKept();
    TestSaveAndLoad();
    return CheckResult("TextBoxSaveTests");
}
