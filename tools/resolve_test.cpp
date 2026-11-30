// Offline check of Pet Chirp Settings' game addresses against a CrimsonDesert.exe on disk, by search alone.
// Usage: PetChirpResolveTest.exe <CrimsonDesert.exe>. Exit 0 only if every address and offset is found and equals
// the known build's (on another build: read the lines, then update the known values in src/sigs.h).
#include "addrs.h"
#include "log.h"
#include "resolver.h"
#include "sigs.h"

#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

// The species name offset has no runtime witness (the game reads it in inlined code only). Offline: every inlined
// species lookup that reads the name right after must use the getter's table and kOffInfoName; returns how many
// do (-1 if one reads another table, i.e. the pattern no longer means what it did).
static int name_offset_witnesses(std::uint64_t base)
{
    const std::uint64_t getter = base + pcs::kRvaSpeciesInfo;
    std::int32_t d = 0;
    std::memcpy(&d, reinterpret_cast<const void*>(getter + 10), 4);
    const std::uint64_t table = getter + 14 + d; // the getter's mov rcx, [rip+table]
    const std::uint32_t off = static_cast<std::uint32_t>(pcs::kOffInfoName);
    // mov rcx,[rip+t]; call; mov rcx,[rip+def]; test rax,rax; cmovnz rcx,rax; mov rcx,[rcx+off]; mov rax,[rcx]; xor edx,edx; call [rax+8]
    const int pat[] = {0x48, 0x8B, 0x0D, -1, -1, -1, -1, 0xE8, -1, -1, -1, -1, 0x48, 0x8B, 0x0D, -1, -1, -1, -1, 0x48, 0x85, 0xC0,
                       0x48, 0x0F, 0x45, 0xC8, 0x48, 0x8B, 0x89, -2, -2, -2, -2, 0x48, 0x8B, 0x01, 0x33, 0xD2, 0xFF, 0x50, 0x08};
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    int n = 0;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const auto* b = reinterpret_cast<const unsigned char*>(base + sec->VirtualAddress);
        const size_t len = std::min<size_t>(sec->Misc.VirtualSize, sec->SizeOfRawData);
        for (size_t k = 0; k + sizeof pat / sizeof *pat <= len; ++k) {
            size_t j = 0;
            for (; j < sizeof pat / sizeof *pat; ++j) {
                const int p = pat[j];
                if (p == -2) { // the name offset itself
                    if (b[k + j] != ((off >> (8 * (j - 29))) & 0xFF)) break;
                } else if (p >= 0 && b[k + j] != p) {
                    break;
                }
            }
            if (j != sizeof pat / sizeof *pat) continue;
            std::int32_t t = 0;
            std::memcpy(&t, b + k + 3, 4);
            if (base + sec->VirtualAddress + k + 7 + t != table) return -1;
            ++n;
        }
    }
    return n;
}

int wmain(int argc, wchar_t** argv)
{
    if (argc < 2) {
        std::fwprintf(stderr, L"usage: PetChirpResolveTest <CrimsonDesert.exe>\n");
        return 2;
    }
    logx::open(L"CONOUT$");
    HMODULE m = LoadLibraryExW(argv[1], nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE);
    if (!m) {
        std::fwprintf(stderr, L"cannot map %s (%lu)\n", argv[1], GetLastError());
        return 1;
    }
    const auto base = reinterpret_cast<std::uint64_t>(m) & ~3ull;
    resolver::set_test_image(base);
    pcs::g_base = base;
    bool all = pcs::resolve_addresses(L"", true);
    // (expected values: the known build's, straight from the recipes, so they are kept in one place)
    namespace sg = pcs::sigs;
    struct {
        const char* name;
        std::uint64_t got, want;
    } expect[] = {
        {sg::kRecipes[sg::kVoiceSoundVt].name, pcs::kRvaVoiceSoundVt, sg::kRecipes[sg::kVoiceSoundVt].known},
        {sg::kRecipes[sg::kChildActorVt].name, pcs::kRvaChildActorVt, sg::kRecipes[sg::kChildActorVt].known},
        {sg::kRecipes[sg::kNormalActorVt].name, pcs::kRvaNormalActorVt, sg::kRecipes[sg::kNormalActorVt].known},
        {sg::kRecipes[sg::kVoiceFire].name, pcs::kRvaVoiceFire, sg::kRecipes[sg::kVoiceFire].known},
        {sg::kRecipes[sg::kNoSoundId].name, pcs::kRvaNoSoundId, sg::kRecipes[sg::kNoSoundId].known},
        {sg::kOffsets[0].name, pcs::kOffActorComp, sg::kOffsets[0].known},
        {sg::kOffsets[1].name, pcs::kOffCompStatus, sg::kOffsets[1].known},
        {sg::kRecipes[sg::kSpeciesInfo].name, pcs::kRvaSpeciesInfo, sg::kRecipes[sg::kSpeciesInfo].known},
        {sg::kRecipes[sg::kDefaultSpeciesInfo].name, pcs::kRvaDefaultSpeciesInfo, sg::kRecipes[sg::kDefaultSpeciesInfo].known},
    };
    int bad = all ? 0 : 1;
    for (const auto& e : expect) {
        bool ok = e.got == e.want;
        bad += !ok;
        std::printf("%-22s +%llX %s\n", e.name, e.got, ok ? "ok" : "DIFFERS from the known build");
    }
    if (pcs::g_offsets_confirmed != 2) {
        std::printf("offsets confirmed by the game's code: %d of 2\n", pcs::g_offsets_confirmed);
        ++bad;
    }
    if (!pcs::g_names_ok) {
        std::printf("names: not resolved\n");
        ++bad;
    }
    int witnesses = name_offset_witnesses(base);
    std::printf("name offset +0x%llX: %d witnesses\n", pcs::kOffInfoName, witnesses);
    if (witnesses < 10) ++bad;
    std::printf("%s\n", bad ? "RESOLVE TEST FAILED" : "resolve test ok");
    return bad;
}
