#include "./Color.hpp"

Color::Color() : r(0xFF), g(0xFF), b(0xFF), a(0xFF) {}

Color::Color(uint32_t hex, uint8_t alpha)
    : r((hex >> 0x10) & 0xFF), g((hex >> 0x08) & 0xFF), b((hex >> 0x00) & 0xFF),
      a(alpha) {}

Color::Color(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
    : r(r), g(g), b(b), a(a) {}

float Color::GetFloatR() const { return r / 255.0f; }
float Color::GetFloatG() const { return g / 255.0f; }
float Color::GetFloatB() const { return b / 255.0f; }
float Color::GetFloatA() const { return a / 255.0f; }
