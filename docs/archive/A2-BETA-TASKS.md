# A2 — BETA task list

> **Archived 2026-12-10: the first beta task list, from before the 0.2 Big Crunch. Superseded by [BIG-CRUNCH-0.2.md](../BIG-CRUNCH-0.2.md) and [STATUS.md](../STATUS.md).**

**Goal:** Ghost of Tsushima from Jin's eyes. The player looks down and sees Jin's
body and equipped gear, swings his arms, draws and uses his weapons, and fights
enemies with real game-side damage. Alpha is the systems prototype; A2 turns it
into a playable beta.

Status legend: `[ ]` not started · `[~]` partial · `[x]` done

---

## A2.0 — Alpha closeout and baseline

- [x] Menus in VR (quad screen + OpenXR actions + ViGEm pad).
- [x] Mono right-eye rendering with eye parity `xr: eye diff max=0`.
- [x] Stereo as world-pinned per-eye quad layers; user-confirmed visually.
- [x] Automatic cutscene hold: `camera: cutscene hold (fov=0.563/0.694, manual=0)`.
- [x] Cutscenes forced to mono quads (no AER in cinematics).
- [x] VR sword swing → haptics → virtual X game attack.
- [x] VR bow draw/release → real gamepad trigger path; user-confirmed working.
- [x] VRIK arms with two-bone IK; cyan segments verified in monitor.
- [x] Body solver prototype (torso/hip/knee/foot segments; green overlay).
- [x] Debug training overlay: magenta target + 3-pip progress.
- [x] Accurate FPS split: `game: present fps` vs `xr: loop frame avg`.
- [ ] Freeze baseline commit/tag for A2.
- [ ] Record a 5-minute baseline capture (menus, cutscene, sword, bow).

**Alpha decision:** system-level prototype complete. Full body, equipment,
game-side damage/targets and a playable training ground move to A2 below.

---

## A2.1 — First-person body and equipment (P0)

### Camera
- [ ] Camera locked to Jin's eye/head bone, not the third-person boom.
- [ ] Eye height and neck offset calibrated per player height.
- [ ] Recenter (seated/standing) and world-scale calibration.
- [ ] Look-down/up body visibility without clipping the torso.

### Body
- [ ] Torso chain: pelvis → spine → chest → neck → head driven by HMD.
- [ ] Hip/knee/foot chain with ground and stair contact.
- [ ] Two-bone arm IK with elbow poles, wrist orientation and finger/grip poses.
- [ ] Shoulder width, arm length and leg length from calibration, not constants.
- [ ] Crouch, jump, fall, landing and slope handling.
- [ ] Body collision with world/camera (no camera through walls).
- [ ] First-person shadow/reflection; body hidden in cutscenes where needed.

### Equipment
- [ ] Katana socket on hip/back; draw and sheath with hand tracking.
- [ ] Bow socket on back; draw when grabbed.
- [ ] Arrow/quiver attachment and arrow count.
- [ ] Equipped armor/headgear/mask visible on the body and in shadows.
- [ ] Equipment follows hand/body sockets with correct scale and orientation.
- [ ] Cosmetic polish: hand poses per weapon, idle/guard stances.

**DoD:** stand, look down, see Jin's torso/legs/arms/armor; draw and sheath the
katana and bow with tracked hands; no floating or detached gear.

---

## A2.2 — Sword (P0)

- [ ] Held blade follows right hand grip; blade length and edge aligned.
- [ ] Swing velocity/direction from controller motion; no debug capsule.
- [ ] Blade-vs-enemy collision against real enemy hitboxes/capsules.
- [ ] Damage, hitstop, haptics, blood/spark feedback, camera shake.
- [ ] Block with blade orientation; parry window and clash sparks.
- [ ] Two-hand grip support and sheathing collision.
- [ ] Attack cooldown and combo gating (no repeated hits per swing).
- [ ] Game-side damage confirmed in the combat log/health bar.

**DoD:** cut a training dummy/enemy with a tracked swing; health drops; hitstop
and haptics fire; blocking an enemy attack prevents damage.

---

## A2.3 — Bow (P0)

- [ ] Bow held in left hand; right hand nocks and draws the string.
- [ ] Draw fraction from hand separation, release from trigger/grip.
- [ ] Arrow follow/nock visuals, quiver, arrow count and reload.
- [ ] Ballistics: gravity, travel time, penetration/drop.
- [ ] Aim alignment and no reticle requirement; optional subtle aim aid.
- [ ] Hit detection/damage on enemies; headshot handling.
- [ ] Haptics on draw/release/hit; bow-hand fatigue/tremble.
- [ ] Game-side arrow damage confirmed.

**DoD:** nock, draw, aim and release an arrow at an enemy; arrow travels and deals
damage; empty quiver blocks firing.

---

## A2.4 — Combat and enemies (P0)

- [ ] Enemy target acquisition and lock-on; attack tokens (1–2 attackers).
- [ ] Enemy health/damage, stagger, block/parry, death.
- [ ] Player health, damage, death/respawn.
- [ ] Enemy attack telegraphs readable in first person.
- [ ] Dodge/roll and block/parry windows (base 0.167 s, charms widen).
- [ ] Stealth, assassination and ranged enemy responses.
- [ ] Combat UI: health/resolve, enemy indicators, hit markers.
- [ ] Training dummy and sparring enemy with reset.

**DoD:** enter combat, exchange attacks, block/parry/dodge, damage and be damaged,
kill an enemy without leaving VR.

---

## A2.5 — First-person UX and VR comfort (P0/P1)

- [ ] Weapon wheel, stance switching, quick items, map, inventory, quests.
- [ ] Diegetic HUD placement; readable text at 2 m.
- [ ] Menus ray/controller navigation; no mouse required.
- [ ] Pause/menu/recenter/height settings in VR.
- [ ] Comfort: vignette during movement, snap/smooth turn, no unintended roll.
- [ ] Cutscene transitions: mono quad, letterbox, skip, return to stereo.
- [ ] Subtitles/objective text anchored in world space.
- [ ] Controller reconnect and tracking-loss recovery.

---

## A2.6 — Performance (P0)

- [ ] Establish target: stable 72 fps (or 90) with frame-time graph.
- [ ] Diagnose the 64 fps Present cap (engine/VSync/CPU) seen in alpha.
- [ ] Stereo path: avoid AER temporal ghosting or offer mono default.
- [ ] Dynamic resolution/render scale and fixed foveation.
- [ ] Reduce copy/readback/debug overlay cost in gameplay.
- [ ] Memory budget and no per-frame allocations in hot paths.
- [ ] Long-session stability (60+ minutes).

**DoD:** 95th-percentile frame time within budget; no visible temporal doubling;
mono fallback always available.

---

## A2.7 — Training level (P1)

- [ ] Repeatable dojo/training ground reachable from the main menu.
- [ ] Stations: arm calibration, sword dummy, bow targets, sparring enemy.
- [ ] Guided prompts and progress (armed/sword/bow/combat/cutscene).
- [ ] Reset/retry without reloading the save.
- [ ] Score/timer and completion state.
- [ ] Save-independent entry so testing never overwrites story progress.

**DoD:** a new player can learn and test every A2 mechanic in one repeatable
scenario.

---

## A2.8 — QA and release gates (P0)

- [ ] Test matrix: fresh save, old save, cutscene entry/exit, death, reload.
- [ ] Controller disconnect/reconnect and headset sleep/wake.
- [ ] Mono/stereo toggle and settings persistence.
- [ ] No crash on alt-tab, resolution change, or monitor change.
- [ ] Logs and diagnostic overlay behind a debug flag.
- [ ] Reproducible builds and version stamp in log.
- [ ] Performance and gameplay capture per milestone.

---

## Milestones

| Milestone | Scope | Exit criteria |
|---|---|---|
| A2.1 Body | first-person body + equipment sockets | look down, see body and gear; draw/sheath |
| A2.2 Sword | real blade vs enemy | damage, hitstop, haptics, block/parry |
| A2.3 Bow | real draw/release vs enemy | arrow flight and damage; quiver |
| A2.4 Combat | enemies and player damage | win/lose a fight in VR |
| A2.5 UX | menus/HUD/comfort | play without desktop input |
| A2.6 Perf | stable frame time | 72 fps target, no ghosting |
| A2.7 Training | repeatable dojo | all mechanics testable |
| A2.8 QA | release gates | no blockers, captures recorded |

## Priority order

1. A2.1 body/equipment (blocks first-person feel).
2. A2.2 sword and A2.3 bow against real targets.
3. A2.4 combat loop.
4. A2.5 UX + A2.6 performance in parallel.
5. A2.7 training level as the integration test.
6. A2.8 QA gate.

## Evidence required per task

- Log line or capture showing the behavior in game.
- Before/after performance numbers where relevant.
- No regression to mono, cutscenes, menus or input.
