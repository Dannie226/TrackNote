#pragma once
#include <string>
#include <vector>

#include "abstrack/tracking/Tracking.hpp"
#include "abstrack/ui/Hotkeys.hpp"

struct Monitor {
    std::string name;
    Area area;
};

struct AppState {
    TrackingBackend* backend = nullptr;
    TrackpadInfo trackpad;

    std::vector<Monitor> monitors;
    float desktopWidth  = 0.0f;
    float desktopHeight = 0.0f;
    float desktopLeft   = 0.0f; // real OS position of the desktop's top-left (can be negative)
    float desktopTop    = 0.0f;

    TrackingSettings settings;
    TrackingSettings appliedSettings;

    bool lockAspectRatio   = false;
    bool showScreenOutline = false;
    bool wantsToQuit       = false;
    std::string statusMessage;

    // Settings window
    HotkeyMap   hotkeys;
    bool        showSettings    = false;
    int         rebindingHotkey = -1; // action waiting for a new key, -1 if none
    std::string hotkeyNotice;         // e.g. which action lost its key to a conflict
};

void InitState(AppState& state, TrackingBackend* backend, std::vector<Monitor> monitors);

void ApplyStyle();

void DrawUI(AppState& state);
