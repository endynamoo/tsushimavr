# Changelog

All notable changes to this project are documented here. The format follows
Keep a Changelog, and the project aims to follow Semantic Versioning once it
has releases.

## [Unreleased]

### Added

- Initial repository: roadmap, architecture, combat design, research, risks and
  build notes for a VR-first conversion of Ghost of Tsushima: Director's Cut.
- D3D12 probe (`tsushimavr.asi`): device, queue and swapchain discovery; module
  and game-build logging; root constant-buffer and descriptor-table snapshots
  to a binary dump for offline camera hunting.
- `tools/analyze_cbv.py`: finds matrix-like blocks in the constant-buffer dump.
- Memory matrix scanner: `scan.trigger` produces `scan_<tick>.txt` with
  orthonormal 4×4 candidates; `tools/diff_scans.py` diffs two scans to locate
  the camera view matrix.
- Verified on game build `v1053.9.0623.1807` (Steam): probe loads, hooks D3D12,
  observes 7 queues, 2 devices and a 1600×900 flip swapchain.
- All seven GoTFix signature patterns still match the 2026 build; the cutscene-FOV
  mid hook (`module+0xA33211`) is installed.
- **Camera found:** a live 4×4 camera transform in heap memory responds to writes
  (25° yaw whips the view into Jin's shoulder). Address is session-specific;
  pointer-chain and restore-after-render experiments are next.
- Tools: `poke_matrix.py` (temporary matrix write/restore), `hold_matrix.py`
  (per-frame read-modify-write), `pointer_scan.py`, `find_camera_by_player.py`,
  `analyze_scans.py`, `dump_mem.py`.
- One-shot 25° write moves the camera rig; a held 10° read-modify-write is
  corrected before rendering. The address is rig state, not the render view
  matrix — the page-guard probe is the next step.
- Page guard caught the camera-matrix writer: `module+0xEDF068` inside a
  transform batch builder (`module+0xEDEEF0`), called from `module+0xB2E1B7`.
  Full call stack and registers are in `docs/RE-NOTES.md`; the camera entry is
  at `rax+0x240` in the palette.
- **Camera control verified:** the builder entry/return hook applies a live yaw
  offset to the camera palette matrix; 10° visibly rotated the whole view and 0°
  restored it. Two alternating camera bases observed; both must be driven next.
- **OpenXR live:** D3D12-bound session, 2688×2880 stereo swapchain, HMD
  orientation sampling, composition layer (test pattern) and a browser mirror of
  eye 0 (`%TEMP%\tsushimavr\xr_preview.bmp`). The headset is no longer black.
- **Mono game image in the headset:** the Present hook copies the game backbuffer
  and a fullscreen-triangle blit submits it to both eyes; the browser mirror now
  shows the game's menu rather than a test pattern.
- **AER stereo verified:** the game renders alternating eyes with a per-eye
  camera toe-in; the side-by-side capture shows 2,897 differing samples (max
  delta 276) on a 30,240-sample grid. Live tuning via `stereo_toe.txt` and
  `stereo_ipd.txt`.
- **VR input:** OpenXR action set attached to the Oculus Touch profile, driving a
  ViGEm virtual Xbox 360 pad (`input: virtual Xbox 360 pad connected`,
  `xr: controller actions attached`). Mappings in `docs/VR-INPUT.md`.
- **Controller pose tracking:** grip poses for both hands are sampled each frame
  (`xr: hand 0 pose=...`, `xr: hand 1 pose=...`) and a debug hand/sword overlay is
  drawn into the XR image.
- **Auto-focus:** the mod finds the game window and forces it to the foreground
  when the XR session runs or controller activity arrives, so Touch input no
  longer needs a manual desktop click.
- **Cutscene suspend:** the camera hook stops all HMD writes while
  `cutscene_hold.txt` exists or the cutscene-FOV hook reports a narrow cinematic
  FOV. Manual toggle verified (`camera: cutscene hold ON/OFF`); FOV hook installed
  at `module+0xA33211`.
- **Collision scaffolding:** swept blade-vs-capsule and bow draw/launch self-tests
  pass at startup. With controllers tracked, a real right-hand swing above
  1.2 m/s logs `melee: hit` and pulses the controller; a right-trigger draw and
  release logs `bow: release draw=... speed=...`.
- **Training scenario:** create `training_mode.txt` next to the game exe. The
  overlay shows a magenta sword target and a 3-pip status strip (sword hit, bow
  release, both hands tracked) plus a one-line instruction in the log.
- **Stereo toggle:** `stereo_on.txt` next to the game exe enables AER stereo with
  per-eye toe-in; remove it for the stable mono quad screen. Stereoscopic preview
  shows real left/right parallax (`xr: eye diff max=582–723`).
- **VRIK body visible:** green torso and leg segments render in both eyes
  alongside the cyan arms and magenta training target.

- **Virtual screen fills the quad:** with the quad layer active the game image fills the 1.6×0.9 m screen (no inset sub-viewport).

