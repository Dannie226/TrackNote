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
#include "ui/ScreenOverlay.hpp"

#include "../packaging/AppPaths.hpp"

// Files dropped on the window are placed in the open note on the next frame
static void OnDrop(GLFWwindow* window, int count, const char** paths) {
    App* app = static_cast<App*>(glfwGetWindowUserPointer(window));
    if (app == nullptr || app->screen != Screen::Editor) {
        return;
    }
    app->editorUi.importer.QueueDrop(
        std::vector<std::string>(paths, paths + count));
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
#include "input/AndroidTouchBackend.h"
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
    std::filesystem::path notesDir = argc > 1 ? std::filesystem::path(argv[1])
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
    app.input.addBackend(std::make_unique<MacTouchpadBackend>());
#endif

#ifdef TRACK_LINUX
    app.input.addBackend(std::make_unique<LinuxDrawingBackend>());

    // The phone touchpad
    auto phone = std::make_unique<AndroidTouchBackend>();
    if (!phone->start()) {
        fprintf(stderr, "Phone input is off: port 5600 is not available\n");
        app.phoneLink.error = "Phone input is off: port 5600 is not "
                              "available. Another program may be using it.";
    } else {
        printf("Phone pairing code: %s\n", phone->token().c_str());
        fflush(stdout);
        // The backend moves into app.input below, which keeps it alive
        // for as long as app.phoneLink can be called
        AndroidTouchBackend* backend = phone.get();
        app.phoneLink.available = true;
        app.phoneLink.token = backend->token();
        app.phoneLink.port = backend->port();
        app.phoneLink.connected = [backend] { return backend->connected(); };
    }
    app.input.addBackend(std::move(phone));
#endif

    glfwSetWindowUserPointer(window, &app);
    glfwSetDropCallback(window, OnDrop);

    ScreenOverlay overlay;
    overlay.Create(window, glslVersion);

    while (!app.quitting) {

        glfwPollEvents();
        // Gives the touchpad back to the system if the editor wasn't open
        // last frame
        app.input.endFrame();
        // Closing the window asks about unsaved notes first. It stays open
        // until the app is ready to quit
        if (glfwWindowShouldClose(window)) {
            glfwSetWindowShouldClose(window, GLFW_FALSE);
            app.RequestQuit();
            if (app.quitting) {
                break;
            }
        }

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
        overlay.Frame(app);
    }

    overlay.Destroy();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
