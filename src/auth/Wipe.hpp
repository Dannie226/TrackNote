#pragma once

#include <cstddef>
#include <string>

// Zeroes memory in a way the compiler can't optimize away
void Wipe(void* p, size_t n);

// Zeroes the string's buffer, then clears it
void Wipe(std::string& s);
