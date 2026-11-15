#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

// glad goes before anything that pulls in the system's GL header
#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif

#include "./ScreenOverlay.hpp"

#include "./App.hpp"
#include "./Icons.hpp"
#include "./Widgets.hpp"

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

// A light dim over the screen, so it's clear the overlay is on. It also
// keeps every pixel of the window clickable, since macOS sends clicks on
// fully clear pixels to the window underneath
static constexpr float kTint = 0.06f;

// The monitor holding the middle of the window, or the primary one
static GLFWmonitor* MonitorOf(GLFWwindow* window) {
    int x, y, width, height;
    glfwGetWindowPos(window, &x, &y);
    glfwGetWindowSize(window, &width, &height);
    x += width / 2;
    y += height / 2;
    int count = 0;
    GLFWmonitor** monitors = glfwGetMonitors(&count);
    for (int i = 0; i < count; i++) {
        int left, top;
        glfwGetMonitorPos(monitors[i], &left, &top);
        const GLFWvidmode* mode = glfwGetVideoMode(monitors[i]);
        if (mode && x >= left && x < left + mode->width && y >= top &&
            y < top + mode->height) {
            return monitors[i];
        }
    }
    return glfwGetPrimaryMonitor();
}

void ScreenOverlay::Create(GLFWwindow* main, const char* glslVersion) {
    mainWindow = main;
    ImFontAtlas* fonts = ImGui::GetIO().Fonts;
    ImGuiContext* previous = ImGui::GetCurrentContext();

    glfwDefaultWindowHints();
#ifdef __APPLE__
    // The same context as the main window's, so the two can share
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
    glfwWindowHint(GLFW_FLOATING, GLFW_TRUE);
    glfwWindowHint(GLFW_TRANSPARENT_FRAMEBUFFER, GLFW_TRUE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    window = glfwCreateWindow(1, 1, "TrackNote overlay", nullptr, main);
    glfwDefaultWindowHints();
    if (window == nullptr) {
        return;
    }
#ifdef _WIN32
    // Keep it out of the taskbar and Alt+Tab
    HWND hwnd = glfwGetWin32Window(window);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE,
                      GetWindowLongPtrW(hwnd, GWL_EXSTYLE) | WS_EX_TOOLWINDOW);
#endif

    glfwMakeContextCurrent(window);
    glfwSwapInterval(0); // the main window already waits for vsync
    context = ImGui::CreateContext(fonts);
    ImGui::SetCurrentContext(context);
    ImGui::GetIO().IniFilename = nullptr;
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glslVersion);

    ImGui::SetCurrentContext(previous);
    glfwMakeContextCurrent(mainWindow);
}

void ScreenOverlay::Destroy() {
    if (window == nullptr) {
        return;
    }
    ImGuiContext* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context);
    glfwMakeContextCurrent(window);
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext(context);
    glfwDestroyWindow(window);
    window = nullptr;
    ImGui::SetCurrentContext(previous);
    glfwMakeContextCurrent(mainWindow);
}

// Covers the whole monitor the app is on, menu bar and taskbar too
void ScreenOverlay::Show() {
    GLFWmonitor* monitor = MonitorOf(mainWindow);
    int left, top;
    glfwGetMonitorPos(monitor, &left, &top);
    const GLFWvidmode* mode = glfwGetVideoMode(monitor);
    glfwSetWindowPos(window, left, top);
    glfwSetWindowSize(window, mode->width, mode->height);
    glfwShowWindow(window);
    glfwFocusWindow(window);
}

// A small bar at the top of the screen, movable, with the overlay's
// controls
static void DrawToolbar(App& app) {
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(
        ImVec2(viewport->Pos.x + viewport->Size.x / 2, viewport->Pos.y + 40),
        ImGuiCond_FirstUseEver, ImVec2(0.5f, 0));
    ImGui::Begin("##overlay-toolbar", nullptr,
                 ImGuiWindowFlags_NoDecoration |
                     ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Drawing on screen");
    ImGui::SameLine();
    if (ImGui::Button(Icon::Close)) {
        app.overlayUi.show = false;
    }
    ui::Tooltip("Close the overlay");
    ImGui::End();
}

void ScreenOverlay::Frame(App& app) {
    if (window == nullptr) {
        return;
    }
    if (app.overlayUi.show != visible) {
        visible = app.overlayUi.show;
        if (visible) {
            Show();
        } else {
            glfwHideWindow(window);
        }
    }
    if (!visible) {
        return;
    }

    // The main window's style, so the overlay follows the theme
    ImGuiStyle style = ImGui::GetStyle();
    ImGuiContext* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context);
    ImGui::GetStyle() = style;
    glfwMakeContextCurrent(window);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    DrawToolbar(app);
    ImGui::Render();

    int width, height;
    glfwGetFramebufferSize(window, &width, &height);
    glViewport(0, 0, width, height);
    glClearColor(0, 0, 0, kTint);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glfwSwapBuffers(window);

    ImGui::SetCurrentContext(previous);
    glfwMakeContextCurrent(mainWindow);
}
