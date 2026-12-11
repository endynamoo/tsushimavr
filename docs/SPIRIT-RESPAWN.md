# The vengeful spirit: the Legends spawn smoke, final death, hard mode (spirit.txt)

> **Status (2026-12-10):** 🟡 built and on in the shipped defaults (`spirit.txt`), not confirmed in the headset. Hard mode is off.

The owner, 2026-12-10: "pull the animation that the legends get when in the multiplayer mode.
When you spawn in, there's this sort of smoky thing that happens. We should do the same thing
every time Jin spawns in ... not on the intro scene, but after the spirit intro ... to represent
that he's dead and he just can't be killed ... there's no more getting back up. There's no more
you res yourself. Like when you die, you die. And I'm thinking on hard mode, your weapons stay
there, so you have to go back and get them or get new weapons."

Build v1053.9.1110.1020 (Steam 26564530), offsets are RVAs. Tags: **[static]** read in the exe
(pefile + capstone, read only), **[data]** read in the game's own packages (the extracted copies in
`C:\Apps\_tools`, read only, hashes only), **[log]** seen in `tsushimavr.log` (2026-12-10),
**[guess]**. Clean room: nothing from other mods; no game file is shipped (the effect is played by
its key at runtime).

## 1. The Legends spawn smoke: what the game calls it

The game names particle systems (psys, resource kind 0x3C8) by the hash of their names
(`+0x4E0870`: `h = h * 101 + lower(c)`, 64 bits; EffectCatalogue.h `NameHash`), and the packages
hold only the hashes. So names were guessed and hashed (about 63 000 candidates: `fx_legends_`,
`fx_legends_player_`, `fx_hero_` and the like, times spawn, respawn, revive, warp, appear,
teleport, arrive, smoke, ghost, vanish ... and their suffixes) and looked for among every 8-byte
value (at 0 and 4 alignment) of core_common/core_tsu/core_iki (`CORE`), the Legends mission
packages (`m_lm_*`, `LM`) and the story packages (`ST`), the index built for the effect catalogue
(2026-12-08). Names of 10 letters or more are reliable (a chance match of a 64-bit hash is
negligible); shorter ones are not trusted.

| Name | Hash | Where [data] | What it is |
|---|---|---|---|
| **`fx_legends_player_spawn_in`** | `0xF55643D1C0466E41` | core_common `+0x2F998A8`, once, in a record of floats (`15 00 00 00 \| 30.0 \| 15 00 00 00 \| 1.0 \| <hash> \| 1.0`), not a script call | **the Legends player's spawn-in effect** by its name: the default |
| `fx_legends_warp_player` | `0xC27FF682353088D0` | core_common scripts `+0x881908`, `+0x90ECE0`, and a Legends package: the scripts' trigger-by-name op (`01 08 08 00 <hash> 24 08 00 00 dc 1a`, as `fx_legends_vampsword_loop` is called) | a player warped (Legends): second |
| `fx_legends_vanish_appear` | `0xB338A33F3676CCA7` | core_common script `+0x47AACE0` (the same op) | the Assassin's vanish, its appearing: third |
| `fx_legends_smoke_heal` | `0x39127BBEF3B5ACA6` | core_common scripts (3) | the smoke heal (already in the catalogue) |

The Legends missions also hold `respawn_hero`, `respawn_intro`, `respawn_start`, `respawn_01`
and `respawn_02` (and the story packages `respawn_ground`, `respawn_end`): under 13 letters,
most likely animation or marker names, not trusted as effects.

The exe [static] has the respawn machinery's names but no effect name: the warp flag names
(`+0x1197668` `LegendsRespawn`, beside `FastRespawn`, `SlowReload`, `AllowQuickLoad`,
`RequestRespawnPosFromHost`), `SRespawnPointData`, `RESPAWN_DELAY`, `QUICK_RESPAWN`, and the
revive's (`REVIVE_SELF_COST`, `MIN_REVIVE_SELF_TIME`, `MAX_REVIVE_TIME`, `WAS_DEATH_REVIVE`,
`LEGENDS_RECOVER_ANIMATION`, `HeroNeedRevive`, `EnableRevive`).

**Verified: the name is in the game's always-loaded data. Not verified: that a psys of that name
is resident and that it shows on Jin.** The mod's way of starting a psys by name (Chi-Homura's:
the tables near Jin, then the global scan of memory, PsysLookupGame.h; then TriggerPsys
`+0x747E30(psys, entity)`) has **never found a psys in the headset** [log, today 13:17:44:
`psys index: scan 1: ... 6 psys by their own name (1 distinct) ... 0 table row(s) holding a psys`,
and every Chi-Homura and grass-touch lookup since: `NOT spawned`]. So:

- spirit.txt `smoke auto` (the default) tries the three names (and `effect <hex|name>` first),
  and **when none is found it makes the game's own smoke bomb at Jin's feet** (SmokeAtPoint.h,
  `+0xBABA70` ammo 19 with a 0 s fuse: the same cloud a thrown smoke bomb makes). That is the
  game's smoke, in single player, and always loaded. It also blinds the enemies in it, as a
  thrown one does (a spirit's arrival).
- `smoke psys` tries only the names; `smoke bomb` only the bomb; `smoke off` none.

## 2. When Jin "spawns in"

All on the game's thread, from what the mod already reads each image (SpiritGame.cpp):

- **A load**: a Jin object that was not there (the first after the title, or after a load, where
  the game unloads and spawns the hero: the warp of 13:37:32 logged `UnloadHero > ... >
  SpawnHero` and a new Jin object `0x30FA8758000` [log]).
- **The respawn after a death**: the same, after the mod saw Jin dead.
- **A fast-travel arrival**: the game's clock restarts (NativeDrop.h `kClockOffset`), and
  TravelWatch's heuristic (START then Y on the map) says fast travel.
- **The spirit start's wake on the shore** (`wake`, on by default): the spirit start's summary
  logged (StoryStampGame.h `SpiritStartDone`), the first spirit arrival.

The smoke plays once Jin's own camera is up, with no cutscene or menu, and Jin alive for
`delay` ms (600 by default): the view is back from the load's black.

**The gate: after the spirit start, never in the intro.** Open when the spirit start was done in
this world, or when the task graph reads no prologue mission Active (m_gp_invasion .. m_gp_storm,
WorldLook.h `kPrologue`) outside the title. Closed on the title and in the prologue (the beach ride
is the intro). The graph unreadable (safe mode): closed, logged once. `anytime` opens it always
(tests).

## 3. Death is final: what let Jin get back up

[static] The game's downed state (Jin's life state `+0x3DFC` 2: no health, not dead; RE-NOTES
"Downed and suffering") is a timed window:

- `+0x8FB990(hero, out)` (callers `+0xB86682`, the downed state's update, and the script native
  at `+0xCD234F`) gives the time the down ends: the time Jin went down (`[hero+0x3E00]`) plus
  **10.0 s** (`+0x110A558`) when the revive is offered, else **3.5 s** (`+0x13B1308`). Past it,
  the downed update moves Jin on to death (`+0xB84F30(state, 3)`).
- `+0x8FBAB0(hero, out)` (callers: script natives `+0xCC84C6`, `+0xCCF173`, `+0xCD28E4`, and
  `+0xB83DEA`) gives the earliest time the player may revive himself: down time + **1.75 s**
  (`+0x113C938`), or never (`0x7FFFFFFF`).
- Both offer the revive only when Jin is downed, has the ability `WoundedHeal` (0x8C) and not
  0x103, and **his Resolve (`+0x8EB250`, the most when he has InfiniteUltimate) is at least
  `+0x8E6E60(hero)`**, the revive's cost: {1, 2, 3, 3}[difficulty] (`+0x1214E10`, `+0x51F3A0`),
  times stat 98 (`+0x4530`) when that is above 0. **`+0x8E6E60` has exactly these two callers.**
- This is "PRESS (+) TO SPEND 3 RESOLVE TO REVIVE." (HudLayout.h, bout 202: Jin lay downed 10 s).
  With `infinite_resolve.txt` on, Resolve never runs out, so he could always get back up.

**The fix (`final_death`, on by default):** an inline hook on `+0x8E6E60` returns 1e9 Resolve for
Jin while the gate is open. Both offers fail: no prompt, no revive self, and the down ends after
the game's own 3.5 s, then the death and the game's MissionFail screen (77) and its reload. The
game's code is untouched otherwise. Checked at start: the cost's whole body (its pattern) and both
offers (`+0x8FB9B4`, `+0x8FBAD0`: the down check, then WoundedHeal). Any miss: no hook, logged.

Today's death [log]: downed 13:37:26.288 (`Jin's life state 2, health 0.0`), dead 13:37:30.625
(life 3; Resolve was 0, so no revive was offered: 3.5 s plus the fall), MissionFail shown
13:37:31.842, the warp 13:37:32.358 (flags 0x198103, asked by `+0x5108ED`), done 13:37:35.151.

The mod's own "back up": CameraProbe's `drop: Jin is alive again ... the sword is given back`
(alive after dead without a reload). With final death a revive cannot happen; the line stays for
the respawn (and hard mode decides about the give-back, below). A get-up from downed with final
death on is logged loudly (`spirit: death is final, yet Jin GOT UP`).

**The "Jin died" event**: SpiritGame.h `OnDeath(listener)`: Downed, Died, GotUp, Back (alive
again after a death), on the game's thread, from realhit's JinState. Weapon release at death is
feat/weapon-inherit's (ThrowRelease); it can subscribe here.

## 4. Hard mode (`hard`, off by default)

What gives Jin his weapons back today [static, code]: CameraProbe.cpp's katana update sets
`in.giveBack` (NativeDraw.h: a Dropped katana goes back to Stored or Sheathed) and counts
`g_giveBacks` (the tanto's DriveTanto, the finder) on (a) a clock restart that is not fast travel
("a death or a LOAD") and (b) "Jin is alive again". The comment there: "for now. Later, harder
difficulties may not".

With `hard` (and the gate open), after a death **neither gives back**: the katana and the tanto
stay Dropped where they fell (the mod keeps their world place; the finder marks them; force pull
and the pick-up work on them). A load from the menu, or fast travel, still gives back (the scene
they lay in is not the one Jin comes back to). Pure rule: Spirit.h `KeepWeapons`.

The equipment record (EquipmentPersist, `equipment.txt`): the death's reload read `auto.sav`
(13:37:32.349: `NO record ... the game's own gear stands`) [log]; note the game autosaved at the
down (13:37:26.317 `equipment: saved auto.sav ... the katana in the right hand`). With a record,
its plan sets what Jin owns, not where the dropped katana is; the draw machine stays Dropped
without the give-back. Untested: whether the new hero's katana (the hero is respawned) shows at
the dropped place as the old one did.

## 5. spirit.txt

On with no file? No: shipped on (`ShippedDefaults.h`: `on`, `smoke auto`, `final_death on`,
`hard off`). Words: `off`, `on`, `smoke auto|psys|bomb|off`, `effect <hex|name>` (tried first),
`final_death on|off`, `hard on|off` (or bare `hard`), `wake on|off`, `delay <ms>` (0..10000),
`anytime` (no gate, tests). Logs: `spirit: smoke on Jin (<key>) at <why>`,
`spirit: death is final: <what was suppressed>`, `spirit: hard: the weapons stay where they fell`.

## 6. Live tests (untested in the headset)

1. After the spirit start (or any save past the prologue): load the save. Expect
   `spirit: smoke on Jin (...) at a load`: the psys name, or `the game's smoke bomb at his feet`.
2. Die (let enemies cut Jin down). Expect no "PRESS (+) ... TO REVIVE" prompt even with Resolve
   (infinite_resolve on), `spirit: death is final: the game's revive refused ...`, the death screen
   after about 4 s, then on the retry `spirit: smoke on Jin ... at the respawn after a death`.
3. `hard` in spirit.txt, die with the katana drawn: after the respawn the katana is not on the belt;
   it lies where Jin died (`spirit: hard: ...`); walk back or force pull it.
4. Fast travel: smoke at the arrival.
5. A new game: no smoke and the revive is the game's during the intro ride; the first smoke when the
   spirit start fades in on the shore.

## 7. The sound (2026-12-10, the owner after the first test)

"The smoke effect is good" (the smoke-bomb fallback), but its sound should be "the sound of when
the multiplayer Legends spawn in".

- **The game's audio cues are named by the same 64-bit hash as the effects** and posted through
  the audio spawn `+0x5B4600(out, owner, tag, cue, entity, joint, pos)` (Chi-Homura's `sound`;
  EFFECT-CATALOGUE-2026-12-08: it is the game's audio layer, resolved to Wwise through the
  registry `[+0x20B6810]`). [data] common_sound.sprig (always loaded) holds a sorted list of 90
  cue IDs at file `+0x398A2A94` that contains **`fx_legends_player_spawn_in`**
  (`0xF55643D1C0466E41`, `+0x398A2BCC`) and **`fx_legends_warp_player`** (`0xC27FF682353088D0`,
  `+0x398A2B4C`): the spawn-in's name is a sound cue as well as an effect. The Wwise layer had no
  match: 11 286 candidate event names (FNV-1 32) against the 4 155 events of common_sound's banks,
  none; legends_mode_sound.sprig (gapack_misc_l) holds no Wwise bank (no BKHD/HIRC).
- **The bomb's own sound** [static]: the bomb's set-off (`+0xBAD500`) posts its impact at
  `+0xBADBAE` through `+0x5B4600` with **the bomb as the owner** (rdx = rdi, the ammo object;
  the cue `[bomb+0x6E8]` or `[[bomb+0x28]+0x340]`). A def with `[+0x34C]` set goes through
  `+0x6B47E0` instead (not covered: logged as "went another way").
- **The fix**: a mid hook at `+0x5B4615` (`cmp r9, -1`, the audio spawn's own "no cue" return;
  bytes `+0x5B4609..+0x5B4620` checked; outside Chi-Homura's 16-byte check of the entry). An
  audio spawn **owned by the spirit's own bomb**, within 3 s of it being made, gets cue -1:
  nothing is made. A bomb the player throws is never that owner. Then `fx_legends_player_spawn_in`
  is played at Jin's feet with Jin as the owner (`chihomura::SoundPlayOnce`, a looping one
  stopped at once), and with the psys too when that starts.
- spirit.txt: `sound legends` (the default), `sound bomb` (the bomb's own), `sound off` (the
  bomb's dropped, nothing played); `sound_event <hex|name>` another cue.
- Log: `spirit: sound: the bomb's <cue> dropped (N of its sound(s)), Legends spawn-in <cue>
  (fx_legends_player_spawn_in) played on Jin`; with nothing dropped, the first other audio spawns
  of the window and their owners (to find the bomb's other way).
- **Untested**: whether the cue resolves in single player (an ID outside the loaded bank is queued
  and resolved by the registry; 129 of 138 such IDs played in an earlier probe); whether the ammo
  object Spawn returns is the owner at `+0xBADBAE`.
