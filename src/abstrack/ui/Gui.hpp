#pragma once
#include <string>
#include <vector>

#include "abstrack/tracking/Tracking.hpp"
#include "abstrack/ui/HotkeyEditor.hpp"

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
    abstrack::HotkeyEditor hotkeys;
    bool showSettings = false;
};

void InitState(AppState& state, TrackingBackend* backend, std::vector<Monitor> monitors);

void ApplyStyle();

void DrawUI(AppState& state);
