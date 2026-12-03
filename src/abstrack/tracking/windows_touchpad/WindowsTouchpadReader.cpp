#include "abstrack/tracking/windows_touchpad/WindowsTouchpadReader.hpp"

#include <hidusage.h>
#include <winternl.h> // NTSTATUS, which hidpi.h needs
extern "C" {
#include <hidpi.h>
}

#include <algorithm>
#include <cmath>

namespace {

constexpr USHORT pageDigitizer = 0x0D;
constexpr USHORT usageTouchpad = 0x05;
constexpr USHORT usageTipSwitch = 0x42; // finger is touching
constexpr USHORT usageContactId = 0x51; // stays the same while a finger is down
constexpr USHORT usageContactCnt =
    0x54; // fingers in this frame, only sent in a frame's first report

// Physical extent of an axis in mm, or 0 if the device doesn't give a unit we
// know
float PhysicalMm(const HIDP_VALUE_CAPS& cap) {
    const float extent = static_cast<float>(cap.PhysicalMax - cap.PhysicalMin);
    if (extent <= 0.0f)
        return 0.0f;

    int exponent =
        static_cast<int>(cap.UnitsExp & 0xF); // 4-bit two's complement
    if (exponent >= 8)
        exponent -= 16;
    const float scaled = extent * std::pow(10.0f, static_cast<float>(exponent));

    switch (cap.Units & 0xFF) {
    case 0x11:
        return scaled * 10.0f; // centimetres (what precision touchpads use)
    case 0x13:
        return scaled * 25.4f; // inches
    default:
        return 0.0f;
    }
}

float Normalize(ULONG value, LONG low, LONG high) {
    const float t =
        (static_cast<float>(value) - low) / static_cast<float>(high - low);
    return std::clamp(t, 0.0f, 1.0f);
}

} // namespace

bool WindowsTouchpadReader::FindTouchpad(float& widthMm, float& heightMm) {
    UINT count = 0;
    if (GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST)) !=
            0 ||
        count == 0)
        return false;
    std::vector<RAWINPUTDEVICELIST> list(count);
    count =
        GetRawInputDeviceList(list.data(), &count, sizeof(RAWINPUTDEVICELIST));
    if (count == static_cast<UINT>(-1))
        return false;

    for (UINT i = 0; i < count; ++i) {
        if (list[i].dwType != RIM_TYPEHID)
            continue;

        RID_DEVICE_INFO info{};
        info.cbSize = sizeof(info);
        UINT size = sizeof(info);
        if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICEINFO, &info,
                                   &size) == static_cast<UINT>(-1))
            continue;
        if (info.hid.usUsagePage != pageDigitizer ||
            info.hid.usUsage != usageTouchpad)
            continue;

        const Device& device = GetDevice(list[i].hDevice);
        if (device.valid) {
            widthMm = device.widthMm;
            heightMm = device.heightMm;
            return true;
        }
    }
    return false;
}

bool WindowsTouchpadReader::Register(HWND hwnd) {
    RAWINPUTDEVICE rid{};
    rid.usUsagePage = pageDigitizer;
    rid.usUsage = usageTouchpad;
    rid.dwFlags = RIDEV_INPUTSINK;
    rid.hwndTarget = hwnd;
    return RegisterRawInputDevices(&rid, 1, sizeof(rid)) == TRUE;
}

void WindowsTouchpadReader::Unregister() {
    RAWINPUTDEVICE rid{};
    rid.usUsagePage = pageDigitizer;
    rid.usUsage = usageTouchpad;
    rid.dwFlags = RIDEV_REMOVE;
    rid.hwndTarget = nullptr;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));
}

WindowsTouchpadReader::Device& WindowsTouchpadReader::GetDevice(HANDLE handle) {
    auto it = devices.find(handle);
    if (it != devices.end())
        return it->second;

    Device& device = devices[handle];
    UINT size = 0;
    GetRawInputDeviceInfoW(handle, RIDI_PREPARSEDDATA, nullptr, &size);
    if (size == 0)
        return device;
    device.preparsed.resize(size);
    if (GetRawInputDeviceInfoW(handle, RIDI_PREPARSEDDATA,
                               device.preparsed.data(),
                               &size) == static_cast<UINT>(-1))
        return device;
    auto ppd = reinterpret_cast<PHIDP_PREPARSED_DATA>(device.preparsed.data());

    HIDP_CAPS caps;
    if (HidP_GetCaps(ppd, &caps) != HIDP_STATUS_SUCCESS)
        return device;

    // Each finger's link collection has its own X, Y and contact ID; contact
    // count is shared
    USHORT valueCount = caps.NumberInputValueCaps;
    std::vector<HIDP_VALUE_CAPS> values(valueCount);
    if (HidP_GetValueCaps(HidP_Input, values.data(), &valueCount, ppd) !=
        HIDP_STATUS_SUCCESS)
        return device;

    for (USHORT i = 0; i < valueCount; ++i) {
        const HIDP_VALUE_CAPS& cap = values[i];
        if (cap.IsRange)
            continue;

        if (cap.UsagePage == HID_USAGE_PAGE_GENERIC &&
            cap.NotRange.Usage == HID_USAGE_GENERIC_X) {
            device.xMin = cap.LogicalMin;
            device.xMax = cap.LogicalMax;
            device.widthMm = PhysicalMm(cap);
        } else if (cap.UsagePage == HID_USAGE_PAGE_GENERIC &&
                   cap.NotRange.Usage == HID_USAGE_GENERIC_Y) {
            device.yMin = cap.LogicalMin;
            device.yMax = cap.LogicalMax;
            device.heightMm = PhysicalMm(cap);
        } else if (cap.UsagePage == pageDigitizer &&
                   cap.NotRange.Usage == usageContactId) {
            device.links.push_back(cap.LinkCollection);
        }
    }

    device.valid = !device.links.empty() && device.xMax > device.xMin &&
                   device.yMax > device.yMin;
    return device;
}

bool WindowsTouchpadReader::HandleRawInput(HRAWINPUT raw) {
    UINT size = 0;
    GetRawInputData(raw, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
    buffer.resize(size);
    if (size == 0 || GetRawInputData(raw, RID_INPUT, buffer.data(), &size,
                                     sizeof(RAWINPUTHEADER)) != size)
        return false;

    const RAWINPUT* input = reinterpret_cast<const RAWINPUT*>(buffer.data());
    if (input->header.dwType != RIM_TYPEHID)
        return false;

    Device& device = GetDevice(input->header.hDevice);
    if (!device.valid)
        return false;

    // A report can hold several fingers, and a frame can span several reports
    const RAWHID& hid = input->data.hid;
    bool frameDone = false;
    for (DWORD i = 0; i < hid.dwCount; ++i) {
        char* report =
            reinterpret_cast<char*>(const_cast<BYTE*>(hid.bRawData)) +
            i * hid.dwSizeHid;
        if (ParseReport(device, report, hid.dwSizeHid))
            frameDone = true;
    }
    return frameDone;
}

bool WindowsTouchpadReader::ParseReport(Device& device, char* report,
                                        ULONG length) {
    auto ppd = reinterpret_cast<PHIDP_PREPARSED_DATA>(device.preparsed.data());

    // Contact count is only non-zero in a frame's first report, so that's when
    // the old fingers go
    ULONG fingerCount = 0;
    bool newFrame = true;
    if (HidP_GetUsageValue(HidP_Input, pageDigitizer, 0, usageContactCnt,
                           &fingerCount, ppd, report,
                           length) == HIDP_STATUS_SUCCESS)
        newFrame = fingerCount > 0;
    if (newFrame) {
        contacts.clear();
        fingersLeftInFrame = static_cast<long>(fingerCount);
    }

    for (USHORT link : device.links) {
        USAGE usages[8];
        ULONG usageCount = 8;
        if (HidP_GetUsages(HidP_Input, pageDigitizer, link, usages, &usageCount,
                           ppd, report, length) != HIDP_STATUS_SUCCESS)
            continue;
        if (std::find(usages, usages + usageCount, usageTipSwitch) ==
            usages + usageCount)
            continue; // finger lifted (or this slot is unused)

        ULONG id = 0, x = 0, y = 0;
        if (HidP_GetUsageValue(HidP_Input, pageDigitizer, link, usageContactId,
                               &id, ppd, report,
                               length) != HIDP_STATUS_SUCCESS ||
            HidP_GetUsageValue(HidP_Input, HID_USAGE_PAGE_GENERIC, link,
                               HID_USAGE_GENERIC_X, &x, ppd, report,
                               length) != HIDP_STATUS_SUCCESS ||
            HidP_GetUsageValue(HidP_Input, HID_USAGE_PAGE_GENERIC, link,
                               HID_USAGE_GENERIC_Y, &y, ppd, report,
                               length) != HIDP_STATUS_SUCCESS)
            continue;

        contacts[static_cast<int>(id)] = {
            static_cast<int>(id), Normalize(x, device.xMin, device.xMax),
            Normalize(y, device.yMin, device.yMax)};
    }

    fingersLeftInFrame -= static_cast<long>(device.links.size());
    return fingersLeftInFrame <= 0;
}
