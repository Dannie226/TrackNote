#pragma once

#include "tools/Shape.hpp"
#include "tools/Tool.hpp"

#include "../Camera.hpp"
#include "../undo/Tree.hpp"

#include <map>
#include <optional>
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
    void BeginStroke(Tool tool, Color color, float width, InputPoint point,
                     Camera& cam, Vector2 canvasSize);
    void AddPoint(InputPoint point, Camera& cam, Vector2 canvasSize);
    void EndStroke();
    bool IsDrawing() const { return drawing; }

    void AddShape(const ShapeParams& params);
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

    /*
     * Saved means the tree is at the change it was at when last saved,
     * so undoing back to it counts too
     */
    void MarkSaved() { saved = tree.GetCurrent(); }
    bool IsSaved() const { return tree.GetCurrent() == saved; }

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

    /*
     * Records what the eraser removed since it went down as one undo
     * step. Called when it lifts
     */
    void EndErase();

    const std::vector<Stroke>& GetStrokes() const { return strokes; }

private:
    // Adds the last placed shape to the undo tree
    void RecordShape();
    // Take an action off the canvas or put it back
    void UndoAction(const Action& a);
    void RedoAction(const Action& a);
    void Remove(uint64_t id);
    void Restore(uint64_t id);

    std::vector<Stroke> strokes;
    bool drawing = false;

    bool shaping = false;
    ShapeParams shapeBase;
    InputPoint shapeStart{};

    UndoTree tree;
    SharedRef<UndoTree::Node> saved;
    std::vector<Action> erasing; // removed by the eraser since it went down
    std::map<uint64_t, Stroke> erased; // by id, so undo can bring them back
};
