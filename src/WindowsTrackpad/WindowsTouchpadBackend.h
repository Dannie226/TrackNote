//
// Created by mt917 on 10/13/2026.
//

#ifndef TRACKNOTE_WINDOWSTOUCHPADBACKEND_H
#define TRACKNOTE_WINDOWSTOUCHPADBACKEND_H

#pragma once

#include "../Input/InputManager.h"
#include "WindowsTouchpadReader.h"

class WindowsTouchpadBackend : public InputBackend
{
public:
    explicit WindowsTouchpadBackend(WindowsTouchpadReader& r) : reader(r) {}

    void poll(const InputContext& ctx, std::vector<BrushDetails>& out) override
    {

        for (const auto& [id, c] : reader.getContacts())
        {

            out.push_back( {BrushSource::Touchpad, id, c.x * ctx.canvasWidth, c.y * ctx.canvasHeight} );

        }

    }

private:
    WindowsTouchpadReader& reader; //outlives this backend instance
};

#endif //TRACKNOTE_WINDOWSTOUCHPADBACKEND_H