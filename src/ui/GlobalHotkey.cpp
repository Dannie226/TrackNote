// Before X11's headers, which define None, Bool and Status as macros
#include "./GlobalHotkey.hpp"
#include "./Shortcuts.hpp"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
// After windows.h, which it needs
#include <commctrl.h>
#endif

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif

#ifdef __APPLE__
#include <Carbon/Carbon.h>
#endif

#ifdef TRACKNOTE_X11
#include <X11/Xlib.h>
#include <X11/keysym.h>
#endif

namespace {

constexpr const char* kTakenProblem =
    "Another app already uses this key, so it works in TrackNote only. "
    "Pick another one";

#ifdef __APPLE__

constexpr OSType kSignature = 'TrkN';

// The virtual key codes on a US layout, which Carbon matches by position
const UInt32 kLetterCodes[] = {
    kVK_ANSI_A, kVK_ANSI_B, kVK_ANSI_C, kVK_ANSI_D, kVK_ANSI_E, kVK_ANSI_F,
    kVK_ANSI_G, kVK_ANSI_H, kVK_ANSI_I, kVK_ANSI_J, kVK_ANSI_K, kVK_ANSI_L,
    kVK_ANSI_M, kVK_ANSI_N, kVK_ANSI_O, kVK_ANSI_P, kVK_ANSI_Q, kVK_ANSI_R,
    kVK_ANSI_S, kVK_ANSI_T, kVK_ANSI_U, kVK_ANSI_V, kVK_ANSI_W, kVK_ANSI_X,
    kVK_ANSI_Y, kVK_ANSI_Z};
const UInt32 kDigitCodes[] = {kVK_ANSI_0, kVK_ANSI_1, kVK_ANSI_2, kVK_ANSI_3,
                              kVK_ANSI_4, kVK_ANSI_5, kVK_ANSI_6, kVK_ANSI_7,
                              kVK_ANSI_8, kVK_ANSI_9};
const UInt32 kFunctionCodes[] = {kVK_F1, kVK_F2,  kVK_F3,  kVK_F4,
                                 kVK_F5, kVK_F6,  kVK_F7,  kVK_F8,
                                 kVK_F9, kVK_F10, kVK_F11, kVK_F12};

OSStatus OnHotKey(EventHandlerCallRef, EventRef event, void* pressed) {
    EventHotKeyID id = {};
    GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID,
                      nullptr, sizeof(id), nullptr, &id);
    if (id.signature == kSignature) {
        *static_cast<bool*>(pressed) = true;
    }
    return noErr;
}

#endif

#ifdef _WIN32

constexpr int kHotkeyId = 0x544E; // any id, only this app's are compared

// Older MinGW headers leave it out
#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif

LRESULT CALLBACK HotkeySubclass(HWND hwnd, UINT message, WPARAM wParam,
                                LPARAM lParam, UINT_PTR, DWORD_PTR pressed) {
    if (message == WM_HOTKEY && wParam == static_cast<WPARAM>(kHotkeyId)) {
        *reinterpret_cast<bool*>(pressed) = true;
        return 0;
    }
    return DefSubclassProc(hwnd, message, wParam, lParam);
}

#endif

#ifdef TRACKNOTE_X11

// NumLock and CapsLock count as modifiers on X11, so the key is grabbed
// with each of them on or off
const unsigned int kLockMasks[] = {0, LockMask, Mod2Mask, LockMask | Mod2Mask};

bool grabFailed = false;

int OnGrabError(Display*, XErrorEvent*) {
    grabFailed = true;
    return 0;
}

#endif

} // namespace

GlobalHotkey::~GlobalHotkey() { Detach(); }

void GlobalHotkey::Attach(GLFWwindow* main) {
#ifdef _WIN32
    HWND hwnd = glfwGetWin32Window(main);
    nativeWindow = hwnd;
    SetWindowSubclass(hwnd, HotkeySubclass, kHotkeyId,
                      reinterpret_cast<DWORD_PTR>(&pressed));
#else
    (void)main;
#endif
#ifdef __APPLE__
    EventTypeSpec spec = {kEventClassKeyboard, kEventHotKeyPressed};
    EventHandlerRef handler = nullptr;
    InstallApplicationEventHandler(&OnHotKey, 1, &spec, &pressed, &handler);
    handlerRef = handler;
#endif
#if defined(__linux__)
    if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) {
        unsupported = "Wayland doesn't let apps use keys while another app "
                      "is focused, so this one works in TrackNote only. You "
                      "can add a system shortcut that opens TrackNote";
    }
#ifdef TRACKNOTE_X11
    else if (glfwGetPlatform() == GLFW_PLATFORM_X11) {
        display = XOpenDisplay(nullptr);
    }
#endif
    if (unsupported.empty()
#ifdef TRACKNOTE_X11
        && display == nullptr
#endif
    ) {
        unsupported = "This build can't watch keys in other apps, so this "
                      "one works in TrackNote only";
    }
#endif
    attached = true;
}

void GlobalHotkey::Detach() {
    if (!attached) {
        return;
    }
    Unregister();
#ifdef _WIN32
    RemoveWindowSubclass(static_cast<HWND>(nativeWindow), HotkeySubclass,
                         kHotkeyId);
#endif
#ifdef __APPLE__
    if (handlerRef != nullptr) {
        RemoveEventHandler(static_cast<EventHandlerRef>(handlerRef));
        handlerRef = nullptr;
    }
#endif
#ifdef TRACKNOTE_X11
    if (display != nullptr) {
        XCloseDisplay(static_cast<Display*>(display));
        display = nullptr;
    }
#endif
    attached = false;
    chord = -1;
}

void GlobalHotkey::Set(int newChord) {
    if (!attached || newChord == chord) {
        return;
    }
    Unregister();
    chord = newChord;
    problem = GlobalKeyProblem(chord);
    if (problem.empty() && !unsupported.empty()) {
        problem = unsupported;
    }
    if (problem.empty()) {
        Register();
    }
}

bool GlobalHotkey::TakePressed() {
#ifdef TRACKNOTE_X11
    // Only the grabbed key's presses come to this connection
    Display* x = static_cast<Display*>(display);
    while (x != nullptr && XPending(x) > 0) {
        XEvent event;
        XNextEvent(x, &event);
        if (event.type == KeyPress && registered) {
            pressed = true;
        }
    }
#endif
    bool was = pressed;
    pressed = false;
    return was;
}

void GlobalHotkey::Register() {
    GlobalKey key = ToGlobalKey(chord);
#ifdef __APPLE__
    UInt32 code = key.kind == GlobalKey::Letter  ? kLetterCodes[key.index]
                  : key.kind == GlobalKey::Digit ? kDigitCodes[key.index]
                                                 : kFunctionCodes[key.index];
    UInt32 mods = (key.ctrl ? cmdKey : 0) | (key.super ? controlKey : 0) |
                  (key.alt ? optionKey : 0) | (key.shift ? shiftKey : 0);
    EventHotKeyRef ref = nullptr;
    EventHotKeyID id = {kSignature, 1};
    if (RegisterEventHotKey(code, mods, id, GetApplicationEventTarget(), 0,
                            &ref) == noErr) {
        hotKeyRef = ref;
        registered = true;
    }
#elif defined(_WIN32)
    UINT code = key.kind == GlobalKey::Letter  ? 'A' + key.index
                : key.kind == GlobalKey::Digit ? '0' + key.index
                                               : VK_F1 + key.index;
    UINT mods = MOD_NOREPEAT | (key.ctrl ? MOD_CONTROL : 0) |
                (key.super ? MOD_WIN : 0) | (key.alt ? MOD_ALT : 0) |
                (key.shift ? MOD_SHIFT : 0);
    registered = RegisterHotKey(static_cast<HWND>(nativeWindow), kHotkeyId,
                                mods, code) != 0;
#elif defined(TRACKNOTE_X11)
    Display* x = static_cast<Display*>(display);
    KeySym sym = key.kind == GlobalKey::Letter  ? XK_a + key.index
                 : key.kind == GlobalKey::Digit ? XK_0 + key.index
                                                : XK_F1 + key.index;
    keycode = XKeysymToKeycode(x, sym);
    modifiers = (key.ctrl ? ControlMask : 0) | (key.super ? Mod4Mask : 0) |
                (key.alt ? Mod1Mask : 0) | (key.shift ? ShiftMask : 0);
    if (keycode != 0) {
        // A key another app grabbed fails later, as an error event
        grabFailed = false;
        XErrorHandler previous = XSetErrorHandler(OnGrabError);
        for (unsigned int lock : kLockMasks) {
            XGrabKey(x, static_cast<int>(keycode), modifiers | lock,
                     DefaultRootWindow(x), False, GrabModeAsync, GrabModeAsync);
        }
        XSync(x, False);
        XSetErrorHandler(previous);
        registered = !grabFailed;
        if (!registered) {
            for (unsigned int lock : kLockMasks) {
                XUngrabKey(x, static_cast<int>(keycode), modifiers | lock,
                           DefaultRootWindow(x));
            }
        }
    }
#else
    (void)key;
#endif
    if (!registered) {
        problem = kTakenProblem;
    }
}

void GlobalHotkey::Unregister() {
    if (!registered) {
        return;
    }
#ifdef __APPLE__
    UnregisterEventHotKey(static_cast<EventHotKeyRef>(hotKeyRef));
    hotKeyRef = nullptr;
#elif defined(_WIN32)
    UnregisterHotKey(static_cast<HWND>(nativeWindow), kHotkeyId);
#elif defined(TRACKNOTE_X11)
    Display* x = static_cast<Display*>(display);
    for (unsigned int lock : kLockMasks) {
        XUngrabKey(x, static_cast<int>(keycode), modifiers | lock,
                   DefaultRootWindow(x));
    }
    XSync(x, False);
#endif
    registered = false;
}
