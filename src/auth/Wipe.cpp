#include "auth/Wipe.hpp"

#include <cstring>

void Wipe(void* p, size_t n) {
    if (!p || n == 0)
        return;
#if defined(__GLIBC__) || defined(__OpenBSD__) || defined(__FreeBSD__)
    explicit_bzero(p, n);
#else
    volatile unsigned char* v = static_cast<volatile unsigned char*>(p);
    while (n--)
        *v++ = 0;
#endif
}

void Wipe(std::string& s) {
    if (!s.empty())
        Wipe(s.data(), s.size());
    s.clear();
}
