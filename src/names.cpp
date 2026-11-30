#include "names.h"

#include "addrs.h"
#include "log.h"
#include "mem.h"
#include "scan.h"

#include <windows.h>
#include <atomic>

namespace {

std::atomic<bool> g_off{false}; // a lookup faulted: no more calls into the game this session

using GetterFn = std::uint64_t(__fastcall*)(const std::uint16_t*);
using TextFn = const char*(__fastcall*)(std::uint64_t, std::uint64_t);

std::atomic<bool> g_told{false}; // the first rejected lookup was logged (one line per session, for diagnosis)

void reject(const char* why, std::uint16_t species, std::uint64_t addr)
{
    if (!g_told.exchange(true))
        LOG("names: a lookup was refused (%s, species %04X, +%llX); that creature goes by its code", why, species,
            addr >= pcs::g_base ? addr - pcs::g_base : addr);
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
    if (!info || info == rp(g_base + kRvaDefaultSpeciesInfo)) return {}; // (an unknown species: no name, nothing wrong)
    if (!readable(info + kOffInfoName, 8)) return reject("info unreadable", species, info), std::string();
    const std::uint64_t text = rp(info + kOffInfoName), vt = text ? rp(text) : 0, fn = vt ? rp(vt + 8) : 0;
    if (!text) return {}; // (a species without a name)
    // a real text object's vtable lives in the exe's image, and its vfunc in one of the exe's executable sections
    if (!in_module_image(g_base, vt)) return reject("vtable outside the game", species, vt), std::string();
    if (!in_module_code(g_base, fn)) return reject("vfunc outside the game's code", species, fn), std::string();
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
