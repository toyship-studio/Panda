#pragma once

#include "PandaUI/Core/Base.hpp"

#include <cmath>
#include <cstdio>
#include <initializer_list>

// What the two programs of this folder check with. A check that does not hold says where it is
// and what it found, and the program ends with the number of those.

namespace Smoke {

inline int &failures() {
    static int count = 0;
    return count;
}

inline void failed(const char *file, int line, const char *what) {
    ++failures();
    std::printf("  FAILED %s:%d: %s\n", file, line, what);
}

// Near enough for a number that went through the arithmetic of a layout.
inline bool isNear(float value, float expected) {
    return std::abs(value - expected) < 0.01f;
}

inline bool isRect(const PandaUI::Rect &rect, const PandaUI::Rect &expected) {
    return isNear(rect.origin.x, expected.origin.x) && isNear(rect.origin.y, expected.origin.y) &&
           isNear(rect.size.width, expected.size.width) && isNear(rect.size.height, expected.size.height);
}

inline void
checkRect(const PandaUI::Rect &rect, const PandaUI::Rect &expected, const char *file, int line, const char *what) {
    if (isRect(rect, expected)) { return; }
    failed(file, line, what);
    std::printf(
        "    is (%g, %g, %g, %g), expected (%g, %g, %g, %g)\n",
        rect.origin.x,
        rect.origin.y,
        rect.size.width,
        rect.size.height,
        expected.origin.x,
        expected.origin.y,
        expected.size.width,
        expected.size.height
    );
}

inline void checkNumber(float value, float expected, const char *file, int line, const char *what) {
    if (isNear(value, expected)) { return; }
    failed(file, line, what);
    std::printf("    is %g, expected %g\n", value, expected);
}

struct Test {
    const char *name;
    void (*run)();
};

inline int run(const char *title, std::initializer_list<Test> tests) {
    for (const Test &test : tests) {
        std::printf("%s\n", test.name);
        test.run();
    }
    if (failures() == 0) {
        std::printf("%s: PASS\n", title);
        return 0;
    }
    std::printf("%s: FAIL (%d)\n", title, failures());
    return 1;
}

} // namespace Smoke

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) { Smoke::failed(__FILE__, __LINE__, #condition); }                                           \
    } while (false)
// A rectangle against the one expected, and a number against a number: both are shown when they differ.
#define CHECK_RECT(rect, ...) Smoke::checkRect(rect, PandaUI::Rect(__VA_ARGS__), __FILE__, __LINE__, #rect)
#define CHECK_NUMBER(value, expected) Smoke::checkNumber(value, expected, __FILE__, __LINE__, #value)
