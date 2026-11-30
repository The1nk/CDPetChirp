#include "addrs.h"

#include "log.h"
#include "resolver.h"
#include "mem.h"
#include "scan.h"

#include <windows.h>
#include <algorithm>

#include <iterator>

#include "sigs.h"

std::uint64_t pcs::g_base = 0;
std::uint64_t pcs::kRvaVoiceSoundVt = 0x5b230e0;
std::uint64_t pcs::kRvaChildActorVt = 0x5b237d0;
std::uint64_t pcs::kRvaNormalActorVt = 0x5b23ce8;
std::uint64_t pcs::kRvaVoiceFire = 0x800a10;
std::uint64_t pcs::kRvaNoSoundId = 0x737bc10;
std::uint64_t pcs::kOffActorComp = 0x68;
std::uint64_t pcs::kOffCompStatus = 0x20;
std::uint64_t pcs::kOffStatusSpecies = 0x30; // (no witness in the code we read: as Gear Hide Wheel's literal)
std::uint64_t pcs::kRvaSpeciesInfo = 0x3e5590;
std::uint64_t pcs::kRvaDefaultSpeciesInfo = 0x736cf90;
std::uint64_t pcs::kOffInfoName = 0x110; // (no runtime witness: checked offline by PetChirpResolveTest)
bool pcs::g_names_ok = false;
int pcs::g_name_witnesses = 0;
int pcs::g_offsets_confirmed = 0;

namespace {

// The name offset is read in inlined code only, so no resolved function witnesses it: count the game's own
// "species lookup, then the name" sequences (getter table and default info, kOffInfoName) in the code sections.
// Names are used only if at least 10 agree and none contradicts (a patch could move the field: never on doubt).
bool confirm_name_offset()
{
    using namespace pcs;
    std::int32_t d = 0;
    if (!rd(g_base + kRvaSpeciesInfo + 10, d)) return false;
    const std::uint64_t table = kRvaSpeciesInfo + 14 + d; // the getter's mov rcx, [rip+table]
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_base + reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base)->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    int total = 0;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections && total >= 0; ++i, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) || (sec->Characteristics & IMAGE_SCN_MEM_WRITE)) continue;
        const std::size_t len = std::min<std::size_t>(sec->Misc.VirtualSize, sec->SizeOfRawData);
        if (!readable(g_base + sec->VirtualAddress, len)) continue;
        const int n = count_name_witnesses(reinterpret_cast<const std::uint8_t*>(g_base + sec->VirtualAddress), len,
                                           sec->VirtualAddress, table, kRvaDefaultSpeciesInfo,
                                           static_cast<std::uint32_t>(kOffInfoName));
        total = n < 0 ? -1 : total + n;
    }
    g_name_witnesses = total;
    return total >= 10;
}

}

bool pcs::resolve_addresses(const std::wstring& cache_path, bool search_only)
{
    std::uint64_t* const vars[] = {&kRvaVoiceSoundVt, &kRvaChildActorVt, &kRvaNormalActorVt, &kRvaVoiceFire,
                                   &kRvaNoSoundId,    &kRvaSpeciesInfo,  &kRvaDefaultSpeciesInfo};
    static_assert(std::size(vars) == sigs::kCount);
    resolver::Result res[sigs::kCount];
    resolver::resolve(sigs::kRecipes, sigs::kCount, res, cache_path.empty() ? nullptr : cache_path.c_str(), search_only);
    bool all = true;
    for (int i = 0; i < sigs::kCount; ++i) {
        const auto h = res[i].how;
        const bool ok = h == resolver::How::Cached || h == resolver::How::Known || h == resolver::How::Found;
        *vars[i] = ok ? res[i].rva : 0;
        if (i <= sigs::kNoSoundId) all = all && ok; // (the calls need these five; names are optional)
    }
    g_names_ok = kRvaSpeciesInfo && kRvaDefaultSpeciesInfo && confirm_name_offset();

    std::uint64_t* const offs[] = {&kOffActorComp, &kOffCompStatus};
    constexpr std::size_t kOffCount = std::size(sigs::kOffsets);
    std::uint64_t values[kOffCount];
    resolver::OffsetStatus status[kOffCount];
    resolver::resolve_offsets(sigs::kOffsets, kOffCount, res, values, status);
    g_offsets_confirmed = 0;
    for (std::size_t i = 0; i < kOffCount; ++i) {
        *offs[i] = values[i];
        g_offsets_confirmed += status[i] == resolver::OffsetStatus::Same || status[i] == resolver::OffsetStatus::Moved;
    }
    return all;
}
