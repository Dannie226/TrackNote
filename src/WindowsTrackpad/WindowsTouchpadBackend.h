//
// Created by mt917 on 10/13/2026.
//

#ifndef TRACKNOTE_WINDOWSTOUCHPADBACKEND_H
#define TRACKNOTE_WINDOWSTOUCHPADBACKEND_H

#pragma once

#include "input/InputManager.h"
#include "abstrack/tracking/windows_touchpad/WindowsTouchpadReader.hpp"

// Contacts are read by the absolute tracking app's reader, which main
// feeds with the window's WM_INPUT messages
class WindowsTouchpadBackend : public InputBackend
{
public:
    explicit WindowsTouchpadBackend(WindowsTouchpadReader& r) : reader(r)
    {

        float widthMm = 0;
        float heightMm = 0;
        if (reader.FindTouchpad(widthMm, heightMm))
        {

            info = {true, widthMm, heightMm};

        }

    }

    void poll(const InputContext&, std::vector<BrushDetails>& out) override
    {

        for (const auto& [id, c] : reader.GetContacts())
        {

            out.push_back( {BrushSource::Touchpad, id, c.x, c.y} );

        }

    }

    TrackpadInfo trackpadInfo() const override
    {

        return info;

    }

private:
    WindowsTouchpadReader& reader; //outlives this backend instance
    TrackpadInfo info;
};

#endif //TRACKNOTE_WINDOWSTOUCHPADBACKEND_H
