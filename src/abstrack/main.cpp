#include <cstdio>
#include <vector>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include "abstrack/tracking/Tracking.hpp"
#include "abstrack/ui/Gui.hpp"
#include "abstrack/ui/ScreenOutline.hpp"
#include "ui/Theme.hpp"

static void GlfwErrorCallback(int error, const char* description) {
    std::fprintf(stderr, "GLFW error %d: %s\n", error, description);
}

static std::vector<Monitor> DetectMonitors() {
    std::vector<Monitor> result;
    int count = 0;
    GLFWmonitor** monitors = glfwGetMonitors(&count);
    for (int i = 0; i < count; ++i) {
        int x = 0, y = 0;
        glfwGetMonitorPos(monitors[i], &x, &y);
        const GLFWvidmode* mode = glfwGetVideoMode(monitors[i]);
        if (!mode)
            continue;

        Monitor monitor;
        monitor.name = glfwGetMonitorName(monitors[i]);
        monitor.area = {x + mode->width / 2.0f, y + mode->height / 2.0f,
                        static_cast<float>(mode->width),
                        static_cast<float>(mode->height)};
        result.push_back(monitor);
    }
    return result;
}

int main() {
    glfwSetErrorCallback(GlfwErrorCallback);
    if (!glfwInit())
        return 1;

    // using opengl 4.1 (highest version macOS supports)
    const char* glslVersion = "#version 410";
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE); // macOS

    GLFWwindow* window =
        glfwCreateWindow(945, 880, "Absolute Tracking", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    // Load OpenGL functions (needs a current context)
    if (!gladLoadGL(glfwGetProcAddress)) {
        std::fprintf(stderr, "Failed to load OpenGL\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    // Set up imgui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;

    ApplyStyle();

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glslVersion);

    // App state
    std::unique_ptr<TrackingBackend> backend = CreateTrackingBackend();
    AppState state;
    InitState(state, backend.get(), DetectMonitors());

    ScreenOutline screenOutline;
    screenOutline.Create(window);

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        // dont render when minimized
        if (glfwGetWindowAttrib(window, GLFW_ICONIFIED)) {
            screenOutline.Hide();
            glfwWaitEvents();
            continue;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        DrawUI(state);
        if (state.wantsToQuit)
            glfwSetWindowShouldClose(window, GLFW_TRUE);

        if (state.showScreenOutline) {
            // The GUI works relative to the desktop's top-left, the outline
            // needs real OS coordinates
            Area onDesktop = state.settings.screenArea;
            onDesktop.centerX += state.desktopLeft;
            onDesktop.centerY += state.desktopTop;
            screenOutline.Show(onDesktop);
        } else {
            screenOutline.Hide();
        }

        ImGui::Render();
        int fbWidth, fbHeight;
        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        glViewport(0, 0, fbWidth, fbHeight);
        // TrackNote's content background
        const ImVec4 background =
            ImGui::ColorConvertU32ToFloat4(Palette::ContentBg);
        glClearColor(background.x, background.y, background.z, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    screenOutline.Destroy();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
