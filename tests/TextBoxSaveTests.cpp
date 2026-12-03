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

static void TestStructureObserver() {
    Canvas canvas;
    std::vector<Canvas::StructureChange> changes;
    canvas.SetStructureObserver([&](const Canvas::StructureChange& change) { changes.push_back(change); });
    canvas.newPage();
    canvas.addLayer();
    canvas.setLayerVisible(1, false);
    canvas.setLayerVisible(1, false); // no change
    canvas.moveLayer(1, -1);
    canvas.deleteLayer(0);
    canvas.deletePage(1);
    canvas.deletePage(0); // last page cannot be removed
    using Kind = Canvas::StructureChange::Kind;
    CHECK(changes.size() == 6);
    if (changes.size() == 6) {
        CHECK(changes[0].kind == Kind::AddPage && changes[0].page == 1);
        CHECK(changes[1].kind == Kind::AddLayer && changes[1].page == 1 && changes[1].index == 1);
        CHECK(changes[2].kind == Kind::SetLayerVisibility && !changes[2].visible);
        CHECK(changes[3].kind == Kind::MoveLayer && changes[3].index == 1 && changes[3].destination == 0);
        CHECK(changes[4].kind == Kind::DeleteLayer && changes[4].index == 0);
        CHECK(changes[5].kind == Kind::DeletePage && changes[5].page == 1);
    }
    canvas.appendPage();
    CHECK(changes.size() == 7 && changes.back().kind == Kind::AddPage);
    canvas.goToPage(1);
    canvas.prevPage();
    CHECK(changes.size() == 7); // navigation is local
}

static void TestApplyRemoteStructure() {
    Canvas source, target;
    int echoed = 0;
    target.SetStructureObserver([&](const Canvas::StructureChange&) { ++echoed; });
    source.SetStructureObserver([&](const Canvas::StructureChange& c) { CHECK(target.ApplyRemoteStructure(c)); });
    source.newPage();
    source.addLayer();
    source.setLayerVisible(1, false);
    CHECK(target.pageCount() == 2);
    CHECK(target.page(1).layers.size() == 2 && !target.page(1).layers[1].visible);
    source.moveLayer(1, -1);
    CHECK(!target.page(1).layers[0].visible);
    source.deleteLayer(0);
    source.deletePage(1);
    CHECK(target.pageCount() == 1);
    CHECK(echoed == 0);
    CHECK(!target.ApplyRemoteStructure({Canvas::StructureChange::Kind::DeletePage, 0}));
}

static void TestHistoryObserver() {
    Canvas canvas;
    std::vector<std::pair<UndoTree::ChangeKind, uint64_t>> changes;
    canvas.GetTree().SetChangeObserver([&](UndoTree::ChangeKind kind, const Action& action) {
        changes.emplace_back(kind, action.itemId);
    });
    auto root = canvas.GetTree().GetCurrent();
    CHECK(canvas.AddStroke(Tool::Pen, Color(0x123456), 2.0f, {{1, 2}, {3, 4}}));
    auto stroke = canvas.GetTree().GetCurrent();
    uint64_t id = stroke->action->itemId;
    canvas.Undo();
    canvas.Redo();
    canvas.GoTo(root);
    canvas.GoTo(stroke);
    CHECK(changes.size() == 5);
    if (changes.size() == 5) {
        CHECK(changes[0].first == UndoTree::ChangeKind::Add);
        CHECK(changes[1].first == UndoTree::ChangeKind::Undo);
        CHECK(changes[2].first == UndoTree::ChangeKind::Redo);
        CHECK(changes[3].first == UndoTree::ChangeKind::Undo);
        CHECK(changes[4].first == UndoTree::ChangeKind::Redo);
        for (const auto& change : changes) CHECK(change.second == id);
    }
    canvas.GetTree().SetChangeObserver({});
    canvas.Undo();
    CHECK(changes.size() == 5);
}

static void TestStrokeLocationsSurviveReload() {
    Canvas original;
    original.appendPage();
    original.goToPage(1);
    original.addLayer();
    CHECK(original.AddStroke(Tool::Pen, Color(0x123456), 2.0f,
                             {{1, 2}, {3, 4}}));
    ShapeParams shape;
    CHECK(original.AddShape(shape));
    NoteSummary note;
    std::string bytes;
    CHECK(WriteNoteBytes(note, original.GetTree(), {}, bytes));
    Canvas loaded;
    CHECK(ReadNoteBytes(bytes, note, &loaded.GetTree()));
    loaded.Replay();
    CHECK(loaded.pageCount() == 2);
    if (loaded.pageCount() == 2) {
        CHECK(loaded.page(1).layers.size() == 2);
        if (loaded.page(1).layers.size() == 2) {
            CHECK(loaded.page(1).layers[0].strokes.empty());
            CHECK(loaded.page(1).layers[1].strokes.size() == 2);
        }
    }
}

static void TestCanvasLayoutRoundTrip() {
    Canvas source, restored;
    source.newPage();
    source.addLayer();
    CHECK(source.AddStroke(Tool::Pen, Color(0x123456), 2, {{1, 2}, {3, 4}}));
    source.moveLayer(1, -1);
    source.setLayerVisible(0, false);
    source.deletePage(0);
    source.appendPage();
    source.InitializeCollaborationLayout();
    source.CaptureLayout();
    std::string bytes;
    NoteSummary note;
    CHECK(WriteNoteBytes(note, source.GetTree(), {}, bytes));
    CHECK(ReadNoteBytes(bytes, note, &restored.GetTree()));
    restored.Replay();
    CHECK(restored.pageCount() == 2);
    CHECK(restored.page(0).layers.size() == 2);
    CHECK(!restored.page(0).layers[0].visible);
    CHECK(restored.page(0).layers[0].strokes.size() == 1);
    CHECK(restored.page(1).layers[0].strokes.empty());
    restored.Undo();
    CHECK(restored.page(0).layers[0].strokes.empty());
}

int main() {
    TestCanvasLayoutRoundTrip();
    TestApplyRemoteStructure();
    TestStructureObserver();
    TestHistoryObserver();
    TestStrokeLocationsSurviveReload();
    TestUndoRedo();
    TestMoveResizeDelete();
    TestNoChangeRecordsNothing();
    TestOrderKept();
    TestSaveAndLoad();
    return CheckResult("TextBoxSaveTests");
}
