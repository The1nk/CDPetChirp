#include "mem.h"

#include <windows.h>
#include <cstring>

namespace {
thread_local std::uint64_t t_ok_lo = 0, t_ok_hi = 0; // the last readable region this thread saw
}

bool pcs::readable(std::uint64_t p, std::size_t n)
{
    if (p < 0x10000 || p > 0x00007FFFFFFEFFFFull || n == 0) return false;
    if (p >= t_ok_lo && p + n <= t_ok_hi) return true;
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery(reinterpret_cast<const void*>(p), &mi, sizeof mi) || mi.State != MEM_COMMIT) return false;
    const DWORD ok = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                     PAGE_EXECUTE_WRITECOPY;
    if ((mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || !(mi.Protect & ok)) return false;
    const auto lo = reinterpret_cast<std::uint64_t>(mi.BaseAddress), hi = lo + mi.RegionSize;
    if (p + n > hi) return false;
    t_ok_lo = lo, t_ok_hi = hi;
    return true;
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
