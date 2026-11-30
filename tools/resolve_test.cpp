// Offline check of Gear Hide Wheel's game addresses against a CrimsonDesert.exe on disk.
// Usage: resolve_test.exe <CrimsonDesert.exe> <log path>
#include "common.h"
#include "addrs.h"
#include "log.h"
#include "resolver.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace ghw {
U64 g_base = 0;
}

namespace {

struct Direct {
    const char* name;
    unsigned long long known;
    const char* pattern;
};

// Patterns checked outside the resolver (headgear.cpp readers, stack.cpp, vis.cpp).
const Direct kDirect[] = {
    {"headgear decide", 0xb01b80, "48 89 5C 24 10 48 89 6C 24 18 56 57 41 54 41 56 41 57 48 83 EC 30 41 0F B6 F1 45 0F B6 F0"},
    {"headgear refresh", 0xb01f80, "48 89 5C 24 18 48 89 74 24 20 57 48 83 EC 20 48 8B F1 48 8B 41 08 48 8B 50 68 48 8B 42 20 0F B7 50 30 48 8B 0D"},
    {"headgear helper", 0xb02090, "48 89 6C 24 18 48 89 74 24 20 41 56 48 83 EC 20 48 8B 41 08 48 8B EA 48 8B F1 48 8B 0D ?? ?? ?? ?? 4C 8B 40 68 49 8B 40 20 0F B7 50 30 E8"},
    {"headgear battle loop", 0xb05210, "48 89 5C 24 08 44 89 4C 24 20 4C 89 44 24 18 48 89 54 24 10 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 60 E8 FF FF B8 A0 18 00 00"},
    {"headgear consumer", 0xb1bde0, "48 8B C4 4C 89 48 20 66 44 89 40 18 48 89 50 10 48 89 48 08 55 53 56 57 41 54 41 55 41 56 41 57 48 8D A8 C8 FD FF FF 48 81 EC F8 02 00 00"},
    {"stack build", 0x30df840, "48 89 4C 24 08 53 56 41 55 41 56 48 83 EC 78 4C 8B 32 4C 8D 69 20 49 83 C6 48 48 8B F1"},
    {"stack rebuild", 0xe6a8bb0, "40 53 48 83 EC 20 48 8B 41 50 48 89 CB B9 78 00 00 00 48 8B 50 08 48 85 D2"},
    {"vis part attached", 0x30d5d60, "48 89 5C 24 08 57 48 83 EC 20 48 8B 49 28 48 85 C9 74 ?? 48 8B 49 08 48 85 C9 74 ?? 80 79 15 00"},
    {"vis model rebuild", 0x30dedd0, "48 89 5C 24 20 44 88 44 24 18 88 54 24 10 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 A0 FD FF FF 48 81 EC 60 03 00 00 49 8B F1 44 0F B6 FA 4C 8B F1"},
};

void parse(const char* t, std::vector<int>& out)
{
    for (const char* c = t; *c;) {
        if (*c == ' ') { ++c; continue; }
        if (c[0] == '?') { out.push_back(-1); c += 2; continue; }
        char h[3] = {c[0], c[1], 0};
        out.push_back(int(std::strtoul(h, nullptr, 16)));
        c += 2;
    }
}

void check_direct(unsigned long long base)
{
    auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    for (const Direct& d : kDirect) {
        std::vector<int> p;
        parse(d.pattern, p);
        auto at = [&](const unsigned char* b) {
            for (size_t i = 0; i < p.size(); ++i)
                if (p[i] >= 0 && b[i] != p[i]) return false;
            return true;
        };
        std::vector<unsigned long long> hits;
        auto sec = IMAGE_FIRST_SECTION(nt);
        for (unsigned s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++sec) {
            if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
            size_t len = std::min<size_t>(sec->Misc.VirtualSize, sec->SizeOfRawData);
            auto b = reinterpret_cast<const unsigned char*>(base + sec->VirtualAddress);
            for (size_t i = 0; i + p.size() <= len; ++i)
                if (b[i] == p[0] && at(b + i)) hits.push_back(sec->VirtualAddress + i);
        }
        bool known_ok = false;
        for (auto h : hits) known_ok = known_ok || h == d.known;
        std::string list;
        for (auto h : hits) { char one[24]; std::snprintf(one, sizeof one, " +%llX", h); list += one; }
        LOG("direct: %-22s known +%llX %s, %zu hit(s):%s", d.name, d.known, known_ok ? "OK" : "--", hits.size(), list.c_str());
    }
}

}

int wmain(int argc, wchar_t** argv)
{
    if (argc < 3) {
        std::fwprintf(stderr, L"usage: resolve_test <exe> <log>\n");
        return 2;
    }
    logx::open(argv[2]);
    HMODULE m = LoadLibraryExW(argv[1], nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE);
    if (!m) {
        std::fwprintf(stderr, L"cannot map %s (%lu)\n", argv[1], GetLastError());
        return 1;
    }
    unsigned long long base = reinterpret_cast<unsigned long long>(m) & ~3ull;
    resolver::set_test_image(base);
    ghw::g_base = base;
    ghw::g_cache_path = L""; // no cache: known build, then search, as on a first launch
    ghw::resolve_addresses();
    check_direct(base);
    logx::close();
    return 0;
}
