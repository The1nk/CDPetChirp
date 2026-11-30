#pragma once
// The decision, without the game: is this caller one of the player's pets, and may its call play now?
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace pcs {

struct PetRule {
    std::uint16_t species = 0;
    std::string name;         // non-empty: a name rule (in-game display name); species is then ignored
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

using NameFn = std::string (*)(std::uint16_t species); // the game display name ("" if unknown)

bool same_name(std::string_view a, std::string_view b); // ASCII case-insensitive, surrounding spaces ignored
bool is_playable_name(std::string_view name);            // Kliff, Damiane, Oongka
// The section header to write for a creature: its name when that reads back as the same name, else its code (XXXX).
std::string ini_header_for(std::uint16_t species, std::string_view name);
// A species code as written in a section header: 1-4 hex digits, optional 0x (any value, FFFF included).
bool parse_species_code(std::string_view s, std::uint16_t& out);

class Throttle {
public:
    explicit Throttle(Settings s, NameFn name_of = nullptr);
    // One call of a creature of this species and kind, at now_ms (a monotonic millisecond clock).
    Verdict decide(std::uint16_t species, ActorKind kind, std::uint64_t now_ms);
    // The header to append to the .ini for one of the player's creatures no rule covers, once per session (else none).
    std::optional<std::string> take_new_creature(std::uint16_t species, ActorKind kind);
    // The species' display name (asked once, cached; "" without a NameFn).
    std::string name_of(std::uint16_t species);
    const Settings& settings() const { return settings_; }

private:
    const PetRule* rule_for(std::uint16_t species, ActorKind kind); // code rule, else name rule; nullptr: none

    Settings settings_;
    NameFn name_fn_;
    std::unordered_map<std::uint16_t, PetRule> code_rules_; // (never change after construction)
    std::vector<PetRule> name_rules_;
    bool name_at_camp_ = false; // some name rule covers normal actors too
    std::unordered_map<std::uint16_t, std::string> names_;   // cache: species -> display name
    std::unordered_map<std::uint16_t, int> name_rule_of_;    // cache: species -> index in name_rules_, or -1
    std::unordered_map<std::uint16_t, std::uint64_t> last_played_;
    std::unordered_set<std::uint16_t> added_species_;
    std::vector<std::string> added_headers_;
    std::mutex mu_;
};

}
