#include "config.h"

#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cstdio>

const char pcs::kDefaultIni[] =
    "; Pet Chirp Settings - how often each of your pets may call. Changes apply on the next game start.\n"
    "; Sections are your pets' and mounts' names as the game shows them (or species codes like [1A17]).\n"
    "; New ones are added at the end of this file the first time they call.\n"
    "[Options]\n"
    "Verbose = false            ; log every call of a configured pet (played / skipped)\n"
    "\n"
    "[Baby Wyvern]\n"
    "MinSecondsBetween = 60     ; at most one call a minute (0 = as the game does)\n"
    "Off = false                ; true = never\n"
    "AtCamp = true              ; also when it is not following you (e.g. at camp); also covers wild creatures of this kind\n"
    "\n"
    "[Abyss Heuklang]           ; the Abyss cat\n"
    "MinSecondsBetween = 0\n";

namespace {

constexpr std::uint32_t kMaxSeconds = 86400;

std::string_view trim(std::string_view s)
{
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return s;
}

bool iequals(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

bool parse_bool(std::string_view s, bool& out)
{
    for (const char* t : {"true", "1", "yes", "on"})
        if (iequals(s, t)) return out = true, true;
    for (const char* f : {"false", "0", "no", "off"})
        if (iequals(s, f)) return out = false, true;
    return false;
}

void warn(std::vector<std::string>* w, std::string text)
{
    if (w) w->push_back(std::move(text));
}

}

pcs::Settings pcs::parse_settings(std::string_view text, std::vector<std::string>* warnings)
{
    if (text.size() >= 3 && text.substr(0, 3) == "﻿") text.remove_prefix(3); // (a UTF-8 BOM some editors write)
    Settings s;
    enum class Section { None, Options, Pet, Ignored } section = Section::None;
    size_t pet = 0; // index in s.pets while in a pet section
    while (!text.empty()) {
        size_t e = text.find('\n');
        std::string_view line = text.substr(0, e);
        text.remove_prefix(e == std::string_view::npos ? text.size() : e + 1);
        if (size_t c = line.find_first_of(";#"); c != std::string_view::npos) line = line.substr(0, c);
        line = trim(line);
        if (line.empty()) continue;
        if (line.front() == '[') {
            std::string_view name = trim(line.substr(1, line.find(']') == std::string_view::npos ? line.size() - 1 : line.find(']') - 1));
            std::uint16_t species = 0;
            if (iequals(name, "Options")) {
                section = Section::Options;
            } else if (parse_species_code(name, species) && species != kNoSpecies) { // a code: [1A17]
                section = Section::Pet;
                pet = s.pets.size();
                for (size_t i = 0; i < s.pets.size(); ++i)
                    if (s.pets[i].name.empty() && s.pets[i].species == species) pet = i;
                if (pet == s.pets.size()) s.pets.push_back({species});
            } else if (parse_species_code(name, species) || name.empty() || name.size() > 64 ||
                       name.find_first_of("[]=") != std::string_view::npos) {
                section = Section::Ignored;
                warn(warnings, "[" + std::string(name) + "] is neither a creature's name nor a species code; its settings are ignored");
            } else if (is_playable_name(name)) {
                section = Section::Ignored;
                warn(warnings, "[" + std::string(name) + "] is one of your characters, not a pet; its settings are ignored");
            } else { // a name: [Baby Wyvern]
                section = Section::Pet;
                pet = s.pets.size();
                for (size_t i = 0; i < s.pets.size(); ++i)
                    if (!s.pets[i].name.empty() && same_name(s.pets[i].name, name)) pet = i;
                if (pet == s.pets.size()) s.pets.push_back({0, std::string(name)});
            }
            continue;
        }
        if (section == Section::Ignored) continue;
        size_t eq = line.find('=');
        std::string_view key = trim(line.substr(0, eq)), value = eq == std::string_view::npos ? std::string_view() : trim(line.substr(eq + 1));
        std::string where = "\"" + std::string(line) + "\"";
        if (eq == std::string_view::npos || section == Section::None) {
            warn(warnings, where + " is not a setting under a section; ignored");
            continue;
        }
        if (section == Section::Options) {
            if (!iequals(key, "Verbose")) {
                warn(warnings, where + ": unknown option; ignored");
            } else if (!parse_bool(value, s.verbose)) {
                s.verbose = false;
                warn(warnings, where + ": expected true or false; using false");
            }
            continue;
        }
        PetRule& r = s.pets[pet];
        if (iequals(key, "MinSecondsBetween")) {
            std::uint64_t v = 0;
            bool ok = !value.empty();
            for (char c : value) {
                if (!std::isdigit(static_cast<unsigned char>(c))) {
                    ok = false;
                    break;
                }
                v = std::min<std::uint64_t>(v * 10 + static_cast<std::uint64_t>(c - '0'), 1ull << 40);
            }
            if (!ok) {
                v = 0;
                warn(warnings, where + ": expected a whole number of seconds; using 0 (as the game does)");
            } else if (v > kMaxSeconds) {
                v = kMaxSeconds;
                warn(warnings, where + ": more than a day; using 86400");
            }
            r.min_ms = static_cast<std::uint32_t>(v * 1000);
        } else if (iequals(key, "Off") || iequals(key, "AtCamp")) {
            bool& b = iequals(key, "Off") ? r.off : r.at_camp;
            if (!parse_bool(value, b)) {
                b = false;
                warn(warnings, where + ": expected true or false; using false");
            }
        } else {
            warn(warnings, where + ": unknown setting; ignored");
        }
    }
    return s;
}

pcs::Settings pcs::load_or_write_settings(const std::wstring& path, std::vector<std::string>* notes)
{
    std::string text;
    const bool missing = GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES &&
                         (GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND);
    if (missing) {
        FILE* w = nullptr;
        // (exclusive create: if the file appeared meanwhile, or the attribute check misled us, it is never truncated)
        bool written = _wfopen_s(&w, path.c_str(), L"wbx") == 0 && w;
        if (written) {
            written = std::fwrite(kDefaultIni, 1, sizeof kDefaultIni - 1, w) == sizeof kDefaultIni - 1;
            written = std::fclose(w) == 0 && written;
        }
        warn(notes, written ? "PetChirpSettings.ini not found; wrote the default one"
                            : "PetChirpSettings.ini not found and could not be written; using the defaults");
        text = kDefaultIni;
    } else if (FILE* f = nullptr; _wfopen_s(&f, path.c_str(), L"rb") == 0 && f) {
        char buf[4096];
        for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
        std::fclose(f);
    } else {
        warn(notes, "PetChirpSettings.ini could not be read; using the defaults");
        text = kDefaultIni;
    }
    return parse_settings(text, notes);
}

bool pcs::append_section(const std::wstring& path, std::string_view header, std::uint16_t species)
{
    bool ends_with_newline = true; // (an empty or missing file needs none)
    if (FILE* r = nullptr; _wfopen_s(&r, path.c_str(), L"rb") == 0 && r) {
        if (std::fseek(r, -1, SEEK_END) == 0) ends_with_newline = std::fgetc(r) == '\n';
        std::fclose(r);
    }
    std::string head = "[" + std::string(header) + "]";
    head.append(head.size() < 27 ? 27 - head.size() : 1, ' '); // (comments line up at column 28, as in the default file)
    char code[8];
    std::snprintf(code, sizeof code, "%04X", species);
    const std::string block = std::string(ends_with_newline ? "" : "\n") + "\n" + head +
                              "; added by Pet Chirp Settings (species " + code + ")\n" +
                              "MinSecondsBetween = 0\nOff = false\nAtCamp = false\n";
    FILE* a = nullptr;
    if (_wfopen_s(&a, path.c_str(), L"ab") != 0 || !a) return false;
    const bool wrote = std::fwrite(block.data(), 1, block.size(), a) == block.size();
    return std::fclose(a) == 0 && wrote;
}
