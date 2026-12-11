# Alpha complete — 2026-11-21

> **Archived 2026-12-10: a record of 2026-11-21. The current state is in [STATUS.md](../STATUS.md) and the README.**

> **A record of 2026-11-21, not the current state.** Much of it has been replaced
> since then, including the cyan and green debug body. See "Working today" in the
> [README](../../README.md) and the [changelog](../../CHANGELOG.md).

Alpha is complete as a **VR systems prototype**: every alpha subsystem exists and
has in-build evidence. The remaining product-level work (first-person body and
equipment, game-side weapon damage, full combat, in-game training ground) is
scoped in `docs/A2-BETA-TASKS.md` as beta.

## Audit for the Alpha v0.1.0 (2026-12-05, `feat/alpha-next` at 159b5d2)

The rows of 2026-11-21 against the code today. The goals the Alpha is judged by are in
[ALPHA-CRITERIA.md](../ALPHA-CRITERIA.md) ("Audit for the Alpha v0.1.0").

| Area | Today | Evidence |
|---|---|---|
| Menus in VR | Met, changed | The floating UI and HUD (docs/FLOATING-UI.md); the VR menu's guide on a prayer clap (VERIFY-LIST.md 5) |
| Mono | Met | Still the fallback; stereo is on in the tested settings (`stereo_on.txt`) |
| Stereo | Met | AER pairs (docs/STEADY-RENDER.md, `steady_render.txt`) |
| Cutscene handling | Partly | In Jin's eyes where it can be, else the floating screen (docs/CUTSCENE-POV.md) |
| Camera tracking | Met | The eye anchor (docs/EYE-ANCHOR.md); 82 of 85 offsets by signature (docs/SIGNATURES.md) |
| VRIK arms | Met, replaced | Jin's own arms follow the controllers; the cyan debug segments are gone |
| Body prototype | Met, replaced | Jin's own body follows the player; the green debug body is gone |
| Sword | Met, replaced | Real hits, blocks and parries through the game's own moves (ALPHA-CRITERIA.md) |
| Bow | Partly, replaced | `vr_bow.txt`, drawn with the hands (ALPHA-CRITERIA.md) |
| Physics math | Met | 95 self-tests in `build/bin` |
| Training overlay | Dropped | `training_mode.txt` is a development switch; the guide and the Controls page teach instead |
| Focus safety | Met | `focus_game.txt` is a development switch, off |
| Performance | Partly | Stereo needs about 144 fps for 72 pairs (STATUS.md known limits) |

## Evidence (2026-11-21)

| Area | Evidence |
|---|---|
| Menus in VR | pinned mono/quad screen; OpenXR actions drive ViGEm; menu navigation works |
| Mono | `xr: eye diff max=0`; full-screen right-eye image |
| Stereo | per-eye world-pinned quad layers; user-confirmed |
| Cutscene handling | automatic `camera: cutscene hold (fov=0.563/0.694, manual=0)`; cutscenes force mono |
| Camera tracking | yaw + recentered position; camera palette hook at `+0xEF1D90` / `+0xB2E6AC` |
| VRIK arms | two-bone IK, cyan segments and hands verified in monitor |
| Body prototype | torso/hip/knee/foot segments rendered green in monitor |
| Sword | tracked swing, debug target hit, haptics, virtual X game attack |
| Bow | draw fraction, release speed, game controller path; user-confirmed |
| Physics math | `melee: selftest hit=1 ... miss=1`; `bow: selftest ... hit=1` |
| Training overlay | `training_mode.txt` target + progress pips |
| Focus safety | auto-focus opt-in via `focus_game.txt`; no desktop mouse stealing |
| Performance | `game: present fps` (64) separated from `xr: loop frame avg` (72) |

## Known limitations → A2

- Body is estimated debug segments, not a tracked full-body rig with equipment.
- Sword/bow use a debug capsule; game damage is via the virtual attack button, not
  per-blade/per-arrow hit resolution.
- Training is a debug overlay, not a playable dojo/training level.
- AER stereo shows temporal warping at low frame rates; mono is the stable fallback.
- 64 fps Present rate is unresolved (not pixel-bound; 720p did not help).

## Artifacts

- Repo: `C:\Apps\tsushimavr`
- Skill: `skills/vr-development/SKILL.md`
- Alpha docs: `docs/ALPHA-CRITERIA.md`, `docs/CUTSCENE.md`, `docs/TRAINING.md`,
  `docs/XR-PIPELINE.md`
- Beta plan: `docs/A2-BETA-TASKS.md`
