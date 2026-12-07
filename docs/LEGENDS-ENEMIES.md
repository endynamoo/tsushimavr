# Legends enemies in single player (phase 1)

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

The file in the game folder turns it on; an empty file is enough. It is in the launcher's
development list and `tools/uninstall.ps1` removes it. It is read live: delete it and every living
swapped enemy gets his own archetype back within a quarter of a second.

| Word | Default | What it does |
|---|---|---|
| `chance <0..1>` | `0.5` | the share of the game's enemies swapped, decided once per person |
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
