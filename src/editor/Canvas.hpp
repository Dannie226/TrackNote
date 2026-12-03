#pragma once

#include "editor/CommentBoard.hpp"
#include "tools/Shape.hpp"
#include "tools/Tool.hpp"

#include "../Camera.hpp"
#include "../undo/Tree.hpp"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

struct Stroke {
    Tool tool;
    Color color;
    float width;
    std::vector<InputPoint> input;
    std::vector<InkPoint> ink;
    std::optional<ShapeParams> shape;
    // Pencil only, kept so it isn't worked out again every frame
    std::vector<InkPoint> grain;
    // The undo tree item that created it. Undo finds strokes by this, so
    // the eraser removing others doesn't throw it off
    uint64_t id = 0;
};

struct Layer {
    std::string name;
    bool visible = true;
    std::vector<Stroke> strokes;
    uint64_t collaborationId = 0;
};

// Typed text on a page, in world coordinates. Text wraps at width
struct TextBox {
    float x;
    float y;
    float width;
    float size; // font size
    std::string text;
    bool fixedWidth = false; // resized, until then it fits its text
    uint64_t id = 0;         // the undo tree item, like a stroke's
};

struct Page {

    std::vector<Layer> layers;
    int activeLayer = 0;
    std::vector<TextBox> textBoxes;
    uint64_t collaborationId = 0;
};

struct Rect {
    float x0;
    float y0;
    float x1;
    float y1;
};

/*
 * The stroke a shape is stored as. Also used to preview a shape
 * before it is placed
 */
Stroke MakeShapeStroke(const ShapeParams& params);

/*
 * The strokes of an open note, in canvas coordinates.
 * Input can come from the mouse or the trackpad mapping
 */
class Canvas {
public:
    struct StructureChange {
        enum class Kind {
            AddPage,
            DeletePage,
            AddLayer,
            DeleteLayer,
            MoveLayer,
            SetLayerVisibility
        } kind;
        int page = 0;
        int index = 0;
        int destination = 0;
        bool visible = true;
        uint64_t pageId = 0, layerId = 0, destinationId = 0;
    };
    using StructureObserver = std::function<void(const StructureChange&)>;
    // Called after a structural edit, not for navigation or replay.
    // Observers must not mutate this canvas reentrantly.
    void SetStructureObserver(StructureObserver observer) {
        structureObserver = std::move(observer);
    }
    // Applies a validated remote structural change without reporting it as
    // local input. Returns false if the target does not exist.
    bool ApplyRemoteStructure(const StructureChange& change);
    void ApplyRemoteHistory(UndoTree::ChangeKind kind, Action action);
    void CopyDocumentFrom(const Canvas& source, bool preserveView = false);
    bool HasUnfinishedEdit() const {
        return drawing || shaping || moving || !erasing.empty();
    }
    void UseCollaborationIds(bool enabled) {
        tree.UseCollaborationIds(enabled);
        commentBoard.UseCollaborationIds(enabled);
    }
    void BeginStroke(Tool tool, Color color, float width, InputPoint point,
                     Camera& cam, Vector2 canvasSize);
    void AddPoint(InputPoint point, Camera& cam, Vector2 canvasSize);
    void EndStroke();
    bool IsDrawing() const { return drawing; }

    /*
     * Adds a finished stroke to the active layer, with its points in
     * canvas coordinates. For strokes that don't come from the mouse,
     * like a plugin's. Returns false and adds nothing when the layer is
     * hidden, there are no points, or a stroke or shape is being drawn
     */
    bool AddStroke(Tool tool, Color color, float width,
                   const std::vector<InputPoint>& points);

    // False when the active layer is hidden, so nothing was added
    bool AddShape(const ShapeParams& params);
    void BeginShape(const ShapeParams& base, InputPoint start);
    void DragShape(InputPoint point);
    void EndShape();
    bool IsShaping() const { return shaping; }

    void Undo();
    void Redo();
    bool CanUndo() const { return tree.CanUndo(); }
    bool CanRedo() const { return tree.CanRedo(); }

    /*
     * Jumps to any change in the undo tree, undoing back to where the
     * branches meet and redoing down to the node
     */
    void GoTo(const SharedRef<UndoTree::Node>& node);
    const UndoTree& GetTree() const { return tree; }
    // For reading a note into, then call Replay
    UndoTree& GetTree() { return tree; }

    /*
     * Rebuilds the strokes from the tree's current path
     */
    void Replay();
    void CaptureLayout();
    void InitializeCollaborationLayout();
    int FindPage(uint64_t id) const;
    int FindLayer(int page, uint64_t id) const;

    /*
     * Saved means the tree is at the change it was at when last saved,
     * so undoing back to it counts too, and no comment has changed
     * since
     */
    void MarkSaved() {
        saved = tree.GetCurrent();
        commentBoard.MarkSaved();
        savedStructure = structureRevision;
    }
    bool IsSaved() const {
        return tree.GetCurrent() == saved && commentBoard.IsSaved() &&
               structureRevision == savedStructure;
    }

    /*
     * The note's comments. They live beside the strokes rather than in
     * the undo tree, so undo and redo never touch them
     */
    CommentBoard& Comments() { return commentBoard; }
    const CommentBoard& Comments() const { return commentBoard; }

    /*
     * Removes every stroke and shape. For scratch canvases like the
     * cue's, since a Canvas can't be copied over with its undo tree.
     * The tree is left as is, so don't undo on a cleared canvas
     */
    void Clear();

    /*
     * Removes every stroke that passes within radius of the point
     * and returns how many were removed
     */
    int EraseAt(InputPoint point, float radius);

    void copySelection();
    void cutSelection();
    void pasteClipboard();
    void deleteSelection();
    struct RemovedStrokes {
        int page = 0;
        int layer = 0;
        std::vector<Stroke> strokes;
    };
    RemovedStrokes
    TakeSelection(); // removes the lassoed strokes and returns them
    void PutBack(const RemovedStrokes&
                     removed); // puts them back on the page and layer they left

    using TimeSource = std::function<int64_t()>;
    void SetTimeSource(TimeSource source) { timeSource = std::move(source); }

    const std::map<uint64_t, int64_t>& Times() const { return times; }
    void SetTimes(std::map<uint64_t, int64_t> t) { times = std::move(t); }
    void ClearTimes() { times.clear(); }

    struct Written {

        int page = 0;
        Rect box{0, 0, 0, 0};
        uint64_t id = 0;
        int64_t startMs = 0;
    };

    bool WrittenAt(int64_t ms, Written& out) const;

    bool WrittenUnder(InputPoint point, float radius, Written& out) const;

    void clearSelection();
    bool hasSelection() const { return !selected.empty(); }
    bool hasClipboard() const { return !clipboard.empty(); }
    bool selectionBounds(Rect& out) const;
    void beginSelect(InputPoint point);
    void dragSelect(InputPoint point);
    void endSelect();
    const std::vector<int> selection() const { return selected; }
    const std::vector<InputPoint>& lassoPath() const { return lasso; }
    bool hasPasteAnchor() const { return anchorSet; }
    const InputPoint& pasteAnchor() const { return anchor; }
    Canvas();
    void ResetInteraction();

    void newPage();
    // Adds a page at the end and returns its index, staying on the current page
    int appendPage();
    void deletePage(int i);
    void nextPage();
    void prevPage();
    // Does nothing if i isn't a page
    void goToPage(int i);
    int pageCount() const { return (int)pages.size(); }
    // Any page, for previews. i must be below pageCount()
    const Page& page(int i) const { return pages[i]; }
    int curPageIndex() const { return curPage; }

    void addLayer();
    void deleteLayer(int i);
    void moveLayer(int i, int dir);
    void setLayerVisible(int i, bool visible);
    void setActiveLayer(int i);
    int activeLayer() const { return pages[curPage].activeLayer; }
    const std::vector<Layer>& layers() const { return pages[curPage].layers; }

    std::vector<TextBox>& TextBoxes(int page) { return pages[page].textBoxes; }
    uint64_t NewTextBoxId() { return tree.GetItemID(); }

    /*
     * Records a change already made to a text box as one undo step,
     * which also puts it in the note file. A box with no text counts as
     * no box, so adding and removing one are recorded the same way.
     * Nothing is recorded if nothing changed
     */
    void RecordTextBox(int page, const TextBox& before, const TextBox& after);

    const std::vector<Stroke>& GetStrokes() const {
        return pages[curPage].layers[pages[curPage].activeLayer].strokes;
    }
    /*
     * Records what the eraser removed since it went down as one undo
     * step. Called when it lifts
     */
    void EndErase();

    /*
     * Strokes and shapes added between these are one undo step, like
     * everything one plugin command draws
     */
    void BeginGroup();
    void EndGroup();

private:
    StructureObserver structureObserver;
    void ShiftPageLocations(int page);
    void ShiftLayerLocations(int page, int index, int destination = -1);
    void NotifyStructure(StructureChange change);
    uint64_t structureRevision = 0, savedStructure = 0;
    // Adds to the undo tree, or to the open group
    void Record(Action action);
    // Adds the last placed shape to the undo tree
    void RecordShape();
    // Take an action off the canvas or put it back
    Stroke* FindStroke(uint64_t id);
    Action InvertAction(const Action& action) const;
    void UndoAction(const Action& a);
    void RedoAction(const Action& a);
    void Remove(uint64_t id);
    void Restore(uint64_t id);
    void SetTextBox(uint64_t id, int page, const TextBoxState& state);
    void Mark(uint64_t id, int64_t ms);

    static Page makePage();
    static void TranslateStroke(Stroke& stroke, float dx, float dy);
    void FinishLasso();

    std::vector<Page> pages;
    int curPage = 0;

    int strokePage = 0;
    int strokeLayer = 0;

    std::vector<Stroke> strokes;
    struct Loc {
        int page;
        int layer;
    };
    std::map<uint64_t, Loc> where;
    Layer& LayerFor(uint64_t id);
    bool drawing = false;

    bool shaping = false;
    ShapeParams shapeBase;
    InputPoint shapeStart{};

    UndoTree tree;
    SharedRef<UndoTree::Node> saved;
    CommentBoard commentBoard;
    std::vector<Action> erasing; // removed by the eraser since it went down
    bool grouping = false;
    std::vector<Action> grouped;       // added since BeginGroup
    std::map<uint64_t, Stroke> erased; // by id, so undo can bring them back

    TimeSource timeSource;
    std::map<uint64_t, int64_t> times;
    int64_t strokeStartMs = -1;

    std::vector<InputPoint> lasso;
    std::vector<int> selected;
    std::vector<Stroke> clipboard;
    int pasteCount = 1;
    bool lassoing = false;
    bool moving = false;
    Vector2 selectionDelta;
    InputPoint lastPtr{};
    InputPoint anchor{0, 0};
    bool anchorSet = false;
};
