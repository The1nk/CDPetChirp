# Pet Chirp Settings 0.2: pet names in the .ini

Builds on `2026-11-30-pet-chirp-settings-design.md` (0.1: per-species call throttle) and `AGENTS.md`.

## Why

The player edits `PetChirpSettings.ini` by hand. Its sections are species codes (`[1A17]`), which mean nothing
without a lookup. They want readable names (`[Baby Wyvern]`), and they want the mod to add their pets and mounts to
the file itself, so they only ever change values ("B").

## Goals

- A section can name a creature by its in-game display name: `[Baby Wyvern]`. Matching ignores case and
  surrounding spaces. A name covers every species code with that name ("Wyvern" has 4 codes, "Boarhound Puppy" 9).
- Code sections (`[1A17]`) keep working, as a fallback (other game languages, a broken name lookup) and so 0.1 files
  stay valid. The player's current file (`[1A17]`, `[19E0]`) is not rewritten.
- **Auto-add:** the first time one of the player's own creatures (a `ChildOnly` actor: pets and mounts, active or
  not) calls and no section covers it, the mod appends a section for it to the end of the `.ini`, with settings that
  play as the game does, and logs it.
- The default file written when the `.ini` is missing uses names: `[Baby Wyvern]` (60 s, `AtCamp`) and
  `[Abyss Heuklang]` (the cat; as the game does).
- Log and Verbose lines show names with codes: `Royler (100E)`.
- No hitch: per call, at most one name lookup per species per session (cached); file writes and their log lines
  happen off the game's thread.

## Non-goals

- Volume, names for non-owned creatures, a name table shipped with the mod, an in-game menu.
- Rewriting or reordering anything already in the file.
- Following a game-language change: a name section written in English stops matching in another language. Code
  sections are the fallback.

## Anti-goals

- Touching any existing line of the player's `.ini`. Appending only, and never truncating (exclusive create for a
  new file, as 0.1.1 does; append mode for additions).
- A hitch or stutter from name lookups or file writes on the game thread.
- Appending sections for the playable characters (`0000` Kliff, `0003` Damiane, `0005` Oongka, also never suggested
  in 0.1.1), for an unreadable species (`0xFFFF`), or for a creature already covered by a name or code section.
- Appending the same creature twice: not within a session, and not across sessions, because next start-up parses
  the appended section.

## Facts (2.06.00, Steam build 26949954, exe `0x6B07E5E9`), from spike v5 (`spike/petchirp_names.cpp`)

- **Lookup.** Species code → creature info: the standalone getter `+3E5590`. It takes a `const u16* key`, returns the
  info, and returns the default info (`*(+736CF90)`) for an unknown key. It is the game's most-used table (1,819
  inlined call sites). Its table global is `+73F2178`, with the count at `table+0x20` (7,602 entries).
  - It is the same lookup Gear Hide Wheel's headgear code does on the species code
    (`movzx edx, word [rax+30]; mov rcx, [rip+73F2178]; call +3EA690`).
- **Display name.** `info + 0x110` → a text object. Its vfunc 1 `(text, 0)` returns the UTF-8 display name (46 game
  call sites read it this way, as items read `+0x90`). The names come back in the game's language (English here).
- **Names seen:** Kliff `0000` (also `0A8A`, `0A90`, `0A91`), Damiane `0003`, Oongka `0005`, Baby Wyvern `1A17`
  (unique), Abyss Heuklang `19E0` (unique), Royler `100E` (the player's mount, unique), Wyvern `1AD5` (the player's
  mount; also `109C`–`109E`).
- **`ChildOnly` actors are the player's own creatures.** That covers pets and mounts, including ones not currently
  summoned (Royler and the Wyvern called in sessions where neither was active).
- **Spike v5 looked up all 7,602 codes at once and logged each one with a flush.** That caused a visible load hitch.
  0.2 must not do that.

## Approaches considered

1. **Ask the game at runtime (chosen).** Look the name up through the getter for a creature the first time it
   calls, and cache it. Names match the game's language and future pets. Needs three more resolver recipes.
2. Ship a fixed code-to-name table from spike v5. English only, frozen at 2.06.00 (a new pet would have no name),
   and a large blob. Rejected.
3. Both, with the table as a fallback. Most of 2's weight, for a case (lookup broken after a patch) where the hook
   addresses would likely be broken too. Rejected.

For auto-add, the player chose **"the mod adds it" (B)** over "the log tells you and you add it" (A).

## Behaviour

**Settings.**
- A section header is a code (1–4 hex digits, optional `0x`, as 0.1) or a name (anything else except `[Options]`).
- A rule now carries either a species code or a name.
- `[FFFF]` stays rejected, as in 0.1.
- The same name twice in the file merges, as same-code sections do.

**A call, in the hook (game thread).**
1. Read species and kind, as 0.1.
2. Find the rule for the species:
   - a code rule for it, first;
   - otherwise a name rule, by the species' name, looked up once and cached per species.
3. Decide as 0.1. Everything else is unchanged: the gap clock stays per species, not per name. Two codes sharing a
   name have one rule but separate clocks.
4. If no rule matched, and the caller is `ChildOnly`, not playable, with a readable species: queue it once per
   session for auto-add.

**Auto-add (background thread).**
- Append to the `.ini`:

  ```ini

  [Royler]                   ; added by Pet Chirp Settings (species 100E)
  MinSecondsBetween = 0
  Off = false
  AtCamp = false
  ```

- Then log `one of your pets or mounts called: Royler (100E); added [Royler] to PetChirpSettings.ini`.
- Use the code as the header when the name is empty or unavailable (the name lookup unresolved, or the creature has
  no name).
- Make sure the file ends with a newline before appending.
- If the append fails: log it and carry on. That creature then plays as the game does.
- Additions take effect from the next start; until then the creature plays as the game does.

**Names that cannot be found.** If the lookup's addresses don't resolve, name sections can't match. Log one line
(`names: not available; name sections are ignored, code sections still work`). Throttling by code sections still
works. Auto-add uses codes.

## Settings examples

Default file (written when missing):

```ini
; Pet Chirp Settings - how often each of your pets may call. Changes apply on the next game start.
; Sections are your pets' and mounts' names as the game shows them (or species codes like [1A17]).
; New ones are added at the end of this file the first time they call.
[Options]
Verbose = false            ; log every call of a configured pet (played / skipped)

[Baby Wyvern]
MinSecondsBetween = 60     ; at most one call a minute (0 = as the game does)
Off = false                ; true = never
AtCamp = true              ; also when it is not following you (e.g. at camp); also covers wild creatures of this kind

[Abyss Heuklang]           ; the Abyss cat
MinSecondsBetween = 0
```

## Constraints

- All of 0.1's rules hold:
  - never skip on doubt;
  - validated reads;
  - never overwrite the `.ini`;
  - a bad line never stops start-up.
- Calling into the game (the getter, the text vfunc) only from the hook, i.e. on the game thread that's firing the
  event, as the game itself does. Not from the background thread.

## Calls made after the builder check

1. **The name lookup runs before the original fire function** (on a species' first call; cached after that).
   - 0.1's "integer-only work before the original" rule protected float arguments. The fire function has none (all
     five arguments are pointers), so calling the getter first is safe.
   - It's also the only way a name section applies from the creature's first call.
2. **Guarding the two game calls.**
   - Before calling:
     - the name recipes must all have resolved (getter, default info, the `+0x110` offset);
     - the info must be non-null, readable, and not the default info;
     - the text object and its vtable must be readable;
     - vfunc 1 must point inside the exe's code.
   - Then the calls run inside a last-resort SEH guard. If it ever catches a fault, name lookups switch off for the
     session, with one log line. From then on, name sections stop matching; code sections still work.
   - 0.1's "never rely on SEH" stays the rule for reads.
3. **Playable characters never match, by code or by name.**
   - At match time, the species codes `0000`, `0003` and `0005` never take a rule.
   - Auto-add never writes a section named after a playable character ("Kliff", "Damiane", "Oongka", compared like
     section names). Kliff also has codes `0A8A`, `0A90` and `0A91`. If one of those calls, it's skipped, not added.
4. **Log lines off the game thread:** the auto-add lines only. The Verbose played/skipped lines stay synchronous, as
   in 0.1: they're a debugging aid the player turns on, and moving them would mean changing the log module shared
   with Gear Hide Wheel.
- Version 0.2.0. Recipes hand-written and checked by `PetChirpResolveTest` (search-only), as 0.1.

## Left to the builder

- **The recipes for the getter, the default info and the name offset.**
  - The getter's start is the generic getter shape (25 getters share it), so it needs anchors: unique call sites,
    or a Within anchor from a resolved function that calls it.
  - The `+0x110` name offset could get a witness.
- **How the cache and the auto-add queue share state** between the hook and the background thread (a mutex is fine:
  a handful of entries per session).
- **The exact wording of log lines,** within the examples above.
- **The background thread's life:** start it at init, wake it on new work, nothing at exit.
