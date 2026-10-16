#ifdef TRACK_WINDOWS
#define GLFW_EXPOSE_NATIVE_WIN32
#endif

#include <glad/gl.h>

#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include "input/GlfwMouseBackend.h"
#include "ui/App.hpp"
#include "ui/ScreenCapture.hpp"

#include "../packaging/AppPaths.hpp"

// Files dropped on the window are placed in the open note on the next frame
static void OnDrop(GLFWwindow* window, int count, const char** paths) {
    App* app = static_cast<App*>(glfwGetWindowUserPointer(window));
    if (app == nullptr || app->screen != Screen::Editor) {
        return;
    }
    app->editorUi.importer.QueueDrop(std::vector<std::string>(paths, paths + count));
}

#include <memory>

#ifdef TRACK_WINDOWS
#include "WindowsTrackpad/WindowsTouchpadBackend.h"
#include "abstrack/tracking/windows_touchpad/WindowsTouchpadReader.hpp"
#include <commctrl.h>
#include <windows.h>

static LRESULT CALLBACK TouchpadSubclass(HWND hwnd, UINT msg, WPARAM wParam,
                                         LPARAM lParam, UINT_PTR,
                                         DWORD_PTR ref) {

    if (msg == WM_INPUT) {
        static int count = 0;
        if (++count % 50 == 1) {
            fprintf(stderr, "WM_INPUT #%d\n", count);
        }
        ((WindowsTouchpadReader*)ref)->HandleRawInput((HRAWINPUT)lParam);
    }

    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

#endif

#ifdef TRACK_MACOS
#include "MacTrackpad/MacTouchpadBackend.h"
#endif

#ifdef TRACK_LINUX
#include "LinuxDrawing/LinuxDrawingBackend.hpp"
#endif

int main(int argc, char** argv) {
    if (!glfwInit()) {
        return -1;
    }

#ifdef __APPLE__
    // macOS only gives a modern context when asked for core 3.2 or newer
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    const char* glslVersion = "#version 150";
#else
    const char* glslVersion = "#version 130";
#endif

    GLFWwindow* window = glfwCreateWindow(1280, 800, "TrackNote", NULL, NULL);
    if (window == nullptr) {
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    if (!gladLoadGL(glfwGetProcAddress)) {
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    static std::string iniPath = (AppPaths::DataDir() / "imgui.ini").string();
    ImGui::GetIO().IniFilename = iniPath.c_str();
    ImGui::StyleColorsLight();
    ImGui::GetStyle().FontSizeBase = 15.0f;
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glslVersion);

    // Optional argument: the folder to load notes from. Otherwise a notes
    // folder in the app's data folder, made on first run
    std::filesystem::path notesDir =
        argc > 1 ? std::filesystem::path(argv[1])
                 : AppPaths::DataDir() / "notes";
    std::error_code ec;
    std::filesystem::create_directories(notesDir, ec);

    App app(notesDir.string());
    app.input.addBackend(std::make_unique<GlfwMouseBackend>(window));

#ifdef TRACK_WINDOWS
    WindowsTouchpadReader touchpadReader;
    HWND hwnd = glfwGetWin32Window(window);
    if (!touchpadReader.Register(hwnd)) {
        fprintf(stderr, "Touchpad register failed: %lu\n", GetLastError());
    }
    SetWindowSubclass(hwnd, TouchpadSubclass, 1, (DWORD_PTR)&touchpadReader);
    app.input.addBackend(
        std::make_unique<WindowsTouchpadBackend>(touchpadReader));
#endif

#ifdef TRACK_MACOS
    app.input.addBackend(
        std::make_unique<MacTouchpadBackend>());
#endif

#ifdef TRACK_LINUX
    app.input.addBackend(std::make_unique<LinuxDrawingBackend>());

#endif

    glfwSetWindowUserPointer(window, &app);
    glfwSetDropCallback(window, OnDrop);

    while (!glfwWindowShouldClose(window)) {

        glfwPollEvents();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        app.Frame();

        ImGui::Render();

        // The framebuffer is larger than the window on high DPI screens
        int width, height;
        glfwGetFramebufferSize(window, &width, &height);
        glViewport(0, 0, width, height);
        glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        // A PNG asked for in the last frame is read back here, after
        // rendering and before the buffers are swapped
        app.editorUi.exporter.FinishFrame(
            app.editorUi.canvasRect,
            [&](const ScreenRect& area, const std::string& path) {
                return SaveScreenPng(window, area, path);
            });

        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
