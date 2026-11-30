#include "voice.h"

#include "addrs.h"
#include "log.h"
#include "ini_writer.h"
#include "mem.h"

#include <windows.h>
#include <MinHook.h>

namespace {

using FireFn = std::uint64_t(__fastcall*)(std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t,
                                          std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t);
FireFn g_orig = nullptr;
pcs::Throttle* g_throttle = nullptr;

// The calling creature's species and kind, or false when anything about it cannot be read (then: as the game does).
bool caller_of(std::uint64_t actor_ref, std::uint16_t& species, pcs::ActorKind& kind)
{
    using namespace pcs;
    const std::uint64_t actor = rp(actor_ref);
    const std::uint64_t comp = actor ? rp(actor + kOffActorComp) : 0;
    const std::uint64_t status = comp ? rp(comp + kOffCompStatus) : 0;
    if (!status || !rd(status + kOffStatusSpecies, species)) return false;
    kind = classify(rp(actor), g_base + kRvaChildActorVt, g_base + kRvaNormalActorVt);
    return true;
}

// Every argument is a pointer: only integer work happens before the original runs.
std::uint64_t __fastcall voice_fire_hook(std::uint64_t handler, std::uint64_t out, std::uint64_t a3, std::uint64_t a4,
                                         std::uint64_t actor_ref, std::uint64_t a6, std::uint64_t a7, std::uint64_t a8,
                                         std::uint64_t a9, std::uint64_t a10)
{
    std::uint16_t species = 0;
    pcs::ActorKind kind = pcs::ActorKind::Other;
    if (!caller_of(actor_ref, species, kind)) return g_orig(handler, out, a3, a4, actor_ref, a6, a7, a8, a9, a10);

    const pcs::Verdict v = g_throttle->decide(species, kind, GetTickCount64());
    const char* where = kind == pcs::ActorKind::Child ? "following" : "not following (AtCamp)";
    if (v == pcs::Verdict::Skip) {
        // What the game does when no sound plays: the "no sound" id in *out, and out returned.
        std::uint32_t none = 0;
        if (pcs::writable(out, 4) && pcs::rd(pcs::g_base + pcs::kRvaNoSoundId, none)) {
            *reinterpret_cast<std::uint32_t*>(out) = none;
            if (g_throttle->settings().verbose)
                LOG("species %s (%04X) (%s): skipped", g_throttle->name_of(species).c_str(), species, where);
            return out;
        }
    } else if (v == pcs::Verdict::NotOurs) {
        if (kind == pcs::ActorKind::Child)
            if (auto header = g_throttle->take_new_creature(species, kind)) // (once per creature; written off this thread)
                pcs::queue_ini_append(std::move(*header), g_throttle->name_of(species), species);
        return g_orig(handler, out, a3, a4, actor_ref, a6, a7, a8, a9, a10);
    }
    if (g_throttle->settings().verbose)
        LOG("species %s (%04X) (%s): played", g_throttle->name_of(species).c_str(), species, where);
    return g_orig(handler, out, a3, a4, actor_ref, a6, a7, a8, a9, a10);
}

}

bool pcs::install_voice(Throttle* throttle)
{
    if (!kRvaVoiceSoundVt || !kRvaChildActorVt || !kRvaNormalActorVt || !kRvaVoiceFire || !kRvaNoSoundId) {
        LOG("calls: a game address was not found (unsupported game version?); pets call as the game does");
        return false;
    }
    g_throttle = throttle;
    if (MH_STATUS s = MH_Initialize(); s != MH_OK && s != MH_ERROR_ALREADY_INITIALIZED) {
        LOG("calls: MinHook failed to start (%d)", static_cast<int>(s));
        return false;
    }
    void* target = reinterpret_cast<void*>(g_base + kRvaVoiceFire);
    if (MH_CreateHook(target, reinterpret_cast<void*>(&voice_fire_hook), reinterpret_cast<void**>(&g_orig)) != MH_OK ||
        MH_EnableHook(target) != MH_OK) {
        LOG("calls: hooking the call event (+%llX) failed", kRvaVoiceFire);
        return false;
    }
    return true;
}
