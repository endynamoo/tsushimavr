# The vengeful spirit: the Legends spawn smoke, final death, hard mode (spirit.txt)

> **Status (2026-12-11):** 🟡 built and on in the shipped defaults (`spirit.txt`), not confirmed in the headset. Hard mode is off. The spawn effect is now the hero script's own `fxp_spawn` (section 8), the smoke bomb its fallback.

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

> **Superseded (2026-12-11, section 8):** the three names below are the game's **audio cues**, not
> particle systems. The visual is the hero script's member `fxp_spawn`; read section 8 first.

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

**No lying downed (2026-12-28, `JinDown.h EndByLength`, `down <s>`, default 0).** The owner, bout 411: "Can you
hotfix that fake death that happened". The log: 09:59:40.276 health 0, life state 2 (downed), the katana flung from the
hand; the real death (life state 3) only at 10:00:04.541, 24 s later, 18.7 s of it in a menu. With final death there
is no revive to wait for, so the game's down now ends as it begins and the game itself moves the samurai on to the
death. Log: `death is final, so no lying downed: the down ends 0.00 s after it began, not 3.50`. `down 10` gives the
game's own length back; `down_blow` matters only with a `down` above 0. **Untested in the headset.**

**The down is the dying (2026-12-18, `JinDown.h`, `down_blow`).** The owner: "When down/dying
state kicks in it can be double triggered while being hit in progress, it should accelerate you
down not retry the down state. The held weapons needs to fly out too to reflect the death."

- [static] Past the down's end the downed update builds the killing hit itself and submits it at
  `+0xB86856` (`call +0x85AA40`, the hits' submit, mode 1; return `+0xB8685B`). The end is an int on
  the game's clock (1/1440 s: `+0x8E1EC0` is `(t/1440 + s) * 1440 + 0.5`); `0x7FFFFFFF` is never.
- With final death, an inline hook on `+0x8FB990` (its first 16 bytes checked, 0x24 before the
  `+0x8FB9B4` piece) takes the blows' cut off the end it returns: the game's own death, sooner.
  Nothing of Jin's is written.
- An enemy's hit on the downed samurai is dropped at the submit (BlockHit.cpp OnSubmit, as the
  blade's met hits are: no damage, no reaction), one blow per (striker, attack id) and per striker
  within 150 ms; each blow cuts `down_blow` seconds (1.5 by default; `end` ends the down). The
  down's own killing hit (by its return address, checked at the install) and a pair's kill move on
  him (his pair state not -1) go to the game. Without the checked return address nothing is dropped.
- The hands let go at the down (CameraProbe.cpp DownRelease): the game has the arms then, and the
  release used to wait for the death. Katana, tanto and an enemy's weapon or shield fly out (the
  hand's launch plus JinDown.h Fling). With a revive possible (final death off) as before.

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

On with no file? No: shipped on (`ShippedDefaults.h`: `on`, `spawn_fx legends`, `sound legends`,
`final_death on`, `hard off`). Words: `off`, `on`, `spawn_fx legends|legends_only|smoke|off|probe`
(section 8; `probe`, section 9: the smoke bomb shown, the Legends spawn-in looked for and logged; the old `smoke auto|psys|bomb|off` still works, the same four choices),
`effect <hex|name>` (a psys tried by name after the hero's effect),
`final_death on|off`, `hard on|off` (or bare `hard`), `down_blow <s>|end` (0..10, 1.5 by default:
seconds each blow on the downed samurai cuts off the down), `wake on|off`, `delay <ms>` (0..10000),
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

## 8. The Legends spawn-in's VISUAL (2026-12-11)

The owner: "Research Legends player spawn in effect and replace it with the WIP spirit smoke you
did", and "If single player doesn't have those effects we have to create the proper algorithm and
data structure to make it so."

Tags as above; **[data]** here is a byte search of every extracted package (`got_misc*`,
`got_gapack_misc_*`: core, sound, hero, every `m_lm_*` Legends mission) and the PSARC manifests of
all 19 `gapack_misc_*` archives; names matched by hashing candidates (meet in the middle: 0.7 M
left parts by 16 M right parts, against a small set of target hashes, so a 9-letter match is
already reliable).

### 8.1 `fx_legends_player_spawn_in` is a SOUND, not a particle system [data, high]

- Its hash `0xF55643D1C0466E41` is in **init_sound.sprig** (twice, at `+0x134BC` and `+0x3B044`:
  the cue table) and common_sound.sprig (section 7); in **core_common** once, in a record of
  `{0x15, 30.0, 0x15, 1.0, <hash>, 1.0}` (a sound definition's shape: a 30 m range, volume 1); and in
  **hero.xpps** once, as an immediate in a script call. **No package holds a resource of that name**
  (no directory entry, no `{hash, resource}` table row), and the mod's global scan never found a
  row for it in the game's memory [log, 2026-12-10 20:06 and 20:38: rows only for `fire_blade`,
  `arrow_fire`, `fire_glow`].
- The same holds for every other `fx_legends_*` name the smoke tried (`fx_legends_warp_player`,
  `fx_legends_vanish_appear`) and the catalogue's `fx_legends_vampsword_loop`,
  `fx_legends_vampsword_explode`, `fx_legends_smoke_heal`: all are in init_sound's cue table.
  So "the TRIGGER-style call" of EFFECT-CATALOGUE-2026-12-08 (`01 08 08 00 <hash> 24 08 00 00 dc 1a
  NN 00 ... 1e 18 1a 00 03`) is the scripts' SOUND call. That is why no Legends psys was ever found.
- So: **the Legends spawn-in sound we already play (section 7) is the game's own;** the visual is
  something else.

### 8.2 Where the visual is: the hero script's `fxp_spawn` [data: high; that it is the visual: hypothesis]

- The script VM [static]: the interpreter's switch at `+0x712A74` (table `+0x7163C8`); op `0x01`
  pushes an immediate (`01 08 08 00 <8 bytes>`), op `0xDC` loads a variable of type `[op+1]` from
  the frame `[op+2]` levels up at an int32 offset (`+0x712E14`), op `0x1E` calls a native through
  `+0x7120E0` (the pointer is linked at load: zero in the file), op `0x15` reads a member through an
  accessor linked at load (`+0x713321`).
- **hero.xpps** (Jin's own package, gapack_misc_h: loaded in single player) at file `+0xB0FF8`:
  push `fx_legends_player_spawn_in`, load the hero object, call (the sound); then push
  **`fxp_spawn`** (`0x0F8227C061954A06`), load the hero object, push `0x101`, call native #0xB
  (`1e 28 1a 00 0b`). core_common has the same pair twice (`+0x4B56D88`, `+0x655E5B8`), there
  reading `fxp_spawn` as a member of an object (op 0x15) before the same call with `0x101`.
- hero.xpps's member table (`+0xBB700`, 0x20-byte entries: hash, type, index range, group) has
  **12 members of type 0x5C in one group**, named [data, hash matches]: **`fxp_spawn`**,
  **`fxp_spawn_out`**, **`fxp_wounded`**, **`fxp_chr_teleport`** (+ 8 not named yet). `fxp_` reads
  as "fx preset/prefab". Nothing else in any package carries `fxp_spawn`.
- So the Legends spawn-in is, in the hero's own script: the sound by name, then the hero's
  `fxp_spawn` effect started (`0x101`: two flags, likely start + attach). **That `fxp_spawn` holds a
  particle system is the hypothesis** the build below tests in the game: what the member holds at
  runtime is not readable offline (the member's value comes from the hero's data at load).
- **Loaded in single player: yes for the script and its member table** (hero.xpps is Jin's
  package). Whether the member's VALUE is set in single player (or only by Legends' setup) is what
  the probe lines below say. No separate Legends VFX package exists: the archives hold
  `legends_mode_sound.sprig` (sound only) and the `m_lm_*` missions; the Legends effects live in
  core_common (always loaded) and the hero's package.

### 8.3 Kind 0x2D1: what `fire_blade` and kin really are [static, high]

The resource kinds are registered in a table of 0xA0-byte records (`+0x17CC3C0 + kind * 0xA0`).
Kind 0x2D1 (registered at `+0x4034C`) is made by `+0x823930`: a 0x590-byte object built by
`+0x585B30` on the scene node `+0x9390E0` (CUi's base, GAME-MENU.md). So `fire_blade`,
`arrow_fire`, `fire_glow` are **scene nodes (prefabs)** holding their effects as children, not
particle systems; TRIGGER_PSYS (kind 0x3C8 only) can never start them. Instancing a prefab node is
the generic Instance `+0x8488A0(resource, scene, parent, flag)` (every prefab child), not tried yet.

### 8.4 The warp flag `LegendsRespawn` [static]

The warp flag names' function (around `+0x831D70`; the string `+0x1197668`) gives **LegendsRespawn =
0x800000**. The death warp of 2026-12-10 had flags 0x198103 [log]: not set. Read at `+0x915B3E`
(the warp's flags `+0x218`: with it, a session object's `vt+0x248` picks the respawn point, else
mode 3) and `+0x917FF4`. It chooses WHERE a Legends player respawns (asking the session); nothing
there plays an effect. Setting it in single player would call into the online session object: not
done.

### 8.5 The build: `spawn_fx` (SpiritFx.h, SpiritFxGame.cpp; untested in the headset)

**The resident-effect table** (SpiritFx.h `Resident`, one row per wanted effect: `fxp_spawn`,
`fxp_spawn_out`, `fxp_chr_teleport`, `fxp_wounded`): its state (not looked for / found / missing),
the script context and the member's address it was found at, what the member holds (empty, a psys,
a scene node, another kind, a name hash), and the tries. **Jin's object is made again at each load
and respawn, so the rows are looked for again on each new Jin** (at most 3 tries on one Jin); no
game pointer is kept from one Jin to the next.

**Finding the hero script's context** [static, byte-checked at start: `+0x843B40`, `+0x843C66`,
`+0x8441D0`, `+0x8441E9`, `+0x844204`]: a script context has its class at `+0x20`, its parent at
`+0x18`, its data at `+0x78`; a class's member rows at `+0x18` (0x18 bytes each: hash, offset `+8`,
flags `+0xC`), their count at `+0x20`. The member is at `[ctx+0x78] + offset` (as the game's
Lookup `+0x8441B0` returns it). The mod finds the context two ways, read only under SEH:
1. **the walk from Jin's object**: every pointer in its first 0x3000 bytes, as a context and as a
   component (whose context is at `+0x20`), then one level deeper (0x200 bytes of each); a class
   is the hero's when its rows hold `fxp_spawn` (a 64-bit hash: no false match); classes seen not
   to be the hero's are remembered (up to 1024);
2. **the game's event post** `+0x7E0810(component, event, ...)` (mid hook at its entry, bytes
   checked): each component's context is checked the same way; the last hero context seen is kept
   and checked again before use (only when the walk finds nothing).

**Starting it** (the game's thread, at the spawn, when spirit.txt's `spawn_fx` is `legends` or
`legends_only`): the member's first word is read; **a psys (kind 0x3C8 at its `+0x10`)** is
started on Jin with the game's TriggerPsys `+0x747E30` (Chi-Homura's new `PsysPlayResource`, the
same call and the same count kept and given back as TRIGGER_PSYS: `PsysLetGo` after 8 s); **a
word that is not a pointer** is taken as a name hash and looked up as Chi-Homura's psys are. Any
other value (a scene node, empty, unreadable) is logged and **the WIP smoke (the game's smoke bomb,
section 1) is made instead** (`legends`; `legends_only`: nothing). The Legends spawn-in sound plays
with either (section 7).

**References** (docs/SPAWN-NEVER-APPEARS.md's lesson: take and give back exactly as the game
does): the member belongs to the hero script; the mod takes no count on it, nor on the class or
the context. The only count taken is on the psys instance TriggerPsys returns, exactly as the
native TRIGGER_PSYS does (`+0xCEFC60`: `vt+0x28` "weak" says whether to count), given back once.

### 8.6 The log at a respawn

```
spirit: legends fx: the game's member search found (the hero's `fxp_spawn` is looked for at each spawn); the event post +0x7E0810 hooked (...)
spirit: legends fx: `fxp_spawn` (the Legends spawn-in ...) found by the walk from Jin's object on Jin <jin>: context <ctx>, class <cls>, row <i> of <n> (flags <f>: an object, offset 0x..), at <addr>: <w0> <w1> = a particle system (kind 0x3C8)
spirit: legends fx: `fxp_spawn`'s object: kind 0x3C8, vtable ... (exe+0x...)
spirit: spawn_fx on Jin at the respawn after a death: the Legends spawn-in STARTED (the hero's `fxp_spawn` psys ...: STARTED; object ..., counted)
spirit: sound: Legends spawn-in F55643D1C0466E41 played on Jin (with the effect)
```
or, when it cannot be started:
```
spirit: legends fx: the hero script's context NOT found on Jin <jin> (try 1 of 3; N pointer(s) looked at; the hero class never seen; the event post hooked, 0 hero context(s) seen there)
spirit: legends fx: `fxp_spawn` ... = a scene node (kind 0x2D1, a prefab), not a psys      (or empty (0), another kind)
spirit: smoke on Jin (the game's smoke bomb, ammo 19) at ...: MADE at his feet (...); the Legends spawn-in: not started (the hero's `fxp_spawn` ...)
```

### 8.7 What is next, by what the log shows (the design for the rest)

- **Found, a psys, STARTED**: done; check it shows on Jin in the headset.
- **Found, empty (0)**: the member is set only by Legends' own setup. Next: find who writes it
  (a data breakpoint on the member's address in a Legends session is not allowed: no online; so
  statically, the hero's initialisers at the member table's index range `0x144..0x150`), and the
  resource it names; then the manager loads that resource the game's way: the resource is looked
  up by hash in its package's directory (the packages end with a sorted `{hash, offset}` directory,
  LEGENDS-ENEMIES-PHASE2 point 6) and held with the game's own count for the session, released at
  each world unload.
- **Found, a scene node (0x2D1)**: instance it under Jin with the game's Instance `+0x8488A0
  (node, [jin+0x30], jin, 0)` (TriggerPsys's own first step, CHI-HOMURA.md), then start its psys
  children; give the instance back as the game does at unspawn. Static work first: the node's
  start/stop (its vtable, logged).
- **The context not found**: the walk's reach is too short; the event post's line says whether the
  game posts to the hero script at all. Next: the hero object's component list (a live dump).
- The other 8 `fxp_*` members: name them (the `fxp_` + Legends words search), for the spawn-out
  (a death's vanish) and the teleport.

Effort: the static research above took this session; the build is in; **one headset respawn** reads
the answer (the lines in 8.6). If the member must be loaded (the "empty" case), the loader work is
about a day of static research plus one test session.

## 9. Stage 2: when single player has no hero context (2026-12-11)

**The log of the first headset test** (2026-12-11 11:07-11:09, three respawns, every one):
`legends fx: the hero script's context NOT found on Jin ... (try 1 of 3; 8481 pointer(s) looked at;
the hero class never seen; the event post hooked, 0 hero context(s) seen there)`, then the smoke.
So in single player nothing near Jin is a context of the hero script, and the game never posts an
event to one. The owner: "If single player doesn't have those effects we have to create the proper
algorithm and data structure to make it so."

### 9.1 What the data adds [data, static; this session]

- **hero.xpps's call is by NAME, not a member read.** At file `+0xB1038` the script pushes the
  immediate `fxp_spawn` (`01 08 08 00 <hash>`), loads the hero (`dc 1a 02 00`), pushes `0x101`,
  calls native slot `0xB` (`1e 28 1a 00 0b`). core_common's two copies (`+0x4B56D88`, `+0x655E5B8`)
  push the same hash, load an object, then read through the generic accessor (`15 10 0b 20`)
  before the same call. So `fxp_spawn` is a NAME the native resolves on the object it is given.
- **Where the hash is in the data** (every extracted package but the bitmaps): hero.xpps (the call,
  and the 12-row type-0x5C table at `+0xBB880..+0xBB9E0`, indices 0x144..0x14F), heroine.xpps (the
  same), core_common (the two calls and a symbol table at `+0x4B57080`: `{fxp_spawn,
  0x93716ABB355042BF}`, the second a type-like hash shared by many entries). `fxp_chr_teleport`
  also in eagle.xpps, monk.xpps and six places in core_common. **No package holds a `{fxp_spawn,
  resource}` directory row**: the effect it names is not a resource of that name.
- **The exe's names**: no native has FXP in its name. The likely family is the "effect proxy site"
  properties (`TRIGGER_EFFECT_PROXY_SITE`, `EFFECTS_RIG_PROXY_SITE`, `EFFECTS_RIG_FILE`,
  `BUFF_START_EFFECT_PROXY_SITE`, `LAUNCH_EFFECT_PROXY_SITE`: registered as properties by the
  registrar at `+0x227308`, `+0x2870DA`): `fxp_` reading as "fx proxy" — a named site of an
  effects rig that maps the name to the psys and the joint. **Hypothesis, not checked.**

### 9.2 The build: the memory scan (SpiritFx.h stage 2, SpiritFxGame.cpp)

A read-only scan of the game's memory (VirtualQuery; private and mapped regions, never images; every
chunk read in place under SEH; its own notes in one VirtualAlloc block and its own stack left out so
it never finds itself; a background thread below normal priority; bounded at 96 GB and 90 s a pass;
at most 3 scans a session, a rescan only when its finds went stale). Started at the first spawn
(gate or not) when `spawn_fx` is `legends`, `legends_only` or `probe`, so it is done by the first
respawn; also asked when the walk finds nothing. Three passes:

1. every word equal to one of the hero's **12** `fxp_` member hashes (the 4 named and 8 not named
   yet, from hero.xpps's table), each hit's next word classified (`ShapeOf`): a script class's
   member row `{hash, int32 offset, int32 flags}`, the package's own table (`5C 00 lo hi`), a
   `{name, pointer}` row, or another use (an immediate);
2. for `fxp_spawn`'s member rows: the CLASS whose `[class+0x18]` is the rows' start (the hit minus
   i rows, i below `[class+0x20]`, `RowIndexOf`, `ClassCountFits`);
3. the CONTEXTS of those classes (`[ctx+0x20]` = the class, `[ctx+0x78]` a pointer).

What it says (`ScanCase`, logged as `scan N says: ...`):

| case | the finds | what is done |
|---|---|---|
| A' | a `{fxp_spawn, pointer}` row whose pointer (or the holder's first word) is a psys | played at the next spawn (PsysPlayResource), checked again first |
| A | a context of the hero class (not reachable from Jin) | its `fxp_spawn` read and played as stage 1 would have |
| B | the class is loaded, no context | logged; next stage: make the value (instance the script, or the proxy site's rig) |
| C | the hash only as data (the package's table, an immediate) | logged; next stage: the effects rig / proxy-site table from the package's data |
| C' | nowhere | logged; the hero package's script is not loaded in single player |

The smoke bomb stays the fallback for every case but A and A' (with `spawn_fx legends`).

**`spawn_fx probe`** (spirit.txt): the smoke bomb shown, and at each spawn the full search (the walk,
the event post, the scan's finds) logged with what `legends` would do, never started.

### 9.3 What one respawn tells (the log lines)

```
spirit: legends fx: memory scan 1 of at most 3 started (asked by a spawn ...)
spirit: legends fx: scan 1 pass 1 (the hero's 12 `fxp_` hashes): N MB in R region(s), T ms, F fault(s); H hit(s): ... ; `fxp_spawn`: m member row(s), p package table, n named row(s), o other
spirit: legends fx: scan 1 hit i: <hash> (fxp_spawn) at <addr> (private memory | a mapped view): next <word> = <shape>
spirit: legends fx: scan 1: the row {fxp_spawn, <ptr>} at <addr>: a PSYS (playable) | a scene node | not a psys (kind 0x..)
spirit: legends fx: scan 1 pass 2 ...: k class(es); scan 1: class <c>: n member rows, `fxp_spawn` is row i
spirit: legends fx: scan 1 pass 3 ...: j context(s); scan 1: context <ctx> (data ..., parent ...)
spirit: legends fx: scan 1 says: A | A' | B | C | C': ...
spirit: legends fx: the hero script's context NOT found on Jin ... ; the memory scan done: case ...)
```

Read it as: **A/A'** the visual plays from the next respawn (check it in the headset); **B** the class
is there: the next stage instances it (its `fxp_spawn` row's offset and flags are in the hit's line);
**C** the name is only data: the next stage is the proxy-site / effects-rig reading (9.1's
hypothesis) by the hit addresses in the mapped package; **C'** the hero script is not in memory in
single player at all. The `{name, pointer}` hits of the other 11 hashes say where the rig keeps its
sites, if anywhere.
