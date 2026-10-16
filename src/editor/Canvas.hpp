#pragma once

#include "tools/Shape.hpp"
#include "tools/Tool.hpp"

#include "../Camera.hpp"

#include <optional>
#include <vector>
#include <string>

struct Stroke {
    Tool tool;
    Color color;
    float width;
    std::vector<InputPoint> input;
    std::vector<InkPoint> ink;
    std::optional<ShapeParams> shape;
    // Pencil only, kept so it isn't worked out again every frame
    std::vector<InkPoint> grain;
};

struct Layer {
    std::string name;
    bool visible = true;
    std::vector<Stroke> strokes;
};

struct Page {

    std::vector<Layer> layers;
    int activeLayer = 0;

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

    /*
     * Removes every stroke that passes within radius of the point
     * and returns how many were removed
     */
    int EraseAt(InputPoint point, float radius);

    void copySelection();
    void cutSelection();
    void pasteClipboard();
    void deleteSelection();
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
    void deletePage(int i);
    void nextPage();
    void prevPage();
    int pageCount() const { return (int)pages.size(); }
    int curPageIndex() const { return curPage; }

    void addLayer();
    void deleteLayer(int i);
    void moveLayer(int i, int dir);
    void setActiveLayer(int i);
    int activeLayer() const { return pages[curPage].activeLayer; }
    std::vector<Layer>& layers() { return pages[curPage].layers; }
    const std::vector<Layer>& layers() const { return pages[curPage].layers; }


    const std::vector<Stroke>& GetStrokes() const { return pages[curPage].layers[pages[curPage].activeLayer].strokes; }

private:
    static Page makePage();
    static void TranslateStroke(Stroke& stroke, float dx, float dy);
    void FinishLasso();

    std::vector<Page> pages;
    int curPage = 0;

    int strokePage = 0;
    int strokeLayer = 0;

    std::vector<Stroke> strokes;
    bool drawing = false;

    bool shaping = false;
    ShapeParams shapeBase;
    InputPoint shapeStart{};

    std::vector<InputPoint> lasso;
    std::vector<int> selected;
    std::vector<Stroke> clipboard;
    int pasteCount = 1;
    bool lassoing = false;
    bool moving = false;
    InputPoint lastPtr{};
    InputPoint anchor{0,0};
    bool anchorSet = false;
};
