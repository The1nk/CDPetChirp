#pragma once
#include <cstdint>
#include <string>

namespace pcs {

// One background thread that appends new creatures' sections to the .ini (never on the game's thread).
void start_ini_writer(std::wstring ini_path);

// Queues one section; returns at once. name: the display name for the log line ("" if unknown: the header is used).
void queue_ini_append(std::string header, std::string name, std::uint16_t species);

}
