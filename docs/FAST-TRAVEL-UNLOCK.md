# Fast travel everywhere: `unlock_fast_travel.txt` (development switch)

Owner, 2026-12-15: "Unlock all fast travel so I can do it fast". This is for a walk-past bout that visits every
activity kind (shrines, Inari, hot springs, haiku, bamboo stands, lighthouses, pillars, loot) so their
prompt text ids can be logged ([WALKUP-INTERACTIONS.md](WALKUP-INTERACTIONS.md)). It is a development switch:
nothing happens without the file, and it is never shipped.

## What the game does (static, build v1053.9.1110.1020, a read-only copy of the exe)

| What | Where | Notes |
|---|---|---|
| Fast-travel gate for one location | `+0x962630(dest)` | 0: the kind is not a fast-travel kind (byte 0 of the 6-byte rows at `+0x121CAD0`). 8: the kind needs discovery (byte `+0x34EA21D + kind*0x24`) and `dest+0x248` lacks bit `0x10`. 7: occupied or the mission is locked. Otherwise the island check. |
| Island check | `+0x962740(dest)` | -1 means allowed from where the player is. Pairs of a hero flag and an island id: this is what keeps Iki and Tsushima apart. |
| Callers of the gate | `+0x8EF200` (the map), `CAN_FAST_TRAVEL` `+0x8EF350`, `TRY_FAST_TRAVEL` `+0xCEAC60` → `+0x8E7970` | All of them go through `+0x962630`, then the hero's own blocks (`+0x8EF270`, hero flag 0xB). |
| Marker | `+0x963930(dest)` | Draws the level of the highest bit of `dest+0x248` (`+0x6C5B60`). `0x10` is a full marker with its name. `0x8` and `0x4` are the "?" levels. |
| Discovery field `dest+0x248` | constructors `+0x960140` / `+0x9602A0` zero it | Written only by `+0x960960`. |
| The graph's write | `+0x960960(dest, value, flag, reason)` | Called by the task graph when the location's discovery node changes (`+0x6C89F3`, also on load). It writes the field, redraws the marker and sends event 0x257. |
| The game's ask | `+0x966160(dest, value, flag, reason)` | If the location has a node (`dest+0x1B8`), the ask is queued into the graph (`+0x6D7C20`). If it has none, it calls `+0x960960` directly. |
| Askers | `+0x9612A4`, `+0x96246E` (`or 0x10`: discovery volumes), `+0x963352` (`or 3`, completion), `+0x9633C1` (`and ~3`), `+0x966504` / `+0x968C77` (`or 4`), `+0x960E50` (`or 2`, `CLEAR_IS_NEW_IN_MAP`), `+0x9612D0` (the script native: its bits OR the field) | Every one of them computes the new value from the field it read. |
| Fog of war | `+0x7F0560`, `+0x7F0610`, `+0x7F06C0` (the erase calls, gated by hero flag 0xFA) | Not touched: the gate does not read it. Whether markers inside fog can be picked on the map is untested. |

So the save keeps the task graph, not the field. A runtime-only answer is possible: set the bit in the field, and
never let it reach the graph.

**Rejected: answering the gate "yes".** A hook on `+0x962630` alone would leave the marker hidden or as a "?",
because the marker reads the field. The map would then have nothing to pick.

## What the mod does

1. When the file turns on (not `dry`), the hooks go in after their bytes are checked. If any byte differs,
   nothing goes in and nothing is shown. The save folder is then backed up once per launch (the story
   stamp's path), before anything is shown.
2. Every 2 s in play, the walk (the occupation row's walk of classes 0x116/0x117) picks each location
   whose kind is a fast-travel kind and needs discovery, that is not discovered yet and that the island
   check allows from here. For each one it sets `0x10` in the field and redraws the marker. One log
   line per location: `fast travel: shown <Kind> label <id> at (x, y, z) (was 0x..)`.
3. The hook on `+0x966160` works on the real value for a location the mod shows. It puts the real value
   back for the call and passes on the caller's own change (`RealAsk`). The mod's bit is passed only when
   the caller meant it: the two discovery volumes, found by their return addresses, or the script
   native's own bits, taken by a mid hook at `+0x9612D0`. The bit is shown again afterwards.
4. The hook on `+0x960960` does the same for the graph's writes. The game's event and marker see the
   real change. If the game itself now has the place discovered, the mod lets it go
   (`discovered by the game itself`).
5. A new hero means a load: the map is forgotten, the new objects are walked again, and nothing is
   written to the old ones. When the file goes, every shown location is put back and redrawn.

6. **The story's locks** (owner, 2026-12-15: "I need to be unexiled in game to be able to fast
   travel everywhere, can you override it" and "Why can't I mount the horse?"). See below.

What can still reach the save: scripts may read `DISCOVERY_STATE` (`+0xBF8880` returns the field). A
script that polls it could act on a shown place. That is why the save is backed up first.

## The story's locks: exile, the Iki intro, fast travel, the horse

The owner's save was in the story stamp's Iki-intro state ([STORY-STAMP.md](STORY-STAMP.md), bout 256:
`m_gp_exile` complete, `t_iki_intro_lock_fast_travel` and `t_iki_intro_disable_summon_hero_horse`
active). The walk showed 54 places on Iki and counted 261 as `other island`; the horse would not
take a mount, not even the game's own (the RT press reached the game: `ability: JIN asks
000000F72E79D0C9 ... reason 117, arg5 0 ... -> other 0`, 2026-12-15 12:05:40).

**How the game reads these locks** [static, the same build]: they are the player's **abilities**.
The hero's ability set lives at `hero+0x4260`, one byte per ability at `+0x28+ability` (0x117 of
them, `+0xA679C0`). The bytes are worked out by `+0xA72530` from layers the story's tasks push (a
dword per ability: -1 none, 0 off, 1 on), so the save keeps the tasks, never the bytes. Every read
goes through the getter `+0xA6A790` (`movsxd rax, edx; movzx eax, byte [rax+rcx+0x28]; ret`): 49
direct calls, and `+0x8E87A0` (the generic "hero has ability") jumps to it for the hero. The names
are the game's own: the ability name table at `+0x17CB3B8`, index + 7.

| Ability | Read at | What it does |
|---|---|---|
| `ExileKamiagata` 0xFC | the island check `+0x962740` (row 1: island 2, answer 5); the map's island filter `+0x983090` | Held: no travel off Kamiagata. |
| `IkiIntro` 0xFD | the island check (row 2: island 3, answer 6); `+0x9830D0` | Held: no travel off Iki. |
| `FastTravel` 0xB | `+0x8EF270` (the hero's own blocks) | Not held: answer 1, no fast travel at all. |
| `HorseCall` 0x18 | no constant read found (data-driven conditions, not traced) | Not held: no whistle [guess]. |
| `RideHorse` 0x1B | `+0x9CE5BA` | Not held: no riding [guess, by the name]. |
| `SummonHeroHorse` 0x1C | `+0x8F22C5` | Not held: the horse does not come [guess, by the name]. |

**What the mod does:** while the file is on (not `dry`, not `keep_locks`), and once the hook is in
and the save is backed up, the getter is hooked. For the hero's own set (`[+0x34DBC30] + 0x4260`)
and these six abilities only, it answers open: the exile and the Iki intro not held, the other
four held. Nothing is written, no task is asked (no `t_act_*`, no `m_gp_*`, no trophies), and
removing the file gives the game's own answers back at once. The island check then allows
Tsushima from Iki, so the walk shows Tsushima's places too.

**The direct mount's arg5:** `arg5` in the `ability:` lines is the ask's third argument, the
byte "now" (`+0x873320` stores it as a byte; the log reads a qword, hence the garbage above it).
The game's own mount press asks with 0. The mod asked with 1. `mount_direct` now asks with 0
(`DirectAsk.h` `Spec::now`). On 2026-12-15 the arg5 was not the whole story: the game refused
its own asks too, because of the locks above.

## Words

- (empty): every kind the game allows fast travel to.
- `kinds Shrine FoxShrine Onsen Haiku BambooGame SwordKitShrine Lighthouse`: only these kinds. Names
  come from `Fortress.h` `KindName`, or use their numbers.
- `skip <Kind...>`: leave these kinds out.
- `dry`: log what would be shown, change nothing (the locks too).
- `keep_locks`: keep the story's locks as the game has them. `exile` asks them open again (the default).
- `off`.

## Headset test

1. Put an empty `unlock_fast_travel.txt` in the game folder and load a save.
   - Look for the backup line: `fast travel: ... backed up to ...`.
   - Look for many `fast travel: shown Shrine ...` lines.
   - Look for the walk's summary: `fast travel: walk of N locations: ... (shown: Shrine .., FoxShrine .., Onsen .., ...)`.
2. Open the map. Shrines, Inari shrines, hot springs, haiku spots, bamboo stands, lighthouses and
   pillars all over Tsushima show as named markers.
3. Pick a far shrine and fast travel to it. You arrive there.
4. On a save in the Iki intro: look for `fast travel: the story's locks (...) answered OPEN for the
   hero`, `fast travel: the hero's story locks as the game holds them: ExileKamiagata ..., IkiIntro
   HELD, ...`, and one `fast travel: the story's lock <name> (...) is HELD by the game: answered ...`
   line for each lock the game asks about. Then the walk shows Tsushima's places too (no `261 other
   island`). Fast travel to a Tsushima shrine. Whistle for the horse and get on.
5. Remove the file. Look for `fast travel: unlock_fast_travel.txt off: N of N locations put back to
   undiscovered`. The markers go back.
