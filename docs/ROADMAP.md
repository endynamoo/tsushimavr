# Roadmap

> **Status (2026-12-10):** Historical plan of record from before the alpha. The alpha shipped (v0.1.263, 2026-12-05); 0.2 follows [BIG-CRUNCH-0.2.md](BIG-CRUNCH-0.2.md), and the current state is the README and [STATUS.md](STATUS.md).

> Working name: **Tsushima VR**. Target: *Ghost of Tsushima: Director's Cut* (PC).
> This document is the plan of record. Every phase ends in a **gate** that is proven
> in-game, not "code written". Dates are deliberately absent; gates are not.

## How to read this

- A phase is done when its gate passes, not when its checklist is empty.
- Each gate lists *evidence* (what we can show) and *fallbacks* (what we ship if the
  perfect version fails). Fallbacks are not failure — they are how a mod of this size
  reaches players at all.
- The first milestone that matters is **G1: in-game VR**. Everything after it is
  iteration on a playable base.
- Estimate ranges assume one experienced developer at ~15–25 h/week with AI tooling.
  Halve them for full-time.

## Effort summary

| Phase | Scope | Estimate (part-time) | Cumulative |
|---|---|---|---|
| 0 | Foundations + camera proof | 2–4 weeks | ~1 month |
| 1 | **In-game VR** (stereo + 6DoF) | 6–10 weeks | ~3 months |
| 2 | Embodiment / VRIK | 8–12 weeks | ~6 months |
| 3 | Sword combat core | 10–16 weeks | ~9–12 months |
| 4 | Bow + ghost tools | 4–6 weeks | ~12 months |
| 5 | VR-first redesign | 8–12 weeks | ~15 months |
| 6 | Distribution polish | ongoing | — |

The honest range for a feature-complete 1.0 is **12–18 months**. G1 is reachable in
roughly **2–3 months** if the camera/render investigation goes well.

---

## Phase 0 — Foundations and reconnaissance

**Objective:** prove we can see into and steer Ghost of Tsushima's renderer and camera.

### Work items

- **P0.1 — Pin the build.** Record `GhostOfTsushima.exe` size, timestamp, SHA-256,
  module list (DLSS/FSR/redist DLLs), GPU driver and OpenXR runtime. Add to
  `docs/BUILDS.md`. Every signature is tied to this build; a game patch invalidates it.
- **P0.2 — Probe DLL.** This repo's ASI loads and logs:
  - adapter, feature level, swapchain format/size/buffer count;
  - queue count, `ExecuteCommandLists` per frame, distinct render targets per frame;
  - `PIXBeginEvent`/debug names if present (Nixxes may leave them in release);
  - D3D12 device creation chain, `D3D12CreateDevice` call site.
- **P0.3 — RenderDoc capture.** Capture the first camp / first duel. Identify the main
  scene pass, G-buffer layout, depth, motion vectors, camera constant buffer(s), and
  which passes are view-dependent. Write it up in `docs/RE-NOTES.md`.
- **P0.4 — Camera hunt.** Hook `SetGraphicsRootConstantBufferView` and
  `SetGraphicsRoot32BitConstants`; build a GPU-VA → resource map from
  `CreateCommittedResource`/`CreatePlacedResource`/`Map`. Correlate constant contents
  with known camera motion (mouse yaw/pitch) and player position. Find:
  - view matrix, projection matrix (or decomposed quat/FOV/near/far),
  - camera world position, and the code that writes them.
  GoTFix proves the FOV arrives in `xmm6` at `0x0F 28 ?? E8...`; use its signatures as
  starting points (`docs/RE-NOTES.md`).
- **P0.5 — Camera override harness.** Config-driven yaw/pitch/offset applied to the
  found camera in **flat** mode, verified on screen. This is the single most important
  proof in the project: if we can move the camera by 0.5 m and the world shifts
  correctly, stereo is possible.
- **P0.6 — State recon.** Locate: player entity/transform, input path (XInput),
  menu/pause state, cutscene flag, photo-mode camera, HUD draw. Log them as they change.

### Gate G0

- Probe log from a full gameplay session, with pass census numbers.
- RenderDoc capture opens and is annotated.
- One camera structure identified and documented.
- A config toggle shifts the rendered view by a known offset in flat mode.
- Signatures survive three cold starts.

### Fallbacks / kill criteria

- If no camera can be identified or overridden after 4–6 weeks, **stop and re-plan**.
  Without camera ownership there is no VR. (Do not burn months on combat first.)

---

## Phase 1 — In-game VR (the milestone)

**Objective:** put the game in a headset with correct head tracking and readable stereo.

### Work items

- **P1.1 — OpenXR bring-up.** Adapt `cyberpunk-vr-port`'s MIT runtime modules:
  instance/session, action sets (gamepad + hands), per-eye swapchains, depth layer,
  recenter, IPD/world scale, runtime detection, present loop. Start with VDXR (active
  runtime on the dev box) and verify SteamVR.
- **P1.2 — First stereo path: AER + OSR.** Render **one eye per frame**, alternating,
  by overriding the camera before the frame; label each presented frame with its eye
  pose; submit both eyes every frame. Synthesize the missing eye with the MIT
  `Render/Osr.cpp` port (splat + resolve + fill; measured 0.44–0.61 ms on a 5070 Ti).
  This is the fastest credible route to playable VR and matches RealVR's proven model.
- **P1.3 — Head tracking.** Compose HMD orientation/position into the camera; snap
  turn, smooth turn, world scale, seated mode, recenter; suppress the game's own
  camera-relative effects (shake, auto-centre) while in VR.
- **P1.4 — Simultaneous stereo investigation.** Using the P0.2 pass census, prototype:
  - **(a) Replay**: re-execute the frame's view-dependent command lists with a
    right-eye camera constant and our own eye render targets.
  - **(b) Engine second view**: if the engine exposes a render-to-texture/second camera
    (photo mode is evidence it can render from a free camera), drive it per eye.
  Choose based on measured pass/RT counts, not hope. Keep AER as the fallback mode.
  *Status (2026-12-09, 0.2):* (b) was built as SyncStereo (the tick's render half run twice,
  docs/NATIVE-STEREO.md part B). It runs, but its second render makes the sun's shadows flicker,
  so it is an early test, off by default; 0.2 ships AER and true native stereo is next.
- **P1.5 — UI and cinematics.** Final-frame capture → HUD on a head-locked quad with
  adjustable scale/depth; menus and map as a flat panel; cutscenes and dialogue in
  theater mode (single eye, 2D screen, letterbox disabled — reuse GoTFix's letterbox
  flags); loading screens suppressed or shown as a panel.
- **P1.6 — Comfort.** Vignette during locomotion, snap turn, horizon lock, per-session
  height/IPD calibration, FPS overlay, and a "kill switch" to disable tracking.
- **P1.7 — Mono + frame generation performance mode.** A mono mode (one image for both
  eyes) as a fallback and as the high-frame-rate option; then adapt the MIT frame
  generation path from the Cyberpunk port (FidelityFX optical flow / ANR FG) using the
  game's depth and motion vectors. Mono is also the safe mode for cutscenes and for
  weak GPUs; framegen is optional and off by default in duels (latency).

### Gate G1 — "it's in game VR"

- 30 minutes of continuous play without a crash or eye swap.
- Head tracking feels 1:1; no perceptible latency in slow head movement.
- HUD readable, menus usable, one cutscene and one dialogue scene handled.
- ≥ 72 Hz effective (with runtime reprojection where needed) at a documented render
  scale on the dev GPU.
- Mono mode selectable; AER/OSR selectable and stable; simultaneous path (if any)
  measurable.

### Fallbacks

- If simultaneous stereo fails, ship AER+OSR as the default (RealVR does exactly this).
- If depth submission is unreliable, submit without depth (runtime reprojection degrades,
  gameplay still works).

---

## Phase 2 — Embodiment

**Objective:** the player has a body and hands that agree with the world.

### Work items

- **P2.1 — Skeleton access.** Find the player character, skeleton bone buffer, bone
  name/hash map, and the animation evaluation point. Prove write access by moving a
  bone by 10 cm and seeing it on screen (photo mode or a mirror).
- **P2.2 — Pose write hook.** Hook after animation evaluation, before skinning;
  suspend during cutscenes, finishers, climbing authored states, and death.
- **P2.3 — VRIK.** Adapt `wrpuppets-fbt-ik` (MIT) and the port's calibration:
  - hips from HMD height + physical crouch,
  - two-bone legs with foot planting,
  - spine twist distributed from hips to head,
  - arms from controller grip poses with elbow poles,
  - neck/head from HMD; hide or blend the first-person head.
- **P2.4 — Hands and holsters.** Katana on the hip, draw/sheathe with grip; two-hand
  grip detection on the hilt; hand collision push-out; weapon prop attachment (reuse
  the game's weapon mesh where possible).
- **P2.5 — Locomotion and body physics.** Stick locomotion + physical step option;
  crouch → game crouch state; jump; climb hand-over-hand; fall/landing feedback.
- **P2.6 — Input merge.** OpenXR actions → virtual XInput pad (adapt the port's
  `Hooks/XInput.cpp`), gesture layer (sheathe, stance, heal), and a bindings UI.

### Gate G2

- 20 minutes of free roam: walk, sprint, crouch, climb a shrine, draw/sheathe.
- Body visible and stable in photo mode; hands do not detach at extreme reach.
- No camera/body separation during slopes, stairs or sitting.

### Fallbacks

- If full-body pose write is impossible, ship **hands + weapon only** (floating hands,
  body hidden). Combat remains playable; embodiment is cosmetic.

---

## Phase 3 — Sword combat core

**Objective:** the fight is decided by the blade, not by a button.

### Work items

- **P3.1 — Swing intent.** Classify controller motion into: horizontal cut, diagonal
  cut, overhead, thrust; measure speed and arc. Map to the game's attack set for the
  active style. Suppress auto-combo sequencing where it fights the player's motion.
- **P3.2 — Blade physics.** Swept capsule for the katana (radius ~2.5 cm, substeps at
  120 Hz), enemy weapon capsules from bone transforms; relative velocity, contact point,
  angle; sparks, hitstop, haptics.
- **P3.3 — Arbiter.** Decide outcomes:
  - **Block** — blade static in the arc, contact speed below threshold; stamina cost.
  - **Parry/deflect** — contact with opposing motion and correct edge alignment inside
    a window (default 120 ms; Stone style 160 ms).
  - **Intercept** — strike the incoming blade to knock it aside; opens a riposte.
  - **Dodge** — physical step/lean (or button) with i-frames only if the body actually
    moved.
- **P3.4 — Damage bridge.** Preferred: when our arbiter says "parried", inject the
  game's own block/parry at that frame so its animation, sound and enemy reaction play.
  Fallback: hook the damage event and veto/redirect it. Document the exact chain.
- **P3.5 — Enemy telegraphs.** Read enemy attack clip/phase and blade transform; drive
  audio/haptic/visual cues. Enforce a minimum windup (≥ 600 ms) for reactable attacks.
- **P3.6 — Styles v0.** Four stances with distinct physical rules and perks (see
  `COMBAT-DESIGN.md`); switching by gesture or blade pose.

### Gate G3

- Duel arena with three enemy archetypes.
- 20 recorded duels: ≥ 90 % of intended blocks/parries resolve as intended; zero
  phantom damage through a correctly placed blade; no crash.
- A player can win a duel using only tracked sword motion.

### Fallbacks

- If damage injection fails, use **input-synthesis parry**: our arbiter presses block
  at the right frame; the game decides the outcome. Less precise, still physical.
- If blade-vs-blade contact is too noisy, fall back to a **guard volume** (a cone/plane
  in front of the body) with blade pose only as a visual.

---

## Phase 4 — Bow and ghost tools

- **P4.1** Nock from quiver (or auto-nock), draw length 0.3–0.8 m → power curve,
  anchor near cheek, release haptic.
- **P4.2** Aim from bow orientation; disable reticle/auto-aim; arrow ballistics with
  gravity, wind drift, headshot zones.
- **P4.3** Override the game's arrow spawn direction/speed (muzzle/aim hook) or spawn a
  visual arrow and apply the game's damage on hit.
- **P4.4** Kunai, smoke bombs, grappling hook: physical throw/aim, gesture activation.
- **P4.5** Focus/slow-mo while drawing past a threshold; comfort-safe.

**Gate G4:** hit a 20 m target without a reticle; complete a stealth outpost using only
physical bow and throwables; grappling hook traversal works.

---

## Phase 5 — VR-first game design

**Objective:** the game's systems now assume a body and a blade.

- **P5.1 — Styles.** Rebuild the four stances as VR styles with mechanics + perk trees
  (see `COMBAT-DESIGN.md`), including unlock pacing and UI.
- **P5.2 — Enemies.** Re-tune attack selection, spacing, crowd tokens, feints, and
  shield/armour rules for first-person reads; add attack-token limits around the player.
- **P5.3 — Encounters.** Redesign camps/duels for roomscale: approach lanes, vertical
  options, archer positions, escape routes. Keep the original encounter identity.
- **P5.4 — HUD and feedback.** Diegetic health/resolve (breathing, wounds, haptics),
  compass on the wrist, minimal world markers; full HUD optional.
- **P5.5 — Progression and economy.** Rebalance technique points, upgrades and charms
  around the new mechanics; gate styles by story progress.
- **P5.6 — Onboarding.** A short, safe tutorial dojo that teaches guard, parry, swing,
  bow draw and stance switch without enemies. **New Game offers it as a dialog**
  ("Learn the VR controls?") before the story starts; the choice is remembered per
  profile and can be replayed from the pause menu.

**Gate G5:** a vertical slice — Act 1 opening through the first major camp — is
playable start-to-finish in VR, with the new styles and at least one redesigned
encounter, at a stable frame rate.

---

## Beta: hand-to-hand combat

The owner (2026-12-04, while testing the tanto): hand-to-hand combat is planned for the beta.
The tanto is the backup when the katana is swatted away or lost (`TANTO.md`); with both blades
gone, Jin should still be able to fight with his hands. Not started. What it can build on:

- The hands already stop at the world and at Jin's body (`HandTouch.h`, `SelfTouch.h`), and the
  blade's physics is made from a blade's numbers and its frame in the hand (`HeldBlade.h`), so a
  fist can be one more "blade": short, round, held at the knuckles.
- Real hits (`RealHit.cpp`) follow any blade's points and their speed; blocks (`BlockHit.cpp`)
  any segment an attack must cross.
- To find: whether the game has unarmed attacks or reactions to play for a punch's hit, and
  how a hit without a weapon is made (damage, stagger, sounds).

---

## Phase 6 — Distribution and polish

- Installer (detects game folder, backs up, uninstalls), version check against pinned
  builds, clear incompatibility list (RealVR, GoTFix, other injectors).
- Settings UI in-headset: world scale, IPD, turn mode, render scale, upscaler, HUD,
  haptics, subtitles, comfort.
- Performance modes: AER/OSR, simultaneous (if available), render scale presets,
  fixed foveated rendering, DLSS/FSR strategy.
- Crash reporting that stays local (no telemetry), log rotation, safe mode.
- Release notes per game patch; signature re-validation tooling.
- Distribution: GitHub releases + Nexus; no assets, no paid tier.

---

## Day-one checklist (when the download finishes)

1. `docs/BUILDS.md`: hash the exe, list modules, note DLSS/FSR versions.
2. Install RenderDoc; capture the prologue and first camp.
3. Build and install the probe (`tsushimavr.asi` + ASI loader as `d3d12.dll`).
4. Run 10 minutes; collect `tsushimavr.log` and the pass census.
5. Open the capture; find the camera CBV; fill `docs/RE-NOTES.md`.
6. Try a 0.5 m camera offset in flat mode. If the world shifts: **G0 is close.**

## Backlog seed (labels)

`area/render`, `area/camera`, `area/xr`, `area/body`, `area/combat`, `area/bow`,
`area/ui`, `area/perf`, `area/re`, `kind/spike`, `gate/G0`…`gate/G5`.
