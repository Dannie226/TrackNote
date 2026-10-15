#include "abstrack/tracking/Mapping.hpp"
#include "abstrack/tracking/Tracking.hpp"

#include <ApplicationServices/ApplicationServices.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <thread>

namespace {

// Reverse-engineered MultitouchSupport types, copied from the ui_prototype.
// Layout is fixed by the framework's binary ABI. Don't reorder.
struct MTPoint {
    float x, y;
};
struct MTReadout {
    MTPoint position, velocity;
};

struct MTFinger {
    int32_t frame;
    double timestamp;
    int32_t identifier;
    int32_t state; // 7 means lifted
    int32_t fingerId;
    int32_t handId;
    MTReadout normalized; // 0..1, origin bottom-left
    float size;
    int32_t zero1;
    float angle;
    float majorAxis;
    float minorAxis;
    MTReadout mm;
    int32_t zero2[2];
    float zDensity;
};

using MTDeviceRef       = void*;
using MTContactCallback = int (*)(MTDeviceRef, MTFinger*, int32_t, double, int32_t);

constexpr int32_t fingerLifted = 7;
constexpr int64_t ourEventMarker = 0x54524B50; // tags the cursor moves we post ourselves

} // namespace

extern "C" {
MTDeviceRef MTDeviceCreateDefault();
void MTRegisterContactFrameCallback(MTDeviceRef, MTContactCallback);
void MTUnregisterContactFrameCallback(MTDeviceRef, MTContactCallback);
void MTDeviceStart(MTDeviceRef, int32_t);
void MTDeviceStop(MTDeviceRef);
// Surface size in hundredths of a millimeter. Returns 0 on success.
int MTDeviceGetSensorSurfaceDimensions(MTDeviceRef, int32_t*, int32_t*);
}

namespace {

class MacTrackingBackend : public TrackingBackend {
  public:
    MacTrackingBackend();
    ~MacTrackingBackend() override;

    TrackpadInfo GetTrackpadInfo() override { return trackpad; }
    void ApplySettings(const TrackingSettings& newSettings) override;
    bool GetFingerPosition(float& x, float& y) override;
    const char* GetProblem() override { return problem; }

    void OnTouchFrame(const MTFinger* fingers, int32_t count);    // MultitouchSupport thread
    CGEventRef OnSystemEvent(CGEventType type, CGEventRef event); // event tap thread

  private:
    bool StartEventTap();
    void StopEventTap();
    void MoveCursor(CGPoint point);
    void SetButton(bool down); // holds the left button for touch-to-draw

    MTDeviceRef device = nullptr;
    TrackpadInfo trackpad;
    const char* problem = nullptr; // only touched on the GUI thread

    std::mutex mutex; // guards settings and the finger position
    TrackingSettings settings;
    bool  fingerDown = false;
    float fingerX = 0.0f;
    float fingerY = 0.0f;

    CGEventSourceRef eventSource = nullptr;
    CGPoint lastCursor = { -1.0, -1.0 };
    bool buttonHeld = false; // MultitouchSupport thread

    CFMachPortRef eventTap = nullptr;
    std::thread tapThread;
    std::atomic<bool> tapRunning{ false };
    std::atomic<bool> stopTap{ false };
    std::atomic<bool> blockTrackpadMovement{ false };
    std::atomic<bool> blockTrackpadButtons{ false }; // while we hold the button, so a click can't end the stroke
};

// MultitouchSupport's callback has no user pointer, so it reaches the backend through this
MacTrackingBackend* activeBackend = nullptr;

// Runs on a framework thread at about 120Hz
int OnTouchFrameCallback(MTDeviceRef, MTFinger* fingers, int32_t count, double, int32_t)
{
    if (activeBackend)
        activeBackend->OnTouchFrame(fingers, count);
    return 0;
}

CGEventRef OnSystemEventCallback(CGEventTapProxy, CGEventType type, CGEventRef event, void* backend)
{
    return static_cast<MacTrackingBackend*>(backend)->OnSystemEvent(type, event);
}

MacTrackingBackend::MacTrackingBackend()
{
    device = MTDeviceCreateDefault();
    if (!device)
        return;

    trackpad.found = true;
    int32_t width = 0, height = 0;
    if (MTDeviceGetSensorSurfaceDimensions(device, &width, &height) == 0 && width > 0 && height > 0)
    {
        trackpad.widthMm  = width / 100.0f;
        trackpad.heightMm = height / 100.0f;
    }

    eventSource = CGEventSourceCreate(kCGEventSourceStateHIDSystemState);

    activeBackend = this;
    MTRegisterContactFrameCallback(device, OnTouchFrameCallback);
    MTDeviceStart(device, 0);
}

MacTrackingBackend::~MacTrackingBackend()
{
    StopEventTap();
    if (device)
    {
        MTUnregisterContactFrameCallback(device, OnTouchFrameCallback);
        MTDeviceStop(device);
    }
    activeBackend = nullptr;
    SetButton(false);
    if (eventSource)
        CFRelease(eventSource);
}

void MacTrackingBackend::ApplySettings(const TrackingSettings& newSettings)
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        settings = newSettings;
    }

    if (!newSettings.enabled)
    {
        blockTrackpadMovement = false;
        return;
    }
    // The event tap (and the Accessibility prompt) only start once tracking is turned on
    if (!tapRunning && StartEventTap())
        problem = nullptr;
}

bool MacTrackingBackend::GetFingerPosition(float& x, float& y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!fingerDown)
        return false;
    x = fingerX;
    y = fingerY;
    return true;
}

void MacTrackingBackend::OnTouchFrame(const MTFinger* fingers, int32_t count)
{
    const MTFinger* first = nullptr;
    for (int32_t i = 0; i < count; ++i)
    {
        if (fingers[i].state != fingerLifted)
        {
            first = &fingers[i];
            break;
        }
    }

    TrackingSettings current;
    {
        std::lock_guard<std::mutex> lock(mutex);
        fingerDown = first != nullptr;
        if (first)
        {
            fingerX = first->normalized.position.x;
            fingerY = 1.0f - first->normalized.position.y; // flip to origin top-left
        }
        current = settings;
    }

    const bool tracking = first && current.enabled && tapRunning;
    blockTrackpadMovement = tracking;
    if (tracking)
    {
        const float padWidth  = trackpad.widthMm  > 0.0f ? trackpad.widthMm  : 1.0f;
        const float padHeight = trackpad.heightMm > 0.0f ? trackpad.heightMm : 1.0f;
        const ScreenPoint point = MapFingerToScreen(current, first->normalized.position.x,
                                                    1.0f - first->normalized.position.y, padWidth, padHeight);
        MoveCursor(CGPointMake(point.x, point.y));
        SetButton(!current.requirePress); // after the move, so the stroke starts where the finger is
    }
    else
    {
        SetButton(false);
        lastCursor = { -1.0, -1.0 };
    }
}

void MacTrackingBackend::SetButton(bool down)
{
    if (down == buttonHeld)
        return;
    buttonHeld = down;
    blockTrackpadButtons = down && tapRunning;

    CGPoint point = lastCursor;
    if (point.x < 0.0)
    {
        CGEventRef current = CGEventCreate(nullptr);
        point = current ? CGEventGetLocation(current) : CGPointMake(0, 0);
        if (current)
            CFRelease(current);
    }

    CGEventRef event = CGEventCreateMouseEvent(eventSource, down ? kCGEventLeftMouseDown : kCGEventLeftMouseUp,
                                               point, kCGMouseButtonLeft);
    if (!event)
        return;
    CGEventSetIntegerValueField(event, kCGMouseEventClickState, 1);
    CGEventSetIntegerValueField(event, kCGEventSourceUserData, ourEventMarker);
    CGEventPost(kCGHIDEventTap, event);
    CFRelease(event);
}

void MacTrackingBackend::MoveCursor(CGPoint point)
{
    if (point.x == lastCursor.x && point.y == lastCursor.y)
        return;
    lastCursor = point;

    CGEventType type = kCGEventMouseMoved;
    CGMouseButton button = kCGMouseButtonLeft;
    if (buttonHeld || CGEventSourceButtonState(kCGEventSourceStateHIDSystemState, kCGMouseButtonLeft))
    {
        type = kCGEventLeftMouseDragged;
    }
    else if (CGEventSourceButtonState(kCGEventSourceStateHIDSystemState, kCGMouseButtonRight))
    {
        type = kCGEventRightMouseDragged;
        button = kCGMouseButtonRight;
    }

    CGEventRef event = CGEventCreateMouseEvent(eventSource, type, point, button);
    if (!event)
        return;
    CGEventSetIntegerValueField(event, kCGEventSourceUserData, ourEventMarker);
    CGEventPost(kCGHIDEventTap, event);
    CFRelease(event);
}

CGEventRef MacTrackingBackend::OnSystemEvent(CGEventType type, CGEventRef event)
{
    // disable timeout
    if (type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput)
    {
        CGEventTapEnable(eventTap, true);
        return event;
    }
    if (CGEventGetIntegerValueField(event, kCGEventSourceUserData) == ourEventMarker)
        return event;

    // a click would end the touch-to-draw stroke
    if (type == kCGEventLeftMouseDown || type == kCGEventLeftMouseUp)
        return blockTrackpadButtons ? nullptr : event;

    // block relative tracing
    if (blockTrackpadMovement)
        return nullptr;
    return event;
}

bool MacTrackingBackend::StartEventTap()
{
    // Shows the system's Accessibility prompt the first time
    const void* keys[]   = { kAXTrustedCheckOptionPrompt };
    const void* values[] = { kCFBooleanTrue };
    CFDictionaryRef options = CFDictionaryCreate(kCFAllocatorDefault, keys, values, 1,
                                                 &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    const bool trusted = AXIsProcessTrustedWithOptions(options);
    CFRelease(options);
    if (!trusted)
    {
        problem = "Absolute tracking needs Accessibility access. Allow it in System Settings > "
                  "Privacy & Security > Accessibility, then press Apply again (you may need to restart the app).";
        return false;
    }

    const CGEventMask mask = CGEventMaskBit(kCGEventMouseMoved) | CGEventMaskBit(kCGEventLeftMouseDragged) |
                             CGEventMaskBit(kCGEventRightMouseDragged) | CGEventMaskBit(kCGEventOtherMouseDragged) |
                             CGEventMaskBit(kCGEventLeftMouseDown) | CGEventMaskBit(kCGEventLeftMouseUp);
    eventTap = CGEventTapCreate(kCGSessionEventTap, kCGHeadInsertEventTap, kCGEventTapOptionDefault, mask,
                                OnSystemEventCallback, this);
    if (!eventTap)
    {
        problem = "Couldn't watch mouse events. Check Accessibility access in System Settings > "
                  "Privacy & Security, then restart the app.";
        return false;
    }

    CFRunLoopSourceRef source = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, eventTap, 0);
    stopTap = false;
    tapThread = std::thread([this, source] {
        CFRunLoopAddSource(CFRunLoopGetCurrent(), source, kCFRunLoopCommonModes);
        CGEventTapEnable(eventTap, true);
        while (!stopTap)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.25, false);
        CFRunLoopRemoveSource(CFRunLoopGetCurrent(), source, kCFRunLoopCommonModes);
        CFRelease(source);
    });
    tapRunning = true;
    return true;
}

void MacTrackingBackend::StopEventTap()
{
    if (!tapThread.joinable())
        return;
    tapRunning = false;
    blockTrackpadMovement = false;
    stopTap = true;
    tapThread.join();

    CGEventTapEnable(eventTap, false);
    CFMachPortInvalidate(eventTap);
    CFRelease(eventTap);
    eventTap = nullptr;
}

} // namespace

std::unique_ptr<TrackingBackend> CreateTrackingBackend()
{
    return std::make_unique<MacTrackingBackend>();
}
