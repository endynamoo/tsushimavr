# Auto interactions: research and design (2026-12-08)

> **2026-12-10:** grown into the interaction system (`src/game/Interaction.h`, the right trigger
> and the overtuned defaults): [INTERACTION.md](INTERACTION.md). This page is its history.

The owner, 2026-12-08: "Check that the auto mount with the horse is on. I've been trying to use it
and it's not working that well. Maybe increase the radius and decrease the threshold it takes to get
on the horse. Also, the other right-trigger events (getting through a fence, getting through a
little trapdoor) need to be the same kind of system. Decouple, and research before you execute."

Branch `feat/auto-interact` (from `test/rolling-16`). Code: `src/game/AutoInteract.h` (the
registry, the gate, the machine), `tests/auto_interact_selftest.cpp`. Marks: **[log]** today's
logs, **[static]** the code or the pinned exe, **[guess]**.

## 1. How each worked before

| | auto mount | auto traverse (squeeze) | hand interact |
|---|---|---|---|
| file | `auto_mount.txt` (on without it) | `auto_traverse.txt` (on without it) | `hand_interact.txt` (off without it) |
| target | his horse: `g_lastHorse`, the horse he rode LAST this session (CameraProbe `UpdateHorse`) | the game's CURRENT CInteract (state 1 at `+0x5E0`), classified by IS_NAVIGATION `+0x2E4`, a CCrawlspaceExit in its chain, listed text/icon ids | the same CURRENT CInteract, by hand |
| where | the rein ends (palette joints 10/11) as the saddle's front; Jin's root in the horse frame (`Locate`) | the CInteract's place `+0x150+0x30` when readable, else none | same |
| zone | 90 cm beside, 135 behind, 63 ahead; feet 220 under to 150 over | the game's own (its INTERACT_DISTANCE and angle make it CURRENT); 300 cm / 60 deg only when placed | 35 cm from the hand |
| approach | 10 cm/s toward the saddle, or a jump; standing never mounts | 40 cm/s along his facing, or the stick at 0.6, for 0.2 s | a grip, a push, a prayer |
| gate | after a dismount: shut 3 s, then 55% and 50 cm/s easing over 4 s | cooldown 3 s, rearm 1 s off the prompt | |
| action | RT 250 ms (the game's mount, bout 167), 3 tries 1.5 s apart | Y 150 ms (the game's interact, bout 232), or SetState(interact, 2) with `setstate` | Y |

Each had its own machine, file parser, log lines and blockers; nothing was shared. [static]

## 2. Why the auto mount "doesn't work that well" [log]

Today's logs (`tsushimavr.2.log` 13:43 to 14:21, `tsushimavr.log` 16:23 to 16:54) have 6 dismounts
and 4 remounts after one. The auto mount pressed RT for **1 of the 4** (13:44:34).

| remount | what the auto mount saw | why it did not act |
|---|---|---|
| 13:44:34 | IN RANGE at 10 fwd, 89 beside: pressed | it worked; the samples before it (13:44:28: 139 behind, 12 beside, 1.04 of the zone, 5 cm/s) were just outside the 135 cm behind and under the 19 cm/s the half-eased gate needed |
| 14:00:09 | no "near" line for the 13.5 min before; "reins: the ends as recorded (**the horse is not read**)" at the mount | the horse he got on was not `g_lastHorse`'s readable horse: the auto mount was blind to it |
| 14:06:45 | the same: no near line, "the horse is not read" | blind |
| 14:11:21 | 165 ms before: 72 behind, **170 beside**, 1.96 of the zone, at 349 cm/s | the player's own RT got on from 1.7 to 1.8 m to the side: the game's own mount reaches much farther than the 90 cm zone |

So, in order: (1) **his horse was not known** in 2 of 4 (the last ridden horse is the only one ever
looked at, and the reins' highlight never lit either); (2) **the zone was small** next to the game's
own reach (1.7 m beside, and 139 cm behind missed by 4 cm); (3) **the speed gates were high** right
after the gate opened (50 cm/s easing over 4 s, after 3 s shut). Standing feet are 186 to 203 cm
under the saddle's front (the old limit was 220: close on a slope).

## 3. The prompts never reached the scene [log]

No `auto traverse: a prompt:` line and no `hand interact: interact ... places:` line exists in ANY
log, although `hand_interact.txt` is `probe` and prompts turned CURRENT 12 times today (the state ring
logs them). The scene (`HandInteractGame.cpp` Measure) dropped every interact whose place read
farther than 20 m from Jin, BEFORE the traversal step; the place `+0x150+0x30` was "not confirmed on
a live interact" (HAND-INTERACT-RESEARCH) and evidently is not the interact's world place. So the
auto traverse could never take a squeeze, and the hand interacts never had a target. Fixed: the
game's CURRENT one is kept even then, with no place (the game's own CURRENT is "near and facing"),
and the first such prompt logs `interact ... is the CURRENT one, but its place reads N m from Jin`.

## 4. What the game's prompt system offers [static, research docs]

- One CInteract (class 0xCE) per usable thing: loot, supplies, doors, shrines, bodies,
  squeeze-throughs, crawlspaces. State `+0x5E0`: -1 off, 0 active near Jin, **1 the ONE the game
  would use now (the prompt)**, then 2 approach, 3, 4 begin, 7 complete, 6 cancel. Every change goes
  through SetState `+0x6B02F0` and the notifier (vtable slot 62, `+0x6AE4A0`), which the mod hooks.
- The hero's interact user keeps the current one at `[user + 0x58]` (`+0x6B15E0`), checks it is in
  state 1, and on the button calls SetState(current, 2): a direct "do it" exists for every prompt.
- What a prompt is: its SInteractData at `+0x2D0`: ACTION_ICON `+0x2DC`, IS_NAVIGATION `+0x2E4`,
  DEFAULT_TEXT `+0x2E8`, ALLOW_IN_COMBAT `+0x37C`; its owner chain `+0x38` (CDoor 0x16,
  CCrawlspaceExit 0x17, CItemContainer 0x19). The exe's navigation portal kinds are `Mantle,
  Zipline, Squeeze, SlideUnder, Door`; camera modes `TightSqueeze`, `Crawlspace`.
- So fences (squeeze gaps, slide-unders) and trapdoors (crawlspaces) are the same system as
  squeezes: the game's CURRENT prompt, told apart by those fields. **The horse is not known to be a
  CInteract**: no prompt turned CURRENT at the 13:44:34 or 14:11:21 mounts. The horse keeps its own
  detector (positions); its "do it" is RT until its game call is found (research/openxr-only).

## 5. The design

`AutoInteract.h`, no game code:

- **Registry** `kKinds`: one entry per kind (key, log name, opposite action, default Rules). Today:
  `horse`, `squeeze`, `crawl`, `door` (off). A new kind = one enum value + one entry + a detector
  filling its Sample in `PlayAutoInteract` (HeadTracking.cpp).
- **Rules** (per kind, in the table and in `auto_interact.txt`): zone radius, approach speed, stick,
  jump, facing cone, standing-facing time, dwell, the gate after the opposite action (shut, ease,
  hard scale, hard speed), cooldown, rearm, tries, button, via (pad or call), hold time.
- **Sample** (the detector's): present, target, reach (1 at the zone's edge; 0 = the game's own
  zone), approach, rise, stick, facing cosine, done, opposite. **Blockers**: not in play, busy
  (sword/bow/gadget), fight, riding, fist stance, target too fast.
- **Machine** (shared): the gate, zone, approach (speed, stick, jump, or standing facing it once
  the gate is easy), dwell, cooldown, tries, re-arm when away, blockers, probe. **Registry** runs
  every kind's machine; while one holds its button the others wait.
- **The action** is a description, performed by `PlayAutoInteract`: `via pad` holds the kind's
  button; `via call` runs the call registered for the kind (`kAutoCalls`: the prompts' is the
  game's SetState(interact, 2); the horse has none yet). Moving a kind off the emulated pad is a
  change of its entry.
- Detectors: the horse's is `MeasureAutoMount` (CameraProbe) with `AutoMount.h`'s geometry, now
  also finding **his own horse in the game's world** (a CHorse with IS_HERO_HORSE `+0x41B0`, through
  the world's add/take hooks: DebugTools `HeroHorseInWorld`) when the last ridden one is gone or
  over 10 m away; that horse becomes the last one, so the reins' highlight and grab follow too. The
  prompts' is the CURRENT interact and `AutoTraverse.h` `PromptOf` (crawlspace -> crawl, other
  traversals -> squeeze, door -> door, loot -> none).
- The fist stance: `fix/fist-gate`'s `FistGateNow()` is not on this base; `Blockers::fist` is wired
  to false with a note where `FistGateNow().stance` goes once merged.

## 6. The new defaults

| kind | zone | approach | gate / cooldown | action |
|---|---|---|---|---|
| horse | 150 cm beside (was 90), 180 behind (1.2x, was 135), 105 ahead; feet 260 under (was 220) to 150 over | 5 cm/s toward it (was 10), a jump, or standing facing it within 45 deg for 0.3 s (only once the gate is easy) | after a dismount: shut 1.5 s (was 3), then 60% and 30 cm/s easing over 2.5 s (was 55%, 50 cm/s, 4 s); 3 tries 1.5 s apart | RT 250 ms |
| squeeze | the game's prompt (300 cm / 60 deg when placed) | 40 cm/s along his facing or the stick, 0.2 s | 3 s cooldown, rearm 1 s | Y 150 ms (`call`: SetState) |
| crawl | the same | the same | the same | the same |
| door | off | the same | the same | Y |

## 7. Switches

`auto_interact.txt` (optional), one statement per line:

```
off | on | probe                 # all kinds
horse radius 180 speed 0         # any kind: off|on|probe, radius, speed, facing, face <s>|face off,
squeeze call                     #   dwell, shut, ease, cooldown, rearm, tries, button Y|RT|A|B|X,
door on                          #   pad|call
```

The older files still work and are read first: `auto_mount.txt` (`off`, `probe`, `range` ->
radius, `cooldown` -> shut, `ease`) and `auto_traverse.txt` (`off`, `probe`, `setstate` -> call,
`speed`, `dwell`, `reach` -> radius, `angle` -> facing, `cooldown`, `rearm`; its `hide`, `nonav`,
`text`, `icon` stay the prompts' detector words).

Log: `auto interact: <kind>: ...`, each kind's rules when they change, every act / release /
dismount / gate change, refusals once a second, and the state once a second while its target is
there (the horse within two zones); `auto interact: his own horse found in the game's world`;
`hand interact: interact ... is the CURRENT one, but its place reads N m from Jin` once each.

## 8. Headset steps

1. No switch files. Ride, get off, walk away 3 m, walk back to the side of the horse: on without a
   press. Get off and stand: not back on for 1.5 s; walk at it after 2 s: on.
2. Whistle the horse from far away, or go back to it after a fast travel: `his own horse found in
   the game's world`, then walking to it mounts.
3. Walk at a fence gap / squeeze-through and a trapdoor (crawlspace): `auto traverse: a prompt:
   ... auto interact kind: squeeze|crawl`, then `auto interact: squeeze-through: ACT`.
4. If a fence or trapdoor says `kind: none`: send its `a prompt:` line (with `auto_traverse.txt`
   `probe`: the field dump); its text id or icon then goes in `auto_traverse.txt` (`text`, `icon`).
