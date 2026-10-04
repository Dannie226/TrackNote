#pragma once
#include <string>
#include <vector>

#include "tracking/Tracking.hpp"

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

    TrackingSettings settings;
    TrackingSettings appliedSettings;

    bool lockAspectRatio = false;
    bool wantsToQuit     = false;
    std::string statusMessage;
};

void InitState(AppState& state, TrackingBackend* backend, std::vector<Monitor> monitors);

void ApplyStyle();

void DrawUI(AppState& state);
