#include "test.h"

#include "config.h"

#include <windows.h>
#include <cstdio>
#include <string>

static const pcs::PetRule* find_rule(const pcs::Settings& s, std::uint16_t species)
{
    for (const auto& r : s.pets)
        if (r.name.empty() && r.species == species) return &r;
    return nullptr;
}

static const pcs::PetRule* find_named(const pcs::Settings& s, const char* name)
{
    for (const auto& r : s.pets)
        if (r.name == name) return &r;
    return nullptr;
}

TEST(test_default_ini_parses_to_spec_defaults)
{
    std::vector<std::string> w;
    auto s = pcs::parse_settings(pcs::kDefaultIni, &w);
    CHECK(w.empty());
    CHECK(!s.verbose);
    CHECK(s.pets.size() == 2);
    auto* wy = find_named(s, "Baby Wyvern");
    CHECK(wy && wy->min_ms == 60000 && !wy->off && wy->at_camp);
    auto* cat = find_named(s, "Abyss Heuklang");
    CHECK(cat && cat->min_ms == 0 && !cat->off && !cat->at_camp);
}

TEST(test_parse_section_spellings)
{
    std::vector<std::string> w;
    auto s = pcs::parse_settings("[1a17]\nOff=true\n[ 0x19E0 ] ; cat\nAtCamp = yes # here\n[Kitty]\nOff=true\n[Options2=]\nOff=true\n", &w);
    CHECK(find_rule(s, 0x1A17) && find_rule(s, 0x1A17)->off);
    CHECK(find_rule(s, 0x19E0) && find_rule(s, 0x19E0)->at_camp);
    CHECK(find_named(s, "Kitty") && find_named(s, "Kitty")->off); // a name section now
    CHECK(s.pets.size() == 3);
    CHECK(w.size() == 1); // [Options2=]
}

TEST(test_parse_bad_values)
{
    std::vector<std::string> w;
    auto s = pcs::parse_settings("[1A17]\nMinSecondsBetween = -5\n[19E0]\nMinSecondsBetween = abc\n[1AD5]\n"
                                 "MinSecondsBetween = 999999999\nOff = maybe\nColour = red\n",
                                 &w);
    CHECK(find_rule(s, 0x1A17) && find_rule(s, 0x1A17)->min_ms == 0);
    CHECK(find_rule(s, 0x19E0) && find_rule(s, 0x19E0)->min_ms == 0);
    CHECK(find_rule(s, 0x1AD5) && find_rule(s, 0x1AD5)->min_ms == 86400000);
    CHECK(find_rule(s, 0x1AD5) && !find_rule(s, 0x1AD5)->off);
    CHECK(w.size() == 5); // -5, abc, clamp, maybe, Colour
}

TEST(test_later_section_overrides)
{
    auto s = pcs::parse_settings("[1A17]\nMinSecondsBetween=10\n[1A17]\nMinSecondsBetween=20\n", nullptr);
    CHECK(s.pets.size() == 1 && s.pets[0].min_ms == 20000);
}

static std::string read_all(const std::wstring& path)
{
    std::string t;
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return t;
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) t.append(buf, n);
    std::fclose(f);
    return t;
}

TEST(test_load_or_write)
{
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + L"PetChirpTest" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring ini = dir + L"\\PetChirpSettings.ini";
    DeleteFileW(ini.c_str());

    std::vector<std::string> notes;
    auto first = pcs::load_or_write_settings(ini, &notes);
    CHECK(read_all(ini) == pcs::kDefaultIni); // written when missing
    CHECK(notes.size() == 1);
    CHECK(first.pets.size() == 2);

    notes.clear();
    auto second = pcs::load_or_write_settings(ini, &notes);
    CHECK(second.pets.size() == 2 && notes.empty()); // read back, not written again

    FILE* f = nullptr;
    _wfopen_s(&f, ini.c_str(), L"wb");
    if (f) {
        std::fputs("[1A17]\nOff=true\n", f);
        std::fclose(f);
    }
    auto third = pcs::load_or_write_settings(ini, nullptr);
    CHECK(third.pets.size() == 1 && third.pets[0].off);
    CHECK(read_all(ini) == "[1A17]\nOff=true\n"); // never overwritten

    DeleteFileW(ini.c_str());
    RemoveDirectoryW(dir.c_str());
}

TEST(test_bom_is_ignored)
{
    std::vector<std::string> w;
    auto s = pcs::parse_settings("\xEF\xBB\xBF[1A17]\r\nOff=true\r\n", &w);
    CHECK(w.empty());
    CHECK(find_rule(s, 0x1A17) && find_rule(s, 0x1A17)->off);
}

TEST(test_ffff_section_is_rejected)
{
    std::vector<std::string> w;
    auto s = pcs::parse_settings("[FFFF]\nOff=true\n", &w);
    CHECK(s.pets.empty());
    CHECK(w.size() == 1);
}

TEST(test_parse_more_odd_lines)
{
    std::vector<std::string> w;
    auto s = pcs::parse_settings("[Options]\nVerbose = sure\n[1A17\nMinSecondsBetween =\nOff = TRUE\n[19E0]\r\nAtCamp=1\r\n", &w);
    CHECK(!s.verbose);                                                     // "sure": false, warned
    CHECK(find_rule(s, 0x1A17) && find_rule(s, 0x1A17)->min_ms == 0);      // empty value: 0, warned
    CHECK(find_rule(s, 0x1A17) && find_rule(s, 0x1A17)->off);              // header without ']' still names it
    CHECK(find_rule(s, 0x19E0) && find_rule(s, 0x19E0)->at_camp);          // CRLF lines
    CHECK(w.size() == 2);
}

TEST(test_name_sections)
{
    std::vector<std::string> w;
    auto s = pcs::parse_settings("[Baby Wyvern]\nOff=true\n[baby wyvern]\nAtCamp=true\n[Kliff]\nOff=true\n", &w);
    CHECK(s.pets.size() == 1);
    CHECK(find_named(s, "Baby Wyvern") && find_named(s, "Baby Wyvern")->off && find_named(s, "Baby Wyvern")->at_camp);
    CHECK(w.size() == 1); // [Kliff]
}

static std::wstring temp_ini(const wchar_t* tag)
{
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    return std::wstring(tmp) + L"PetChirpAppend" + tag + std::to_wstring(GetCurrentProcessId()) + L".ini";
}

static void write_all(const std::wstring& path, const char* text)
{
    FILE* f = nullptr;
    _wfopen_s(&f, path.c_str(), L"wb");
    if (f) {
        std::fputs(text, f);
        std::fclose(f);
    }
}

static const char kRoylerBlock[] = "\n[Royler]                   ; added by Pet Chirp Settings (species 100E)\n"
                                   "MinSecondsBetween = 0\nOff = false\nAtCamp = false\n";

TEST(test_append_section)
{
    const std::wstring ini = temp_ini(L"a");
    write_all(ini, "[1A17]\nOff=true\n");
    CHECK(pcs::append_section(ini, "Royler", 0x100E));
    CHECK(read_all(ini) == std::string("[1A17]\nOff=true\n") + kRoylerBlock);
    auto s = pcs::parse_settings(read_all(ini), nullptr);
    CHECK(find_named(s, "Royler") && find_named(s, "Royler")->min_ms == 0);
    DeleteFileW(ini.c_str());
}

TEST(test_append_adds_missing_newline)
{
    const std::wstring ini = temp_ini(L"b");
    write_all(ini, "[1A17]\nOff=true");
    CHECK(pcs::append_section(ini, "Royler", 0x100E));
    CHECK(read_all(ini) == std::string("[1A17]\nOff=true\n") + kRoylerBlock);
    DeleteFileW(ini.c_str());
}
