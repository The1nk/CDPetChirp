#pragma once
// A tiny self-registering test runner: TEST(name) { CHECK(expr); ... }. tests/test_main.cpp runs them all.
#include <vector>

namespace test {
struct Case {
    const char* name;
    void (*fn)();
};
std::vector<Case>& registry();
void fail(const char* file, int line, const char* expr);
struct Reg {
    Reg(const char* n, void (*f)()) { registry().push_back({n, f}); }
};
}

#define TEST(name)                                     \
    static void name();                                \
    static const ::test::Reg name##_reg(#name, &name); \
    static void name()

#define CHECK(expr) ((expr) ? (void)0 : ::test::fail(__FILE__, __LINE__, #expr))
