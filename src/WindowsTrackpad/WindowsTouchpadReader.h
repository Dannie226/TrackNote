//
// Created by mt917 on 10/9/2026.
//

#ifndef TRACKNOTE_WINDOWSTOUCHPADREADER_H
#define TRACKNOTE_WINDOWSTOUCHPADREADER_H

#pragma once

#include <map>
#include <vector>
#include <Windows.h>

struct Contact
{

    int id;
    float x;
    float y;

};

class WindowsTouchpadReader
{
    public:
    bool init(HWND hwnd);
    void handleRaw(HRAWINPUT raw);

    const std::map<int, Contact>& getContacts() const
    {

        return contact_points;

    }

    float aspectRatio() const
    {

        return aspect;

    };

    private:

    struct Device
    {

        std::vector<BYTE> preparsed;
        std::vector<u_short> links;
        long xMin = 0;
        long xMax = 1;
        long yMin = 0;
        long yMax = 1;
        bool valid = false;

    };

    Device& getDevice(HANDLE h);
    void parseReport(Device& device, char* report, u_long len);

    std::map<HANDLE, Device> devices;
    std::map<int, Contact> contact_points;
    std::vector<BYTE> buffer;
    float aspect = 0.5;

};

#endif //TRACKNOTE_WINDOWSTOUCHPADREADER_H