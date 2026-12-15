# Legends enemies in single player (phase 1)

> **Status (2026-12-14):** 🧪 Legends Oni in single player: the Oni groups (`oni.txt`) are the game's own fighters given their Oni archetype and its Legends class rules (section "Phase 3" below). Their Legends Oni masks are model groups, put on by `masks` (section "The masks"). Before: 🟡 phase 1 built 2026-12-10; the Oni groups of their own made no person in any run ([SPAWN-NEVER-APPEARS.md](SPAWN-NEVER-APPEARS.md)).

The owner (2026-12-07): "start looking at how to wire Legends enemies into single player, and just
start wiring them into these normal fights that we're doing so we can see how it feels."

Phase 1 swaps the archetype of enemies the game already spawns to their Oni counterparts (way (a) of
the research, `captures/LEGENDS-ENEMIES-RESEARCH-2026-12-07.md`). It changes the game's rules for
that enemy (tribe, the Oni counters, `IsOni`), not his body, mask, moves or health: those come from
his prefab.

Code: `src/game/LegendsEnemies.h` (the rules, tested in `tests/legends_enemies_selftest.cpp`),
`src/game/LegendsEnemiesGame.cpp` (the game's side), the tick in `src/game/CameraProbe.cpp` (after
the horde's) and the damage hook in `src/game/HitLog.cpp`. Built on build v1053.9.1110.1020.

## The switch: `legends_enemies.txt` (a development switch, off without the file)

**Since 2026-12-09** (the owner: "I still want Mongols, and I want an ADDITIONAL enemy spawn that
spawns Oni"): the Oni are their own faction, spawned as their own groups (`oni.txt`,
`OniGroups.h`: 4 groups of 6 in 0.2), and the game's Mongols are no longer swapped (`chance` 0 by
default). The mod ships the file with the Oni looks for its own Oni members (`looks ...`), no
`chance`. Enemies die in a set number of hits (`damage.txt`, `HitsToKill.h`), which sets a floor
under the `hits` divisor below.

The file in the game folder turns it on; an empty file is enough. It is in the launcher's
development list and `tools/uninstall.ps1` removes it. It is read live: delete it and every living
swapped enemy gets his own archetype back within a quarter of a second.

| Word | Default | What it does |
|---|---|---|
| `chance <0..1>` | `0` (`0.5` until 2026-12-09) | the share of the game's enemies swapped, decided once per person |
| `only <archetype>` | any | only this swap: a name (`Brute`, `OniBrute`, any case) or a number, on either side of the swap |
| `hits <x>` | `2.5` | a swapped enemy takes x times the hits of the plain enemy he was (1 to 8): each hit does 1/x of the mod's amount for it (the game's own hits: 1/x of what they would do to a plain enemy). A blow that kills him still kills. `tough <x>` is read as `hits` |
| `probe` | off | the research probes P1, P2 and P4 (below), logging only |
| `kind <hex>` | | one more kind for P4 to ask about (at most 8) |
| `off` | | as if there were no file |

`#` starts a comment. A line not understood is counted in the log's ON line.

## Who becomes what

Each pair keeps the human, body and combat-role bits of the game's flags (the director's budgets
and the crowd read those), and the selftest checks every pair against the real flag table.

| The game's enemy | Becomes |
|---|---|
| Brute, HeavyShieldman, HeavyShieldman2, HeavyAxeman, FireLancer | OniBrute (51) |
| Shieldman, SpikeShieldman, SpikeShieldman2, FireShieldman, BanditShieldman, PirateShieldman | OniShieldman (52) |
| Archer, Sniper, Eaglemaster, FireArcher, PoisonArcher, BanditArcher, PirateArcher | OniArcher (63) |
| Skirmisher, Spearman, DualSword, DualSword2, Halberdman, Pikeman, Pikeman2, the bandits' and pirates' blades and spears | OniBerserker (64) |

The research's four pairs (Brute, Shieldman, Archer, the swords) and their kin of the same role.
Never swapped: grenadiers (no Oni has their role), the elites (EliteSwordman 41 and 58), the
duelists and warlords, Samurai, Ronin, the intro's, villagers, animals, Una (56) and Shaman (74).

## How it runs

- Four times a second, on the game's thread (the camera update), while Jin is played: every living
  hostile person within 80 m (`AllFoesNear`, the world's add and take hooks) whose archetype has a
  swap and whose roll is under `chance` is noted; one second after he is first seen,
  `SetArchetype +0x69DE50(person, oni)` is called, under SEH, and the archetype is read back.
- The killing blow: the damage function's hook (`+0x694180`, at its start) sees a hit on a swapped
  enemy that takes his health to 0 or less (or the game's -3.4e38) and calls SetArchetype with his
  own archetype first, so the game counts the kill as the story's, not toward a Legends counter or
  trophy (that they share the kill counters is the research's guess, finding 6).
- His hits, in the same hook (`hits`, since bout 229): the game lands only a third of any hit on an
  Oni archetype (13 of 13 real hits on two Oni in bout 229, very likely the Oni rules the swap turns
  on), and the old `tough 1.25` divided that again: no swapped enemy died in the whole bout. Now
  the hit's amount (`+0x94`, written under SEH) is the mod's own amount for it (RealHit's MakeHit
  notes it, `NoteSent`) divided by `hits`; for the game's own hits, the game's amount undone by the
  share learned from the mod's (a third at first) and divided by `hits`. A mod hit whose amount is
  at least his health left (the killing cut, Mushin) kills, and the game's kills stay kills. With
  `hits 2.5` and real hits of about 24, an Oni of 138 health takes 14 hits, the plain enemy 6.
  His first hit is logged in full (`oni ... about N such hits to kill him, M on the plain`), then
  one line a hit, and `oni ... killed by hit N`.
- Each look also restores any swapped enemy found dead (a kill the hook missed), and all of them
  when the file goes. Nothing is written to an enemy the game no longer has in its world; one gone
  for a minute is forgotten.
- Its checks at start: SetArchetype's 21 bytes, the flags' reader `+0xB3E4B0` and the whole flag
  table `+0x1821E80` (AnimalKind.h). Any difference: NOT ready, nothing is swapped.
- A fault in SetArchetype, or an archetype that reads back as neither the old nor the new one, turns
  it off until the game restarts.

## The probes (`probe`, logging only)

| Probe | What the mod does | Log |
|---|---|---|
| **P1** archetype data | At each load, reads every archetype's data handle as ArchetypeData `+0xB60FD0` would give it (its 32 bytes checked; nothing of the game is called) | `legends: data: OniBrute 0x...` for all 82, then `legends: data: N of 82 archetypes have data`. -1 means none: whether an Oni kill would hand a reward on |
| **P2** one swap | With `only Brute` and `chance 1`: each hostile Brute becomes OniBrute. With `probe`, each swap logs what it changed in him | `legends: probe: <id> class reads 51, data 0x... -> 0x..., flags 04000231 -> 04008031, health 300` |
| **P4** may spawn | Every 2 s, the spawn manager's answer (`MaySpawn +0xB93120`, a read-only lookup) for each kind not yet asked: the file's `kind` words, then every entry kind of the rosters the horde's hooks have seen, with the archetype a member of that kind spawned. No member is made | `legends: may spawn 0x52857740718947E9 yes (Brute, a roster)` |

P4 needs the horde's code as expected (`intro_horde.txt`'s hooks, made at start whether or not the
file is there); without it nothing is asked. Its kind-to-archetype pairs are phase 3's start.

## The log lines

```
legends: Legends enemies in normal fights: ready (legends_enemies.txt turns it on)
legends: legends_enemies.txt there: ON, chance 0.50, only any, hits 2.50 (a swapped enemy takes 2.50 times the hits of the plain one), probe off
legends: archetype 10 Brute flags 04000231 normal
legends: archetype 51 OniBrute flags 04008031 normal
legends: swapped 1A2B3C40 Brute -> OniBrute
legends: oni 1A2B3C40 (OniBrute, was Brute; 138 of 138 health): the mod's hit 23.7, the game would land 7.9 (x0.33 on an Oni), takes 9.5 (hits 2.50): about 14 such hits to kill him, 6 on the plain Brute
legends: oni 1A2B3C40 hit 2 (the mod's): 128.5 -> 119.0 of 138 health (the hit 23.7, the game would land 7.9)
legends: oni 1A2B3C40 killed by hit 14
legends: restored 1A2B3C40 (killing blow)          (or: switch off, dead)
legends: legends_enemies.txt not there: off (the swapped enemies get their own archetype back)
```

`legends: archetype <n> <name> flags <hex> elite|boss|normal` comes once a run for each class among
the enemies near Jin and each swap's new class: the game's flags read from its table then, and the
rank by `EliteBoss.h`.

## Elites and bosses (for the charge punch)

`src/game/EliteBoss.h` (tested in `tests/elite_boss_selftest.cpp` on all 82 archetypes) has the
pure rule `IsEliteOrBoss(flags, archetype)`, for the charge punch that must not kill them with one
hit (HAND-TO-HAND H4):

- **Boss:** the game's `Duelist` flag (0x1000000: Khan, Samurai, the warlords, Ronin, WeaponMaster,
  BloodBrute, IkiFinalBoss), or a Legends boss that carries no flag: Crowmaster 53, Una 56,
  Uchitsune 57, OniLord 62.
- **Elite:** `OniElite` (0x400000: the four Oni elites, 69 to 72), or the story's EliteSwordman 41
  and 58, which carry no flag.
- `OneHitProof(flags, archetype, mostHealth)` adds the research's health cap: over 300 is never one
  hit either (the heavy axeman's 300 still is).

The flags are read from the game's table at the time, so a swapped enemy is judged by his new
archetype. None of phase 1's swaps makes an elite or a boss.

## Save safety: how we know a swap is never saved

1. **Only one writer, and it is the one the mod calls.** A scan of every reference to `+0x3E84` in
   the exe's code (116 of them, in 102 functions) finds one write to a character's archetype:
   `+0x69DE8D`, inside SetArchetype. The other write is to a stack slot (`[rsp+0x3E84]` in
   `+0xE7070`). SetArchetype has no direct callers; its one reference is the script registrar's
   (`+0x188F4E`). So a character's archetype comes from his prefab's script property when he is
   spawned, and a load spawns him again from the prefab [static; a copy of a whole block of the
   character would not show in this scan, and none that carries it is known].
2. **SetArchetype writes only the character.** Its code (`+0x69DE50` to `+0x69DF83`) moves him
   between the per-archetype groups (`[person+0x16F8]`), writes `+0x3E84` and the data handle
   `+0x3FE8`, and touches `+0x3ED8` only when Shaman (74) is on either side, which the mod never
   asks for. No task, roster, mission or progress state [static].
3. **The mod writes nothing else that lasts**: no file, no task, no roster entry. `hits` changes
   one hit's amount as the damage function reads it.
4. **Every swap is undone before it could count**: on the killing blow (before the game's damage
   function runs), on any other death at the next look, and when the file goes. Quit to the title
   unloads the enemies; the next load spawns them from their prefabs.
5. **The headset test checks it** (step 5 below): after a reload, the census shows the game's own
   classes again.

What is not known: whether the game's network snapshots (`CStepSnapshotComp`, used by Legends'
online play) carry the archetype. Story mode has no peers, so nothing reads them.

## Risks

- The AI's guarding may change: guard reactions whose class mask needs the Mongol tribes stop
  matching (watch the `defend:` lines).
- A stray crash in the group move (`+0xACDC70` / `+0xACBB30`) when the archetype changes: every
  call is under SEH, and a fault turns it off.
- Kill counters: the killing blow restores first; a kill by a path that skips the damage function
  (none known) would be restored at the next look, after the game counted it.

## The owner's headset test (a recorded camp fight with the file on)

1. Make `legends_enemies.txt` in the game folder with `chance 1` and `probe` (every enemy that has
   a swap is swapped, and the probes log), and `enemy_census.txt` (the Debug tab's census, for
   the class lines). Start the game from the launcher.
2. Check the log's start: `legends: Legends enemies in normal fights: ready ...` and
   `legends: legends_enemies.txt there: ON, chance 1.00, only any, hits 2.50 (...), probe on`.
3. Load a save near a Mongol camp. Start the recording, then fight the whole camp in VR.
4. Read the log: a `legends: swapped ...` line for each enemy, a `legends: restored ... (killing
   blow)` for each kill, the census's `class 51 (OniBrute)` and the like, the `defend:` lines, and no
   crash for the whole fight. Say how it felt: did they guard, attack and die as before, and did
   they take about 2 to 3 times the hits of a plain enemy (`hits`)?
5. With some swapped enemies still alive, quit to the title. At the title, delete the file. Load
   the same save and go back to the camp: the census shows the game's own classes (no class 51, 52,
   63 or 64) and the log has no new `swapped` line. That is the save left alone.
6. Make the file again, start a second fight, and delete it in the middle: a `restored ...
   (switch off)` line for each living swapped enemy.

# Phase 2: the real Oni looks, and genuine Legends kinds (first version, 2026-12-08)

Research: `captures/LEGENDS-ENEMIES-PHASE2-2026-12-08.md`. Code: `src/game/LegendsLooks.h` (pure,
in `legends_enemies_selftest`), `LegendsEnemiesGame.cpp` (the flavor hook, probes P5 to P7, the
spawn tick) and `MoreEnemies.cpp` (`MakeOfKind`, `CheckKindMade`). Same switch file, new words.
Nothing here is tested in the game yet.

What the research found [static, offline, from the game's own packages]:

- **A look is a flavor.** `ApplyFlavors +0x590A40(object, count, ids, out)` applies flavor ids,
  once per object (the applied list `[object+0x480]` must be empty), each looked up in the
  prefab's own table (`[[[object+0x28]+0x30]]`, 16-byte rows `{id, pointer}` sorted, count
  `+0x38`; `+0x9D4D70`). An id the prefab does not carry is skipped by the game.
- **The Mongol prefabs carry Oni entries.** The always-loaded `core_common` package lists
  `oni_mask`, `oni_shieldman_mask` and `oni_archer_mask` in at least twelve prefabs, beside six
  unnamed siblings; `mongols_melee_oni_mask_01`, `mongols_heavy_oni_mask` and
  `mongols_heavy_oni_hair` are referenced there too. Whether those entries are flavor rows the
  game's table search finds is what P5 checks in the game.
- **Genuine Legends kinds are in the story's spawn table.** `core_common` holds the spawn
  manager's spawnables (0x70 bytes each, 592 of them, the kind first): `brute_oni`,
  `shieldman_oni`, `dog_oni`, `oni_archer`, `oni_archer_elite`, `oni_berserker`,
  `oni_brute_elite`, `oni_lord`, `oni_lord_elite`, `oni_melee_elite`, `crowmaster`, `una`,
  `uchitsune`, `onibaba`, and Legends variants of the story's Mongols
  (`archer_tribe1_legends`, `heavy_axe_tribe3_legends`, `shaman_tribe6_legends`, ...). Whether
  MaySpawn says yes for them in story (their prefab resource loaded) is what P7 checks.

## The words

| Word | What it does |
|---|---|
| `looks [<archetype>] <name or hex>` | When a person who will be swapped (an Oni swap for him, his roll under `chance`, `only` kept) is spawned, his flavors get this look after the game's own, if his prefab carries it. Up to 4 lines; the first that is for his archetype (or his swap's) and that his prefab carries is used. A name is hashed as the game does. None carried: the game's own look, and a log line (a few only) |
| `looks_replace` | the look instead of the game's flavors (the game's tribe costume dropped) |
| `looks_all` | the look for any person whose prefab carries it, not only those with an Oni swap |
| `spawn <name or hex>` | in a fight near Jin (enemies within 80 m), one member of this kind every 5 s, added to a tracked hostile roster as the horde adds (a copy of a living enemy's entry with this kind), only if MaySpawn says yes. Up to 4 kinds, used in turn. Refused: one log line a fight, nothing made, phase 1 goes on. A member with no person after 12 s is taken out again |
| `spawns <n>` | how many `spawn` makes in one fight (2; 0 to 6) |
| `looks_probe` | read only: which Oni looks each prefab carries (flavor rows, model groups), its particle systems, and each person's worn flavors (`docs/LEGENDS-LOOKS.md`) |

**Note (2026-12-08, `docs/LEGENDS-LOOKS.md`):** `oni_mask`, `oni_shieldman_mask` and
`oni_archer_mask` are not flavor ids (no prefab carries them); the masks are
`mongols_melee_oni_mask_01`/`02`, `mongols_ranged_oni_mask_01`/`02` and `mongols_heavy_oni_mask`.
A `looks` line with an archetype never matches at a spawn (the archetype is not set yet).

Looks are given only at spawn (the game applies flavors once): enemies already standing keep
their look. Load a save, or go to a new camp, after changing the file.

## The probes (with `probe`)

| Probe | Log |
|---|---|
| **P5** each prefab's flavor table, once a prefab (at a spawn, and for enemies near Jin) | `legends: flavors: prefab <data> (<class>, at its spawn): N looks, M named` then the ids, named when the dictionary knows them |
| **P6** each person's flavors at his spawn (400 lines at most) | `legends: flavors: <who> (<class>) spawns with 1: random` |
| **P7** the spawn manager, once a load | `legends: spawn manager ...: K kinds it may spawn now, 592 spawnables in its data, S stand-ins, the mask M`, then `legends: spawnable <i> brute_oni may spawn|NOT loaded (pack ...)` for each |

## The log lines

```
legends: phase 2: the flavor hook (looks) ready, the spawn manager's reading ready
legends: phase 2: looks OniShieldman oni_shieldman_mask, OniArcher oni_archer_mask, oni_mask; spawn brute_oni, oni_berserker, 2 a fight
legends: looks: 1A2B3C40 (Shieldman) spawned with the look oni_shieldman_mask (3 flavors applied)
legends: looks: 1A2B3C40 (Brute): his prefab carries none of the `looks` (41 flavors): the game's own look
legends: spawn: made a member of brute_oni (1 of 2 in this fight)
legends: spawned 1A2B3C40 appeared: OniBrute, 300 health, prefab 2B3C4D50 (12 looks)
legends: spawn: oni_lord not made: the spawn manager may not spawn it (its prefab is not loaded) (phase 1 goes on)
```

## Fail-safe

- Every byte the hook and the readers rely on is checked at start (the flavor apply's prologue,
  its once-only test, its table lookup, the binary search, MaySpawn's table, the stand-ins, the
  spawnables). Any difference: `NOT ready`, no hook, phase 1 as before.
- `looks` changes a call only when the prefab carries the look (the same search the game does,
  read in place). Otherwise the game's call is left as it is.
- `spawn` makes nothing unless MaySpawn says yes for the kind. Members that never appear are
  taken out of their roster again.
- Spawned members are roster members: as with the horde, the roster may wait for them, and they
  may be saved with the roster's members. Test on a throwaway slot (the save folder backed up).
- A genuine Oni (archetype 51 and up already) is not in the swap book: `hits` does not apply to
  him, so he takes the game's own Oni share of a hit (a third). Phase 3 can add him to `hits`.

## The owner's headset test (phase 2)

1. Back up the save folder; use a throwaway slot. Make `legends_enemies.txt` with:
   ```
   chance 1
   probe
   looks OniShieldman oni_shieldman_mask
   looks OniArcher oni_archer_mask
   looks oni_mask
   spawn brute_oni
   spawn oni_berserker
   spawns 2
   ```
   and `enemy_census.txt`. Start the game from the launcher.
2. The log's start: `legends: phase 2: the flavor hook (looks) ready, the spawn manager's reading
   ready`, and the `phase 2: looks ...; spawn ...` line.
3. Load the save and ride to a Mongol camp or patrol you have not met since loading (looks are
   given at spawn). Start the recording; fight the whole group in VR.
4. Look at the enemies before the fight: Oni masks on the shieldmen, archers and swords? Two
   extra enemies once the fight starts (brutes, berserkers)? Do they fight, guard and die?
5. Quit to the title. Read the log: the P7 lines (which Legends kinds `may spawn`), the P5
   tables (are `oni_mask` and the others among a Mongol prefab's flavors), the `looks:` and
   `spawn:` lines, and no crash.
6. Delete the file at the title, load the slot again and check the camp: the game's own Mongols,
   no masks, no extras (the save left alone), or note what stayed.

# Phase 3: the Oni rules on the Oni groups (2026-12-14, feat/legends-oni)

The beta gate "New enemies, from the Legends mode". Code: `OniGroups.h` (the rules, in
`spawn_system_selftest`), `OniGroupsGame.cpp`, `LegendsEnemies.h` (`Called`, `CallFateOf`, in
`legends_enemies_selftest`) and `LegendsEnemiesGame.cpp` (`CallOni`).

## What the logs showed

Every run of 2026-12-12 to 12-14 (`tsushimavr.log` and `.1` to `.10`): each Oni group of its own
started (`oni: group N starts: systemic roster ... made Oni at its start`), then `members of
brute_oni, shieldman_oni, oni_archer still have no person after 20 s`, then `ended (the game made no
person in it)`. Not one Oni appeared, and each such group took a Mongol group away. The pools make
people only of the kinds they spawned.

Proven instead (bout 240, 2026-12-08, the README's clips): a Mongol given the Oni archetype by
`SetArchetype` fights by the Legends class rules: the Oni archer rolls away from the katana, the
Oni berserker guards each cut and answers it, and the game lands a third of a hit on an Oni.

## How it works now

- **A group is a claimed roster.** While a group is due, the next roster the systemic pools spawn
  40 to 150 m from Jin, of fighters with an Oni counterpart (no villager or animal), is claimed and
  left as the game made it. Kinds not seen yet are fine now (a fighter with no counterpart keeps
  the game's rules). The bigger groups leave it alone (`OwnsRoster`), so it is never tripled.
- **Each fighter gets the Oni rules.** Four times a second every living fighter of a group (the
  game's and the mod's) is handed to `legends::CallOni`. Once he has been in the world for a second,
  he gets his Oni archetype with phase 1's swap: brutes and heavies become OniBrute, shields
  OniShieldman, archers OniArcher, swords and spears OniBerserker. Then he has the Legends class
  rules: the archer's rolls, the berserker's guard, the Oni share of a hit, `hits`, and damage.txt's
  Oni counts (8, the Oni brute 9). The killing blow gives his own archetype back, so the kill counts
  as the story's. This works anywhere in the world, not only within 80 m, and whatever `chance`
  says (the Mongols stay the game's: `chance 0`).
- **Filled to `size` through the one spawn system.** Copies of the roster's own entries (the
  bigger groups' proven path, with the person beside a living member), at most 2 a look and 750 ms
  apart, and never past 8 in a group (nine times a group crashed the game once). Their persons
  become Oni the same way. The roster save component's arrays still grow with each member.
- **The red tone** (`legends_world.txt`) follows every living Oni archetype near Jin, so it follows
  these groups.
- **`genuine`** keeps the old conversion to the Legends kinds (experimental: no person so far).

## The masks (2026-12-14, feat/oni-masks; `masks` in oni.txt)

Before: the probes of 2026-12-12 to 12-14 (`looks_probe`) found **none** of the 21 Oni look names
in any Mongol prefab (`Oni looks carried: 0`, rows and model groups both), and a scan of
`core_common` found no mask name stored as a flavor id.

**Found [data, the player's own unpacked `core_common` and meshes, `tools/head_groups.py`'s table
search]: the masks are model GROUPS of the story's Mongol models.** A group's hash is the game's
name hash of `"<mesh>_grp"` (Dismember.h, proved on the game's own rows), and the probe had tried
the bare mesh names. All 13 melee/ranged group tables of `core_common` (the 145 and 147 group
models the probe logged in the game) hold `mongols_melee_oni_mask_01` (+`_hair`),
`mongols_melee_oni_mask_02_mask`/`_hair`/`_rope`, `mongols_ranged_oni_mask_01` (+`_hair`) and
`mongols_ranged_oni_mask_02_main`/`_hair`/`_rope`; all 6 heavy tables hold
`mongols_heavy_oni_mask` and `mongols_heavy_oni_hair`. The masks' materials have an emissive map,
so the red eyes come with the mesh. (`mongols_legends_bust` and `mongols_heavy_01_legends_bust` are
groups there too: very likely the Legends body; not used yet.)

**How it works** (`OniMasks.h`, in `legends_enemies_selftest`; `OniMasksGame.cpp`): when
`legends::CallOni`'s swap gives a fighter his Oni archetype (the Oni groups, the fortress), on the
game's thread:

- the set: the heavies' model gets the heavy mask and its hair; the others a mask of their role
  (archers, the flags' ranged bit: a ranged mask; the rest melee), 01 or 02 by the person, and only
  a set whose every group is on his model;
- every shown helmet, hat, mask and hair group of his (HeadGroups.h's Gear and Hair, and
  `mongols_head_hair_long`) is hidden by RemoveGroup `+0x58F150`; his head stays;
- the set's groups are shown by AddGroup `+0x587700` (the same bytes the samurai creator checks);
- once a second each masked fighter is checked: a mask the game took off is put back (3 times at
  most). A fighter gone from the world is forgotten. A fault in either call: no more masks until the
  game restarts (the Oni rules go on).

The `looks_probe` now also tries the `_grp` names, so its `Oni looks carried` lines show the groups.

Log lines:

```
oni: masks on: each fighter given the Oni rules wears his model's Legends Oni mask (the helmet and hair under it hidden)
oni: masks: the game's AddGroup (+0x587700) and RemoveGroup (+0x58F150) found: the Oni get their masks
oni: masks: 1A2B3C40 (OniBerserker): the Oni mask mongols_melee_oni_mask_02 on (3 of its 3 groups shown, 0 were already), 4 helmet/hair group(s) hidden under it
oni: masks: 1A2B3C40 (OniArcher): no mask (his model, 98 groups, carries no Oni mask)
oni: masks: 1A2B3C40 (OniBrute): the game took the mask mongols_heavy_oni_mask off: put back (1 of 3), 2 hidden again
oni: masks: 5 Oni masked in the world now; 7 masked so far, 0 without one (a line each), 0 put back ...
```

Not done: the genuine Oni kinds (which may come masked) still get no person from the pools; a red
tint or smoke on the body (no Oni particle system is in the story prefabs' tables).

## oni.txt words (new)

| Word | What it does |
|---|---|
| `adopt <m>` | also claim the nearest standing hostile roster (a camp, a patrol) within m of Jin when a group is due (0 to 300; none by default): Oni found quickly. Only where the change is not seen (out of the head's view, or 100 m away; never nearer than 30 m), and with `masks` only rosters whose every fighter's model carries an Oni mask (the Mongols'; bandits, ronin and pirates are skipped) |
| `abilities [1\|0]` | the Oni archers' arrow mortar and the Oni shieldmen's shield molotov at the samurai (Phase 4; on with no word); `abilities 0`: their weapons only |
| `genuine` | the old conversion to the Legends kinds (no person so far) |
| `bridge_probe` | development only: the Legends bridge's find-only log every 10 s (the pack table, the pack requests, the mode field, the factory slots; docs/LEGENDS-BRIDGE.md); writes nothing |
| `masks [1\|0]` | each fighter given the Oni rules wears his model's Legends Oni mask, the helmet and hair under it hidden (on with no word; the shipped file says `masks`); `masks 0`: the game's look |
| `test [m]` | development only, for a quick headset test: the nearest standing hostile roster within m of Jin (150; 10 to 300), by the same rules as `adopt`, is adopted as an Oni group, the next 10 s after the last (unless `every` is given), and no far systemic roster is claimed. Logs `oni: test: no standing hostile roster to adopt ...` (why, every 10 s) or `oni: group N adopted (test, oni.txt)` |

The shipped `oni.txt` is unchanged (`groups 2 size 3 every 45 near 40 far 150`), and now means
the Oni rules. `legends_enemies.txt` must be there (it is shipped): it carries the swap.

## The Oni's weapons (2026-12-15, feat/oni-weapons)

The Oni keep the Mongol fighter's own weapon: no Oni weapon type exists in the game's table of 80
(`WeaponTypes.h`; no kanabo, Oni bow or Oni blade, and no such string in the exe), and the logs show
an OniArcher dying with a saber 8 and a Mongol longbow 20, an OniBerserker with a spear 15, an
OniShieldman with a round shield 17. Each of these drops and can be taken as the Mongols' does
(`ForeignWeapon.h kClasses`; the OniBrute's mace 33 is the kanabo class). Details and the rows added
for the remaining types: [WEAPON-SYSTEM.md](WEAPON-SYSTEM.md) "the remaining types, and the Oni's".

## What the logs of 2026-12-14 showed (fix/w2-oni-collision, 2026-12-15)

Eleven runs, about 40 groups claimed from the far systemic rosters (124 to 148 m from Jin, 1 to 6
members each): not one person came in any of them within the 60 s give-up (`oni: group N ended
(the game made no person in it)`), so no Oni, no mask and no red tone was ever seen. The bigger
groups do see persons in other systemic rosters at about 135 m, so why these got none is still
open: a claimed group with members and no person after 20 s now logs what its first member holds
(`oni: group N: own roster ...: N member(s), no person after 20 s (the first member ... holds ...,
vtable ...)`). Until that is answered, `test` (above) is the reliable way to meet Oni: standing
rosters near Jin have their people, and the Oni rules, masks and red tone follow them.

## Transformed out of sight (fix/oni-transform, 2026-12-15)

The owner (headset): "Onis get mask but take too long to transform". The log of 08:56: `test`
adopted four bandits at 60 m (`no mask (his model, 250 groups, carries no Oni mask)` for all
four: only the Mongols' models carry the mask groups), then single Mongols at 48, 5, 18 and 6 m,
already in the fight, so the change was seen. Now (`JudgeAdopt`, `PickAdopt` in OniGroups.h,
in `spawn_system_selftest`) a standing roster is adopted only if every living fighter's model
carries a mask (read from the model: `onimasks::Carries`), and only out of the head's view or at
least 100 m away, never nearer than 30 m. `test` reaches 150 m by default. The systemic claims
skip rosters with an entry whose kind carries no mask (bandit, pirate, ronin flags, or a model
read earlier). Each group logs where it was adopted (`at (x, y) m, N m from Jin, out of view;
models carrying an Oni mask N of M`) and, once its fighters are Oni, `oni: group N transformed
T s after its claim: N Oni, masks on N of M, the nearest D m from Jin, K in view`.

## For the fortress (OniGroupsGame.h)

- `uint32_t AdoptRoster(roster, size, who, why)`: a hostile roster of the game's (a garrison, or
  one the caller filled through `spawnsys::Spawn`) becomes an Oni group. Each living fighter
  becomes Oni, and the mod adds members up to `size` (1 to 8). It is not counted in `groups`, and
  it works with oni.txt off. Returns the id, or 0 with `why`.
- `bool MakeOni(person)`: one fighter gets the Oni rules.
- `int OniAlive(group)`: the group's living Oni, -1 once it has ended. Groups end at a load, so
  adopt again after one.

## Log lines

```
oni: oni.txt there: ON, up to 2 Oni group(s) at once, 3 Oni each, one every 45 s, each a roster of the systemic pools claimed at its start, its fighters given the Oni rules, 40 to 150 m from Jin; adopt none
oni: group 1 starts: systemic roster ... (started in a systemic spawn, ...), 3 entries; the game makes its fighters and each gets the Oni rules (its Oni archetype), up to 3 with the mod's; 131 m from Jin; 1 group(s) live of 2
oni: group 1 adopted (adopt, oni.txt): roster ..., 4 member(s), 4 fighter(s) living, the nearest 35 m from Jin; each gets the Oni rules, and the mod adds 0 up to 4
legends: swapped 1A2B3C40 Archer -> OniArcher
oni: group 1: 3 of its fighter(s) now Oni (the Oni rules): OniArcher, OniBerserker, OniBrute
oni: the Oni rules (on): 3 Oni alive in the groups now; 3 fighter(s) called, 3 given their Oni archetype by the swap, 0 refused (legends_enemies.txt off?); 1 adopted standing (0 a caller's now)
legends: oni 1A2B3C40 killed by hit 8
legends: restored 1A2B3C40 (killing blow)
```

# Phase 4: the real Legends Oni (research and build, 2026-12-15, feat/legends-oni-real)

The owner (2026-12-15): "real Legends Oni". Research first: the logs of 2026-12-14 and 12-15
(`tsushimavr.log`, `.1` to `.10`, read only), a read-only copy of the exe (v1053.9.1110.1020,
pefile/capstone), and the earlier research (`captures/LEGENDS-ENEMIES-RESEARCH-2026-12-07.md`,
`LEGENDS-ENEMIES-PHASE2-2026-12-08.md`, `LEGENDS-LOOKS.md`). Clean room: no other mod's code or data.
Tags: **[static]** read in code, **[live]** in the logs, **[guess]**.

## 1. How Legends makes its Oni, and why ours get no person

- **There is no Oni body.** The Oni are the story's Mongol prefabs with the Oni options: the masks
  are model groups of the Mongol models (phase 3), their materials glow red; `mongols_legends_bust`
  is a group too. No Oni character package exists; named characters have their own (`khan.xpps`, ...)
  [data, phase 2].
- **The genuine kinds** (`brute_oni`, `oni_berserker`, `shieldman_oni`, `oni_archer`, ... 592
  spawnables of `core_common`) pass the spawn manager's MaySpawn for some kinds in story [live,
  `kinds brute_oni ready, ...`], but no member of one ever got a person in any run [live]. The member
  is made; its person is the spawn request's, and the encounter asks for its characters' assets by
  the members' kinds (+0x8AD420). The Legends missions (`m_lm_*`) hold the Oni rosters, spawners and
  scripts and are never streamed in story [data]. Most likely the kinds' character requests wait on
  Legends-only data that never comes [guess, medium].
- **The mode byte** `+0x1D865F8` (1 Legends, tested by `+0x59A960`) also picks the sound package
  (`legends_mode_sound`), skips the story's death handling (`+0x69072A`) and steers the online
  session. Setting it in story is not safe and was not tried.
- **Our far claimed rosters with no person** are a different matter: plain Mongol rosters of the
  systemic pools, left as the game made them. The new line of 2026-12-15 09:46 says the first member
  holds nothing where its person goes (`holds 0000000000000000`, 103 m from Jin) [live]: the game had
  not asked for the person at all. The pools make a roster at 100 to 150 m and, most likely, its
  people only once the player comes near [guess]. A group that ends with no person now logs how near
  the samurai came (`oni: group N: no person: ... came no nearer than D m`), which answers it in the
  next run. Until then `test` / `adopt` (standing rosters, people there) is the way to meet Oni.

## 2. The Oni's abilities by name [static]

| Name | What it is in the exe | Single player |
|---|---|---|
| `OniArrowMortar` (+0x116BBA0), `OniArrowMortarFragment` | ammo kinds 5 and 6 of the one ammo spawn `+0xBABA70` (kind -> slot table `+0x1274C00`: slots 0xF and 0x10) | the spawn makes it from the game's global object slots (`+0x33C88E0`, 60 counted pointers, read by `+0x659010`), which a script native fills (`+0xCF2DC0` -> `+0x659130`). Whether story fills slot 0xF is read live (`TemplateLoaded`) |
| `OniShieldMolotov` (+0x116C0D8), `OniShieldMolotovFire` | ammo kind 26 (slot 0x2E); its fire an effect-script name | the same: read live |
| `OniCharge`, `OniChargeBackDash`, `OniTeleportDash` | bits 0x20000, 0x10000 and 0x4 of an AI action mask, named by `+0x82EC00` beside `BackDash`, `Nock`, `Pull`, `Fire`, `GrenadePrime`, `DaggerThrow` | moves of the Legends Oni's own move sets (their behaviour data): nothing the mod can call. Not built |
| `OniAura` (+0x116C488) | only a name in the game's list of effect-script names (beside `GhostParticleSystem`, `ShamanBuffReactEffect`, `WindupEffectsDodge`); no code reads it | no resident particle system of that name (the psys index found none of the Legends `fx_` names in memory). The red tone (`legends_world.txt`) stays the aura. Not built |
| `OniElite`, `TribeOni` | archetype flag names | already used (the Oni archetypes) |

## 3. What was built: the abilities on our Oni (`abilities` in oni.txt)

Code: `OniAbilities.h` (pure, in `legends_enemies_selftest`), `OniAbilitiesGame.cpp`, and
`SmokeAtPointGame` (the throw now takes another thrower, an exact speed and an arrow's damage;
`TemplateLoaded` reads the slot). On with no word (the shipped oni.txt is unchanged);
`abilities 0` turns it off.

- Each living Oni of a group (the systemic, `adopt`/`test` and the fortress's) is offered four times
  a second. **Oni archers** (OniArcher, OniArcherElite) lob the **arrow mortar** at the samurai from
  12 to 45 m, once each 14 s; **Oni shieldmen** (OniShieldman, OniShieldmanElite) throw the **shield
  molotov** from 5 to 18 m, once each 16 s. Only while the Oni targets the samurai (his target spec,
  NoGlints.h), never in the first 4 s after he became Oni, and at least 3 s between any two uses.
- The projectile is the game's own: made by the ammo spawn at his raised hand, its owner the Oni
  (its hits are his), launched along a lob solved to land on the samurai (2.4 s for the mortar,
  1.1 s for the molotov), a bomb fused where it comes down.
- The Legends ammo when its template is loaded; otherwise its story stand-in: three fire arrows
  (ammo 1) falling on and round the samurai for the mortar, the Mongols' fire bottle (ammo 16) for
  the molotov. A stand-in arrow with no hit of its own hits for 20.
- Logged: the templates at the first use, each use, and a summary every 10 s.

Log lines:

```
oni: abilities on: the Oni archers lob the arrow mortar at the samurai (12 to 45 m, once each 14 s), ...
oni: abilities: the game's ammo templates here: OniArrowMortar NOT loaded (its stand-in FireArrow loaded), OniShieldMolotov NOT loaded (its stand-in ThrowingBottleMongol loaded)
oni: abilities: OniArcher 000001A2B3C4D500, 27 m from the samurai, used the arrow mortar (OniArrowMortar): 3 of 3 FireArrow made (its stand-in: the Legends template is not loaded here), 3 launched at 1250 cm/s, landing in 2.4 s
oni: abilities: OniShieldman 000001A2B3C4D600, 9 m from the samurai, used the shield molotov (OniShieldMolotov): 1 of 1 OniShieldMolotov made (the Legends ammo), 1 launched at 900 cm/s, landing in 1.1 s
oni: abilities: 2 Oni archer(s) and 1 Oni shieldman/men in reach of the look; uses so far: arrow mortar 3, shield molotov 1 (...); not now: ...
oni: group 3: no person: 2 member(s); the samurai was 131 m from its spawn place at its start and came no nearer than 118 m (...)
```

Not done: the Oni charge and teleport dash (the Legends move sets), the aura as a particle system,
and genuine Legends kinds with people (blocked on Legends-only data, section 1).
