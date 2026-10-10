//
// Created by mt917 on 10/4/2026.
//
#define GLFW_EXPOSE_NATIVE_WIN32
#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include "Drawing/DrawingController.h"
#include "Input/InputManager.h"

#include <vector>

#include <windows.h>
#include <commctrl.h>

#include "WindowsTrackpad/WindowsTouchpadReader.h"

static LRESULT CALLBACK TouchpadSubclass(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR ref)
{

    if (msg == WM_INPUT)
    {

        ((WindowsTouchpadReader*)ref)->handleRaw((HRAWINPUT)lParam);

    }

    return DefSubclassProc(hwnd, msg, wParam, lParam);

}

int main() {

    if (!glfwInit()) {

        return -1;

    }

    GLFWwindow* window = glfwCreateWindow(1280, 720, "TrackNote", NULL, NULL);

    if (window == nullptr) {

        glfwTerminate();
        return -1;

    }

    glfwMakeContextCurrent(window);

    if (!gladLoadGL(glfwGetProcAddress))
    {

        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;

    }

    glfwSwapInterval(1);

    InputManager inputManager;
    inputManager.init(window);
    DrawingController drawingController;

    float brushSize = 5.0;
    float color_vals[3] = {0,0,0};

    bool draw = false;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");

    WindowsTouchpadReader touchpadReader;
    HWND hwnd = glfwGetWin32Window(window);
    touchpadReader.init(hwnd);

    SetWindowSubclass(hwnd, TouchpadSubclass, 1, (DWORD_PTR)&touchpadReader);

    int activeID = -1;
    bool waitForRelease = false;

    while (!glfwWindowShouldClose(window))
    {
        glfwPollEvents();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        inputManager.update();

        int width;
        int height;

        glfwGetWindowSize(window, &width, &height);

        auto mapToCanvas = [&](float nx, float ny)
        {

            return ImVec2(nx * width, ny * height);

        };

        const auto& contacts = touchpadReader.getContacts();

        if ((activeID != -1) &&
            (contacts.find(activeID) == contacts.end()))
        {

            activeID = -1;
            waitForRelease = true;

        }

        if ((activeID == -1) && !waitForRelease && !contacts.empty())
        {

            activeID = contacts.begin()->first;

        }

        if (contacts.empty())
        {

            waitForRelease = false;

        }

        bool touchDown = activeID != -1;
        bool mouseDown = inputManager.isMouseDown();

        bool inputDown = touchDown || mouseDown;

        float inX = 0;
        float inY = 0;

        if (touchDown)
        {

            const Contact& contact = contacts.at(activeID);
            ImVec2 pos = mapToCanvas(contact.x, contact.y);
            inX = pos.x;
            inY = pos.y;

        } else
        {

            inX = inputManager.getX();
            inY = inputManager.getY();

        }

        if (inputDown)
        {

            if (!draw)
            {

                if (touchDown || !ImGui::GetIO().WantCaptureMouse)
                {

                    drawingController.startStroke(inX, inY);
                    draw = true;

                }

            } else
            {

                drawingController.addPoint(inX, inY);

            }

        } else if (draw)
        {

            drawingController.endStroke();
            draw = false;

        }

        ImDrawList* drawList = ImGui::GetBackgroundDrawList();

        for (const Stroke& stroke : drawingController.getStrokes())
        {

            std::vector<ImVec2> points;

            for (const auto& point : stroke.points)
            {

                points.push_back(ImVec2(point.x, point.y));

            }

            ImU32 color = stroke.erased ? IM_COL32(255, 255, 255, 255) : IM_COL32((int)(stroke.color.r * 255), (int)(stroke.color.g * 255), (int)(stroke.color.b * 255), 255);

            if (points.size() == 1) {

                drawList->AddCircleFilled(points[0], stroke.size / 2.0, color);

            } else if (points.size() > 1) {

                drawList->AddPolyline(points.data(), static_cast<int>(points.size()), color, ImDrawFlags_None, stroke.size);

            }

        }

        ImGui::Begin("Tools");

        ImGui::SliderFloat("Brush Size", &brushSize, 1.0, 50.0);
        drawingController.setBrushSize(brushSize);

        if (ImGui::ColorEdit3("Brush Color", color_vals))
        {

            drawingController.setBrushColor({color_vals[0], color_vals[1], color_vals[2]});

        }

        if (ImGui::Button("Pencil")) {

            drawingController.setErase(false);

        }

        if (ImGui::Button("Eraser")) {

            drawingController.setErase(true);

        }

        ImGui::End();
        ImGui::Render();

        glViewport(0, 0, width, height);
        glClearColor(1.0, 1.0, 1.0, 1.0);
        glClear(GL_COLOR_BUFFER_BIT);

        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);

    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();

    return 0;

}