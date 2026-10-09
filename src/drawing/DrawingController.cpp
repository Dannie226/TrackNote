//
// Created by mt917 on 10/4/2026.
//

#include "DrawingController.h"

void DrawingController::startStroke(float x, float y) {

    Stroke stroke;

    stroke.size = brushSize;
    stroke.color = brushColor;
    stroke.erased = erase;

    stroke.points.push_back({x,y});

    strokes.push_back(stroke);

    draw = true;

}

void DrawingController::addPoint(float x, float y) {

    if (!draw || strokes.empty()) {
        return;
    }

    strokes.back().points.push_back({x,y});
}

void DrawingController::endStroke() {

    draw = false;

}

void DrawingController::setBrushSize(float size) {

    brushSize = size;

}

void DrawingController::setBrushColor(Color cur_color)
{

    brushColor = cur_color;

}

void DrawingController::setErase(bool erase) {

    this->erase = erase;

}

const std::vector<Stroke>& DrawingController::getStrokes() const {

    return strokes;

}
