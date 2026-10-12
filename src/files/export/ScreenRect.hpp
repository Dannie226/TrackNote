#pragma once

// a rectangle in window coordinates, where y counts down from the top
struct ScreenRect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};
