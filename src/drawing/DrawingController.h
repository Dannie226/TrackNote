//
// Created by mt917 on 10/4/2026.
//

#ifndef TRACKNOTE_DRAWINGCONTROLLER_H
#define TRACKNOTE_DRAWINGCONTROLLER_H

#pragma once
#include <string>
#include <vector>

struct Point {

    float x;
    float y;

};

struct Color
{

    float r; // red
    float g; // green
    float b; // blue

};

struct Stroke {

    std::vector<Point> points;
    float size;
    Color color;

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

enum class Tool {
    Pencil,
    Eraser,
    Lasso
};

struct Rect {
    float x0;
    float y0;
    float x1;
    float y1;
};

class DrawingController {

public:
    DrawingController();

    void startStroke(float x, float y);
    void addPoint(float x, float y);
    void endStroke();

    void setBrushSize(float size);
    void setBrushColor(Color cur_color);

    void setTool(Tool t);
    Tool currentTool() const { return tool; }

    void copySelection();
    void cutSelection();
    void pasteClipboard();
    void deleteSelection();
    void clearSelection();
    bool hasSelection() const { return !selected.empty(); }
    bool hasClipboard() const { return !clipboard.empty(); }
    bool selectionBounds(Rect& out) const;
    const std::vector<int> selection() const { return selected; }
    const std::vector<Point>& lassoPath() const { return lasso; }
    bool hasPasteAnchor() const { return anchorSet; }
    const Point& pasteAnchor() const { return anchor; }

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

private:

    void eraseAt(float x, float y);
    static Page makePage();

    std::vector<Page> pages;
    int curPage = 0;

    int strokePage = 0;
    int strokeLayer = 0;

    bool draw = false;

    Tool tool = Tool::Pencil;

    void finishLasso();
    void moveSelection(float dx, float dy);

    std::vector<Point> lasso;
    std::vector<int> selected;
    std::vector<Stroke> clipboard;
    int pasteCount = 1;
    bool lassoing = false;
    bool moving = false;
    float lastPtrX = 0;
    float lastPtrY = 0;
    Point anchor{0,0};
    bool anchorSet = false;

    Color brushColor {0.0, 0.0, 0.0};
    float brushSize = 5.0;

};

#endif //TRACKNOTE_DRAWINGCONTROLLER_H
