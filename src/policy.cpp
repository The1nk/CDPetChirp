#include "policy.h"

#include <cctype>
#include <cstdio>

namespace {

std::string_view trim(std::string_view s)
{
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return s;
}

std::string code_text(std::uint16_t species)
{
    char buf[8];
    std::snprintf(buf, sizeof buf, "%04X", species);
    return buf;
}

}

pcs::ActorKind pcs::classify(std::uint64_t actor_vtable, std::uint64_t child_vtable, std::uint64_t normal_vtable)
{
    if (!actor_vtable) return ActorKind::Other;
    if (child_vtable && actor_vtable == child_vtable) return ActorKind::Child;
    if (normal_vtable && actor_vtable == normal_vtable) return ActorKind::Normal;
    return ActorKind::Other;
}

bool pcs::calls_allowed(bool all_addresses, int offsets_confirmed, int offsets_total)
{
    return all_addresses && offsets_confirmed == offsets_total;
}

bool pcs::same_name(std::string_view a, std::string_view b)
{
    a = trim(a), b = trim(b);
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

bool pcs::is_playable_name(std::string_view name)
{
    return same_name(name, "Kliff") || same_name(name, "Damiane") || same_name(name, "Oongka");
}

bool pcs::parse_species_code(std::string_view s, std::uint16_t& out)
{
    s = trim(s);
    if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s.remove_prefix(2);
    if (s.empty() || s.size() > 4) return false;
    std::uint32_t v = 0;
    for (char c : s) {
        if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
        v = v * 16 + static_cast<std::uint32_t>(std::isdigit(static_cast<unsigned char>(c)) ? c - '0' : std::tolower(c) - 'a' + 10);
    }
    out = static_cast<std::uint16_t>(v);
    return true;
}

std::string pcs::ini_header_for(std::uint16_t species, std::string_view name)
{
    name = trim(name);
    std::uint16_t code = 0;
    const bool unsafe = name.empty() || name.size() > 64 || name.find_first_of("[];#=\r\n") != std::string_view::npos ||
                        same_name(name, "Options") || parse_species_code(name, code);
    return unsafe ? code_text(species) : std::string(name);
}

pcs::Throttle::Throttle(Settings s, NameFn name_of) : settings_(std::move(s)), name_fn_(name_of)
{
    for (const PetRule& r : settings_.pets) {
        if (r.name.empty()) {
            code_rules_[r.species] = r;
        } else {
            name_rules_.push_back(r);
            name_at_camp_ = name_at_camp_ || r.at_camp;
        }
    }
}

std::string pcs::Throttle::name_of(std::uint16_t species)
{
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (auto it = names_.find(species); it != names_.end()) return it->second;
    }
    std::string name = name_fn_ ? name_fn_(species) : std::string(); // (outside the lock: it calls into the game)
    std::lock_guard<std::mutex> lock(mu_);
    return names_.emplace(species, std::move(name)).first->second;
}

const pcs::PetRule* pcs::Throttle::rule_for(std::uint16_t species, ActorKind kind)
{
    if (species == kNoSpecies || is_playable(species)) return nullptr;
    if (auto it = code_rules_.find(species); it != code_rules_.end()) return &it->second;
    // name rules: only worth a name lookup for the player's creatures, or normal ones when a name rule covers them
    if (name_rules_.empty() || kind == ActorKind::Other || (kind == ActorKind::Normal && !name_at_camp_)) return nullptr;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (auto it = name_rule_of_.find(species); it != name_rule_of_.end())
            return it->second < 0 ? nullptr : &name_rules_[static_cast<size_t>(it->second)];
    }
    const std::string name = name_of(species);
    int found = -1;
    for (size_t i = 0; i < name_rules_.size() && !name.empty(); ++i)
        if (same_name(name_rules_[i].name, name)) found = static_cast<int>(i);
    std::lock_guard<std::mutex> lock(mu_);
    name_rule_of_[species] = found;
    return found < 0 ? nullptr : &name_rules_[static_cast<size_t>(found)];
}

pcs::Verdict pcs::Throttle::decide(std::uint16_t species, ActorKind kind, std::uint64_t now_ms)
{
    const PetRule* r = rule_for(species, kind);
    if (!r) return Verdict::NotOurs;
    const bool ours = kind == ActorKind::Child || (kind == ActorKind::Normal && r->at_camp);
    if (!ours) return Verdict::NotOurs;
    if (r->off) return Verdict::Skip;
    if (r->min_ms == 0) return Verdict::Play;
    std::lock_guard<std::mutex> lock(mu_);
    auto last = last_played_.find(species);
    if (last != last_played_.end() && now_ms - last->second < r->min_ms) return Verdict::Skip;
    last_played_[species] = now_ms;
    return Verdict::Play;
}

std::optional<std::string> pcs::Throttle::take_new_creature(std::uint16_t species, ActorKind kind)
{
    // (Kliff's other codes: excluded by code too, so they are never added even when names are unavailable)
    if (species == 0x0A8A || species == 0x0A90 || species == 0x0A91) return std::nullopt;
    if (kind != ActorKind::Child || species == kNoSpecies || is_playable(species) || code_rules_.count(species))
        return std::nullopt;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (added_species_.count(species)) return std::nullopt;
    }
    const std::string name = name_of(species);
    if (is_playable_name(name) || rule_for(species, kind)) return std::nullopt;
    std::string header = ini_header_for(species, name);
    std::lock_guard<std::mutex> lock(mu_);
    if (!added_species_.insert(species).second) return std::nullopt;
    for (const auto& h : added_headers_)
        if (same_name(h, header)) return std::nullopt;
    added_headers_.push_back(header);
    return header;
}
