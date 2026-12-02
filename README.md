> **Archived.** Development moved to a private monorepo on 2026-12-02. This repo is no longer updated.

# Pet Chirp Settings (Crimson Desert)

Make your pets call less often, or not at all, separately for each kind of pet. Made for the Baby Wyvern, whose
screech every 8 seconds pulls focus, but every pet can have its own setting.

Status: **0.2.0.** Built for Crimson Desert 2.06.00 (Steam build 26949954).

## What it does

- **Only your pets.** A pet that follows you is always yours. A creature of the same kind out in the world is left
  alone, unless you turn on `AtCamp` for that kind of pet (see below).
- **Only calls.** Wing flaps, footsteps and every other sound play as usual.
- **Less often, or off.** Per kind of pet, a minimum number of seconds between calls; calls in between are skipped.
  Or `Off = true` for none at all.
- **At camp, too (optional).** A pet resting at your camp doesn't follow you, so the game treats it like any other
  creature. `AtCamp = true` applies the setting there as well. Because the game can't tell your resting pet from a
  wild one of the same kind, this also covers wild creatures of that kind.

## Install

**With DMM:** drop `PetChirpSettings-<version>.zip` (from the Releases page) onto DMM, or Import it. Enable
`PetChirpSettings` on the ASI Mods page, then Mount Mods. DMM puts the `.asi` in `bin64`.

**By hand:** with an ASI loader in `<Crimson Desert>/bin64` (e.g. Ultimate ASI Loader as `winmm.dll`), copy
`PetChirpSettings.asi` into `bin64`.

Then start the game. `PetChirpSettings.ini` and `PetChirpSettings.log` appear beside the `.asi`, and the log's start-up
should end with `ready: 2 pet(s) configured, calls on`.

The zip holds only the `.asi`: the mod writes its own `.ini` and adds your pets to it, so importing a newer version
never resets your settings. Your settings live in `bin64\PetChirpSettings.ini`; back it up before you uninstall.

To uninstall, delete `PetChirpSettings.asi` (or disable it in DMM). Nothing in your saves changes.

## Settings (`PetChirpSettings.ini`)

Written with these defaults on the first start (an existing file is never overwritten). Changes apply on the next game
start.

```ini
[Options]
Verbose = false            ; log every call of a configured pet (played / skipped)

[Baby Wyvern]
MinSecondsBetween = 60     ; at most one call a minute (0 = as the game does)
Off = false                ; true = never
AtCamp = true              ; also when it is not following you (e.g. at camp); also covers wild creatures of this kind

[Abyss Heuklang]           ; the Abyss cat
MinSecondsBetween = 0
```

**Sections are your creatures' names, as the game shows them.** Case and surrounding spaces don't matter, and a name
covers every kind of creature with that name. Species codes such as `[1A17]` still work, and a code section wins over
a name section for the same creature.

**Your pets and mounts add themselves.** The first time one of your own creatures calls and no section covers it, the
mod adds a section for it at the end of the file, set to play as the game does:

```ini
[Royler]                   ; added by Pet Chirp Settings (species 100E)
MinSecondsBetween = 0
Off = false
AtCamp = false
```

Change its values to quiet it, from the next game start. Nothing else in the file is ever changed. Your own
characters are never added.

**Names come in your game's language.** If you switch the game's language, name sections stop matching; species codes
keep working (the log and the added sections show each creature's code). After a game update that moves things, the
mod checks the game's own code and turns names off rather than guessing (`names: not available` in the log); code
sections keep working.

The gap is real time: after a long pause or a menu, a pet may call once right away.

## Not yet

- Volume per pet.
- Telling your resting pet from a wild one at camp (until then, `AtCamp` covers both).
- A meow the game plays as an ordinary sound effect (the cat jumping off your shoulder) is not a call and is not
  affected.
## Build

`build.cmd` (Visual Studio 2022 or later with the C++ tools): builds the plugin, runs the unit tests, and checks the
game addresses against `CrimsonDesert.exe` on disk (`PetChirpResolveTest`).

## Credits

- `src/resolver.*`, `src/game.*` and `src/log.*` come from [Gear Hide Wheel](https://github.com/ralexms/CDGearHideWheel)
  (MIT, `third_party/GearHideWheel-LICENSE.txt`), which derives in part from Outfit Manager by Strahlimeier
  (MIT, `third_party/OutfitManager-LICENSE.txt`).
- [MinHook](https://github.com/TsudaKageyu/minhook) v1.3.4 (BSD 2-Clause, `third_party/minhook/LICENSE.txt`).

## License

MIT (see `LICENSE`): use it, change it, share it. The bundled third-party code keeps its own permissive licence
(see Credits).
