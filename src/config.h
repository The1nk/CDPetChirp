#pragma once
// PetChirpSettings.ini: the default text, the parser, and writing the file when it is missing.
#include "policy.h"

#include <string>
#include <string_view>
#include <vector>

namespace pcs {

extern const char kDefaultIni[];

// warnings (optional): one line per value or section that was not understood (the rest still applies).
Settings parse_settings(std::string_view text, std::vector<std::string>* warnings);

// Reads path; if it does not exist, writes kDefaultIni there and uses it. Never overwrites an existing file.
// notes (optional): what happened (written / could not write) and the parser's warnings.
Settings load_or_write_settings(const std::wstring& path, std::vector<std::string>* notes);

// Appends a section for one creature (settings: as the game does) to the end of the file, after a newline if the
// file does not end with one. Creates the file if missing. False on any I/O failure.
bool append_section(const std::wstring& path, std::string_view header, std::uint16_t species);

}
