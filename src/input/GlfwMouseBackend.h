//
// Created by mt917 on 10/13/2026.
//

#ifndef TRACKNOTE_GLFWMOUSEBACKEND_H
#define TRACKNOTE_GLFWMOUSEBACKEND_H

#pragma once
#include "InputManager.h"
#include <GLFW/glfw3.h>

class GlfwMouseBackend : public InputBackend {
public:
    explicit GlfwMouseBackend(GLFWwindow* w) : window_(w) {}

    void poll(const InputContext& ctx,
              std::vector<BrushDetails>& out) override {
        if (!ctx.mouseDraws &&
            glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_LEFT) != GLFW_PRESS)
            return;
        double x, y;
        glfwGetCursorPos(window_, &x, &y);
        out.push_back({BrushSource::Mouse, 0, (float)x, (float)y});
    }

private:
    GLFWwindow* window_;
};

#endif // TRACKNOTE_GLFWMOUSEBACKEND_H