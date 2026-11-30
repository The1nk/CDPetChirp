# Pet Chirp Settings Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An ASI plugin for Crimson Desert that limits how often each of the player's pets may call (minimum gap per species, or off), configured in `PetChirpSettings.ini`.

**Architecture:** Hook the game's `ClientFrameEventVoiceSound` fire function (vtable slot 1). On each call, read the calling actor's species and class. If it's the player's pet (a child actor, or a normal actor of a species with `AtCamp`) and its rule says skip, do what the game does when no sound plays: write the game's "no sound" id into `*a2` and return `a2`. Otherwise call the original. The decision logic is a pure, unit-tested module (`policy`). Game addresses come from Gear Hide Wheel's resolver with hand-written recipes, checked by an offline harness against the exe on disk.

**Tech Stack:** C++20, MSVC (VS 2022/2026 via vswhere), CMake + Ninja, MinHook v1.3.4 (vendored), Windows API only.

**Spec:** `docs/superpowers/specs/2026-11-30-pet-chirp-settings-design.md`

## Global Constraints

- Game build: CrimsonDesert 2.06.00, Steam build 26949954, exe timestamp `0x6B07E5E9`, exe at `C:\Program Files (x86)\Steam\steamapps\common\Crimson Desert\bin64\CrimsonDesert.exe`.
- File names beside the `.asi`: `PetChirpSettings.asi`, `PetChirpSettings.ini`, `PetChirpSettings.log`, `PetChirpSettings.cache`.
- Calls only: hook `ClientFrameEventVoiceSound` only. Never hook `ClientFrameEventKillSound` (`+801050`, jumps into protected code). `ClientFrameEventSoundEvent` isn't needed in v1.
- The player's pets only: a `ClientChildOnlyInGameActor` with a configured species, or a `ClientNormalInGameActor` whose species has `AtCamp = true`. Anything else always plays as the game does.
- On any doubt (unreadable actor, unknown species, unresolved address), play as the game does. Never skip on doubt.
- Validate memory before reading it (`VirtualQuery`-based `readable()`). Never rely on SEH to survive a read.
- The hook only does integer work before calling the original (every fire argument is a pointer).
- The gap clock is real time (`GetTickCount64`), one clock per species across its actors. `Off = true` wins over `MinSecondsBetween`.
- A missing `.ini` is written with the default text; an existing one is never overwritten.
- MinHook from `C:\git\CDGearHideWheel\third_party\minhook` (copied into this repo, v1.3.4, its licence kept).
- Commits end with the session's attribution lines.

## Review Focus

1. **Malformed `.ini` values** (`MinSecondsBetween = -5`, `= abc`, `= 999999999`, `Off = maybe`): the value falls back to its default (0 / false), is clamped to 86400 s, and is reported in the log. The plugin must never fail to start over a bad line. Test: `test_parse_bad_values` (Task 2).
2. **Section header spelling** (`[1a17]`, `[0x1A17]`, `[ 1A17 ]`, trailing comments): these all mean species `0x1A17`. A non-hex header other than `[Options]` is ignored with a warning. Test: `test_parse_section_spellings` (Task 2).
3. **The first call after start or after a re-summon** plays (there's no previous call to measure from), and a re-summon (new actor, same species) doesn't reset the clock. Test: `test_first_call_plays_and_clock_is_per_species` (Task 1).
4. **Calls from several threads at once** (frame events run on worker threads): within one gap exactly one call plays. Test: `test_concurrent_decide_plays_once` (Task 1).
5. **An actor that isn't a pet, or is unreadable** (null actor, unknown vtable, species `0xFFFF`): it plays and is never logged as a pet. Tests: `test_classify_unknown_is_other` (Task 1), and the hook's doubt paths are covered in the in-game check (Task 5).

---

## File Structure

| File | Responsibility |
|---|---|
| `CMakeLists.txt` | Targets: `PetChirpSettings` (.asi), `PetChirpTests` (unit tests), `PetChirpResolveTest` (offline harness) |
| `build.cmd` | vswhere → vcvars64 → CMake/Ninja: build all targets, run `PetChirpTests` |
| `src/policy.h/.cpp` | Pure logic: `Settings`, `PetRule`, `ActorKind`, `classify`, `Throttle` |
| `src/config.h/.cpp` | `.ini` text: default text, parser, load-or-write |
| `src/mem.h/.cpp` | Validated reads: `readable`, `rd`, `rp` |
| `src/log.h/.cpp` | Copy of Gear Hide Wheel's log (`LOG(...)`) |
| `src/game.h/.cpp` | Copy of Gear Hide Wheel's `game::main_module` and friends |
| `src/resolver.h/.cpp` | Copy of Gear Hide Wheel's resolver (cache header renamed) |
| `src/addrs.h/.cpp`, `src/sigs.h` | Recipes, offsets, `resolve_addresses()` |
| `src/voice.h/.cpp` | The fire hook: actor → species/kind → `Throttle` → play or skip |
| `src/main.cpp` | `DllMain`, init thread: log, settings, resolve, install, "ready" line |
| `tests/test_main.cpp`, `tests/test_policy.cpp`, `tests/test_config.cpp` | Tiny assert runner and the unit tests |
| `tools/resolve_test.cpp` | Offline harness (adapted from the existing copy) |
| `third_party/minhook/` | Vendored MinHook |
| `README.md` | Install, settings, how to find a new pet's code |

---

### Task 1: Project skeleton and the throttle policy

**Files:**
- Create: `CMakeLists.txt`, `build.cmd`, `src/policy.h`, `src/policy.cpp`, `tests/test_main.cpp`, `tests/test_policy.cpp`

**Interfaces:**
- Produces (namespace `pcs`, `src/policy.h`):
  - `struct PetRule { std::uint16_t species; std::uint32_t min_ms = 0; bool off = false; bool at_camp = false; };`
  - `struct Settings { std::vector<PetRule> pets; bool verbose = false; };`
  - `enum class ActorKind : std::uint8_t { Child, Normal, Other };`
  - `enum class Verdict : std::uint8_t { Play, Skip, NotOurs };`
  - `ActorKind classify(std::uint64_t actor_vtable, std::uint64_t child_vtable, std::uint64_t normal_vtable);`: `Other` when `actor_vtable` is 0 or matches neither (and when a known vtable is 0).
  - `class Throttle { public: explicit Throttle(Settings s); Verdict decide(std::uint16_t species, ActorKind kind, std::uint64_t now_ms); bool first_unknown_child(std::uint16_t species); const Settings& settings() const; };`
    - `decide`: no rule for the species → `NotOurs`. `Child` → ours. `Normal` with `at_camp` → ours. Otherwise `NotOurs`. Ours: `off` → `Skip`; `min_ms == 0` → `Play`; no call has played yet for this species → `Play` and record `now_ms`; `now_ms - last >= min_ms` → `Play` and record; else `Skip`. Thread-safe (one `std::mutex`).
    - `first_unknown_child`: true the first time per session it's asked about a species with no rule, false afterwards (for the discovery log line).
  - Test runner (`tests/test_main.cpp`): `CHECK(expr)` and `TEST(name)` macros that self-register. `main` runs all tests, prints `name: ok` / `name: FAILED at file:line (expr)`, and returns the number of failures.

- [ ] **Step 1: Write the skeleton**: `CMakeLists.txt` with the C++20/MSVC settings of `C:\git\CDGearHideWheel\CMakeLists.txt` (static runtime, `/W4 /permissive- /utf-8`, `UNICODE`, `NOMINMAX`, `WIN32_LEAN_AND_MEAN`) and a `PetChirpTests` executable target from `tests/*.cpp` + `src/policy.cpp`. Write `build.cmd` modelled on Gear Hide Wheel's: find VS with vswhere (`-requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64`), configure into `build/`, `cmake --build build`, then run `build\PetChirpTests.exe` and fail if it returns nonzero. Write the runner in `tests/test_main.cpp`.

- [ ] **Step 2: Write the failing tests** in `tests/test_policy.cpp`:

```cpp
static pcs::Settings wyvern_cat() {
    pcs::Settings s;
    s.pets.push_back({0x1A17, 60000, false, true});  // Baby Wyvern: 60 s, AtCamp
    s.pets.push_back({0x19E0, 0, false, false});     // Abyss cat: as the game does
    return s;
}
TEST(test_classify) {
    CHECK(pcs::classify(0x5B237D0, 0x5B237D0, 0x5B23CE8) == pcs::ActorKind::Child);
    CHECK(pcs::classify(0x5B23CE8, 0x5B237D0, 0x5B23CE8) == pcs::ActorKind::Normal);
}
TEST(test_classify_unknown_is_other) {
    CHECK(pcs::classify(0, 0x5B237D0, 0x5B23CE8) == pcs::ActorKind::Other);
    CHECK(pcs::classify(0x1234, 0x5B237D0, 0x5B23CE8) == pcs::ActorKind::Other);
    CHECK(pcs::classify(0x5B237D0, 0, 0) == pcs::ActorKind::Other);
}
TEST(test_not_ours) {
    pcs::Throttle t(wyvern_cat());
    CHECK(t.decide(0x1A10, pcs::ActorKind::Child, 0) == pcs::Verdict::NotOurs);   // no rule
    CHECK(t.decide(0x19E0, pcs::ActorKind::Normal, 0) == pcs::Verdict::NotOurs);  // cat: no AtCamp
    CHECK(t.decide(0x1A17, pcs::ActorKind::Other, 0) == pcs::Verdict::NotOurs);
}
TEST(test_first_call_plays_and_clock_is_per_species) {
    pcs::Throttle t(wyvern_cat());
    CHECK(t.decide(0x1A17, pcs::ActorKind::Child, 1000) == pcs::Verdict::Play);
    CHECK(t.decide(0x1A17, pcs::ActorKind::Child, 9000) == pcs::Verdict::Skip);    // 8 s later
    CHECK(t.decide(0x1A17, pcs::ActorKind::Normal, 30000) == pcs::Verdict::Skip);  // re-summoned / at camp: same clock
    CHECK(t.decide(0x1A17, pcs::ActorKind::Child, 61000) == pcs::Verdict::Play);   // 60 s after the last that played
    CHECK(t.decide(0x19E0, pcs::ActorKind::Child, 61001) == pcs::Verdict::Play);   // min 0: always
    CHECK(t.decide(0x19E0, pcs::ActorKind::Child, 61002) == pcs::Verdict::Play);
}
TEST(test_off_wins) {
    pcs::Settings s;
    s.pets.push_back({0x1A17, 60000, true, false});
    pcs::Throttle t(s);
    CHECK(t.decide(0x1A17, pcs::ActorKind::Child, 0) == pcs::Verdict::Skip);
    CHECK(t.decide(0x1A17, pcs::ActorKind::Child, 999999) == pcs::Verdict::Skip);
}
TEST(test_first_unknown_child_once) {
    pcs::Throttle t(wyvern_cat());
    CHECK(t.first_unknown_child(0x1AD5));
    CHECK(!t.first_unknown_child(0x1AD5));
    CHECK(!t.first_unknown_child(0x1A17));  // configured: never "unknown"
}
TEST(test_concurrent_decide_plays_once) {
    pcs::Throttle t(wyvern_cat());
    std::atomic<int> played{0};
    std::vector<std::thread> th;
    for (int i = 0; i < 8; ++i)
        th.emplace_back([&] { for (int k = 0; k < 1000; ++k) if (t.decide(0x1A17, pcs::ActorKind::Child, 5000) == pcs::Verdict::Play) ++played; });
    for (auto& x : th) x.join();
    CHECK(played == 1);
}
```

- [ ] **Step 3: Run to verify they fail**: Run: `build.cmd`. Expected: the build fails (no `policy.h` symbols) or the tests report FAILED.

- [ ] **Step 4: Implement** `classify` and `Throttle` in `src/policy.cpp` as the Interfaces block says (rules in a `std::unordered_map<uint16_t, PetRule>`; last-played times in a second map; a `std::unordered_set` for reported unknowns).

- [ ] **Step 5: Run to verify they pass**: Run: `build.cmd`. Expected: every test line ends `: ok`, and the script exits 0.

- [ ] **Step 6: Commit**: `git add CMakeLists.txt build.cmd src/policy.* tests/` and commit "Throttle policy and test runner".

---

### Task 2: Settings file

**Files:**
- Create: `src/config.h`, `src/config.cpp`, `tests/test_config.cpp`
- Modify: `CMakeLists.txt` (add `src/config.cpp` to `PetChirpTests`)

**Interfaces:**
- Consumes: `pcs::Settings`, `pcs::PetRule` (Task 1).
- Produces (namespace `pcs`, `src/config.h`):
  - `extern const char kDefaultIni[];`: exactly the `.ini` block of the spec's "Settings" section.
  - `Settings parse_settings(std::string_view text, std::vector<std::string>* warnings);`
    - Sections: `[Options]` (key `Verbose`). Otherwise a hex species: case-insensitive, optional `0x`, surrounding spaces allowed, 1–4 hex digits. Any other header: one warning, and its keys are ignored.
    - Keys (case-insensitive, `key = value`, spaces trimmed, `;` or `#` starts a comment anywhere on the line): `MinSecondsBetween` (non-negative integer seconds → `min_ms`; invalid → 0 plus a warning; above 86400 → 86400 plus a warning), `Off`, `AtCamp`, `Verbose` (`true/false/1/0/yes/no/on/off`; invalid → false plus a warning). An unknown key: one warning.
    - The same species twice: the later lines override, and the rule appears once.
  - `Settings load_or_write_settings(const std::wstring& path, std::vector<std::string>* notes);`: reads the file if it exists. Otherwise writes `kDefaultIni` there (one note: written) and parses `kDefaultIni`. If writing fails: one note, and the defaults are used. Never overwrites.

- [ ] **Step 1: Write the failing tests** in `tests/test_config.cpp`:

```cpp
TEST(test_default_ini_parses_to_spec_defaults) {
    std::vector<std::string> w;
    auto s = pcs::parse_settings(pcs::kDefaultIni, &w);
    CHECK(w.empty());
    CHECK(!s.verbose);
    CHECK(s.pets.size() == 2);
    // wyvern
    auto* wy = find_rule(s, 0x1A17);  // test-local helper
    CHECK(wy && wy->min_ms == 60000 && !wy->off && wy->at_camp);
    auto* cat = find_rule(s, 0x19E0);
    CHECK(cat && cat->min_ms == 0 && !cat->off && !cat->at_camp);
}
TEST(test_parse_section_spellings) {
    std::vector<std::string> w;
    auto s = pcs::parse_settings("[1a17]\nOff=true\n[ 0x19E0 ] ; cat\nAtCamp = yes # here\n[Kitty]\nOff=true\n", &w);
    CHECK(find_rule(s, 0x1A17) && find_rule(s, 0x1A17)->off);
    CHECK(find_rule(s, 0x19E0) && find_rule(s, 0x19E0)->at_camp);
    CHECK(s.pets.size() == 2);
    CHECK(w.size() == 1);  // [Kitty]
}
TEST(test_parse_bad_values) {
    std::vector<std::string> w;
    auto s = pcs::parse_settings("[1A17]\nMinSecondsBetween = -5\n[19E0]\nMinSecondsBetween = abc\n[1AD5]\nMinSecondsBetween = 999999999\nOff = maybe\nColour = red\n", &w);
    CHECK(find_rule(s, 0x1A17)->min_ms == 0);
    CHECK(find_rule(s, 0x19E0)->min_ms == 0);
    CHECK(find_rule(s, 0x1AD5)->min_ms == 86400000);
    CHECK(!find_rule(s, 0x1AD5)->off);
    CHECK(w.size() == 5);  // -5, abc, clamp, maybe, Colour
}
TEST(test_later_section_overrides) {
    auto s = pcs::parse_settings("[1A17]\nMinSecondsBetween=10\n[1A17]\nMinSecondsBetween=20\n", nullptr);
    CHECK(s.pets.size() == 1 && s.pets[0].min_ms == 20000);
}
TEST(test_load_or_write) {
    // a fresh temp dir (GetTempPathW + a unique name); a missing file is written with kDefaultIni and parsed
    // a second call reads the written file; after the test edits it to "[1A17]\nOff=true\n", a third call sees off == true
    // and the file still holds the edit (never overwritten)
}
```

`test_load_or_write` uses a temp directory it creates and removes. Its three assertions are spelled out in the comment above: the file is written equal to `kDefaultIni`, the second call parses identically, and the edit survives the third call.

- [ ] **Step 2: Run to verify they fail**: Run: `build.cmd`. Expected: build errors or FAILED lines for the new tests.

- [ ] **Step 3: Implement** `kDefaultIni`, `parse_settings` and `load_or_write_settings` in `src/config.cpp` (line-based parser over `std::string_view`; `_wfopen_s` with `rb` / `wb`, as Gear Hide Wheel's `config.cpp` does).

- [ ] **Step 4: Run to verify they pass**: Run: `build.cmd`. Expected: all tests `: ok`.

- [ ] **Step 5: Commit**: "Settings file: defaults, parser, write when missing".

---

### Task 3: Game addresses and the offline harness

**Files:**
- Create: `src/mem.h`, `src/mem.cpp`, `src/addrs.h`, `src/addrs.cpp`, `src/sigs.h`
- Copy from `C:\git\CDGearHideWheel\src`: `log.h/.cpp`, `game.h/.cpp`, `resolver.h/.cpp` (in `resolver.cpp` set `kCacheHeader` to `"PetChirpSettings address cache v1"`). Copy `third_party/minhook/` wholesale.
- Modify: `tools/resolve_test.cpp` (adapt to this repo), `CMakeLists.txt` (target `PetChirpResolveTest`)

**Interfaces:**
- Produces (namespace `pcs`):
  - `src/mem.h`: `bool readable(std::uint64_t p, std::size_t n);` (as the spike's: `VirtualQuery`, committed, readable protection, no guard, whole range in one region, cached per thread), `bool rd(std::uint64_t p, void* out, std::size_t n);`, `std::uint64_t rp(std::uint64_t p);` (0 if unreadable), plus `template <class T> bool rd(std::uint64_t p, T& out)`.
  - `src/addrs.h`: `extern std::uint64_t g_base, kRvaVoiceSoundVt, kRvaChildActorVt, kRvaNormalActorVt, kRvaVoiceFire, kRvaNoSoundId, kOffActorComp, kOffCompStatus, kOffStatusSpecies;` and `bool resolve_addresses(const std::wstring& cache_path, bool search_only);`, which returns true when all five `kRva*` resolved. Unresolved ones are 0.
  - Values on this build (the recipes' known addresses): `kRvaVoiceSoundVt = 0x5B230E0` (Vtable, RTTI `.?AVClientFrameEventVoiceSound@pa@@`), `kRvaChildActorVt = 0x5B237D0` (Vtable, `.?AVClientChildOnlyInGameActor@pa@@`), `kRvaNormalActorVt = 0x5B23CE8` (Vtable, `.?AVClientNormalInGameActor@pa@@`), `kRvaVoiceFire = 0x800A10` (Func, slot 1 of the VoiceSound vtable, `check` = `"48 8B C4 48 89 58 08 48 89 70 18 48 89 78 20 48 89 50 10 55 41 54 41 55 41 56 41 57 48 8D 6C 24 80 48 81 EC 80 01 00 00"`, not unique, so it's a fingerprint, not a pattern), `kRvaNoSoundId = 0x737BC10` (Data: Within the fire function, pattern `"8B 05 ?? ?? ?? ?? 41 89 07 49 8B C7"`, operand 2, end 6, nth 0, known site `0x800FDA`).
  - Offsets: `kOffActorComp = 0x68`, `kOffCompStatus = 0x20`, both read from the witness `"4C 8B 27 49 8B 44 24 68 48 8B 48 20"` in the fire function (disp 1 byte at offset 7 and offset 11; unique in the exe). `kOffStatusSpecies = 0x30` has no witness (as in Gear Hide Wheel).
  - `PetChirpResolveTest.exe <exe path>`: maps the exe as an image, runs `resolve_addresses(L"", true)` (search only), prints each recipe's line, and exits 0 only if all five resolved to the known values above and both offsets read 0x68 / 0x20.

- [ ] **Step 1: Write the failing check**: adapt `tools/resolve_test.cpp` to call `pcs::resolve_addresses` and to compare against the known values above. Add the `PetChirpResolveTest` target. Add to `build.cmd`: after the unit tests, run `build\PetChirpResolveTest.exe "<exe path>"`, but skip with a note when the exe doesn't exist.

- [ ] **Step 2: Run to verify it fails**: Run: `build.cmd`. Expected: link errors (`resolve_addresses` undefined) or a nonzero exit.

- [ ] **Step 3: Implement** `mem.*`, `sigs.h` (five recipes in the resolver's `Recipe` / `Alt` / `Offset` / `OffAnchor` form, see `C:\git\CDGearHideWheel\src\sigs.h` for the shape) and `addrs.cpp` (variables, `kRecipeVars`, `resolve_addresses`). In search-only mode, `resolve` is called with `ignore_known = true`.

- [ ] **Step 4: Run to verify it passes**: Run: `build.cmd`. Expected: unit tests ok, and the harness prints five `found` lines (`5/5 addresses … found by search`), the offsets unchanged, and exit 0.

- [ ] **Step 5: Commit**: "Game addresses: recipes, validated reads, offline harness".

---

### Task 4: The voice hook and the plugin

**Files:**
- Create: `src/voice.h`, `src/voice.cpp`, `src/main.cpp`
- Modify: `CMakeLists.txt` (target `PetChirpSettings`, SHARED, suffix `.asi`, links `minhook`)

**Interfaces:**
- Consumes: `pcs::Throttle`, `classify`, `Verdict` (Task 1), `load_or_write_settings` (Task 2), `resolve_addresses`, `rp`, `rd`, the `kRva*` / `kOff*` variables (Task 3).
- Produces:
  - `bool install_voice(pcs::Throttle* throttle);`: hooks `g_base + kRvaVoiceFire` with MinHook. Returns false (and logs) if any `kRva*` is 0 or the hook fails.
  - The hook: `std::uint64_t __fastcall voice_fire_hook(std::uint64_t handler, std::uint64_t out, std::uint64_t a3, std::uint64_t a4, std::uint64_t actor_ref, std::uint64_t a6, std::uint64_t a7, std::uint64_t a8, std::uint64_t a9, std::uint64_t a10)`.
    1. `actor = rp(actor_ref)`. Species = `u16` at `rp(rp(actor + kOffActorComp) + kOffCompStatus) + kOffStatusSpecies`. Kind = `classify(rp(actor), g_base + kRvaChildActorVt, g_base + kRvaNormalActorVt)`. If any read fails, call the original.
    2. `throttle->decide(species, kind, GetTickCount64())`.
    3. `Skip`: if `readable(out, 4)` and the no-sound id reads, write it (`u32` from `g_base + kRvaNoSoundId`) to `*(u32*)out` and return `out`. Otherwise call the original.
    4. `NotOurs` with `kind == Child` and `first_unknown_child(species)`: log once `"a pet called: species %04X (following you). Add [%04X] to PetChirpSettings.ini to set it."`.
    5. When `settings().verbose`: log `"species %04X (%s): %s"` (child / at camp, played / skipped) for configured species.
  - `main.cpp`: DllMain (only inside `CrimsonDesert.exe`), init thread. Open `PetChirpSettings.log`, log `"Pet Chirp Settings 0.1.0 started"`, load or write the `.ini` (log each note and warning), set `g_base = game::main_module().base`, `resolve_addresses(cache, false)`, `install_voice`, then log `"ready: %zu pet(s) configured, calls %s"` (`on` / `OFF`).

- [ ] **Step 1: Write** `voice.cpp`, `main.cpp` and the `PetChirpSettings` target.

- [ ] **Step 2: Build**: Run: `build.cmd`. Expected: `build\PetChirpSettings.asi` exists, and unit tests and harness pass as before.

- [ ] **Step 3: Commit**: "Voice hook and plugin entry".

---

### Task 5: In-game check and README

**Files:**
- Create: `README.md`
- Remove from the game folder: `bin64\PetChirpSpike.asi` (the spike would hook the same function twice).

- [ ] **Step 1: Install**: delete `bin64\PetChirpSpike.asi`, and copy `build\PetChirpSettings.asi` into `bin64`. No `.ini` yet: the first start must write it.
- [ ] **Step 2: The player runs the game.** Check `bin64\PetChirpSettings.log`. It must show:
  - `PetChirpSettings.ini` written
  - five addresses resolved
  - `ready: 2 pet(s) configured, calls on`
  - for the wyvern following: with `Verbose = true` (set by the player for this run), one `played` and then `skipped` lines 8 s apart until 60 s have passed
  - the wyvern keeps animating normally while its calls are skipped
  - at camp: `at camp` lines, skipped the same way
  - the cat: `played` every time
  - townsfolk and other creatures: no lines
  - `EnhancedPets.log`: no `[fault]` lines naming `PetChirpSettings.asi`
- [ ] **Step 3: Write `README.md`**: what it does, install (by hand / DMM, like Gear Hide Wheel's), the `.ini` keys, how to find a new pet's code ("a pet called: species …"), and `AtCamp`'s side effect on wild creatures of that species.
- [ ] **Step 4: Commit**: "README; checked in game".
