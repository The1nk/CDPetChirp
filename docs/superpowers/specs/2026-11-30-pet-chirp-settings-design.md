# Pet Chirp Settings: design

Crimson Desert ASI mod. Status: design, approved approach; v1 scope below.

## Why

The player's favourite pet, the Baby Wyvern, screeches every 8 seconds while it follows them (and at camp). The
sound is high-pitched and pulls focus, and the game has no setting to make it rarer or mute it. The player wants to
keep the pet and lose the noise. There are many pets, so each kind of pet gets its own setting.

## Goals (v1)

- Per kind of pet (species): limit how often its **calls** play, as a minimum gap in seconds, or turn them off.
- Calls only: the pet's vocal calls. Wing flaps, footsteps, landing thumps and every other sound play as normal.
- **The player's pets only.** A wild creature of the same species, or any other creature in the world, is never
  affected, with one deliberate, per-pet exception (`AtCamp`, below).
- Settings in an `.ini` beside the `.asi`, read at start-up, like Gear Hide Wheel's.
- A log beside the `.asi` (`PetChirpSettings.log`) that, among other things, tells the player the species code of each
  pet that calls, so they can add it to the `.ini`.

## Non-goals (v1)

- **Volume.** Wanted later ("if it can be done later, easily, we'll do that"). See Later.
- Pets whose calls are not voice events (see Constraints: the cat).
- Pet names in the `.ini` (codes for now; see Later).
- An in-game menu.
- Any sound that is not a pet's call.

## Anti-goals (a failure even if it technically works)

- Muting or thinning a creature that is not the player's (a wild Baby Wyvern, a townsperson) when `AtCamp` is off.
- Touching non-vocal sounds.
- Crashing, or leaving the pet in a broken animation state, when a call is skipped.
- Fault spam in other mods' crash handlers (EnhancedPets logs first-chance faults from other plugins): memory is
  validated before it is read, never read blind under SEH.

## What the spikes established (CrimsonDesert 2.06.00, Steam build 26949954, exe `0x6B07E5E9`)

The throwaway spike is in `spike/` (v1-v4). Findings:

1. **Calls are animation frame events of class `ClientFrameEventVoiceSound`** (`pa` namespace). Its vtable slot 1 is
   the "fire" function (same layout as `ClientFrameEventTransformShowPart`, whose slot 1 Gear Hide Wheel resolves as
   `kRvaFrameShowPart`). On this build: vtable `+5B230E0`, fire `+800A10`. Other frame-event sounds go through
   `ClientFrameEventSoundEvent` (fire `+7FC3A0`); `ClientFrameEventKillSound` (fire `+801050`) is a jump into the
   protected code and must not be hooked.
2. **Fire function shape:** `fire(handler, a2, a3, a4, a5)`, all pointers. `handler` (rcx) is one shared object for
   every call, not the individual event. `a5` points at the calling actor (`actor = *a5`; `a5 == a4 + 0x30`). `a2` and
   `a3` are the caller's stack structures (animation context, effect names); neither carries a volume.
3. **The species of the caller:** `u16` at `*(*(actor + 0x68) + 0x20) + 0x30` (the same chain Gear Hide Wheel uses for
   Kliff 0 / Damiane 3 / Oongka 5; `*(actor+0x68)+0x20` is a `ClientStatusActorComponent`). Baby Wyvern = **`1A17`**,
   Abyss cat = **`19E0`** (unique pet). The species is stable; each summon or re-spawn creates a new actor.
4. **The wyvern's screech is a VoiceSound on a fixed 8.000 s loop** (confirmed against the player's F9 marks: 5 of 5).
5. **The player's summoned (following) pets are actors of class `ClientChildOnlyInGameActor`;** every other creature in
   the world seen so far is `ClientNormalInGameActor`. `ChildOnly` is not exclusively pets: species `1AD5` (not the
   horse; unidentified) is one too and calls often. So "the player's following pet" = ChildOnly actor **and** a species
   the player configured.
6. **At camp, the player's wyvern is a `ClientNormalInGameActor`**, not distinguishable by class from a wild one. No
   pointer link from the player's actor / component (two levels, 0x800 bytes) to either pet was found, nor from the
   pets back to the player (the game likely links them by entity id).
7. **The cat's meow** came through as VoiceSound in one run (5 fires) but looked like a SoundEvent burst in another.
   v1 covers whatever the cat sends as VoiceSound; a meow sent as a SoundEvent is out of scope.

## Approaches considered

- **A. Hook Wwise `PostEvent`** (the sound engine; statically linked). Sees every sound, robust across game patches,
  but needs mapping Wwise game objects back to actors and classifying events as calls. Not chosen: the player
  preferred B, and B turned out to give the actor and the call/non-call split for free.
- **B. Hook the game's own call trigger: the VoiceSound frame event. Chosen.** The actor is an argument, the event
  class itself means "a call", throttling is skipping the call. Patch-fragility is handled the Gear Hide Wheel way
  (resolver recipes, offline harness).
- **C. Edit game data through DMM.** No runtime per-pet control, no "at most every N seconds". Rejected.

For "the player's pets only":
- **Child-actor class + species (chosen for following pets).** One vtable comparison and one species read per call.
- **`AtCamp`: species alone, per pet, opt-in (chosen by the player for camp pets).** When on for a species, its
  normal (non-child) actors are throttled too: covers the camp wyvern, at the cost of also covering any wild creature
  of that species, which the player accepts per pet.
- Owner link by id, or summon tracking: exact everywhere, more reverse-engineering. Later, if `AtCamp` proves too broad.

## Behaviour

On each VoiceSound fire:

1. Read the actor (`*a5`) and its species. If the species has no `.ini` section: play as the game does.
2. Is it the player's pet? `ChildOnly` actor class: yes. `Normal` actor and the species' `AtCamp = true`: treated as
   the player's. Otherwise: play as the game does.
3. `MinSecondsBetween = 0`: play. `Off = true`: skip. Otherwise play only if at least `MinSecondsBetween` seconds have
   passed since this species' last call that played (one clock per species, across its actors, so a re-summon does
   not reset it); else skip.
   - The clock is real time (`GetTickCount64`), not game time. Finding the game's clock would mean more reverse
     engineering, and the only difference is that one call may play right after a long pause or menu. (My call;
     revisit if that call is noticeable.)
   - `Off = true` wins over `MinSecondsBetween`.
4. Skipping = not running the original fire function (or the part of it that starts the sound: see Left to the builder).

## Settings (`PetChirpSettings.ini`)

```ini
; Pet Chirp Settings - how often each of your pets may call. Changes apply on the next game start.
; Sections are pet species codes (see PetChirpSettings.log: "something following you called: species ...").
[Options]
Verbose = false            ; log every call of a configured pet (played / skipped)

[1A17]                     ; Baby Wyvern
MinSecondsBetween = 60     ; at most one call a minute (0 = as the game does)
Off = false                ; true = never
AtCamp = true              ; also when it is not following you (e.g. at camp); also covers wild creatures of this species

[19E0]                     ; Abyss cat
MinSecondsBetween = 0
```

**When the file is missing, the mod writes it** (as Gear Hide Wheel writes its `.ini`), with the content above:
the wyvern at 60 s with `AtCamp` on, the cat at 0. It then uses those values for that session. An existing file is
never overwritten. An unknown species called by a `ChildOnly` actor is logged once per session, so the player
can find a new pet's code.

## Constraints

- One game build at a time, as Gear Hide Wheel: addresses come from resolver recipes with a known build, anchors
  that re-find them after a patch, and an offline harness against the exe on disk.
  - Gear Hide Wheel's recipe generator (`tools/siggen.py`, `sigs2h.py`) is not available. Recipes are written by
    hand, as for Gear Hide Wheel 0.6.4: a known address, a fingerprint or unique prologue, and reference anchors that
    were checked to be unique in the current exe.
  - Tools for that are in `tools/`: `probe.cpp` (pattern search, hex dump, call / rip-reference finder, RTTI vtable
    lookup) and `resolve_test.cpp` (maps the exe with `LoadLibraryExW(... AS_IMAGE_RESOURCE)` and runs the
    resolver offline, also in search-only mode). Both were built against Gear Hide Wheel's sources and need adapting
    to this repo's.
  - The game exe: `C:\Program Files (x86)\Steam\steamapps\common\Crimson Desert\bin64\CrimsonDesert.exe`.
- Coexist with the player's other ASI mods (EnhancedPets, Gear Hide Wheel and others): chain hooks via MinHook; do
  not hook anything another mod is known to own exclusively.
  - None of them hooks the VoiceSound fire function in the player's setup. The spike checked its first bytes before
    hooking in all four runs, with every other mod loaded, and found the game's own prologue each time. If one does
    later, the resolver's hooked-prologue allowance (`hook_len` in Gear Hide Wheel's resolver) still finds the function,
    and MinHook chains onto the other hook.
- Calling convention: every fire argument is a pointer; the hook may only do integer work before calling the
  original (no float arguments are disturbed).
- Validate memory before reading (the spike's `VirtualQuery` check); no reads that rely on SEH to survive.
- Builds with VS 2022/2026 (CMake + Ninja), MinHook v1.3.4, like Gear Hide Wheel.

## Decided

- Hook point: VoiceSound fire (approach B).
- Scope: per species; following pets by child-actor class; camp pets via per-pet `AtCamp` (species-wide).
- Throttle as a minimum gap per species; `Off` to mute; volume later.
- `.ini` keyed by species code with the pet's name as a comment; the log reports new pets' codes.
- New repo `C:\git\CDPetChirp` (local; pushing it anywhere is a later decision).

## Left to the builder

- **What skipping does to the game.** Whether returning early from the fire function is safe (return value, any
  side effects besides the sound: lip sync, effects, state the caller expects), or whether the hook should instead
  skip only the inner call that posts the sound. Verify in game: the wyvern keeps animating normally while skipped.
- Resolver recipes (fire function, `ClientChildOnlyInGameActor` and `ClientFrameEventVoiceSound` vtables by RTTI) and
  the offline harness, reusing Gear Hide Wheel's resolver.
- Whether `ClientNormalInGameActor` must be checked explicitly for `AtCamp` (vs "anything not ChildOnly").
- Log wording and how often the "a pet called" discovery line repeats.
- Whether `SoundEvent` needs hooking at all in v1 (it does not for the goals above).

## Later

- **Volume per pet.** Not available at the frame-event level. Likely needs a small Wwise-level piece (the call
  re-posted on a game object with its own volume, or an RTPC), keyed by the same "is it my pet" test.
- **Exact camp ownership** (the player's camp pet vs a wild one) by finding the game's owner id link; would let
  `AtCamp` stop covering wild creatures.
- Pet names instead of codes (the game's character name lookup).
- Calls sent as SoundEvents (the cat's leap meow), if they bother the player.
