#include "test.h"

#include "mem.h"

#include <windows.h>
#include <cstdint>

static std::uint64_t addr(const void* p) { return reinterpret_cast<std::uint64_t>(p); }

TEST(test_freed_memory_is_not_readable)
{
    void* page = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    CHECK(page && pcs::readable(addr(page), 8)); // (remembered as readable by this thread)
    VirtualFree(page, 0, MEM_RELEASE);
    CHECK(!pcs::readable(addr(page), 8)); // gone: must not be answered from memory of the old region
}

TEST(test_writable_needs_write_access)
{
    std::uint32_t local = 0;
    CHECK(pcs::writable(addr(&local), sizeof local));
    void* page = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READONLY);
    CHECK(page && pcs::readable(addr(page), 4));
    CHECK(!pcs::writable(addr(page), 4));
    CHECK(!pcs::writable(0, 4));
    VirtualFree(page, 0, MEM_RELEASE);
}
