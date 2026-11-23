#pragma once

#include <string>

struct GLFWwindow;

/*
 * One key combination watched in every app, even while TrackNote isn't
 * focused, for showing the screen overlay. macOS uses Carbon hot keys,
 * which need no Accessibility access, Windows RegisterHotKey and Linux
 * XGrabKey on X11. Wayland doesn't let apps watch keys in other apps, so
 * there Problem says why and the key only works in TrackNote
 */
class GlobalHotkey {
public:
    GlobalHotkey() = default;
    GlobalHotkey(const GlobalHotkey&) = delete;
    GlobalHotkey& operator=(const GlobalHotkey&) = delete;
    ~GlobalHotkey();

    // The app's main window. Windows sends the key's presses to it
    void Attach(GLFWwindow* window);
    // Stops watching. Call before the main window is destroyed
    void Detach();

    /*
     * Watches chord (ImGuiKey | ImGuiMod_*) from now on, in place of the
     * last one. Does nothing when it's the same, so it can be called
     * every frame
     */
    void Set(int chord);

    // True once for each press since the last call
    bool TakePressed();

    // Why the key only works while TrackNote is focused, empty if it works
    // in every app
    const std::string& Problem() const { return problem; }

private:
    void Register();
    void Unregister();

    bool attached = false;
    int chord = -1; // -1 until the first Set
    bool registered = false;
    bool pressed = false;
    std::string problem;
    std::string unsupported; // why this OS can't, whatever the key
#ifdef _WIN32
    void* nativeWindow = nullptr; // HWND
#endif
#ifdef __APPLE__
    void* hotKeyRef = nullptr;
    void* handlerRef = nullptr;
#endif
#ifdef TRACKNOTE_X11
    void* display = nullptr;
    unsigned int keycode = 0;
    unsigned int modifiers = 0;
#endif
};
