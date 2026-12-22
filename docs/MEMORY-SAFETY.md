# Memory safety: every write into the game's memory (the memory gate)

2026-12-18, beta day. Code: `src/core/GameWrite.h` (the gate), `src/game/GameWriteGame.h` (its game side),
`tests/memory_gate_selftest.cpp` and `tests/memory_gate_allowlist.h` (the enforcement).

## Why

Bout 394 crashed with an access violation in the game's own code (+0xC007AC), writing through
0x4780000025A. That pointer's low half had become 0x252 (594, the tanto's holster joint).

The mod had remembered the tanto's object across frames (`attachedItem` in CameraProbe.cpp DriveTanto).
A death freed the tanto, and the heap gave its memory to another object. The mod then wrote "back on its
own joint 594" into `attachedItem + 0xF0`, which was by then that other object's pointer. The game used
that pointer three minutes later.

A use-after-free write corrupts an unrelated object, so it crashes far from its cause. That makes it the
worst kind of bug to find. The first fix was 293c751a2 (StillCarried). This document and the gate make
the rule general.

## The classes

Every write into game memory falls in one of these classes:

| Class | Meaning | Safe? |
|---|---|---|
| FRESH | The address was read from the game's live structures in the same call. Examples: walked from a global in the exe image, re-found in the game's own list, or the hero read this frame. | Yes |
| HOOK-OUTPUT | The game handed the address to the mod inside the current hook: a register (`ctx.rcx`, `ctx.rsi`...), a stack slot, an out-parameter, or the pose job's joint palette. It is written before the hook returns. | Yes |
| STATIC | The address is in the exe's image (.data, .rdata, .text, vtables, the import table) and is never freed. | Yes |
| MOD-OWN | The mod's own memory: our specs, buffers and stand-in objects. These sites are listed but excluded. | Yes |
| REMEMBERED | The address, or the object it sits in, was kept across frames or calls (a static, a global, an atomic, a member, a queue, a put-back record). This is the dangerous class. | Only through the gate, or re-validated in the same call |

There are three ways a REMEMBERED write can be acceptable:

- **Through a GameObjectRef.** The write goes through the gate.
- **REMEMBERED-revalidated.** The very object is re-found in the game's live list in the same call before
  the write, or its class vtable and liveness are checked in the same call. Examples: StoryHide's node
  re-found in the graph, RealHit's Strikable, the bamboo stalk's ReadStalk, the taken weapon's
  IsWeaponObject.
- **REMEMBERED pinned.** The mod holds its own reference count on the object, so the game's count cannot
  free it. Examples: Chi-Homura's psys and sound handles, the quests' alert item, the held rosters.

## The gate (core/GameWrite.h)

A remembered game object is a `game::GameObjectRef`. It holds three things:

- the object's address,
- the vtable it had when it was taken (0 for a plain struct),
- the **world generation** it was taken in.

`Write(offset, bytes, size, site)` and `Read(...)` ask the virtual `Valid()` first. A refused write writes
nothing and logs one line for its `site`. The first refusal at a site is always logged, then at most one
line per 10 s with a count, from a fixed table of 64 sites. `Allow(site)` is `Valid()` with the same log
line, for a game call on the object (a write by proxy).

The design is allocation-free: a ref is three words plus a vtable pointer.

Each kind of remembered object inherits the base and adds its own live check (the owner, 2026-12-18:
"Should make it a class so you can inherit it"):

| Class | Valid while | Where |
|---|---|---|
| `GameObjectRef` | Its vtable is the same and the world generation is unchanged since the take. | GameWrite.h |
| `ListedRef<Listed>` | Its vtable is the same and the game's list still has it. The list is the authority, so the ref survives a generation bump while the object is still listed. | GameWrite.h |
| `PartRef` | Its owner is valid and the owner's pointer at +link still names it (read again each time). For a pawn's comp. | GameWrite.h |
| `HeroRef` | It is still the game's local hero (`[exe+0x34DBC30]`, read again). A death keeps him; a load or a respawn into a new pawn refuses. | GameWriteGame.h |
| `CarriedThingRef` | The hero's carried things still hold it (`camera::HeroCarries` = StillCarried, the game's list read again, with the carried-thing vtable). | GameWriteGame.h |
| `AmmoRef` | The base check, and the object is still on the game's update list (+0x598 != -1, as KunaiTick asks). | CameraProbe.cpp |
| `MenuRowRef` | Its vtable is still a menu row's. The title's pauses do not make a new row, so the generation does not apply. | MainMenuGame.cpp |

`WriteFresh(at, bytes, size)` is the thin path for FRESH and image addresses: no guard beyond the fault catch.

### The world generation

`game::Generation()` starts at 1. `GameWriteGame.cpp NoteWorld` bumps it once per image of the main view,
called from OnSetPose before the feature table's rows, on any of these:

- **A death**: life alive or downed, then dead. Read from `realhit::JinState`.
- **The respawn**: dead, then alive.
- **Another hero object**: a nonzero hero that differs from the last nonzero one (a load, a respawn into a
  new pawn).
- **The title menu's camera** coming up.
- **A pause in images of 1.5 s or more**: a load.

`RigMapGame NoteWorn` also bumps it when the worn model changes (a model swap). Every bump logs one line:

    memory gate: world generation N (<why>): every remembered object taken before is checked again before a write

A refusal logs:

    memory gate: REFUSED a write at "<site>": the <kind> <addr> (vtable <v>, taken in generation G, now N): <why>; nothing written (K more refusal(s) here since the last line)

Threads: a ref belongs to one thread, or the owner's lock covers it. A check followed by a write is not
atomic against the game freeing the object on another thread at that instant. That window is a few
instructions instead of minutes; the generation and the live lists close the rest.

## The inventory (2026-12-18, test/beta 293c751a2)

The scan (`memory_gate_selftest --list`) found two kinds of entry in src/game, src/xr, src/core and
src/render:

- **206 raw write lines in 159 functions.** These are memcpy into a cast address, `*cast(x) = `,
  `cast(x)[i] = `, Interlocked on a cast, a non-const pointer from a cast, a cast passed first to a
  writer, and VirtualProtect.
- **The calls of every writer, counted per file.** That is 330 counted calls in all.

Five read-only reviews classified each site and traced every address to its origin:

- CameraProbe.cpp 1-16500
- CameraProbe.cpp 16501 to the end
- combat and AI
- jutsu, world and menus
- stereo, render, xr and core

src/xr and src/core write no game memory directly. Rough totals by site:

| Class | Sites (about) | Where |
|---|---|---|
| HOOK-OUTPUT | 177 | Slicing's draw site (SliceDrawGame `SiteBKeeps`, two stack slots); The pose palette writers (CameraProbe, HitReact, Ragdoll, Decap, DeathProbe, Kanashibari), the damage hook's hit (HitsToKill, Suffering, Urami, LegendsEnemies, MoreEnemies, HurtReact), RoomMove, MoveSolve, BigJump, the stereo hooks, TitleScene, SpawnZones |
| STATIC | 80 | Craft counts, quick-fire, the clock and sun, the stereo slots and stamps, MoreAttackers tables, PadInject vtable slots, the import table |
| FRESH | 55 | The hero's health and resolve from `[exe+kLocalHero]` or this frame's jin, effects just spawned, the menus walked this call, the katana and the tanto in ListThings this call |
| MOD-OWN | 30 | FakeAttack's and RealHit's specs and plans, GhostClones' specs, g_lodFake, EnumWindows params |
| REMEMBERED | 95 | 25 through a ref now (below), about 45 re-validated in the same call, about 18 pinned by the mod's own count, 7 not migrated (below) |

### Every REMEMBERED site and its guard

All line numbers are of fix/memory-gate.

**Migrated to the gate:**

| file:line | Target | Was | Now |
|---|---|---|---|
| CameraProbe.cpp:9482 | the tanto's carried thing +0xF0 (back on 594) | `StillCarried` (293c751a2) | `game::CarriedThingRef attachedItem` (vtable from the list + HeroCarries). The attach write at :9469 only while the ref holds the very thing. |
| CameraProbe.cpp:25357-25361 | Jin's launched arrow +0x120..0x128, +0x630.., +0x640.. (FollowArrow) | the vtable from the launch only; the arrow remembered from OnArrowLaunch, written on the next hero image (can be late, after a menu, a death or a load) | `AmmoRef g_arrowWatch.ref` (vtable, generation, still on the update list) |
| CameraProbe.cpp:6378 | the rein attach probe's put-back (rein_attach_probe.txt, dev only) | a value compare | `g_attachRef` (plain field: the generation) |
| CameraProbe.cpp:7786, 7805 | the raised katana's thing +0xF0 | the remembered `item` re-found in ListThings this call | writes into `katana->item`, the list's entry this call (FRESH by construction, the same object) |
| FakeAttack.cpp:861, 872 | the katana +0x5E8 (the stance row) | `g_katana` from Begin, non-null only | `g_katanaRef` (CarriedThingRef) |
| FakeAttack.cpp:1082, 1088 | Jin's comp +0x570 (the pair's weapon) | `g_jinComp`, non-null only | `g_compRef` (PartRef of `g_jinRef`, HeroRef, link +kComp) |
| FakeAttack.cpp:1648 | Jin's comp +kTarget (the lent spec) | as above | `g_compRef` |
| FakeAttack.cpp:1665 | Jin's comp +kTarget (given back at End) | as above (End runs on a death's or a load's frame) | `g_compRef`: a death keeps him the hero, so it is still given back; a new hero is not written |
| FakeAttack.cpp:1740-1767 | Jin's comp +0x500/+0x570, the katana +0x678, the foe's comp +0x10B8 (the events and their put-backs) | `g_jinComp`/`g_katana`/`g_foes`, non-null and value compares | `g_compRef`, `g_katanaRef`, the foes' `g_foeRefs` (taken at Begin) and a PartRef of each, `Allow()` first (:1704) |
| FakeAttack.cpp:2175, 1837 | the paired deflect (the game's evaluator on comp and katana) and the lent outcome's removal (game calls) | nothing | `Allow()` on the refs |
| MainMenuGame.cpp:839-840, 1827-1828 | title and pause-menu row places (+kLocalX/Y) | a value compare | `MenuRowRef` taken with the row vtable expected at each write |

**Re-validated in the same call (left as they were):**

| file:line | Target | Guard |
|---|---|---|
| CameraProbe.cpp WriteLocal/WriteTurn callers (quiver, bow; 11 calls) | carried thing +0x110..0x128 | FindThing walks the hero's list this call (hero vtable checked) |
| RealHit.cpp LowerHealth (4232, 5816, 6880, 7689, 12779), Warn (1621/1622, 1886) | enemy +kHealth, comp +0x564/+0x56C | Strikable/StrikableNow (person vtable, health, not an ally) in the same call |
| RealHit.cpp 7871, 8030 | Jin's comp +kAttackTarget | g_jin is stored by Update this frame before those calls |
| BlockHit.cpp:1542 | Jin +0x1974 | written in the damage hook only when the request names g_jin |
| GhostClones.cpp:461 | the clone's +0x3670 | IsPerson (vtable) this call |
| ForeignWeaponGame.cpp:408, 817 | the taken weapon +0x110/+0x120 | IsWeaponObject (vtable) + in world this call |
| MoreEnemies.cpp:1720 | an ally +kHealth | IsPerson + archetype + life this call |
| StoryHideGame.cpp:267, 290, 338 | task-graph node flags | re-found in the live graph (slot + NodeId) |
| Overrun.cpp:415, FortressReact.cpp:1067/1085, BattlefieldDead.cpp:647/648 | pool caps and spacing (put-backs) | re-derived from a fresh manager; manager, name and value checked |
| BambooCutGame.cpp:381-390, 443-444, 565 | stalk props | ReadStalk/Same (breakable vtable, in world, data) this call |
| MainMenuGame.cpp Redo (1776, 1898, 1901, 1962) | text box +kBoxDirty | box vtable + text id this call |
| SpawnSystem.cpp:827 | the encounter's lists | ObjectLive (magic + count) this call |

**Pinned by the mod's own reference count (left as they were):**

| file:line | Target |
|---|---|
| ChiHomuraGame.cpp:419, 431, 437, 695, 714, 720, 737 | psys and sound handles +8 (`--refs`), and the game's Stop/Release |
| IbukiGame.cpp:211, 313; RaikenGame.cpp:218, 364 | psys handles +8 |
| FakeAttack.cpp Release (396, 2159) | the held outcome +8 |
| SpawnSystem.cpp:743, 773, 1052 | held/rescued rosters +kRefs |
| LegendsBridgeGame.cpp:587, 867 | pack requests +kReqRefs |
| QuestsGame.cpp CallPost/CallDrop | the alert item +kItemRefs |

These are not migrated because a refusal would leak the mod's count, and the object would stay alive for
good. Open question for the beta: does the game's teardown on a load free them regardless of the count?
If it does, the `--refs` after a load (Chi-Homura's StopAll after a stall, Ibuki's StopRing, Raiken's
StopAll on a new Jin) are use-after-free writes, and the fix is a vtable-only ref (the psys vtable) on each.

**Not migrated (why):**

| file:line | Target | Why |
|---|---|---|
| FastTravelUnlockGame.cpp:409 (Restore) | map locations +kField (discovery bits) | A refusal would leave a location marked discovered: save state. It is value-checked (StillOurs), and the map is cleared on a hero change. Risk: a load and the switch flipped in the same tick. |
| SpawnZonesGame.cpp:465, 466 | pool and group spacing put-back | Remembered between two hooks of one draw call (OnSpot, then OnProxy); a value compare. Low. |
| CameraProbe.cpp:29426 (OnBuilderReturn) | the builder's camera | `t_base` is thread_local, set by the entry hook of the same call (an entry/return pair). Legacy research hook (legacy_camera_hooks.txt). In effect HOOK-OUTPUT. |
| render/HudSplit.cpp:584, 682 | the UI render target | GPU commands only (barriers and a copy recorded on the game's list); no CPU write. |
| StereoHistoryGame.cpp:440/479, StereoBuffers/Finish swaps | STATIC slots that receive the mod's long-lived copies | The address is static; the content is game-heap objects the mod made once. UNSURE whether a resolution, quality or device change frees them. |

### Reads through remembered pointers, then written (the tanto pattern)

- **FollowArrow:** the values come from reads through the remembered arrow. Gated now: the write asks the
  AmmoRef.
- **GhostClones:** `ClonePerson(s.member)` reads through a remembered member, then WriteFaction. The person
  is vtable-checked (IsPerson) before the write.
- **FakeAttack TellTarget:** `foeComp` is read through a remembered foe. Gated now: the foe's ref and a
  PartRef link check.
- **RealHit.cpp:12900:** writes the remembered `g_finishTarget` (a pointer VALUE) into Jin's
  +kAttackTarget every frame while the move waits, with no vtable check. The game would then read a
  dangling pointer. This is a value hazard, not an address one; a follow-up.

### Game calls on remembered pointers (writes by proxy, not migrated; for the next pass)

- **CameraProbe:** SetAmmoVelocity on the kunai and arrow flights (vtable + update list checked in the same
  tick), and `smokeatpoint::Adjust` on g_heroPawn via the gear (no vtable check).
- **FakeAttack:** Close/Push on g_foes; EndOldPairs/EndHeldPairs.
- **RealHit:** MakeHit(g_pendingHit); CallDiveAsk(run.thing).
- **Kanashibari:** PlaceNow/HoldTime/OnKicked on bound enemies (Alive only).
- **Genjutsu, Gofu, ShadowDouble:** queued killers and targets.
- **DecapGame:** Spray on g_bleeds' persons (no vtable check).
- **Overrun:** RefreshMarker over g_mapShown.
- **Chi-Homura:** CallPsys on queued targets.
- **Stereo:** Probe's present queue.

Root pointers: `g_heroPawn` (CameraProbe) is set by ReadHero and never cleared. Every list walk from it
checks the hero vtable, but a freed hero whose memory still holds the vtable would pass. The CarriedThingRef
inherits that, as StillCarried did.

## The enforcement

`tests/memory_gate_selftest.cpp` has two parts:

1. **The guard logic** on fake objects in the test's memory: a vtable change, a bump, a freed page, a live
   list that lost the object, the rate-limited refusal log, and the world watch's events.
2. **The scan** of src/game, src/xr, src/core and src/render, which runs two checks:
   - Every raw write line must sit in a function that `tests/memory_gate_allowlist.h` names, with its class.
   - Every writer's calls are counted per file.

   A new write site, or a new call of an existing writer, fails the test until it is classified. A
   REMEMBERED address goes through a GameObjectRef. `memory_gate_selftest --list` prints every raw write and
   every writer's count.

The scan reads code by hand, with no backtracking regex. It misses writes through a `float*` or struct
pointer received as a parameter, since the cast sits in the caller and is counted there. It also misses
the game's own functions called on an object (listed above).
