#include "test.h"

#include <cstdio>

namespace {
int g_failed_checks = 0; // in the running test
}

std::vector<test::Case>& test::registry()
{
    static std::vector<Case> r;
    return r;
}

void test::fail(const char* file, int line, const char* expr)
{
    ++g_failed_checks;
    std::printf("    FAILED at %s:%d (%s)\n", file, line, expr);
}

int main()
{
    int failed = 0;
    for (const auto& c : test::registry()) {
        g_failed_checks = 0;
        c.fn();
        if (g_failed_checks) ++failed;
        std::printf("%s: %s\n", c.name, g_failed_checks ? "FAILED" : "ok");
    }
    std::printf("%zu tests, %d failed\n", test::registry().size(), failed);
    return failed;
}
