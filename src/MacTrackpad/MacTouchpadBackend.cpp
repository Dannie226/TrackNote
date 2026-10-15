#include "MacTrackpad/MacTouchpadBackend.h"

#include <cstdint>
#include <utility>

namespace {

// MultitouchSupport has no public headers. These types are
// reverse-engineered and their layout must match the framework
struct MTPoint {
    float x, y;
};

struct MTReadout {
    MTPoint position, velocity;
};

struct MTFinger {
    int32_t frame;
    double timestamp;
    int32_t identifier; // stable while the finger stays down
    int32_t state;      // 7 means lifted
    int32_t fingerId;
    int32_t handId;
    MTReadout normalized; // 0 to 1, origin bottom-left
    float size;
    int32_t zero1;
    float angle;
    float majorAxis;
    float minorAxis;
    MTReadout mm;
    int32_t zero2[2];
    float zDensity;
};

using MTDeviceRef = void*;
using MTContactCallback = int (*)(MTDeviceRef, MTFinger*, int32_t, double,
                                  int32_t);

constexpr int32_t kLifted = 7;

// The callback carries no user data, so it reaches the backend here
MacTouchpadBackend* active = nullptr;

} // namespace

extern "C" {
MTDeviceRef MTDeviceCreateDefault();
void MTRegisterContactFrameCallback(MTDeviceRef, MTContactCallback);
void MTUnregisterContactFrameCallback(MTDeviceRef, MTContactCallback);
void MTDeviceStart(MTDeviceRef, int32_t);
void MTDeviceStop(MTDeviceRef);
int MTDeviceGetSensorSurfaceDimensions(MTDeviceRef, int32_t*, int32_t*);
}

static int OnFrame(MTDeviceRef, MTFinger* fingers, int32_t count, double,
                   int32_t) {
    std::map<int, MacTouchpadBackend::Contact> next;
    for (int32_t i = 0; i < count; i++) {
        if (fingers[i].state != kLifted) {
            // Flip y so the top of the pad is 0, like every other OS
            next[fingers[i].identifier] = {
                fingers[i].normalized.position.x,
                1.0f - fingers[i].normalized.position.y};
        }
    }
    if (active != nullptr) {
        active->SetContacts(std::move(next));
    }
    return 0;
}

MacTouchpadBackend::MacTouchpadBackend(const bool& enabled)
    : enabled(enabled) {
    device = MTDeviceCreateDefault();
    if (device != nullptr) {
        // Hundredths of a millimetre
        info.found = true;
        int32_t width = 0, height = 0;
        if (MTDeviceGetSensorSurfaceDimensions(device, &width, &height) == 0 &&
            width > 0 && height > 0) {
            info.widthMm = width / 100.0f;
            info.heightMm = height / 100.0f;
        }
        active = this;
        MTRegisterContactFrameCallback(device, OnFrame);
        MTDeviceStart(device, 0);
    }
}

MacTouchpadBackend::~MacTouchpadBackend() {
    if (device != nullptr) {
        MTUnregisterContactFrameCallback(device, OnFrame);
        MTDeviceStop(device);
    }
    active = nullptr;
}

void MacTouchpadBackend::SetContacts(std::map<int, Contact> next) {
    std::lock_guard<std::mutex> lock(mutex);
    contacts = std::move(next);
}

void MacTouchpadBackend::poll(const InputContext&,
                              std::vector<BrushDetails>& out) {
    if (!enabled) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex);
    for (const auto& [id, c] : contacts) {
        out.push_back({BrushSource::Touchpad, id, c.x, c.y});
    }
}
