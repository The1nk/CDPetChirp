// Offline check of Pet Chirp Settings' game addresses against a CrimsonDesert.exe on disk, by search alone.
// Usage: PetChirpResolveTest.exe <CrimsonDesert.exe>. Exit 0 only if every address and offset is found and equals
// the known build's (on another build: read the lines, then update the known values in src/sigs.h).
#include "addrs.h"
#include "log.h"
#include "resolver.h"

#include <windows.h>
#include <cstdio>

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
    struct {
        const char* name;
        std::uint64_t got, want;
    } expect[] = {
        {"kRvaVoiceSoundVt", pcs::kRvaVoiceSoundVt, 0x5B230E0}, {"kRvaChildActorVt", pcs::kRvaChildActorVt, 0x5B237D0},
        {"kRvaNormalActorVt", pcs::kRvaNormalActorVt, 0x5B23CE8}, {"kRvaVoiceFire", pcs::kRvaVoiceFire, 0x800A10},
        {"kRvaNoSoundId", pcs::kRvaNoSoundId, 0x737BC10},         {"kOffActorComp", pcs::kOffActorComp, 0x68},
        {"kOffCompStatus", pcs::kOffCompStatus, 0x20},
    };
    int bad = all ? 0 : 1;
    for (const auto& e : expect) {
        bool ok = e.got == e.want;
        bad += !ok;
        std::printf("%-18s +%llX %s\n", e.name, e.got, ok ? "ok" : "DIFFERS from the known build");
    }
    if (pcs::g_offsets_confirmed != 2) {
        std::printf("offsets confirmed by the game's code: %d of 2\n", pcs::g_offsets_confirmed);
        ++bad;
    }
    std::printf("%s\n", bad ? "RESOLVE TEST FAILED" : "resolve test ok");
    return bad;
}
