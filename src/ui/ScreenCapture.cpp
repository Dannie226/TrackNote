#include <glad/gl.h>

#include <GLFW/glfw3.h>

#include "./ScreenCapture.hpp"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <algorithm>
#include <vector>

bool SaveScreenPng(GLFWwindow* window, const ScreenRect& area,
                   const std::string& path) {
    int windowWidth, windowHeight, frameWidth, frameHeight;
    glfwGetWindowSize(window, &windowWidth, &windowHeight);
    glfwGetFramebufferSize(window, &frameWidth, &frameHeight);
    if (windowWidth <= 0 || windowHeight <= 0) {
        return false;
    }

    // The framebuffer is larger than the window on high DPI screens
    float scaleX = static_cast<float>(frameWidth) / windowWidth;
    float scaleY = static_cast<float>(frameHeight) / windowHeight;

    int x = std::max(0, static_cast<int>(area.x * scaleX));
    int top = std::max(0, static_cast<int>(area.y * scaleY));
    int width = std::min(static_cast<int>(area.width * scaleX),
                         frameWidth - x);
    int height = std::min(static_cast<int>(area.height * scaleY),
                          frameHeight - top);
    if (width <= 0 || height <= 0) {
        return false;
    }

    // OpenGL counts rows from the bottom of the window
    int y = frameHeight - top - height;

    std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * 3);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(x, y, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());

    stbi_flip_vertically_on_write(1);
    return stbi_write_png(path.c_str(), width, height, 3, pixels.data(),
                          width * 3) != 0;
}
