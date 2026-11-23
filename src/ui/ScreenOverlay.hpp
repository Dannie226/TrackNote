#pragma once

#include "./GlobalHotkey.hpp"

struct App;
struct GLFWwindow;
struct ImGuiContext;

/*
 * The see-through layer over the whole screen, shown while
 * app.overlayUi.show is on. It's its own borderless, always-on-top window
 * that shares the main window's OpenGL objects and fonts, with its own
 * ImGui context. Wayland ignores always-on-top and window positions, so
 * there it's a normal window
 */
class ScreenOverlay {
public:
    // Call once ImGui is set up for the main window
    void Create(GLFWwindow* mainWindow, const char* glslVersion);
    void Destroy();

    /*
     * Toggles the overlay when its key was pressed in any app, shows or
     * hides it to match app.overlayUi.show, then draws a frame of it if
     * it's shown. Call after the main window's frame
     */
    void Frame(App& app);

private:
    void Show();

    GLFWwindow* mainWindow = nullptr;
    GLFWwindow* window = nullptr;
    ImGuiContext* context = nullptr;
    bool visible = false;
    GlobalHotkey hotkey; // the Shortcuts tab's "Draw on screen" key
};
