#pragma once

// Tiny check macro shared by the test programs, so the team doesn't
// need a test framework yet

#include <cstdio>

inline int checkFailures = 0;

#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__,        \
                         __LINE__, #cond);                                     \
            ++checkFailures;                                                   \
        }                                                                      \
    } while (0)

inline int CheckResult(const char* name) {
    if (checkFailures > 0) {
        std::fprintf(stderr, "%s: %d check(s) failed\n", name, checkFailures);
        return 1;
    }
    std::printf("%s: all passed\n", name);
    return 0;
}
