# Architecture

How Tsushima VR is put together, why, and what we borrow from proven MIT code.

## 1. Context and constraints

| Constraint | Consequence |
|---|---|
| Closed engine (Sucker Punch / Nixxes port), no SDK, no script extender | Everything is native: pattern scans, vtable/function hooks, D3D12 interception |
| D3D12 renderer with DLSS/FSR3/frame generation | Stereo must respect temporal upscalers and motion vectors; frame gen is disabled in VR |
| Third-person authored game, animations assume a full body and a camera rig | Owning the camera and the skeleton is mandatory for first-person |
| Single player, no anti-cheat | Safe to inject, hook and synthesize input |
| OpenXR runtime on the dev box is VDXR (Virtual Desktop) over Wi-Fi | Latency/comfort budget is tighter than wired; test wired too |
| AMD RX 9070 XT 16 GB | No DLSS; FSR3/VRS + render scale; fixed foveated rendering matters |
| Game patches change offsets | Signatures + build guard + fast re-validation tooling |

## 2. System overview

```
                 ┌──────────────────────────────────────────────────────────┐
                 │ GhostOfTsushima.exe                                      │
                 │                                                          │
  d3d12.dll ───► │ loader (ASI now, own proxy at ship)                      │
                 │   └─ core: config, log, build guard, version, crash pad  │
                 │        ├─ platform: D3D12 device/queue/swapchain hooks   │
                 │        ├─ xr: OpenXR session, actions, swapchains, frame  │
                 │        ├─ render: camera capture, stereo paths, eye RTs,  │
                 │        │           HUD/UI layer, upscalers, foveation     │
                 │        ├─ game: camera, player, skeleton, anim, combat,   │
                 │        │         input, UI state, cutscenes               │
                 │        ├─ body: VRIK, calibration, hands, holsters        │
                 │        └─ combat: swing intent, blade physics, arbiter,   │
                 │                   telegraphs, styles                     │
                 └──────────────────────────────────────────────────────────┘
                                     │
                         OpenXR (VDXR / SteamVR / Quest Link)
```

One DLL. No second process, no overlay injector, no external server. The mod is
self-contained and must fail safe: if anything throws during init, the game runs flat.

## 3. Process lifecycle

1. `DllMain(PROCESS_ATTACH)` — store module handle, spawn a worker thread, return.
   Never do real work under the loader lock.
2. Worker thread — delay until the game's main module and D3D12 are up (poll
   `GetModuleHandleW(L"d3d12.dll")`, then wait for the first `Present`).
3. Init sequence: log header → read ini → build guard → install platform hooks →
   OpenXR init (can be deferred until the first frame) → install game hooks → arm.
4. Steady state: game threads render; OpenXR frame thread waits/submits; hooks
   exchange data through lock-free queues and a small shared state block.
5. Shutdown: `DllMain(PROCESS_DETACH)` or a `Present`-side watchdog tears down XR and
   removes hooks. Crash-safety: keep a "last checkpoint" file for diagnosis.

**Thread rules**

- Game render thread: camera writes, command-list interception, eye RT redirection.
- Game main/gameplay thread: skeleton pose writes, combat state.
- OpenXR thread: `xrWaitFrame`/`xrBeginFrame`/`xrEndFrame`, action sync, haptics.
- Never call OpenXR from inside a D3D12 hook; never block the render thread on the XR
  thread. Poses are consumed from the last synced snapshot, with prediction.

## 4. Loader strategy

### ADR-0001 — Loader strategy

**Decision (provisional):** development uses **Ultimate ASI Loader** (`d3d12.dll`) +
`tsushimavr.asi`; shipping will use our **own `d3d12.dll` proxy** with export
forwarders to `%SystemRoot%\System32\d3d12.dll`.

**Why provisional:** ASI gets us iterating in days without maintaining an export
table, and GoTFix's ASI approach proves it works with this game. But the final mod
must own `D3D12CreateDevice` before the game calls it, and must not depend on a
third-party loader that other mods also want.

**Conflicts:** GoTFix also uses the `d3d12.dll` slot. We absorb its features (FOV,
letterbox, aspect), so users remove GoTFix. RealVR and any other render injector are
incompatible by design (one camera owner). Document this in the installer.

**Exports to forward** (verify against the installed `d3d12.dll` at build time):
`D3D12CreateDevice`, `D3D12GetDebugInterface`, `D3D12EnableExperimentalFeatures`,
`D3D12SerializeRootSignature`, `D3D12SerializeVersionedRootSignature`, plus any
newer `D3D12Core*`/`GetBehaviorValue` exports the OS exposes. `tools/list_exports.ps1`
generates the `.def` from the system DLL so we never hand-maintain it.

## 5. Platform layer (D3D12)

### 5.1 What we hook

| Target | Method | Purpose |
|---|---|---|
| `D3D12CreateDevice` | IAT/export hook | Capture `ID3D12Device`, hook its vtable |
| `ID3D12Device::CreateCommandQueue` | vtable | Capture queues; classify by `D3D12_COMMAND_LIST_TYPE` |
| `ID3D12CommandQueue::ExecuteCommandLists` | vtable | Frame boundary, command-list census, replay |
| `ID3D12GraphicsCommandList::Reset/Close` | vtable | Command-list lifetime, per-frame lists |
| `ID3D12GraphicsCommandList::OMSetRenderTargets` | vtable | Detect main scene pass and RT set |
| `ID3D12GraphicsCommandList::SetGraphicsRoot*` | vtable | Constant capture (camera hunt), resource binding |
| `IDXGISwapChain::Present/Present1` | vtable | Frame pacing, final image capture, XR submit trigger |
| `CreateCommittedResource`/`CreatePlacedResource`/`Map` | vtable | GPU-VA → CPU pointer/resource map |

Everything is vtable-hooked from the *instance* where possible, so we do not depend
on export addresses. Function hooks use safetyhook (mid hooks keep registers
inspectable, as GoTFix does for `xmm6`).

### 5.2 Camera capture

The camera is the project. Two complementary paths:

1. **Constant-buffer discovery (offline):** RenderDoc capture → find the scene pass →
   inspect root CBVs → note the matrix layout (row/column, reversed-Z, jitter) and
   which pass binds it. Cross-check with GoTFix's FOV hook and the photo-mode camera.
2. **Runtime binding map:** hook `SetGraphicsRootConstantBufferView` (GPU VA) and
   `SetGraphicsRoot32BitConstants` (inline constants), resolve the VA against tracked
   resources (upload heaps are CPU-mapped; default heaps get a shadow copy), and keep a
   ring of recent constant snapshots. Correlate with known camera motion.

Once found, the camera state is represented as:

```cpp
struct CameraState {
  Mat4 view;            // world -> view (or quat + position)
  Mat4 proj;            // possibly decomposed: fovX/fovY, near, far, jitter
  Vec3 worldPos;
  Quat worldRot;
  float fovY;
  bool  valid;
};
```

Override policy: write **after** the game's camera update and **before** the scene's
constant upload. If the engine re-derives the view from the player each frame, our
write must happen at the last possible point; if it copies to an upload buffer, patch
the buffer. Both variants are behind a config switch until proven.

### 5.3 Stereo paths

| Mode | How | Cost | When |
|---|---|---|---|
| **Mono** | No stereo, flat mirror in headset | 1× | Debug, menus, loading |
| **AER + OSR** (default first) | One eye per frame, alternated by camera offset; missing eye reconstructed from color+depth (OSR) | ~1× + 0.5 ms | G1; always available as fallback |
| **Simultaneous replay** | Re-execute view-dependent command lists with right-eye camera, own eye RTs | 1.6–2× | If pass census is tractable |
| **Engine second view** | Drive an engine render-to-texture camera per eye (if the engine exposes one) | ~2× but engine-managed | If RE finds the path; best quality |
| **AFW** | PureDark `PDAFWPlugin.dll` (closed) via its C ABI | ~1× + 1.6 ms | Optional, only if the ABI is stable; no dependency in the default build |

**AER details:** the eye is chosen from the render frame id; the camera is offset by
±IPD/2 along its right axis before the frame is recorded; the presented image is
labelled with the eye that drew it; the other eye is produced by OSR straight into the
second eye's swapchain image. Menus/loading hold the eye and show a mono image.

**Simultaneous details (if pursued):** `ExecuteCommandLists` gives us the frame's
command lists in order. We classify passes as view-dependent (main scene, SSAO, SSR,
volumetrics, transparency, post) vs view-independent (shadow cascades, local shadows,
some compute). We allocate our own right-eye targets; on replay, bind those targets
instead of the left-eye intermediates, patch the camera constants, reset barriers,
and execute. The pass census from Phase 0 decides whether this is 20 passes or 80.

### 5.4 Upscalers and temporal effects

- TAA/DLSS history is per-eye and must not be shared. First ship with TAA off in VR and
  FSR3/DLSS disabled; then add a half-res per-eye mode with in-game upscaling (the
  Cyberpunk port's VRCAM pattern) if quality/perf demand it.
- Motion vectors are per-eye; frame generation is disabled in VR (latency and
  correctness).
- Screen-space effects that assume a mono camera must either run per eye or be
  disabled/corrected (list maintained in `docs/STEREO-DEFECTS.md` as it fills up).

### 5.5 Resource and state tracking

- Shadow registry: `ID3D12Resource*` → {desc, CPU ptr if upload, GPU VA range,
  current state}. Used for camera lookup and replay.
- Barrier discipline: replay must restore the resource states the game expects. Keep
  a per-list state delta and undo it; treat `DEVICE_REMOVED` as a hard fail with a
  diagnostic dump.
- Never allocate inside a game command list recording; use our own allocators/lists
  and submit on the same queue after the game's list, or a dedicated queue with
  explicit sync.

## 6. OpenXR layer

Reuse (MIT) from `cyberpunk-vr-port`: `Runtimes/OpenXRManager.cpp`,
`OpenXRFrameLoop.cpp`, `OpenXRPresent.cpp`, `Haptics.cpp`, `HudQuad.cpp`,
`OpenXRCalibration.cpp`.

- Instance: OpenXR 1.0 + `XR_KHR_D3D12_enable`, depth layer, optional
  `XR_KHR_visibility_mask` for hidden-area/foveation.
- Actions: gamepad (A/B/X/Y, sticks, triggers, grip), hands (grip/aim poses, trigger,
  squeeze, thumbstick, haptic output), optional `EXT_hand_tracking`, optional body
  trackers.
- Swapchains: one per eye, `DXGI_FORMAT_*_UNORM_SRGB` matching the game's swapchain
  where possible; depth swapchain for reprojection.
- Frame loop: predict display time, `xrLocateViews` with the game's frame phase, submit
  both eyes with per-eye pose and FOV, handle `XR_ERROR_SESSION_NOT_RUNNING` by
  pausing VR and letting the game run flat.
- Recenter/scale: compose a `worldFromStage` transform; recenter on demand; persist
  height and IPD per profile.
- Runtime compatibility: VDXR first (dev box), then SteamVR, then Quest Link. Log the
  runtime name/version; gate known-bad combinations.

## 7. Game binding layer

All game knowledge lives in `src/game/`, versioned by build.

```cpp
struct GameBuild { uint32_t timestamp; uint32_t size; char sha[65]; };

namespace game {
  bool Init();                    // resolve signatures, validate build
  Camera*  camera();              // current camera state
  Player*  player();              // transform, velocity, stance
  Skeleton* skeleton();           // bone buffer + name map
  Combat*  combat();              // state machine, attack ids, damage events
  Input*   input();               // XInput state / injection point
  UiState  ui();                  // menu, cutscene, photo mode, loading
}
```

- **Signatures:** pattern strings + offsets in a table, each with a human name and a
  validation predicate (e.g. "the function reads FOV from xmm6"). A signature that
  fails logs a fatal but non-crashing error and disables the dependent feature.
- **Structs:** explicit layouts with `static_assert` offsets where possible; never
  guess a field without a live validation probe.
- **Hooks:** mid hooks for leaf functions (register-level patches), vtable hooks for
  interface methods, detours for larger functions. Keep every hook individually
  disableable by ini flag for bisecting.

## 8. Embodiment

- **Skeleton:** find the pose buffer written by animation evaluation; hook the
  evaluation's tail; map bone names (hashes if stripped) by comparing bone counts and
  hierarchy against the game's rig, validated in photo mode.
- **VRIK pipeline** (adapt `wrpuppets-fbt-ik`):
  1. Body root under HMD (hips), with physical crouch from HMD height.
  2. Legs: two-bone IK to foot targets; feet planted unless the game's locomotion moves
     the root; foot rotation from controller/pose or locomotion direction.
  3. Spine: distribute yaw/pitch from hips to chest to neck; clamp twist per joint.
  4. Arms: shoulder from body, elbow pole from controller up vector, wrist from grip
     pose; weapon grip offsets per weapon.
  5. Head: HMD orientation, neck limits; hide first-person head mesh or shrink it.
- **Hands:** controller grip poses → hand bone curl (optional finger tracking); hand
  collision push-out against world geometry (ray/sphere casts); weapon collision is
  separate (combat).
- **Holsters:** anchor points on the body (hip, back, shoulder); draw on grip + motion;
  the game's equip/unequip is triggered through input/native calls.
- **Calibration:** 3-step (height, arm reach, T-pose/forward), persisted per profile.

## 9. Combat

Two layers, deliberately separated:

```
intent layer     controller motion ──► swing class ──► game attack (input/native)
physics layer    blade capsules ──► contact ──► arbiter ──► outcome
outcome bridge   arbiter ──► game block/parry/damage event (preferred) or veto
```

- Intent: 120 Hz sampling of controller pose, velocity, angular velocity; hysteresis so
  one swing fires once; direction bins; thrust detection by forward velocity with low
  arc; two-hand grip changes the attack set.
- Physics: fixed 120 Hz substeps on the render thread's timeline; blade segment from
  hilt to tip; enemy blade segment(s) from bone transforms; closest-point test with
  relative velocity; contact events queued.
- Arbiter: deterministic rules (block/parry/intercept/whiff) with per-style parameters
  in a data file, not code.
- Bridge: the game's own reactions are the reward. If we can inject "block" or "parry"
  at the frame of contact, the game does the rest. If not, hook the damage application
  and suppress/modify it, then drive a reaction animation by id.
- Telegraphs: animation clip id + normalized time + blade transform; fallback to
  attack start time + authored duration table.

## 10. Input

- OpenXR actions are authoritative for hands; the game sees a **virtual XInput pad**
  synthesized from the same actions plus gamepad pass-through.
- The game's own remapping stays intact: we inject at the XInput layer
  (`XInputGetState` hook), so menus and prompts believe a real pad is present.
- Gestures: grip + motion (sheathe, stance switch, heal, whistle), edge-triggered with
  cooldowns; never overload a combat button.
- Keyboard/mouse remain usable in flat mode; VR mode requires a gamepad for menus or
  the in-headset overlay.

## 11. UI

- **Game HUD:** final frame is captured anyway for AER/compositing; draw it as a
  head-locked quad at 2–3 m, adjustable size/depth, with a "HUD off" mode.
- **Menus/map:** full-screen quad, gamepad-driven; the game's cursor/selection stays
  native.
- **In-headset overlay:** ImGui (MIT) with D3D12 backend (adapt the port's overlay):
  settings, calibration, performance stats, keybinds, safe mode.
- **Cutscenes:** theater mode — mono image on a large quad in a dim void, letterbox
  removed (GoTFix flags), subtitles kept.

## 12. Performance

Budget at 90 Hz: **11.1 ms/frame**; at 72 Hz: **13.8 ms**. Target: 72 Hz stable on the
dev GPU at 0.65–0.75 render scale per eye with FSR3/DLSS-class upscaling; 90 Hz where
the scene allows.

- Per-eye render target: start 2064×2232 (portrait-ish HMD aspect) or native panel res
  × 0.7; make it configurable.
- Fixed foveated rendering via VRS where the engine exposes it; otherwise runtime
  foveation only.
- AER saves ~50 % GPU vs simultaneous; OSR costs 0.4–0.6 ms — the default perf mode.
- Measure with GPU timestamps per pass (adapt the port's `GpuStageProfile`), log p50/p95,
  never ship relying on a single scene.
- CPU: keep hook work O(1) on the render thread; heavy scans only at init.

## 13. Config, logging, versioning

- `tsushimavr.ini` next to the DLL; sections: `[General]`, `[Display]`, `[Stereo]`,
  `[XR]`, `[Body]`, `[Combat]`, `[Bow]`, `[Input]`, `[Hud]`, `[Debug]`.
- Log: rotating text file, INFO default, DEBUG per-subsystem flags, no telemetry, no
  network. Crash pad: last feature checkpoint + build id.
- Build guard: refuse to arm game hooks on an unknown exe hash, but still allow flat
  mode; print the exact supported builds in the log.

## 14. Reuse map (MIT sources)

| Need | Source | Files | Notes |
|---|---|---|---|
| OpenXR session/frame loop | cyberpunk-vr-port | `src/Runtimes/OpenXRManager.cpp`, `OpenXRFrameLoop.cpp`, `OpenXRPresent.cpp` | Strip RED4ext types; keep action/swapchain logic |
| Haptics | cyberpunk-vr-port | `src/Runtimes/Haptics.cpp` | Envelope queue, profiles |
| HUD quad | cyberpunk-vr-port | `src/Runtimes/HudQuad.cpp` | Panel placement, curvature |
| Other-eye reconstruction | cyberpunk-vr-port | `src/Render/Osr.cpp` | Written from OFXR docs, MIT clean |
| D3D12 device/queue hooks | cyberpunk-vr-port | `src/Stereo/DeviceHooks.cpp` | Patterns for vtable hooks and census |
| Constant capture | cyberpunk-vr-port | `src/Render/NativeConstantCapture.cpp` | GPU VA map, shadow copies |
| In-headset overlay | cyberpunk-vr-port | `src/Overlay/*` | ImGui integration |
| Virtual pad | cyberpunk-vr-port | `src/Hooks/XInput.cpp` | XInput hook/merge |
| Body IK | wrpuppets-fbt-ik | library | Engine-independent solver |
| GoT signatures | GoTFix | `src/dllmain.cpp` | FOV/letterbox/aspect, safetyhook usage |

Attribution headers stay in adapted files; `THIRD_PARTY_NOTICES.md` lists upstream
commit hashes. GPL projects are read for technique only.

## 15. Testing and validation

- **Probe harness:** every subsystem has a log line + a live counter; a `probe.json`
  snapshot can be dumped on a hotkey.
- **Offline tests:** camera math, swing classifier, arbiter rules, OSR math — plain
  unit tests with recorded inputs (no game needed).
- **In-game drills:** a dev-only "dojo" save with fixed enemies for combat A/B; a
  photo-mode pose viewer for body validation.
- **Regression runs:** 10-minute scripted route (walk, duel, cutscene, menu, bow) with
  pass/fail assertions from the log; run before each release.
- **Patch day:** re-run the signature validator, open the capture, compare pass census
  to the baseline; `docs/BUILDS.md` records the result.

## 16. ADR log

| ID | Decision | Status |
|---|---|---|
| ADR-0001 | ASI now, own `d3d12.dll` proxy at ship | Accepted (provisional) |
| ADR-0002 | AER+OSR is the first stereo path; simultaneous is an upgrade | Accepted |
| ADR-0003 | Combat outcomes are arbitrated by us, executed by the game | Accepted |
| ADR-0004 | One DLL, no external process | Accepted |
| ADR-0005 | No GPL code; MIT/BSL/Apache only | Accepted |
