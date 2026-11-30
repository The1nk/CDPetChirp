#include "test.h"

#include "policy.h"

#include <atomic>
#include <thread>
#include <vector>

static pcs::Settings wyvern_cat()
{
    pcs::Settings s;
    s.pets.push_back({0x1A17, 60000, false, true}); // Baby Wyvern: 60 s, AtCamp
    s.pets.push_back({0x19E0, 0, false, false});    // Abyss cat: as the game does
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
    s.pets.push_back({0x1A17, 60000, true, false});
    pcs::Throttle t(s);
    CHECK(t.decide(0x1A17, pcs::ActorKind::Child, 0) == pcs::Verdict::Skip);
    CHECK(t.decide(0x1A17, pcs::ActorKind::Child, 999999) == pcs::Verdict::Skip);
}

TEST(test_first_unknown_child_once)
{
    pcs::Throttle t(wyvern_cat());
    CHECK(t.first_unknown_child(0x1AD5));
    CHECK(!t.first_unknown_child(0x1AD5));
    CHECK(!t.first_unknown_child(0x1A17)); // configured: never "unknown"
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
    s.pets.push_back({0xFFFF, 60000, true, true}); // a [FFFF] section must not catch unreadable callers
    pcs::Throttle t(s);
    CHECK(t.decide(0xFFFF, pcs::ActorKind::Child, 0) == pcs::Verdict::NotOurs);
    CHECK(t.decide(0xFFFF, pcs::ActorKind::Normal, 0) == pcs::Verdict::NotOurs);
    CHECK(!t.first_unknown_child(0xFFFF)); // never suggested as "a pet called"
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
    CHECK(!t.first_unknown_child(0x0000)); // Kliff
    CHECK(!t.first_unknown_child(0x0003)); // Damiane
    CHECK(!t.first_unknown_child(0x0005)); // Oongka
    CHECK(t.first_unknown_child(0x100E));  // another follower: still reported once
}
