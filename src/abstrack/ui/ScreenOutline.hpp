#pragma once
#include "abstrack/tracking/Tracking.hpp"

struct GLFWwindow;

// Frame drawn on the real desktop around the screen area.
// Made of four thin, always-on-top, click-through windows (one per edge).
// Note: Wayland doesn't let apps position windows, so it can't be placed there.
class ScreenOutline {
  public:
    void Create(GLFWwindow* mainWindow);
    void Destroy();

    // area is in OS desktop coordinates (pixels)
    void Show(const Area& area);
    void Hide();

  private:
    void Redraw();

    GLFWwindow* mainWindow = nullptr;
    GLFWwindow* edges[4]   = {};
    Area currentArea;
    bool visible = false;
};
