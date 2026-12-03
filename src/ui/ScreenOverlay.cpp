#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

// glad goes before anything that pulls in the system's GL header
#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif

#include "./ScreenOverlay.hpp"

#include "./App.hpp"
#include "./Icons.hpp"
#include "./Widgets.hpp"

#include "abstrack/ui/AreaEditor.hpp"

#include <algorithm>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

// The monitor holding the middle of the window, or the primary one
static GLFWmonitor* MonitorOf(GLFWwindow* window) {
    int x, y, width, height;
    glfwGetWindowPos(window, &x, &y);
    glfwGetWindowSize(window, &width, &height);
    x += width / 2;
    y += height / 2;
    int count = 0;
    GLFWmonitor** monitors = glfwGetMonitors(&count);
    for (int i = 0; i < count; i++) {
        int left, top;
        glfwGetMonitorPos(monitors[i], &left, &top);
        const GLFWvidmode* mode = glfwGetVideoMode(monitors[i]);
        if (mode && x >= left && x < left + mode->width && y >= top &&
            y < top + mode->height) {
            return monitors[i];
        }
    }
    return glfwGetPrimaryMonitor();
}

void ScreenOverlay::Create(GLFWwindow* main, const char* glslVersion) {
    mainWindow = main;
    hotkey.Attach(main);
    ImFontAtlas* fonts = ImGui::GetIO().Fonts;
    ImGuiContext* previous = ImGui::GetCurrentContext();

    glfwDefaultWindowHints();
#ifdef __APPLE__
    // The same context as the main window's, so the two can share
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
    glfwWindowHint(GLFW_FLOATING, GLFW_TRUE);
    glfwWindowHint(GLFW_TRANSPARENT_FRAMEBUFFER, GLFW_TRUE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    window = glfwCreateWindow(1, 1, "TrackNote overlay", nullptr, main);
    glfwDefaultWindowHints();
    if (window == nullptr) {
        return;
    }
#ifdef _WIN32
    // Keep it out of the taskbar and Alt+Tab
    HWND hwnd = glfwGetWin32Window(window);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE,
                      GetWindowLongPtrW(hwnd, GWL_EXSTYLE) | WS_EX_TOOLWINDOW);
#endif

    glfwMakeContextCurrent(window);
    glfwSwapInterval(0); // the main window already waits for vsync
    context = ImGui::CreateContext(fonts);
    ImGui::SetCurrentContext(context);
    ImGui::GetIO().IniFilename = nullptr;
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glslVersion);

    ImGui::SetCurrentContext(previous);
    glfwMakeContextCurrent(mainWindow);
}

void ScreenOverlay::Destroy() {
    hotkey.Detach();
    if (window == nullptr) {
        return;
    }
    ImGuiContext* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context);
    glfwMakeContextCurrent(window);
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext(context);
    glfwDestroyWindow(window);
    window = nullptr;
    ImGui::SetCurrentContext(previous);
    glfwMakeContextCurrent(mainWindow);
}

// Covers the whole monitor the app is on, menu bar and taskbar too
void ScreenOverlay::Show() {
    GLFWmonitor* monitor = MonitorOf(mainWindow);
    int left, top;
    glfwGetMonitorPos(monitor, &left, &top);
    const GLFWvidmode* mode = glfwGetVideoMode(monitor);
    glfwSetWindowPos(window, left, top);
    glfwSetWindowSize(window, mode->width, mode->height);
    glfwShowWindow(window);
    glfwFocusWindow(window);
}

/*
 * Relative mode: a click draws where the pointer is, or the editor's draw
 * key does (held or toggled, from the Trackpad tab), like in the editor.
 * The key only draws over the canvas, so the toolbar can still be reached
 */
static void HandlePointer(App& app, InputPoint point, Vector2 size) {
    OverlayUi& ui = app.overlayUi;
    const EditorUi& editor = app.editorUi;
    if (editor.drawKey == DrawKeyMode::Toggle) {
        if (abstrack::HotkeyPressed(editor.shortcuts, kShortcutDraw)) {
            ui.drawKeyOn = !ui.drawKeyOn;
        }
    } else {
        ui.drawKeyOn = false;
    }
    bool overCanvas = ImGui::IsItemHovered() || ImGui::IsItemActive();
    bool keyDraws =
        overCanvas && !ImGui::GetIO().WantTextInput &&
        (editor.drawKey == DrawKeyMode::Toggle
             ? ui.drawKeyOn
             : editor.drawKey == DrawKeyMode::Hold &&
                   abstrack::HotkeyHeld(editor.shortcuts, kShortcutDraw));
    bool pressing = ImGui::IsItemActive() || keyDraws;
    if (pressing && !ui.pressing) {
        ui.PenDown(point, size);
    } else if (pressing &&
               (point.x != ui.lastPoint.x || point.y != ui.lastPoint.y)) {
        ui.PenMove(point, size);
    } else if (!pressing && ui.pressing) {
        ui.PenUp();
    }
    ui.pressing = pressing;
    ui.lastPoint = point;
}

/*
 * Absolute mode: the editor's trackpad area maps onto the whole screen
 * and a finger on the pad draws. Locked to the canvas's shape in the
 * editor, here it takes the screen's shape. Mouse presses go to the
 * toolbar, not the drawing
 */
static void HandleTouchpad(App& app, Vector2 size) {
    OverlayUi& ui = app.overlayUi;
    const EditorUi& editor = app.editorUi;
    float width = static_cast<float>(size.x);
    float height = static_cast<float>(size.y);
    Area area = editor.trackpadArea;
    float rotation = editor.trackpadRotation;
    if (editor.trackpadAreaLocked && height > 0) {
        abstrack::FixTrackpadArea(area, rotation, width / height,
                                  app.input.trackpad(), false);
    }
    app.input.update({width, height, true, false, area, rotation, false}, true);
    for (const BrushEvent& event : app.input.events()) {
        if (event.source != BrushSource::Touchpad) {
            continue;
        }
        InputPoint point = {event.x, event.y};
        ui.lastTouch = point;
        if (event.phase == BrushPhase::Down) {
            ui.PenDown(point, size);
        } else if (event.phase == BrushPhase::Drawing) {
            ui.PenMove(point, size);
        } else {
            ui.PenUp();
        }
    }
}

// Where the finger is in absolute mode, the size and color of the ink,
// so the first touch lands where it's meant to
static void DrawFingerCursor(const OverlayUi& ui, ImVec2 min) {
    if (!ui.absolute || !ui.lastTouch) {
        return;
    }
    Color color = ui.cue ? OverlayState::kCueColor : ui.color;
    ImVec2 at(min.x + ui.lastTouch->x, min.y + ui.lastTouch->y);
    float radius = std::max(ui.width / 2, 3.0f);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddCircleFilled(at, radius, IM_COL32(color.r, color.g, color.b, 120));
    draw->AddCircle(at, radius + 0.5f, IM_COL32(90, 90, 90, 255));
}

// The whole overlay is the canvas, one screen pixel to one unit
static void DrawCanvas(App& app) {
    OverlayUi& ui = app.overlayUi;
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##overlay-canvas", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar();

    Vector2 size(viewport->Size.x, viewport->Size.y);
    ui.camera.SetSize(size);
    ui.camera.SetPosition(size / 2);
    ImVec2 min = ImGui::GetCursorScreenPos();
    // Also keeps clicks from reaching the app underneath in absolute mode
    ImGui::InvisibleButton("##draw", viewport->Size);
    if (ui.absolute) {
        HandleTouchpad(app, size);
    } else {
        ImVec2 mouse = ImGui::GetMousePos();
        HandlePointer(app, {mouse.x - min.x, mouse.y - min.y}, size);
    }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    DrawStrokes(draw, min, ui.camera, size, ui.canvas);
    DrawStrokes(draw, min, ui.camera, size, ui.cueCanvas);
    DrawFingerCursor(ui, min);
    ImGui::End();
}

static void ToolButton(OverlayUi& ui, Tool tool, const char* icon) {
    float size = ImGui::GetFrameHeight();
    if (ui::IconButton(ToolName(tool), ImGui::GetFont(), icon,
                       ImVec2(size, size), ui.tool == tool, ToolName(tool))) {
        ui.tool = tool;
    }
    ImGui::SameLine();
}

// The editor's ink colors
static void ColorButtons(OverlayUi& ui) {
    static const Color kColors[] = {Color(0x1F2937), Color(0x2563EB),
                                    Color(0xDC2626), Color(0x16A34A),
                                    Color(0xFACC15), Color(0x9333EA)};
    float size = ImGui::GetFrameHeight();
    for (const Color& color : kColors) {
        ImGui::PushID(static_cast<int>(color.r << 16 | color.g << 8 | color.b));
        ImVec4 rgb(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f, 1);
        if (ImGui::ColorButton("##color", rgb, ImGuiColorEditFlags_NoTooltip,
                               ImVec2(size, size))) {
            ui.color = color;
        }
        if (color.r == ui.color.r && color.g == ui.color.g &&
            color.b == ui.color.b) {
            ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(),
                                                ImGui::GetItemRectMax(),
                                                Palette::Text, 0, 0, 2.0f);
        }
        ImGui::PopID();
        ImGui::SameLine();
    }
}

// The editor's drawing mode and cue, for the overlay. They're the
// overlay's own, so switching here leaves the editor as it was
static void DrawModeControls(App& app) {
    OverlayUi& ui = app.overlayUi;
    const abstrack::HotkeyEditor& keys = app.editorUi.shortcuts;
    float modeWidth = ImGui::CalcTextSize("Absolute").x +
                      ImGui::GetStyle().FramePadding.x * 2;
    // ### keeps one id while the label changes. Filled with the accent
    // while the draw key toggle is drawing
    const char* mode = ui.absolute ? "Absolute###mode" : "Relative###mode";
    if (ui.drawKeyOn) {
        ImGui::PushStyleColor(ImGuiCol_Button, Palette::Accent);
        ImGui::PushStyleColor(ImGuiCol_Text, Palette::White);
    }
    if (ImGui::Button(mode, ImVec2(modeWidth, 0))) {
        ui.SetAbsolute(!ui.absolute);
    }
    if (ui.drawKeyOn) {
        ImGui::PopStyleColor(2);
    }
    std::string modeKey = ShortcutName(keys, kShortcutDrawingMode);
    std::string modeTip =
        ui.absolute
            ? "Absolute: the trackpad maps to the whole screen and touching "
              "draws. " +
                  modeKey + " switches"
            : "Relative: clicking, or the draw key, draws where the pointer "
              "is. " +
                  modeKey + " switches";
    ui::Tooltip(modeTip.c_str());
    ImGui::SameLine();
    bool cue = ui.cue;
    if (ImGui::Checkbox("Cue", &cue)) {
        ui.SetCue(cue);
    }
    std::string cueTip = "Cue: try strokes in red without keeping them. " +
                         ShortcutName(keys, kShortcutCue) +
                         " turns it on, and again clears them";
    ui::Tooltip(cueTip.c_str());
}

// How the last save went, with a way to open the note it made
static void DrawSaveMessage(App& app, GLFWwindow* mainWindow) {
    OverlayUi& ui = app.overlayUi;
    if (ui.saveMessage.empty()) {
        return;
    }
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(
                           ui.saveFailed ? Palette::Error : Palette::TextMuted),
                       "%s", ui.saveMessage.c_str());
    if (!ui.savedNoteId.empty()) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Open it")) {
            std::string id = ui.savedNoteId;
            ui.Hide();
            ui.saveMessage.clear();
            app.OpenNote(id);
            glfwFocusWindow(mainWindow);
        }
    }
    ImGui::SameLine();
    // Its own id, since the toolbar's close button has the same icon
    ImGui::PushID("save-message");
    if (ImGui::SmallButton(Icon::Close)) {
        ui.saveMessage.clear();
    }
    ui::Tooltip("Dismiss");
    ImGui::PopID();
}

// A small bar at the top of the screen, movable, with the overlay's tools
static void DrawToolbar(App& app, GLFWwindow* mainWindow) {
    OverlayUi& ui = app.overlayUi;
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(
        ImVec2(viewport->Pos.x + viewport->Size.x / 2, viewport->Pos.y + 40),
        ImGuiCond_FirstUseEver, ImVec2(0.5f, 0));
    ImGui::Begin("##overlay-toolbar", nullptr,
                 ImGuiWindowFlags_NoDecoration |
                     ImGuiWindowFlags_AlwaysAutoResize);
    ToolButton(ui, Tool::Pen, Icon::Pen);
    ToolButton(ui, Tool::Highlighter, Icon::Highlighter);
    ToolButton(ui, Tool::Eraser, Icon::Eraser);
    ImGui::Spacing();
    ImGui::SameLine();
    ColorButtons(ui);
    ImGui::SetNextItemWidth(120.0f);
    ImGui::SliderFloat("##size", &ui.width, 1.0f, 30.0f, "%.0f px");
    ui::Tooltip("Pen size");
    ImGui::SameLine();
    // Shown as a percent, kept as a fraction
    float percent = ui.opacity * 100;
    ImGui::SetNextItemWidth(120.0f);
    if (ImGui::SliderFloat("##opacity", &percent,
                           OverlayState::kMinOpacity * 100,
                           OverlayState::kMaxOpacity * 100, "Dim %.0f%%")) {
        ui.SetOpacity(percent / 100);
    }
    ui::Tooltip("How much the overlay darkens the screen under your drawing");
    ImGui::SameLine();
    DrawModeControls(app);
    ImGui::SameLine();
    ImGui::BeginDisabled(!ui.HasDrawing());
    if (ImGui::Button(Icon::Trash)) {
        ui.Clear();
    }
    ImGui::EndDisabled();
    ui::Tooltip("Clear the drawing");
    ImGui::SameLine();
    ImGui::BeginDisabled(!ui.HasDrawing());
    if (ImGui::Button(Icon::Save)) {
        app.SaveOverlayAsNote();
    }
    ImGui::EndDisabled();
    ui::Tooltip("Save the drawing as a new note in your library");
    ImGui::SameLine();
    if (ImGui::Button(Icon::Close)) {
        ui.Hide();
    }
    ui::Tooltip("Close the overlay (Esc). Your drawing stays for next time");
    DrawSaveMessage(app, mainWindow);
    ImGui::End();
}

void ScreenOverlay::Frame(App& app) {
    OverlayUi& ui = app.overlayUi;
    // Follows the key picked in the Shortcuts tab
    hotkey.Set(app.editorUi.shortcuts.map.Get(kShortcutOverlay).chord);
    ui.keyProblem = hotkey.Problem();
    if (hotkey.TakePressed()) {
        ui.Toggle();
    }
    if (window == nullptr) {
        return;
    }
    if (app.overlayUi.show != visible) {
        visible = app.overlayUi.show;
        if (visible) {
            Show();
        } else {
            glfwHideWindow(window);
        }
    }
    if (!visible) {
        return;
    }

    // The main window's style, so the overlay follows the theme
    ImGuiStyle style = ImGui::GetStyle();
    ImGuiContext* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context);
    ImGui::GetStyle() = style;
    glfwMakeContextCurrent(window);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    // Esc closes it, and so does its key when the OS doesn't watch it.
    // The editor's mode and cue keys work here too
    const abstrack::HotkeyEditor& keys = app.editorUi.shortcuts;
    bool key = !ui.keyProblem.empty() &&
               abstrack::HotkeyPressed(keys, kShortcutOverlay);
    if (key || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        ui.Hide();
    }
    if (abstrack::HotkeyPressed(keys, kShortcutDrawingMode)) {
        ui.SetAbsolute(!ui.absolute);
    }
    if (abstrack::HotkeyPressed(keys, kShortcutCue)) {
        ui.SetCue(!ui.cue);
    }
    DrawCanvas(app);
    DrawToolbar(app, mainWindow);
    ImGui::Render();

    int width, height;
    glfwGetFramebufferSize(window, &width, &height);
    glViewport(0, 0, width, height);
    // The dim shows the overlay is on, and keeps every pixel clickable
    glClearColor(0, 0, 0, ui.opacity);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glfwSwapBuffers(window);

    ImGui::SetCurrentContext(previous);
    glfwMakeContextCurrent(mainWindow);
}
