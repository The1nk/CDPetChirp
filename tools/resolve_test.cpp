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
    const int witnesses = pcs::g_name_witnesses; // (counted at resolve time, as in the game)
    std::printf("name offset +0x%llX: %d witnesses\n", pcs::kOffInfoName, witnesses);
    if (witnesses < 10) ++bad;
    std::printf("%s\n", bad ? "RESOLVE TEST FAILED" : "resolve test ok");
    return bad;
}
