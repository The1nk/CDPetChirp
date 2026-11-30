#pragma once
// Game addresses (rvas) and struct offsets, found again by the resolver after a game update.
#include <cstdint>
#include <string>

namespace pcs {

extern std::uint64_t g_base; // CrimsonDesert.exe's base (or the test image's)

extern std::uint64_t kRvaVoiceSoundVt;  // ClientFrameEventVoiceSound vtable (slot 1: kRvaVoiceFire)
extern std::uint64_t kRvaChildActorVt;  // ClientChildOnlyInGameActor: the player's summoned (following) creatures
extern std::uint64_t kRvaNormalActorVt; // ClientNormalInGameActor: every other creature (and a pet at camp)
extern std::uint64_t kRvaVoiceFire;     // u32* (handler, u32* out sound id, ctx, ctx, actor** ): fires a call
extern std::uint64_t kRvaNoSoundId;     // u32: the id the fire function writes when no sound plays

extern std::uint64_t kOffActorComp;     // actor -> component
extern std::uint64_t kOffCompStatus;    // component -> status component (ClientStatusActorComponent)
extern std::uint64_t kOffStatusSpecies; // status component: u16 species (character key)

extern std::uint64_t kRvaSpeciesInfo;        // info* (const u16* species): creature info; *kRvaDefaultSpeciesInfo if unknown
extern std::uint64_t kRvaDefaultSpeciesInfo; // -> the default (unknown) creature info
extern std::uint64_t kOffInfoName;           // info -> text object; its vfunc 1 (text, 0): the display name (UTF-8)
extern bool g_names_ok;                      // both name addresses resolved (names do not gate the calls)
extern int g_name_witnesses;                 // inlined name reads confirming kOffInfoName at start-up (-1: contradicted)

extern int g_offsets_confirmed; // offsets the game's own code agreed on at the last resolve (0..2)

// True if all five addresses resolved (unresolved ones are 0). search_only: test mode, no cache, no known build.
bool resolve_addresses(const std::wstring& cache_path, bool search_only);

}
