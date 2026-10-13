#include <glad/gl.h>

#include <GLFW/glfw3.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include "ui/App.hpp"
#include "ui/ScreenCapture.hpp"

// Files dropped on the window are placed in the open note on the next frame
static void OnDrop(GLFWwindow* window, int count, const char** paths) {
    App* app = static_cast<App*>(glfwGetWindowUserPointer(window));
    if (app == nullptr || app->screen != Screen::Editor) {
        return;
    }
    app->editorUi.importer.QueueDrop(std::vector<std::string>(paths, paths + count));
}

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
    ImGui::StyleColorsLight();
    ImGui::GetStyle().FontSizeBase = 15.0f;
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glslVersion);

    // Optional argument: the folder to load notes from
    App app(argc > 1 ? argv[1] : "");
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
