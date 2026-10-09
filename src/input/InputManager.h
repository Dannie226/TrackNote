//
// Created by mt917 on 10/4/2026.
//

#ifndef TRACKNOTE_INPUTMANAGER_H
#define TRACKNOTE_INPUTMANAGER_H

#pragma once
#include <GLFW/glfw3.h>

enum class InputType {

    Draw,
    Scroll,
    Pinch

};

struct input_interface {

    InputType type;
    float x;
    float y;
    float dx;
    float dy;

};

struct brush_details {

    enum BrushType {
        Pencil,
        Eraser,
        Bucket,
        Highlighter
    }; // more can be added later

    BrushType type;

    float size; // size of brush in px
    int *R; // text field for red value in RGB
    int *G; // text field for green value in RGB
    int *B; // text field for blue value in RGB

};

class InputManager {
public:

    void init(GLFWwindow* window);

    void update();

    float getX();
    float getY();

    float getDX();
    float getDY();

    bool isMouseDown();

private:
    GLFWwindow* window = nullptr;

    float x = 0.0;
    float y = 0.0;

    float dx = 0.0;
    float dy = 0.0;

    float oldX = 0.0;
    float oldY = 0.0;

    bool mouseDown = false; // will remove later, using for now for testing

};

#endif //TRACKNOTE_INPUTMANAGER_H