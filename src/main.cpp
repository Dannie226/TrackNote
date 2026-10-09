//
// Created by mt917 on 10/4/2026.
//
#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include "drawing/DrawingController.h"
#include "input/InputManager.h"

#include <vector>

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

    while (!glfwWindowShouldClose(window))
    {
        glfwPollEvents();

        inputManager.update();

        if (inputManager.isMouseDown()) {

            if (!draw) {

                drawingController.startStroke(inputManager.getX(), inputManager.getY());
                draw = true;

            } else {

                drawingController.addPoint(inputManager.getX(), inputManager.getY());

            }

        } else if (draw) {

            drawingController.endStroke();
            draw = false;

        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        inputManager.update();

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

        int width, height;
        glfwGetWindowSize(window, &width, &height);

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