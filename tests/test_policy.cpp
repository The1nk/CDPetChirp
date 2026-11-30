#include "test.h"

#include "policy.h"

#include <atomic>
#include <optional>
#include <string>
#include <thread>
#include <vector>

static pcs::Settings wyvern_cat()
{
    pcs::Settings s;
    s.pets.push_back({0x1A17, "", 60000, false, true}); // Baby Wyvern: 60 s, AtCamp
    s.pets.push_back({0x19E0, "", 0, false, false});    // Abyss cat: as the game does
    return s;
}

TEST(test_classify)
{
    CHECK(pcs::classify(0x5B237D0, 0x5B237D0, 0x5B23CE8) == pcs::ActorKind::Child);
    CHECK(pcs::classify(0x5B23CE8, 0x5B237D0, 0x5B23CE8) == pcs::ActorKind::Normal);
}

TEST(test_classify_unknown_is_other)
{
    CHECK(pcs::classify(0, 0x5B237D0, 0x5B23CE8) == pcs::ActorKind::Other);
    CHECK(pcs::classify(0x1234, 0x5B237D0, 0x5B23CE8) == pcs::ActorKind::Other);
    CHECK(pcs::classify(0x5B237D0, 0, 0) == pcs::ActorKind::Other);
}

TEST(test_not_ours)
{
    pcs::Throttle t(wyvern_cat());
    CHECK(t.decide(0x1A10, pcs::ActorKind::Child, 0) == pcs::Verdict::NotOurs);  // no rule
    CHECK(t.decide(0x19E0, pcs::ActorKind::Normal, 0) == pcs::Verdict::NotOurs); // cat: no AtCamp
    CHECK(t.decide(0x1A17, pcs::ActorKind::Other, 0) == pcs::Verdict::NotOurs);
}

TEST(test_first_call_plays_and_clock_is_per_species)
{
    pcs::Throttle t(wyvern_cat());
    CHECK(t.decide(0x1A17, pcs::ActorKind::Child, 1000) == pcs::Verdict::Play);
    CHECK(t.decide(0x1A17, pcs::ActorKind::Child, 9000) == pcs::Verdict::Skip);   // 8 s later
    CHECK(t.decide(0x1A17, pcs::ActorKind::Normal, 30000) == pcs::Verdict::Skip); // re-summoned / at camp: same clock
    CHECK(t.decide(0x1A17, pcs::ActorKind::Child, 61000) == pcs::Verdict::Play);  // 60 s after the last that played
    CHECK(t.decide(0x19E0, pcs::ActorKind::Child, 61001) == pcs::Verdict::Play);  // min 0: always
    CHECK(t.decide(0x19E0, pcs::ActorKind::Child, 61002) == pcs::Verdict::Play);
}

TEST(test_off_wins)
{
    pcs::Settings s;
    s.pets.push_back({0x1A17, "", 60000, true, false});
    pcs::Throttle t(s);
    CHECK(t.decide(0x1A17, pcs::ActorKind::Child, 0) == pcs::Verdict::Skip);
    CHECK(t.decide(0x1A17, pcs::ActorKind::Child, 999999) == pcs::Verdict::Skip);
}

TEST(test_first_unknown_child_once)
{
    pcs::Throttle t(wyvern_cat());
    CHECK(t.take_new_creature(0x1AD5, pcs::ActorKind::Child).has_value());
    CHECK(!t.take_new_creature(0x1AD5, pcs::ActorKind::Child).has_value());
    CHECK(!t.take_new_creature(0x1A17, pcs::ActorKind::Child).has_value()); // configured: never "unknown"
}

TEST(test_concurrent_decide_plays_once)
{
    pcs::Throttle t(wyvern_cat());
    std::atomic<int> played{0};
    std::vector<std::thread> th;
    for (int i = 0; i < 8; ++i)
        th.emplace_back([&] {
            for (int k = 0; k < 1000; ++k)
                if (t.decide(0x1A17, pcs::ActorKind::Child, 5000) == pcs::Verdict::Play) ++played;
        });
    for (auto& x : th) x.join();
    CHECK(played == 1);
}

TEST(test_unreadable_species_is_never_ours)
{
    pcs::Settings s = wyvern_cat();
    s.pets.push_back({0xFFFF, "", 60000, true, true}); // a [FFFF] section must not catch unreadable callers
    pcs::Throttle t(s);
    CHECK(t.decide(0xFFFF, pcs::ActorKind::Child, 0) == pcs::Verdict::NotOurs);
    CHECK(t.decide(0xFFFF, pcs::ActorKind::Normal, 0) == pcs::Verdict::NotOurs);
    CHECK(!t.take_new_creature(0xFFFF, pcs::ActorKind::Child).has_value()); // never suggested as "a pet called"
}

TEST(test_calls_only_with_confirmed_offsets)
{
    CHECK(pcs::calls_allowed(true, 2, 2));
    CHECK(!pcs::calls_allowed(true, 1, 2)); // the game's code contradicts an offset (or no witness): off
    CHECK(!pcs::calls_allowed(false, 2, 2));
}

TEST(test_playable_characters_are_never_suggested_as_pets)
{
    pcs::Throttle t(wyvern_cat());
    CHECK(!t.take_new_creature(0x0000, pcs::ActorKind::Child).has_value()); // Kliff
    CHECK(!t.take_new_creature(0x0003, pcs::ActorKind::Child).has_value()); // Damiane
    CHECK(!t.take_new_creature(0x0005, pcs::ActorKind::Child).has_value()); // Oongka
    CHECK(t.take_new_creature(0x100E, pcs::ActorKind::Child).has_value());  // another follower: still reported once
}

static std::string fake_names(std::uint16_t s)
{
    switch (s) {
    case 0x1A17: return "Baby Wyvern";
    case 0x100E: return "Royler";
    case 0x1AD5: case 0x109C: return "Wyvern";
    case 0x0000: case 0x0A8A: return "Kliff";
    case 0x0ABC: return "Bee";
    case 0x0ABD: return "Odd]Name";
    default: return "";
    }
}

TEST(test_name_rule_matches_case_and_space)
{
    pcs::Settings s;
    s.pets.push_back({0, " baby wyvern ", 60000, false, false});
    pcs::Throttle t(s, &fake_names);
    CHECK(t.decide(0x1A17, pcs::ActorKind::Child, 1000) == pcs::Verdict::Play);
    CHECK(t.decide(0x1A17, pcs::ActorKind::Child, 2000) == pcs::Verdict::Skip);
}

TEST(test_name_covers_every_code)
{
    pcs::Settings s;
    s.pets.push_back({0, "Wyvern", 0, true, true});
    pcs::Throttle t(s, &fake_names);
    CHECK(t.decide(0x1AD5, pcs::ActorKind::Child, 0) == pcs::Verdict::Skip);
    CHECK(t.decide(0x109C, pcs::ActorKind::Normal, 0) == pcs::Verdict::Skip); // AtCamp
}

TEST(test_code_rule_wins_and_blocks_add)
{
    pcs::Settings s;
    s.pets.push_back({0x1A17, "", 60000, false, false});
    s.pets.push_back({0, "Baby Wyvern", 0, true, false});
    pcs::Throttle t(s, &fake_names);
    CHECK(t.decide(0x1A17, pcs::ActorKind::Child, 0) == pcs::Verdict::Play); // the code rule (60 s), not Off
    CHECK(!t.take_new_creature(0x1A17, pcs::ActorKind::Child));
}

TEST(test_playable_never_matched_or_added)
{
    pcs::Settings s;
    s.pets.push_back({0, "Kliff", 0, true, true});
    pcs::Throttle t(s, &fake_names);
    CHECK(t.decide(0x0000, pcs::ActorKind::Child, 0) == pcs::Verdict::NotOurs);
    CHECK(!t.take_new_creature(0x0A8A, pcs::ActorKind::Child));
}

TEST(test_take_new_creature_once_per_header)
{
    pcs::Throttle t(pcs::Settings{}, &fake_names);
    CHECK(t.take_new_creature(0x100E, pcs::ActorKind::Child) == std::optional<std::string>("Royler"));
    CHECK(!t.take_new_creature(0x100E, pcs::ActorKind::Child));
    CHECK(t.take_new_creature(0x1AD5, pcs::ActorKind::Child) == std::optional<std::string>("Wyvern"));
    CHECK(!t.take_new_creature(0x109C, pcs::ActorKind::Child)); // same name: added once
    CHECK(!t.take_new_creature(0x1234, pcs::ActorKind::Normal)); // not the player's
}

TEST(test_header_falls_back_to_code)
{
    CHECK(pcs::ini_header_for(0x100E, "Royler") == "Royler");
    CHECK(pcs::ini_header_for(0x0ABC, "Bee") == "0ABC");
    CHECK(pcs::ini_header_for(0x0ABD, "Odd]Name") == "0ABD");
    CHECK(pcs::ini_header_for(0x0ABE, "options") == "0ABE");
    CHECK(pcs::ini_header_for(0x0ABF, "") == "0ABF");
    CHECK(pcs::ini_header_for(0x0AC0, std::string(65, 'a')) == "0AC0");
}

TEST(test_name_lookup_cached)
{
    static int calls = 0;
    pcs::Throttle t(pcs::Settings{}, [](std::uint16_t) -> std::string {
        ++calls;
        return "Royler";
    });
    t.decide(0x100E, pcs::ActorKind::Child, 0);
    t.decide(0x100E, pcs::ActorKind::Child, 1);
    t.name_of(0x100E);
    CHECK(calls == 1);
    t.decide(0x2222, pcs::ActorKind::Normal, 0); // a normal actor with no AtCamp name rule: no lookup
    CHECK(calls == 1);
}

TEST(test_kliff_variants_never_added_without_names)
{
    pcs::Throttle t(pcs::Settings{}, [](std::uint16_t) { return std::string(); }); // names unavailable
    CHECK(!t.take_new_creature(0x0A8A, pcs::ActorKind::Child));
    CHECK(!t.take_new_creature(0x0A90, pcs::ActorKind::Child));
    CHECK(!t.take_new_creature(0x0A91, pcs::ActorKind::Child));
    CHECK(t.take_new_creature(0x100E, pcs::ActorKind::Child) == std::optional<std::string>("100E"));
}
