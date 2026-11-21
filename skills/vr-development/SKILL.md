---
name: VR Development
description: Convert a flat Direct3D 11/12 game to OpenXR — injection probe, camera ownership, stereo/mono composition, tracked controllers, VRIK, physics scaffolding, performance. Use for any VR mod or OpenXR hooking work.
---

# VR Development

Running notes from the Ghost of Tsushima VR conversion (`C:\Apps\tsushimavr`, MIT).
The OpenXR injection pattern is engine-agnostic: the same probe → camera → composition
→ input → VRIK pipeline applies to other D3D11/D3D12 games.

## 1. Injection and observation first

- Load an ASI/DLL into the game; do not start with rendering.
- Hook device creation (`D3D12CreateDevice` / `D3D11CreateDevice`) and swapchain creation.
- Record: device, queue, swapchain, backbuffer format/size, `Present`/`Present1`.
- Add a `Present` callback that hands the current backbuffer to later systems.
- Never trust one Present path: DXGI may call both `Present` and `Present1`. Deduplicate
  by backbuffer pointer + timestamp or the eye toggle advances twice per frame.
- Keep all game-specific offsets build-pinned and validated against the main module.

## 2. Find the game camera

1. Pattern-scan published fixes (FOV/letterbox/cutscene) to get anchors.
2. Memory-scan for 4x4 affine matrices; take two scans with a known camera turn and diff
   by rotation. Reject scaled/UI/normal matrices.
3. Write a small yaw into a candidate; if the whole view moves, it is camera state.
   Expect the game to integrate the write: recovery may need a save reload.
4. Pointer-scan the exact address; if it finds nothing, scan the containing allocation or
   use a page guard (`PAGE_GUARD` + VEH) to catch the writer and log RIP/registers.
5. Hook the writer/caller. In Ghost of Tsushima the transform-batch builder entry is
   `module+0xEDEEF0`, return `module+0xB2E1BC`, destination palette `rcx+0x80`, camera
   entry `+0x240`.
6. Read-modify-write the camera **after** the game's update, then let rendering consume it.

### Ghidra targeted decompile (use before in-game probing)

Ghidra is faster than guessing at game structs if you keep it targeted:

- Ghidra 12.2 needs **JDK 25+**; set `JAVA_HOME` before `analyzeHeadless`.
- Do **not** run full auto-analysis on a 25–30 MB game exe: it OOMs and spends minutes
  decoding unrelated code. Import with `-noanalysis`.
- Map a module offset to its real function with the PE exception directory (`.pdata`,
  `RUNTIME_FUNCTION` table), not by guessing from a page-guard RIP. `pefile` gives
  `BeginAddress..EndAddress`; decompile at `BeginAddress`.
- Scripts live in `tools/ghidra/`: `DumpAt.java` decompiles one offset, `DumpCallers.java`
  prints the containing function and its callers. Run:
  `analyzeHeadless <proj> <name> -process <exe> -noanalysis -scriptPath tools/ghidra -postScript DumpCallers.java 0xB2E1BC 0xEDF068 0xAB3C3E`
- Mid-function addresses decompile as register soup; always walk to the containing
  function and its callers first.
- GoT function map from `.pdata`: `0xEDEEF0` builder entry (tiny wrapper), parent
  `0xEDEF12..0xEDF1FD`; `0xB2E09D..0xB2E1D8` is the caller that does
  `call 0xEDEEF0`; `0xAB38A0..0xAB3E3C` contains the palette read at `0xAB3C3E`.
- Record offsets and the exe hash together; every game patch shifts them.

### Camera matrix layout gotcha

The GoT palette is a **column-vector camera-to-world** matrix: columns are
right/up/forward and **translation is column 3** — `m[3], m[7], m[11]` (and `m[15]`).
Writing `m[12..14]` looks right in logs (it is the fourth *row*) but does nothing to the
camera; yaw on the basis works while boom/eye offsets appear ignored. Confirm with a
page guard and a visible full-scene shift before building on a matrix.

### Pose application rules

- **Never double-apply the HMD pose.** If the game camera is driven by HMD yaw/position,
  submit an identity/recentered OpenXR view pose; if the virtual screen is a world-fixed
  quad layer, do not drive the game camera with the HMD.
- Room-scale translation on the game camera while also using the HMD pose causes ramping
  and cardinal-direction artifacts. Pick one owner of pose.
- Mono uses the right-eye image and right-eye pose for both eyes; otherwise near objects
  double.
- For AER stereo, render one eye per frame and keep per-eye texture slices; expect half-rate
  per eye and stale-eye artifacts. True simultaneous stereo needs two views or command
  replay.

## 3. OpenXR composition

- Create instance with `XR_KHR_D3D12_enable`, bind the game device/queue, create a session.
- **Mono virtual screen:** submit `XrCompositionLayerQuad` at a fixed pose (e.g.
  `(0,0,-2 m)`, size `1.6 x 0.9 m`). The runtime pins it in world space; the head moves
  around it. Fill the entire swapchain image (no inset sub-viewport) so the quad has no
  borders.
- **Immersive/stereo:** submit `XrCompositionLayerProjection` with per-eye pose/FOV and
  separate array slices.
- `XR_EYE_VISIBILITY_BOTH` for mono quad; per-eye subImage for projection.
- Validate layers: a headless session with `layerCount=0` is a black headset.
- Provide a browser/readback mirror for debugging. Write BMP atomically (`.tmp` then
  rename) or the monitor tears.

## 4. Input

- OpenXR action set with Oculus Touch profile.
- Supported paths: right `a/b`, left `x/y`, triggers, grips, thumbsticks; the system menu
  button is not app-bindable. Use left thumbstick click for START.
- `xrSuggestInteractionProfileBindings` returns `XR_ERROR_PATH_UNSUPPORTED` for invalid
  paths (e.g. right-hand X/Y); fix the binding.
- Map actions to a ViGEm Xbox 360 pad so the game's normal input path works.
- Add grip/aim pose actions and action spaces; `xrLocateSpace` in `LOCAL`.
- Keep last-known pose if tracking is intermittent; log `on=1/0`.
- Auto-focus is hostile to desktop use. Make it **opt-in** (`focus_game.txt`), and never
  run a periodic focus grab from the XR loop.

## 5. VRIK

- Head pose from the eye view; shoulders at head ± right*0.18 m − up*0.15 m + forward*0.12 m
  (keep them in front of the near plane).
- Two-bone IK: upper 0.28 m, forearm 0.26 m; clamp reach; elbow pole from the up vector.
- Project shoulder/elbow/hand to NDC with camera-relative right/up/forward and depth;
  reject depth ≤ 0.05 m.
- Draw arm segments as thick lines in the XR image; log `vr: overlay hand=(... on=1)`.
- Tune shoulder width/height and line thickness visually in the right-eye monitor.

## 6. Physics scaffolding

- Prototype math before engine integration and add deterministic self-tests:
  - Melee: swept blade segment vs target capsule; hit distance, impact point, speed; verify
    a deliberate miss. Log `melee: selftest hit=1 ... miss=1`.
  - Bow: draw fraction → speed `15 + 55*p^1.2`, nock floor 0.15, full draw 0.85, gravity
    drop check. Log `bow: selftest ...`.
- Only after the math passes wire it to controller velocity and game damage.

## 7. Performance

- Start at low game settings; registry (GoT):
  `HKCU\Software\Sucker Punch Productions\Ghost of Tsushima DIRECTOR'S CUT\Graphics`.
- Keep the game window at 1600x900 while stabilizing; disable VSync/framegen/upscale.
- Readback/mirroring is expensive: capture every 45–60 frames, atomically, and not during
  gameplay unless needed.
- Measure XR frame time separately from game Present FPS.
- Kill expensive debug probes once their question is answered.

## 8. Cutscenes and menus

- Cutscene-FOV hook gives cinematic samples (GoT intro: 0.563–0.694 rad; gameplay ~0.798).
  Threshold ~0.75 rad and suspend HMD writes.
- Letterbox detection (black top/bottom bands) is an additional automatic trigger.
- Manual `cutscene_hold.txt` is a useful fallback and test switch.
- Menus: pin the virtual screen with a quad layer; keep the game image filling it.

## 9. QA checklist

- Game build/EXE hash pinned; offsets validated at runtime.
- `xr: swapchain`, `xr: app frame avg`, `xr: eye diff max=0`, `melee/bow selftest`.
- `input: A pressed` from OpenXR → ViGEm, and the menu advances.
- Both hand poses valid, `vr: overlay on=1`, cyan arms visible.
- Cutscene: `camera: cutscene hold` during the intro, resumes after.
- No focus stealing with `focus_game.txt` absent.

## 10. Ghost of Tsushima specifics

- Build `v1053.9.0623.1807`; ASI at `C:\Apps\tsushimavr`.
- Camera palette hook: entry `+0xEDEEF0`, return `+0xB2E1BC`, camera `+0x240`.
- GoTFix signatures: resolution, letterbox, cutscene_fov `+0xA33211`, aspect, fov_limit.
- Settings/saves: `C:\Users\corte\OneDrive\Documents\Ghost of Tsushima DIRECTOR'S CUT\76561198003847023`.
- Log: `<game>\tsushimavr.log`; preview: `%TEMP%\tsushimavr\xr_preview.bmp`.
- Sentinel denies writes under `C:\Users\corte\.config\opencode`; skill/config edits must be
  handed to the user.

## 11. Pitfalls

- Both compactors on = window fights; both off = turns refused.
- `PAGE_GUARD` without `EXCEPTION_CONTINUE_EXECUTION` hangs.
- Restoring camera bytes does not restore the rig if the game integrated them.
- Left/right slices with different overlay poses create a false nonzero eye diff.
- A sub-viewport inset inside a quad layer looks like the window bouncing inside a border.
- AER half-rate eye updates read as temporal warping; mono is the stable fallback.
- Game window focus is required for gamepad input on Windows; do not steal it automatically.
