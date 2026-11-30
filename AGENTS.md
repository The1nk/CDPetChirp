# AGENTS.md: working on Pet Chirp Settings

A Crimson Desert ASI plugin (C++20, Windows x64) that limits how often the player's pets play their vocal calls,
per species, from `PetChirpSettings.ini`. Read `README.md` for what it does for the player. The design and its
reasoning are in `docs/superpowers/specs/2026-11-30-pet-chirp-settings-design.md`; the build plan is in
`docs/superpowers/plans/`.

## Build and test

- `build.cmd` does everything. It finds Visual Studio (2022+ with the C++ tools) through `vswhere`, then:
  1. configures and builds with CMake + Ninja into `build/`;
  2. runs the unit tests (`build\PetChirpTests.exe`);
  3. runs the offline resolve check (`build\PetChirpResolveTest.exe`) against the game exe, if it exists.

  It exits nonzero if anything fails.
- From Git Bash, run `cmd //c "C:\\git\\CDPetChirp\\build.cmd"`. A bare `build.cmd` doesn't resolve. Redirect the
  output to a file and grep it; the CMake output is long.
- Output: `build\PetChirpSettings.asi`.
- Unit tests use a tiny runner (`tests/test.h`: `TEST(name) { CHECK(expr); }`). Write the failing test first, watch
  it fail, then implement.

## Layout

| Path | What |
|---|---|
| `src/policy.*` | Pure decision logic: rules, `classify` (child / normal actor), `Throttle::decide` (one clock per species, thread-safe), `calls_allowed`. Unit-tested; no game access. |
| `src/config.*` | `.ini`: `kDefaultIni` (must match the spec's default text), a tolerant parser (warnings, never fails), write-when-missing (never overwrite). Unit-tested. |
| `src/mem.*` | Validated reads of game memory (`readable` via `VirtualQuery`, `rd`, `rp`, `writable`; asked fresh every time, never cached). |
| `src/sigs.h`, `src/addrs.*` | Hand-written resolver recipes for the seven game addresses (five for the calls, two for names) and two offsets, plus `resolve_addresses` (which also runs the name-offset witness). |
| `src/names.*` | `species_name`: the game's display name for a species code, through the getter and the name text object, with pre-checks and a last-resort SEH. |
| `src/scan.*` | Pure checks on code bytes: `count_name_witnesses`, `in_module_code`, `in_module_image`. Unit-tested. |
| `src/ini_writer.*` | The background thread that appends new creatures' sections (`append_section`) and logs them. |
| `src/voice.*` | The hook on the VoiceSound fire function. |
| `src/main.cpp` | `DllMain` (only inside `CrimsonDesert.exe`) and the init thread: log, settings, resolve, names on/off, writer thread, hook, "ready" line. |
| `src/resolver.*`, `src/game.*`, `src/log.*` | Copied from [Gear Hide Wheel](https://github.com/ralexms/CDGearHideWheel) (MIT). Keep them in sync with that repo rather than diverging. |
| `tools/resolve_test.cpp` | The offline harness (`PetChirpResolveTest`). |
| `tools/probe.cpp` | A standalone reverse-engineering probe (not built by CMake; build it with `cl` from a VS prompt): `find <pattern>`, `dump <rva> <len>`, `calls <rva>`, `riprefs <rva>`, `vtable <rtti name>`, `getters`, `inlined`. Run: `probe.exe "<path>\CrimsonDesert.exe" <command> ...`. |
| `spike/` | The throwaway spikes (v1–v4: the calls and ownership; `petchirp_names.cpp`, v5: names) that found everything below. Reference only; never install it with the real plugin (both hook the same function). |

## The game facts this depends on (2.06.00, Steam build 26949954, exe timestamp `0x6B07E5E9`)

- **The calls.** Pets' calls are `pa::ClientFrameEventVoiceSound` animation frame events. Slot 1 of that class's
  vtable is the fire function: `u32* fire(handler, u32* out, ctx, ctx, actor** actor_ref)`.
  - Every argument is a pointer.
  - It writes a u32 sound id into `*out` and returns `out`.
  - When nothing plays, the id it writes is a global, the "no sound" id. The plugin skips a call by doing exactly
    that: it writes the no-sound id to `*out` and returns `out`.
- **The caller's species.** `u16` at `*(*(actor + 0x68) + 0x20) + 0x30`. The fire function reads the same chain,
  which is how `+0x68` and `+0x20` are confirmed at start-up.
  - Baby Wyvern `1A17`, Abyss cat `19E0`.
  - Kliff `0000`, Damiane `0003`, Oongka `0005`.
- **Which creatures are the player's.** The player's summoned, following creatures are `pa::ClientChildOnlyInGameActor`
  (a vtable compare). Every other creature, including a pet resting at camp, is `pa::ClientNormalInGameActor`.
  - `ChildOnly` actors are the player's own creatures, pets and mounts, even ones not summoned: Royler `100E` and the
    Wyvern `1AD5` are the player's mounts and called in sessions where neither was out. Kliff's variants `0A8A`,
    `0A90` and `0A91` (story versions) are never added.
  - No pointer link from the player to a pet was found (two levels deep); ownership is probably by entity id.
- **Names.** Species code to creature info: the standalone getter `+3E5590` (`const u16* key`; returns
  `*(+736CF90)`, the default info, for an unknown key). The game's most-used table (`+73F2178`, 7,602 entries).
  - `info + 0x110` is a text object; its vfunc 1 `(text, 0)` returns the display name in UTF-8, in the game's language.
  - The offset has no witness in a resolved function. At start-up, `count_name_witnesses` counts the game's own
    inlined "species lookup, then name" reads (45 on 2.06.00). Names stay off unless at least 10 agree on table, default
    and offset, and none contradicts.
  - Names repeat: "Wyvern" has 4 codes, "Herspia" 32, "Kliff" 4. A name section covers them all.
  - Spike v5 looked up all codes at once and flushed a log line for each, which made a visible hitch. The plugin looks
    up one species at a time, on its first call, and caches the result.
- **Other sound events.** `ClientFrameEventSoundEvent` (fire `+7FC3A0`) carries the other sounds; the cat's
  leap-off-the-shoulder meow appears to be one. Never hook `ClientFrameEventKillSound`: its fire function (`+801050`)
  jumps into the game's protected code.
- **Other mods.** The player runs EnhancedPets. It logs first-chance faults from other plugins, which is why every
  read goes through `readable()` and never relies on SEH.

## Rules that must hold

- **Never skip on doubt.** An unreadable actor, species `0xFFFF`, an unknown vtable, an unresolved address, or an
  offset the game's code doesn't confirm (`calls_allowed`) means the call plays as the game does.
- **Only the player's pets.** A `ChildOnly` actor with a configured species, or a `Normal` actor whose species has
  `AtCamp = true`.
- **Game calls (the name lookup) only on the hook's thread**, before the original runs (safe: the fire function has no
  float arguments), at most once per species per session.
- **Section headers the mod writes read back as the same thing** (`ini_header_for`): a name that looks like a code
  (`Bee`, `Dead`), contains `[ ] ; # =` or a newline, is `Options`, or is longer than 64 bytes is written as its code.
- **Appending only**: the writer adds at the end (`ab`), after a newline if needed; earlier lines are never touched.
- **The `.ini` is never overwritten**, and a bad line never stops start-up.

## After a game update

1. Run `build.cmd`. The resolve check shows which addresses or offsets moved or went missing. The resolver also
   re-finds them at runtime (vtables by RTTI, the fire function by vtable slot plus a fingerprint, the no-sound id
   by its pattern inside the fire function), so often nothing breaks.
2. If something is missing, use `tools/probe.cpp` against the new exe:
   - `vtable ".?AVClientFrameEventVoiceSound@pa@@" 4` gives the vtable and slot 1.
   - `dump <fire rva> 0x80` shows the prologue.
   - `find "<pattern>"` checks that a pattern is still unique.
   Update the known values and patterns in `src/sigs.h` and the defaults in `src/addrs.cpp`. The harness takes its
   expected values from `sigs.h`.
3. Gear Hide Wheel's 2.06.00 update (in its repo history) shows a full re-find by hand, if the game changes more.

## Testing in game

- Install by copying `build\PetChirpSettings.asi` into
  `C:\Program Files (x86)\Steam\steamapps\common\Crimson Desert\bin64`. Check the game isn't running first
  (`tasklist | grep -i crimsondesert`).
- Set `Verbose = true` in `bin64\PetChirpSettings.ini`. `PetChirpSettings.log` then shows every configured pet's
  call as `species XXXX (following|not following (AtCamp)): played|skipped`.
- A healthy start-up ends with `ready: N pet(s) configured, calls on`.
- The player does the playing. Ask them to summon the pet, stay near it, and report back. Then read the log.
- Also check `bin64\EnhancedPets.log` for `[fault]` lines naming this plugin.

## Environment notes (this machine)

- **Shells.** Git Bash and PowerShell. Python is only the Microsoft Store stub: running `python` hangs or fails, so
  don't use it.
- **Line endings.** The sources are CRLF on disk. `sed` patterns anchored at `$` need `\r?` (or use `perl -0pi`).
- **Paths.** `cmd` blocks in `.cmd` files break on an unquoted `%VAR%` containing `(x86)`. Quote it.
- **GitHub.** The GitHub CLI is at `C:\Program Files\GitHub CLI\gh.exe`, logged in as the player's account. The repo
  is `The1nk/CDPetChirp`.
- **Related repo.** `C:\git\CDGearHideWheel` (the player's fork of Gear Hide Wheel), the source of the copied
  resolver.
