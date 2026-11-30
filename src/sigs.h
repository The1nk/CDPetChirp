// Recipes for the resolver (hand-written; known build: CrimsonDesert 2.06.00, exe 0x6B07E5E9). Included inside
// addrs.cpp. Indices matter: slot recipes and Within anchors name the recipe they depend on by index.
#pragma once

#include "resolver.h"

#include <cstdint>
#include <iterator>

namespace pcs::sigs {

enum : std::int16_t { kVoiceSoundVt, kChildActorVt, kNormalActorVt, kVoiceFire, kNoSoundId, kSpeciesInfo, kDefaultSpeciesInfo, kCount };

// The fire function writes the "no sound" id (a global) to its out parameter on the path where nothing plays:
// mov eax, [rip+id]; mov [r15], eax; mov rax, r15 (r15 = the out parameter).
constexpr resolver::Alt kAltsNoSoundId[] = {
    {resolver::AltKind::Within, "8B 05 ?? ?? ?? ?? 41 89 07 49 8B C7", 0, 2, 6, kVoiceFire, 0, 0x800fda},
};

// Species code -> creature info: the standalone getter (const u16* key) of the game's most-used table. Its start is
// the generic getter shape (25 getters share it): found by three unique call sites, checked against that shape.
constexpr resolver::Alt kAltsSpeciesInfo[] = {
    {resolver::AltKind::Ref, "E8 ?? ?? ?? ?? 48 83 C0 70 41 BF FF FF 00 00 66", 0, 1, 5, -1, 0, 0x9473e2},
    {resolver::AltKind::Ref, "E8 ?? ?? ?? ?? 0F B7 88 90 00 00 00 66 89 8D E0", 0, 1, 5, -1, 0, 0x11a380b},
    {resolver::AltKind::Ref, "E8 ?? ?? ?? ?? 0F B7 88 A4 00 00 00 66 89 8D E0", 0, 1, 5, -1, 0, 0x2375eef},
};
// The getter returns *default when the key is unknown: mov rcx, [rip+default]; test rax, rax; cmovnz rcx, rax.
constexpr resolver::Alt kAltsDefaultSpeciesInfo[] = {
    {resolver::AltKind::Within, "48 8B 0D ?? ?? ?? ?? 48 85 C0 48 0F 45 C8", 0, 3, 7, kSpeciesInfo, 0, 0x3e55a3},
};

constexpr resolver::Recipe kRecipes[] = {
    {"kRvaVoiceSoundVt", resolver::Kind::Vtable, 0x5b230e0, nullptr, ".?AVClientFrameEventVoiceSound@pa@@", -1, 0, nullptr, 0, nullptr},
    {"kRvaChildActorVt", resolver::Kind::Vtable, 0x5b237d0, nullptr, ".?AVClientChildOnlyInGameActor@pa@@", -1, 0, nullptr, 0, nullptr},
    {"kRvaNormalActorVt", resolver::Kind::Vtable, 0x5b23ce8, nullptr, ".?AVClientNormalInGameActor@pa@@", -1, 0, nullptr, 0, nullptr},
    // slot 1 of the VoiceSound vtable; its start (not unique in the exe) is the fingerprint
    {"kRvaVoiceFire", resolver::Kind::Func, 0x800a10, nullptr, nullptr, kVoiceSoundVt, 1, nullptr, 0,
     "48 8B C4 48 89 58 08 48 89 70 18 48 89 78 20 48 89 50 10 55 41 54 41 55 41 56 41 57 48 8D 6C 24 80 48 81 EC 80 01 00 00"},
    {"kRvaNoSoundId", resolver::Kind::Data, 0x737bc10, nullptr, nullptr, -1, 0, kAltsNoSoundId, 1, nullptr},
    {"kRvaSpeciesInfo", resolver::Kind::Func, 0x3e5590, nullptr, nullptr, -1, 0, kAltsSpeciesInfo, 3,
     "48 83 EC 28 0F B7 11 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 85 C0 48 0F 45 C8 48 8B C1 48 83 C4 28 C3"},
    {"kRvaDefaultSpeciesInfo", resolver::Kind::Data, 0x736cf90, nullptr, nullptr, -1, 0, kAltsDefaultSpeciesInfo, 1, nullptr},
};
static_assert(std::size(kRecipes) == kCount);

// The fire function reads the caller's species itself: mov r12, [rdi]; mov rax, [r12+0x68]; mov rcx, [rax+0x20].
constexpr const char* kSpeciesChain = "4C 8B 27 49 8B 44 24 68 48 8B 48 20";
constexpr resolver::OffAnchor kAnchorsActorComp[] = {{kVoiceFire, kSpeciesChain, 0, 7, 1}};
constexpr resolver::OffAnchor kAnchorsCompStatus[] = {{kVoiceFire, kSpeciesChain, 0, 11, 1}};
constexpr resolver::Offset kOffsets[] = {
    {"kOffActorComp", 0x68, kAnchorsActorComp, 1},
    {"kOffCompStatus", 0x20, kAnchorsCompStatus, 1},
};

}
