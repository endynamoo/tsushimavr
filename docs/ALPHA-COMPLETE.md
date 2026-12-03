# Alpha complete — 2026-11-21

> **A record of 2026-11-21, not the current state.** Much of it has been replaced
> since then, including the cyan and green debug body. See "Working today" in the
> [README](../README.md) and the [changelog](../CHANGELOG.md).

Alpha is complete as a **VR systems prototype**: every alpha subsystem exists and
has in-build evidence. The remaining product-level work (first-person body and
equipment, game-side weapon damage, full combat, in-game training ground) is
scoped in `docs/A2-BETA-TASKS.md` as beta.

## Evidence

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
