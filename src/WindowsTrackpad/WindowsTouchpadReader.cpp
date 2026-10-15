//
// Created by mt917 on 10/9/2026.
//

#include "WindowsTouchpadReader.h"

#include <hidusage.h>
extern "C" {
#include <hidpi.h>
}
#include <hidsdi.h>

static const u_short kPageDigitizer = 0x0D; // look for touchpad data
static const u_short kContactID = 0x51;     // labels for fingers for tracking
static const u_short kTipSwitch = 0x42;     // is something touching
static const u_short kContactCount = 0x54;  // how many fingers are touching

bool WindowsTouchpadReader::init(HWND hwnd) {

    RAWINPUTDEVICE rid{};

    rid.usUsagePage = kPageDigitizer;
    rid.usUsage = 0x05;
    rid.dwFlags = RIDEV_INPUTSINK;
    rid.hwndTarget = hwnd;
    return RegisterRawInputDevices(&rid, 1, sizeof(rid)) == TRUE;
}

WindowsTouchpadReader::Device& WindowsTouchpadReader::getDevice(HANDLE h) {

    auto it = devices.find(h);

    if (it != devices.end()) {

        return it->second;
    }

    Device& device = devices[h];
    u_int size = 0;
    GetRawInputDeviceInfoW(h, RIDI_PREPARSEDDATA, nullptr, &size);
    device.preparsed.resize(size);
    GetRawInputDeviceInfoW(h, RIDI_PREPARSEDDATA, device.preparsed.data(),
                           &size);
    auto ppd = (PHIDP_PREPARSED_DATA)device.preparsed.data();

    HIDP_CAPS caps;

    if (HidP_GetCaps(ppd, &caps) != HIDP_STATUS_SUCCESS) {

        return device;
    }

    u_short value_count =
        caps.NumberInputValueCaps; // each value cap, value, should have (x, y,
                                   // contact id) and then share contact count
                                   // and scan time

    std::vector<HIDP_VALUE_CAPS> value_collection(
        value_count); // the collections of the values

    if (HidP_GetValueCaps(HidP_Input, value_collection.data(), &value_count,
                          ppd) != HIDP_STATUS_SUCCESS) {

        return device;
    }

    float physW = 0; // touchpad physical width
    float physH = 0; // touchpad physical height

    for (u_short i = 0; i < value_count; i++) {

        const HIDP_VALUE_CAPS& cap = value_collection[i];

        if (cap.IsRange) {

            continue;
        }

        if (cap.UsagePage == HID_USAGE_PAGE_GENERIC &&
            cap.NotRange.Usage == HID_USAGE_GENERIC_X) {

            device.xMin = cap.LogicalMin;
            device.xMax = cap.LogicalMax;
            physW = (float)(cap.PhysicalMax - cap.PhysicalMin);

        } else if (cap.UsagePage == HID_USAGE_PAGE_GENERIC &&
                   cap.NotRange.Usage == HID_USAGE_GENERIC_Y) {

            device.yMin = cap.LogicalMin;
            device.yMax = cap.LogicalMax;
            physH = (float)(cap.PhysicalMax - cap.PhysicalMin);

        } else if (cap.UsagePage == kPageDigitizer &&
                   cap.NotRange.Usage == kContactID) {

            device.links.push_back(cap.LinkCollection);
        }
    }

    if (physW > 0 && physH > 0) {

        aspect = physH / physW;
    }

    device.valid = ((!device.links.empty()) && (device.xMax > device.xMin) &&
                    (device.yMax > device.yMin));

    return device;
}

void WindowsTouchpadReader::handleRaw(HRAWINPUT h) {

    u_int size = 0;

    GetRawInputData(h, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
    buffer.resize(size);
    if (GetRawInputData(h, RID_INPUT, buffer.data(), &size,
                        sizeof(RAWINPUTHEADER)) != size) {

        return;
    }

    RAWINPUT* rawinput = (RAWINPUT*)buffer.data();

    if (rawinput->header.dwType != RIM_TYPEHID) {

        return;
    }

    Device& device = getDevice(rawinput->header.hDevice);

    if (!device.valid) {
        return;
    }

    const RAWHID& hid = rawinput->data.hid;

    for (DWORD i = 0; i < hid.dwCount; i++) {

        char* report = (char*)hid.bRawData + i * hid.dwSizeHid;
        parseReport(device, report, hid.dwSizeHid);
    }
}

static float normalize(u_long v, long low, long high) {

    float t = ((float)v - low) / (float)(high - low);
    return t < 0 ? 0 : (t > 1 ? 1 : t);
}

void WindowsTouchpadReader::parseReport(Device& device, char* report,
                                        u_long len) {

    auto ppd = (PHIDP_PREPARSED_DATA)device.preparsed.data();

    u_long finger_count =
        0; // counts fingers. finger_count > 0 means first report of new frame.
           // All else will be 0. Also the number of fingers I will be using to
           // emulate Hal Jordan Batman Vol3 #45
    bool new_frame = true;

    if (HidP_GetUsageValue(HidP_Input, kPageDigitizer, 0, kContactCount,
                           &finger_count, ppd, report,
                           len) == HIDP_STATUS_SUCCESS) {

        new_frame = finger_count > 0;
    }

    if (new_frame) {

        contact_points.clear();
    }

    for (u_short link : device.links) {

        USAGE usages[8];

        u_long usage_count = 8;

        if (HidP_GetUsages(HidP_Input, kPageDigitizer, link, usages,
                           &usage_count, ppd, report,
                           len) != HIDP_STATUS_SUCCESS) {

            continue;
        }

        bool tip = false; // no tip

        for (u_short i = 0; i < usage_count; i++) {

            if (usages[i] == kTipSwitch) {

                tip = true; // just the tip
            }
        }

        if (!tip) {
            continue;
        }
        u_long id = 0;
        u_long x = 0;
        u_long y = 0;

        if (HidP_GetUsageValue(HidP_Input, kPageDigitizer, link, kContactID,
                               &id, ppd, report, len) != HIDP_STATUS_SUCCESS) {
            continue;
        }

        if (HidP_GetUsageValue(HidP_Input, HID_USAGE_PAGE_GENERIC, link,
                               HID_USAGE_GENERIC_X, &x, ppd, report,
                               len) != HIDP_STATUS_SUCCESS) {
            continue;
        }

        if (HidP_GetUsageValue(HidP_Input, HID_USAGE_PAGE_GENERIC, link,
                               HID_USAGE_GENERIC_Y, &y, ppd, report,
                               len) != HIDP_STATUS_SUCCESS) {
            continue;
        }
        contact_points[(int)id] = {(int)id,
                                   normalize(x, device.xMin, device.xMax),
                                   normalize(y, device.yMin, device.yMax)};
    }
}