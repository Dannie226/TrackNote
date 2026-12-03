#pragma once
// Reads Windows Precision Touchpad contacts from raw input (HID digitizer
// reports). TrackNote's own touchpad backend (src/WindowsTrackpad) reads
// contacts with it too.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>

#include <map>
#include <vector>

struct TouchpadContact {
    int id = 0;
    float x = 0.0f; // 0 to 1 across the touchpad, origin top-left
    float y = 0.0f;
};

class WindowsTouchpadReader {
public:
    // Looks for a precision touchpad among the connected devices. Sizes are 0
    // if it doesn't report them.
    bool FindTouchpad(float& widthMm, float& heightMm);

    // Sends the touchpad's raw input to hwnd as WM_INPUT, even when the app
    // isn't focused
    bool Register(HWND hwnd);
    void Unregister();

    // Call for each WM_INPUT. Returns true once a whole frame (every finger)
    // has been read.
    bool HandleRawInput(HRAWINPUT raw);

    const std::map<int, TouchpadContact>& GetContacts() const {
        return contacts;
    }

private:
    struct Device {
        std::vector<BYTE> preparsed;
        std::vector<USHORT> links; // one link collection per finger
        LONG xMin = 0, xMax = 1;
        LONG yMin = 0, yMax = 1;
        float widthMm = 0.0f;
        float heightMm = 0.0f;
        bool valid = false;
    };

    Device& GetDevice(HANDLE handle);
    bool ParseReport(Device& device, char* report,
                     ULONG length); // true at the end of a frame

    std::map<HANDLE, Device> devices;
    std::map<int, TouchpadContact> contacts;
    std::vector<BYTE> buffer;
    long fingersLeftInFrame = 0;
};
