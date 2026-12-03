#include "abstrack/ui/ScreenOutline.hpp"

#include <algorithm>
#include <cmath>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif

namespace {

constexpr int thickness = 3; // px
constexpr float color[4] = {0.26f, 0.59f, 0.98f, 1.0f};

} // namespace

void ScreenOutline::Create(GLFWwindow* main) {
    mainWindow = main;

    glfwDefaultWindowHints();
    // Same OpenGL settings as the main window so the contexts can be shared
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);

    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_DECORATED, GLFW_FALSE); // no title bar or border
    glfwWindowHint(GLFW_FLOATING, GLFW_TRUE);   // always on top
    glfwWindowHint(GLFW_MOUSE_PASSTHROUGH,
                   GLFW_TRUE); // clicks go through to whatever is underneath
    glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_FALSE); // don't steal focus
    glfwWindowHint(GLFW_FOCUSED, GLFW_FALSE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);

    for (GLFWwindow*& edge : edges) {
        edge = glfwCreateWindow(1, 1, "", nullptr, mainWindow);
#ifdef _WIN32
        // Keep the edges out of the taskbar and Alt+Tab
        if (edge) {
            HWND hwnd = glfwGetWin32Window(edge);
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE,
                              GetWindowLongPtrW(hwnd, GWL_EXSTYLE) |
                                  WS_EX_TOOLWINDOW);
        }
#endif
    }

    glfwDefaultWindowHints();
    glfwMakeContextCurrent(mainWindow);
}

void ScreenOutline::Destroy() {
    for (GLFWwindow*& edge : edges) {
        if (edge)
            glfwDestroyWindow(edge);
        edge = nullptr;
    }
    visible = false;
}

void ScreenOutline::Show(const Area& area) {
    if (visible && area == currentArea)
        return;
    currentArea = area;

    const int left =
        static_cast<int>(std::lround(area.centerX - area.width / 2));
    const int top =
        static_cast<int>(std::lround(area.centerY - area.height / 2));
    const int width = std::max(1, static_cast<int>(std::lround(area.width)));
    const int height = std::max(1, static_cast<int>(std::lround(area.height)));
    const int edge = std::max(1, std::min({thickness, width / 2, height / 2}));
    const int sideHeight = std::max(1, height - 2 * edge);

    // Drawn just inside the area, so it stays visible when the area is a whole
    // monitor
    struct EdgeRect {
        int x, y, w, h;
    };
    const EdgeRect rects[4] = {
        {left, top, width, edge},                            // top
        {left, top + height - edge, width, edge},            // bottom
        {left, top + edge, edge, sideHeight},                // left
        {left + width - edge, top + edge, edge, sideHeight}, // right
    };

    for (int i = 0; i < 4; ++i) {
        if (!edges[i])
            continue;
        glfwSetWindowSize(edges[i], rects[i].w, rects[i].h);
        glfwSetWindowPos(edges[i], rects[i].x, rects[i].y);
        if (!visible)
            glfwShowWindow(edges[i]);
    }
    visible = true;

    Redraw();
}

void ScreenOutline::Hide() {
    if (!visible)
        return;
    for (GLFWwindow* edge : edges)
        if (edge)
            glfwHideWindow(edge);
    visible = false;
}

void ScreenOutline::Redraw() {
    for (GLFWwindow* edge : edges) {
        if (!edge)
            continue;
        glfwMakeContextCurrent(edge);
        glfwSwapInterval(
            0); // never wait for vsync here, it would slow down the main window
        int width, height;
        glfwGetFramebufferSize(edge, &width, &height);
        glViewport(0, 0, width, height);
        glClearColor(color[0], color[1], color[2], color[3]);
        glClear(GL_COLOR_BUFFER_BIT);
        glfwSwapBuffers(edge);
    }
    glfwMakeContextCurrent(mainWindow);
}
