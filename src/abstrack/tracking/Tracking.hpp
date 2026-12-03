#pragma once

#include <memory>

struct Area {
    float centerX = 0.0f;
    float centerY = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

inline bool operator==(const Area& a, const Area& b) {
    return a.centerX == b.centerX && a.centerY == b.centerY &&
           a.width == b.width && a.height == b.height;
}

struct TrackingSettings {
    Area screenArea;
    Area trackpadArea;
    float rotation = 0.0f;
    // Touching only moves the cursor. Drawing is a normal click, or TrackNote's
    // draw key
    bool enabled = false;
    Area desktopArea; // added for linux backend
};

inline bool operator==(const TrackingSettings& a, const TrackingSettings& b) {
    return a.screenArea == b.screenArea && a.trackpadArea == b.trackpadArea &&
           a.rotation == b.rotation && a.enabled == b.enabled &&
           a.desktopArea == b.desktopArea;
}

struct TrackpadInfo {
    bool found = false;
    float widthMm = 0.0f;
    float heightMm = 0.0f;
};

class TrackingBackend {
public:
    virtual ~TrackingBackend() = default;

    virtual TrackpadInfo GetTrackpadInfo() = 0;

    virtual void ApplySettings(const TrackingSettings& settings) = 0;

    virtual bool GetFingerPosition(float& x, float& y) = 0;

    virtual const char* GetProblem() { return nullptr; }
};

std::unique_ptr<TrackingBackend> CreateTrackingBackend();
