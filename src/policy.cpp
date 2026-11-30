#include "policy.h"

pcs::ActorKind pcs::classify(std::uint64_t actor_vtable, std::uint64_t child_vtable, std::uint64_t normal_vtable)
{
    if (!actor_vtable) return ActorKind::Other;
    if (child_vtable && actor_vtable == child_vtable) return ActorKind::Child;
    if (normal_vtable && actor_vtable == normal_vtable) return ActorKind::Normal;
    return ActorKind::Other;
}

pcs::Throttle::Throttle(Settings s) : settings_(std::move(s))
{
    for (const PetRule& r : settings_.pets) rules_[r.species] = r;
}

pcs::Verdict pcs::Throttle::decide(std::uint16_t species, ActorKind kind, std::uint64_t now_ms)
{
    if (species == kNoSpecies) return Verdict::NotOurs;
    auto it = rules_.find(species); // (rules_ never changes after construction: no lock needed to read it)
    if (it == rules_.end()) return Verdict::NotOurs;
    const PetRule& r = it->second;
    const bool ours = kind == ActorKind::Child || (kind == ActorKind::Normal && r.at_camp);
    if (!ours) return Verdict::NotOurs;
    if (r.off) return Verdict::Skip;
    if (r.min_ms == 0) return Verdict::Play;
    std::lock_guard<std::mutex> lock(mu_);
    auto last = last_played_.find(species);
    if (last != last_played_.end() && now_ms - last->second < r.min_ms) return Verdict::Skip;
    last_played_[species] = now_ms;
    return Verdict::Play;
}

bool pcs::Throttle::first_unknown_child(std::uint16_t species)
{
    if (species == kNoSpecies || is_playable(species) || rules_.count(species)) return false;
    std::lock_guard<std::mutex> lock(mu_);
    return reported_.insert(species).second;
}


bool pcs::calls_allowed(bool all_addresses, int offsets_confirmed, int offsets_total)
{
    return all_addresses && offsets_confirmed == offsets_total;
}
