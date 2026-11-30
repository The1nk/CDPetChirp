#pragma once
// The decision, without the game: is this caller one of the player's pets, and may its call play now?
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace pcs {

struct PetRule {
    std::uint16_t species;
    std::uint32_t min_ms = 0; // minimum gap between calls that play (0: as the game does)
    bool off = false;         // never (wins over min_ms)
    bool at_camp = false;     // also when it is not following the player (a normal actor of this species)
};

struct Settings {
    std::vector<PetRule> pets;
    bool verbose = false;
};

enum class ActorKind : std::uint8_t { Child, Normal, Other };
enum class Verdict : std::uint8_t { Play, Skip, NotOurs };

// Child: the player's summoned (following) creatures; Normal: everything else in the world; Other: unknown.
ActorKind classify(std::uint64_t actor_vtable, std::uint64_t child_vtable, std::uint64_t normal_vtable);

// Whether the hook may act at all: every address found and every offset confirmed by the game's own code
// (an offset a patch moved, or one no witness confirmed, could read the wrong field: never skip on doubt).
bool calls_allowed(bool all_addresses, int offsets_confirmed, int offsets_total);

constexpr std::uint16_t kNoSpecies = 0xFFFF; // what an unreadable species reads as: never a pet

// Kliff, Damiane, Oongka: followers, never suggested as pets.
constexpr bool is_playable(std::uint16_t species) { return species == 0x0000 || species == 0x0003 || species == 0x0005; }

class Throttle {
public:
    explicit Throttle(Settings s);
    // One call of a creature of this species and kind, at now_ms (a monotonic millisecond clock).
    Verdict decide(std::uint16_t species, ActorKind kind, std::uint64_t now_ms);
    // True the first time this session for a species with no rule (the "a pet called" log line).
    bool first_unknown_child(std::uint16_t species);
    const Settings& settings() const { return settings_; }

private:
    Settings settings_;
    std::unordered_map<std::uint16_t, PetRule> rules_;
    std::unordered_map<std::uint16_t, std::uint64_t> last_played_;
    std::unordered_set<std::uint16_t> reported_;
    std::mutex mu_;
};

}
