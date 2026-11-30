#pragma once
#include <cstdint>
#include <string>

namespace pcs {

// The game's display name for a species code (UTF-8, as the game shows it), or "" whenever anything is in doubt.
// Calls into the game: only from a game thread (the hook), and cache the result (pcs::Throttle does).
std::string species_name(std::uint16_t species);

}
