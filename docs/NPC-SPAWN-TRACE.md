# NPC spawn trace: which game system spawned each person near Jin

Research branch `research/npc-spawn-trace` (2026-12-10). Goal (the owner): every living NPC near
Jin traceable to the game system that spawned it, so the mod can later take over **all** spawns
(stamp the game's own out and own them completely).

Live trigger: a living non-enemy woman standing in a field; the mod's spawner logged 0 members
alive, so she was the game's. The probe pass at 13:24 that day said "10 x class 0xE, prefab
000000F496EF4DCE, nearest 4.5 m, 8 dead". Every person shares that prefab, so the prefab says
nothing about the spawner.

Nothing here has run in the game yet. Everything below marked [built] is **untested**.

## What links a person to its spawner

| Link | How it is read | Confidence |
|---|---|---|
| Person to roster member | every `CRoster` (class 0x1AD, vtable `+0x126E580`) in the object registry: its list `+0x220`, count `+0x228`; a member's person `+0x70` (IntroHorde.h) | verified pointer: the roster's own list holds the member, the member holds the person |
| Same, fallback | `enemies::RosterMemberOf` (the horde's start/end hooks keep up to 48 rosters) | verified pointer, but only rosters started since the mod loaded |
| Roster to encounter | every `CEncounter` 0xB2 / `CDefendEncounter` 0xB3: rosters `+0x2A0`, count `+0x2A8`, alarm `+0x2D8` (FortressGame.cpp byte-checks ENSURE_ALARMED's read of that list) | verified pointer |
| Roster to its task | `roster+0xD8`, the owning task's word (CRUNCH-OCCUPATION-RESEARCH.md §3) | static, medium: printed raw, not resolved to a task id yet |
| Mod-made | the spawn system's registry (`spawnsys::IsModMade(person)`, `IsOurs(member, &caller)`); every mod spawn (groups, horde, legends, Oni, fortress, clones, spirit, overrun, yard) goes through `spawnsys::Spawn` | verified (our own records) |
| Systemic pool | every pool's live slots (`manager+0x198`, stride 0x10D0; live index `+0x1060`, count `+0x1068`; slot 0x50: instance `+8`, place `+0x20`). Verified only when a pointer joins the slot's instance and the person, member, roster or encounter (either way, in the first 0x40 pointer-sized fields) | verified if a pointer is found; else the nearest live slot within 60 m is printed as **GUESSED** (the same 60 m test the groups code uses) |
| Systemic manager's live objects | `manager+0x248` (0x28 each, the object first; SystemicDumpGame.cpp) | verified pointer only |
| Who called "add to the world" | the add hook `+0x6984B0` (every CStep, CStepSwap, CHorse goes through it, debug/AllFoes.h) unwinds the game's stack with the game's own `.pdata` while the probe is on, and keeps 10 return addresses and the start of the function each is in | exact for what it records; the meaning of each function is only as good as the table below |

Known function starts matched on that stack (`src/game/NpcTrace.h kKnown`, all static from the
notes already in the repo): the roster start `+0xB4A890`, roster end `+0xB4AE80`, MakeMember
`+0xB93BC0`, MaySpawn `+0xB93120`, member constructor `+0x945020`, AddToList `+0x5F5970`; the
systemic manager's tick `+0x9F9A30`, try-to-spawn `+0x9FA780`, spawn `+0x9FA9F0`, place pick
`+0x9F9B30`, requests `+0x9FE250`, state run `+0x9FE4A0`, state step `+0x9FE990`, state set
`+0x9FC8F0`, pool picker `+0x9F82F0`, after-cooldown `+0x9FDA30`; the prefab instance
`+0x5A3760` and instance made `+0x5A3AB0`. A roster member does not get its person in MakeMember
(the person appears later, streamed), so expect the roster's people to be added from a spawn
manager update that is **not** in this table yet: the stack's raw addresses are printed so the
first live pass names it.

## [built] What each probe pass prints now

`battlefield.txt` with `probe` (Ctrl+F9 for a pass now; `radius`, `every`, `lines` as before).
After the existing dead pools, objects and prefab groups, `battlefield_probe_N.log` gets:

```
people within 40 m: 10 (212 rosters read of 214, 37 encounters, 9 live pool slots, 6 live systemic objects; add stacks kept 381, world hooks in)
every systemic pool (the address names the pool of an "enemies: pool <address> tried" line):
  pool 0 at 0x0000030FA395E000: name 357716F7A827ED1D, RealityBubble, cap 16, live 1 (slots 16), sites Road, encounters JapaneseDead
  ...
person 0x000002AB12345678: class 0xE CStep, PedFemale (archetype 15, faction Mongol), life 0 alive, hp 100 of 100, +0x3670 0, +0x367C 1; 4.5 m at 212 deg, +0.1 m up (x y z)
    roster 0x..., member 2 of 3 (0x...), task word 0x1234 [verified: the roster's list, found by the registry walk]
    encounter 0x... (class 0xB2), alarm 1 [verified: its rosters list]
    systemic pool 7 (name ..., Japanese) [GUESSED: its live slot 3 is 9 m from the person, no pointer between them]
    added to the world 312 s ago by systemic (systemic manager spawn); stack: +0x... in +0x... <- ...
    person leads: +0x28 -> 0x... class 0x.. ...; +0x.. -> ...
    roster leads: ...
```

(`faction` there is the spawn system's, by archetype: a villager reads "Mongol" because the table
only knows fighters; the archetype name is the useful part. `+0x3670`/`+0x367C` are the raw words
CloneDonor reads as faction and relation.) A person with no link at all gets
`owner: unknown (no roster holds it, no encounter, not the mod's, no pool slot near)`.

And `tsushimavr.log` gets one line per pass:

```
battlefield: people near Jin (40 m): 2 alive (1 pool 7 Japanese?, 1 owner unknown), 8 dead
```

The owner key, strongest first: `mod <caller>`, `pool N <kinds>` (verified), `systemic object`,
`encounter`, `roster (no encounter)`, `pool N <kinds>?` (guessed), `added by <system>`,
`owner unknown`.

Nothing is written to the game. The probe thread only reads (and calls the object-place leaf it
already called); the add hook was already in (AllFoes) and now, only while the probe word is on,
also walks the stack with `RtlLookupFunctionEntry`/`RtlVirtualUnwind` under SEH, a few
microseconds per spawned character. A person spawned before the probe was switched on has no
stack (`added to the world: no stack kept`): put `probe` in `battlefield.txt` **before** the load.

## The spam line: not a runaway spawn loop

```
enemies: pool 0000030FA3963270 spawned (3203): next in 0.5 s, not 4.9 (... 0 of 4 live; 28 pawns)
```

- Logged by `OnCooldown` in `src/game/MoreEnemies.cpp` (more_enemies.txt), the mid hook at
  `+0x9FD511` (`mov [rsi+0x10C0],eax`, the pool's "may spawn again" time).
- The manager rolls a pool's cooldown in state 3 **on every try, before it knows whether the try
  spawns** (RE-NOTES "Open-world spawns": state 3 at `+0x9FCFB2`, then it gives up when the pool is
  full, `+0x9FEA66`, or the place is masked, `+0x9FE598..+0x9FE646`). The counter in brackets is
  the hook's calls, **all pools together**, not spawns of that pool. The log keeps one line a
  second, so the pool address is just whichever pool rolled first that second.
- With `48` (cooldowns a 48th, at least 0.5 s), a pool may retry twice a second; ~28 tries a
  second is consistent with about 14 pools trying (not measured per pool). Bouts 11-13 had the same picture ("the cooldown hook ran about 14
  times a second ... the pawn count stayed at 42 to 46").
- `0 of 4 live` and the pawn count flat at 28 say nothing came of those tries. So: no runaway
  spawning, no spawns that never appear; the pools are trying and being refused (full elsewhere,
  masked places, or the pawn threshold). Cost: one log line a second and the tries the manager
  makes anyway.
- **Could that pool be the woman's? Not at that moment:** with 0 live it has no live slot and no
  instance. Its cap of 4 is not a raised one (more_enemies' x12 would make 12 or more), so it is
  either a pool made before the constructor hook, or one of the dead pools (MongolDead, BanditDead,
  RoninDead keep their slot count; step A caps them at their slots). The probe's new pool list
  prints each pool's address, so one pass names it.
- Changed (log only): the line now reads `enemies: pool <p> tried (<n> tries in all, spawned or
  not): ...`, so it is not read as a spawn count again. No behaviour changed.

## Why the woman could still be there with overrun.txt on

overrun.txt already stamps out two villager sources (src/game/Overrun.h): `pools` sets every
all-friendly pool's cap to 0 (Japanese, JapaneseTertiary, HutBuilder), and `peds` refuses, at the
roster start's MaySpawn answer, a member whose **kind was already seen** to make a villager (the
kinds are learned and kept in overrun_state.txt). So a villager still standing is one of:

1. from a **mixed** pool (friendly and Mongol encounter kinds; `pools` leaves those);
2. the **first** of a roster kind not learned yet (`peds` learns a kind from the villager it makes);
3. alive before the switch came on ("nothing alive is touched");
4. from a system that is neither a systemic pool nor a roster start (a story/side-tale script, a
   site such as CrierRefugee/CrierPriest, or another ambient spawner).

The people section tells these apart: (1) `pool N ...` with both kinds in its list, (2)/(3) a
roster and encounter (and the add stack's age), (4) `owner unknown` with an add stack outside the
known functions.

## Still unknown

- **The slot instance's own link to its rosters.** A systemic pool spawns a prefab (a proxy site
  instance, BATTLEFIELD-DEAD.md step B); its people are members of its rosters. No pointer from the
  instance to the roster (or back) is known; the probe looks for one in the first 0x200 bytes
  either way and prints it as `verified: roster+0xNN == slot instance` when it exists. If none
  shows up, the link is deeper (an entity list under the instance: `[[instance+0x50]]` is its first
  entity, BATTLEFIELD-DEAD.md) and the next probe should walk that.
- **The task word.** `roster+0xD8` is printed raw; resolving it (`+0xB4AF70` then `+0x6CD560`)
  would name the mission or the systemic task that owns the roster.
- **People in no roster.** If the woman shows `owner: unknown` and her add stack has none of the
  known functions, the stack's raw addresses are the lead: disassemble the first frames above
  `+0x6984B0` (the add) to find the system that called it (ambient crowds, scripted villagers and
  the "Crier"/"Refugee" site kinds are candidates: SiteKindName lists them).
- **Whether every roster is in the registry walk.** The registry chain for class 0x1AD is "likely"
  (CRUNCH-OCCUPATION-RESEARCH.md); the line `N rosters read of M` and the hooks' fallback show it.

## Next probe toward taking over all spawns

1. Run a pass where the woman stood (probe on before the load). Read her owner key, her add stack
   and her leads. Name the unknown frames.
2. Count, over a few passes in different places, how the living people split: mod / pool /
   encounter / roster / unknown. That split is the list of systems to stamp out.
3. For each system, the switch point already known or the one to find:
   - systemic pools: overrun.txt's `pools` already sets the friendly pools' cap (`+0x28`) to 0;
     the same write (or the constructor hook `+0x9F2070` making 0 slots) covers every pool;
   - rosters: the start's MaySpawn answer (`+0xB4A973+15`, hooked for overrun's `peds`) refuses a
     kind; the encounter's own start is the cleaner place for "this camp spawns ours";
   - whatever the unknown frames turn out to be.
4. Then the take-over: refuse the game's spawn at that point, and spawn ours through
   `spawnsys::Spawn` with the game's own entry, so the registry knows every person.
