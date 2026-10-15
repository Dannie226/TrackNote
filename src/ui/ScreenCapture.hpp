#pragma once

#include "files/export/ScreenRect.hpp"

#include <string>

// Forward declared so glad can still be included before GLFW
struct GLFWwindow;

/*
 * Saves part of the window as a PNG by reading it back from OpenGL.
 * Call after the frame is rendered and before the buffers are swapped.
 * Returns false if the rect is empty or the file can't be written
 */
bool SaveScreenPng(GLFWwindow* window, const ScreenRect& area,
                   const std::string& path);
