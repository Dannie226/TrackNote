#pragma once

#include <cstdint>

struct Color {
    Color();
    /*
     * Pulls the color channels out of a hex code.
     * Cannot put the alpha channel in the hex code
     * because it is common to just do something
     * like 0xFF0000 for red, which means there is
     * no way to distinguish between 0x00FF0000 and
     * 0xFF0000
     */
    Color(uint32_t hex, uint8_t alpha = 255);
    Color(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255);

    /*
     * Returns the red value of this color as a
     * value from 0-1
     */
    float GetFloatR() const;

    /*
     * Returns the green value of this color as a
     * value from 0-1
     */
    float GetFloatG() const;

    /*
     * Returns the blue value of this color as a
     * value from 0-1
     */
    float GetFloatB() const;

    /*
     * Returns the alpha value of this color as a
     * value from 0-1
     */
    float GetFloatA() const;

    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
};
