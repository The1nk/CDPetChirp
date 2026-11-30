#include "mem.h"

#include <windows.h>
#include <cstring>

namespace {

// The protection of [p, p+n) if it is committed, not a guard / no-access page, and all in one region; else 0.
// (Asked every time: a remembered region could have been freed since, as the game frees and reuses memory.)
DWORD protection_of(std::uint64_t p, std::size_t n)
{
    if (p < 0x10000 || p > 0x00007FFFFFFEFFFFull || n == 0) return 0;
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery(reinterpret_cast<const void*>(p), &mi, sizeof mi) || mi.State != MEM_COMMIT) return 0;
    if (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return 0;
    if (p + n > reinterpret_cast<std::uint64_t>(mi.BaseAddress) + mi.RegionSize) return 0;
    return mi.Protect;
}

}

bool pcs::readable(std::uint64_t p, std::size_t n)
{
    return protection_of(p, n) & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                                  PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY);
}

bool pcs::writable(std::uint64_t p, std::size_t n)
{
    return protection_of(p, n) & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY);
}

bool pcs::rd(std::uint64_t p, void* out, std::size_t n)
{
    if (!readable(p, n)) return false;
    std::memcpy(out, reinterpret_cast<const void*>(p), n);
    return true;
}

std::uint64_t pcs::rp(std::uint64_t p)
{
    std::uint64_t v = 0;
    return rd(p, v) ? v : 0;
}
