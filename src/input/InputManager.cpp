//
// Created by mt917 on 10/3/2026.
//
#include "InputManager.h"

void InputManager::init(GLFWwindow* window) {

    this->window = window;

}

void InputManager::update() {

    if (window == nullptr) {

        return;

    }

    double mouse_x, mouse_y;

    glfwGetCursorPos(window, &mouse_x, &mouse_y);

    x = static_cast<float>(mouse_x);
    y = static_cast<float>(mouse_y);

    dx = x - oldX;
    dy = y - oldY;

    mouseDown = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;

    oldX = x;
    oldY = y;

}

float InputManager::getX() {

    return x;

}

float InputManager::getY() {

    return y;

}

float InputManager::getDX() {

    return dx;

}

float InputManager::getDY() {

    return dy;

}

bool InputManager::isMouseDown() {
    
    return mouseDown;

}


