#include "names.h"

#include "addrs.h"
#include "log.h"
#include "mem.h"

#include <windows.h>
#include <atomic>

namespace {

std::atomic<bool> g_off{false}; // a lookup faulted: no more calls into the game this session

using GetterFn = std::uint64_t(__fastcall*)(const std::uint16_t*);
using TextFn = const char*(__fastcall*)(std::uint64_t, std::uint64_t);

// The exe's largest executable section [lo, hi): where a real text vfunc must point.
void code_range(std::uint64_t& lo, std::uint64_t& hi)
{
    static std::uint64_t s_lo = 0, s_hi = 0;
    if (!s_hi) {
        auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(pcs::g_base + reinterpret_cast<const IMAGE_DOS_HEADER*>(pcs::g_base)->e_lfanew);
        auto sec = IMAGE_FIRST_SECTION(nt);
        std::uint64_t best = 0;
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec)
            if ((sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) && !(sec->Characteristics & IMAGE_SCN_MEM_WRITE) &&
                sec->Misc.VirtualSize > best) {
                best = sec->Misc.VirtualSize;
                s_lo = pcs::g_base + sec->VirtualAddress;
                s_hi = s_lo + best;
            }
    }
    lo = s_lo, hi = s_hi;
}

// (no C++ objects in the __try functions)
bool call_getter(std::uint16_t key, std::uint64_t& info)
{
    __try {
        info = reinterpret_cast<GetterFn>(pcs::g_base + pcs::kRvaSpeciesInfo)(&key);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool call_text(std::uint64_t fn, std::uint64_t text, const char*& out)
{
    __try {
        out = reinterpret_cast<TextFn>(fn)(text, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void switch_off()
{
    if (!g_off.exchange(true)) LOG("names: the game's name lookup faulted; names are off for this session");
}

}

std::string pcs::species_name(std::uint16_t species)
{
    if (!g_names_ok || g_off) return {};
    std::uint64_t info = 0;
    if (!call_getter(species, info)) return switch_off(), std::string();
    if (!info || info == rp(g_base + kRvaDefaultSpeciesInfo) || !readable(info + kOffInfoName, 8)) return {};
    const std::uint64_t text = rp(info + kOffInfoName), vt = text ? rp(text) : 0, fn = vt ? rp(vt + 8) : 0;
    std::uint64_t lo = 0, hi = 0;
    code_range(lo, hi);
    if (!fn || fn < lo || fn >= hi) return {};
    const char* s = nullptr;
    if (!call_text(fn, text, s)) return switch_off(), std::string();
    // the UTF-8 name: at most 64 bytes, NUL-terminated, read through the memory checks
    char buf[65] = {};
    const auto p = reinterpret_cast<std::uint64_t>(s);
    for (size_t n = 0; n < 64; ++n) {
        if (!rd(p + n, buf + n, 1)) return {};
        if (!buf[n]) return std::string(buf, n);
    }
    return {}; // (longer than 64 bytes: not a name we can use)
}
