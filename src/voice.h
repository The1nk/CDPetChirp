#pragma once
#include "policy.h"

namespace pcs {

// Hooks the VoiceSound frame event's fire function (needs every kRva* resolved). The throttle must outlive the game.
bool install_voice(Throttle* throttle);

}
