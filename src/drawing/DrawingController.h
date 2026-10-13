//
// Created by mt917 on 10/4/2026.
//

#ifndef TRACKNOTE_DRAWINGCONTROLLER_H
#define TRACKNOTE_DRAWINGCONTROLLER_H

#pragma once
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
    bool erased;
    Color color;

};

class DrawingController {

public:
    void startStroke(float x, float y);
    void addPoint(float x, float y);
    void endStroke();

    void setBrushSize(float size);
    void setBrushColor(Color cur_color);
    void setErase(bool erase);

    const std::vector<Stroke>& getStrokes() const;

private:

    std::vector<Stroke> strokes;

    bool draw = false;
    bool erase = false;

    Color brushColor {0.0, 0.0, 0.0};

    float brushSize = 5.0;

};

#endif //TRACKNOTE_DRAWINGCONTROLLER_H
