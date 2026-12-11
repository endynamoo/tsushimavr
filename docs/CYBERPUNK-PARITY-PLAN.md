# Ghost of Tsushima VR — CyberpunkVRPort parity plan

> **Status (2026-12-10):** Historical engineering roadmap of 2026-11-27. Much of it is built or replaced; the current state is the README, [STATUS.md](STATUS.md) and [BIG-CRUNCH-0.2.md](BIG-CRUNCH-0.2.md).

**Status:** engineering roadmap, 2026-11-27. **Target:** a production, first-person, native-feeling VR conversion, not a larger pile of probes.

## 0. Evidence, baseline and definition of done

Reviewed the real sources at a local clone of `cyberpunk-vr-port` (**CP**, commit `1337b43d466d10b1a9c83f241e08474f5edc5bd9`) and `C:\Apps\tsushimavr` (**TS**, baseline `db1f1485985b6f5c867d4f79ef0881b0fc927899` plus the current working tree). Paths below are relative to those roots. CP's current default is its engine-side-by-side path, not the older VRCAM path: `src/Stereo/EngineStereo.cpp`, `EngineStereoSdk.cpp`, and `include/Stereo/EngineStereo.hpp` show CP 2.5 cloning two eye cameras in one frame through its Odyssey 3D wrapper. VRCAM remains the alternate, real second engine view; AFW/OSR is another optional path (`include/Render/Afw.hpp`, `src/Render/Osr.cpp`).

The useful lesson is architectural, not “copy CP's offsets”: **one authoritative game state; one camera/head/body pose per frame; real per-eye views; image identity carried from production to OpenXR; native animation/combat wherever possible; measurements and fail-safe fallbacks everywhere.** Parity means those properties across a complete play session, plus calibration, UI, diagnostics, packaging and patch-day discipline—not CP's entire vehicle/cyberware feature count.

TS currently has working ASI/D3D12/OpenXR scaffolding, mono projection and world-pinned quads, camera hooks, ViGEm input, a CPU-skinned proxy, experimental melee/bow and read-only actor discovery. It does **not** yet have a locked head camera, production stereo, verified native first-person equipment, game-resolved physical hits, a real training scenario, performance features or a release UX. The alpha's toe-in AER is reverted for good reason; fixed-coordinate gameplay detection (`src/xr/HeadTracking.cpp`), manual `camera_target.txt`, fixed boom offsets and `OnGameFrame`'s 200 ms copy-fence wait are prototype mechanisms, not foundations to polish. `CMakeLists.txt` currently selects C++23 for safetyhook; this plan does not attempt a C++17 downgrade.

All GoT designs and estimates below are **recommendations**. Unproven reverse-engineering routes are explicitly marked **[Inference]**; no CP engine RVA, structure layout or SDK-specific implementation is assumed transferable.

## 1. Parity map

| CP subsystem and concrete evidence | What CP actually does | GoT target module / slot | Decision |
|---|---|---|---|
| Loader/build guard — `src/Main.cpp`, `src/Core/VrCore.cpp`, `src/Core/GameBuild.cpp`, `include/Core/GameBuild.hpp` | One DLL, staged init, exact-build refusal leaves the game flat; unknown RVAs are feature-gated. | `src/loader/AsiMain.cpp`; new `src/core/Mod.*`, `GameBuild.*`, `FeatureRegistry.*` | **Adapt.** Keep ASI for development; own lifecycle and exact SHA/PE gate before any game hook. |
| OpenXR session, actions, swapchains — `src/Runtimes/OpenXRManager.cpp`, `OpenXRCalibration.cpp` | D3D12-bound session, tracking origins, recenter/calibration, action/haptic ownership. | Split `src/xr/HeadTracking.cpp` into `Session.*`, `Actions.*`, `Swapchains.*`, `Calibration.*` | **Adapt.** Strip CP globals/SDK types; preserve TS's working session and Touch mapping. |
| XR frame loop/pacing — `src/Runtimes/OpenXRFrameLoop.cpp`, `OpenXRPresent.cpp`, `include/Framegen/FramePolicy.hpp` | Display-rate `xrWaitFrame` loop, repeat last image with its old pose, bounded prediction and phase-locked pacing. | `src/xr/FrameLoop.*`, `PosePrediction.*`, `Pacing.*` | **Adapt.** Runtime-paced submission; never sample a new pose for old pixels. |
| Camera director — `src/Hooks/LocateCamera.cpp`, `PatchCamera.cpp`, `FinalCamera.cpp`, `src/Camera/CameraLink.cpp` | Separates native base discovery, pose write and rendered-pose readback; one shared sample feeds view and body. | Refactor `src/game/CameraProbe.cpp` into `Rig.*`, `CameraLock.*`, `CameraReadback.*` | **Adapt pattern, build GoT binding.** Last safe pre-render write, not manual palette pokes. |
| Engine stereo / second view — `src/Stereo/EngineStereo.cpp`, `EngineStereoSdk.cpp`, `VrcamSelection.cpp`, `NativePairedFrame.cpp`, `SinglePass.cpp` | Default: two real eyes in one engine frame. Alternative: authored RTT camera with its own graph, targets and history; menus degrade to one picture. | `src/render/StereoRenderer.*`, `NativePairPath.*`, `EyeCapture.*` | **Build-new, informed by CP.** Find GoT's multi-view/RTT seam; do not imitate Samsung SDK spoofing. |
| AER and reconstruction — `include/Render/Afw.hpp`, `src/Render/Afw.cpp`, `src/Render/Osr.cpp`, `docs/osr-20261104.md` | Alternates real eye renders, reconstructs the other from colour/depth/history; per-frame labels include drawn eye; mono fallback on missing inputs. | `src/render/AerOsrPath.*`, `Osr.*`, `StereoHealth.*` | **Adapt as fallback.** Replace toe-in with parallel eye poses; no OSR without matching depth/camera identity. |
| Image/pose identity — `include/Camera/ImagePoseLedger.hpp`, `src/Camera/ImagePoseIdentity.cpp`, `include/Camera/RenderedPoseHistory.hpp`, `PoseIdentity.hpp` | Records pose at command-list write, commits at queue submit, invalidates on reset/lifetime, rejects ambiguous labels. | `src/render/ImagePoseLedger.*`, `src/xr/PoseBus.*` | **Reuse template/adapt.** This is the cure for TS's Present-time eye guessing. |
| Projection/depth — `src/Stereo/AsymProjection.cpp`, `src/Hooks/DepthCapture.cpp`, `src/Render/DepthResolve.cpp`, `include/Runtimes/StereoDepthPolicy.hpp` | Per-eye off-axis lens windows, captured real depth, strict identity/projection checks before depth submission. | `src/render/Projection.*`, `DepthCapture.*`, `DepthResolve.*`, `DepthPolicy.*` | **Adapt.** Discover GoT depth format/state; synthetic frames get no depth unless derived and validated. |
| Temporal upscalers — `src/Stereo/UpscalerViews.cpp`, `Dlss.cpp`, `EngineStereoDlss.cpp` | Separate FSR3/FFX/XeSS contexts per eye; second context mirrors lifecycle/settings. | `src/render/UpscalerViews.*`, `TemporalHistory.*` | **Adapt.** Start with temporal effects off; add per-eye FSR/XeSS/DLSS only after identifying GoT call sites. |
| Foveation/VRS — `src/Render/FixedVrs.cpp`, `FoveatedDlss.cpp`, `HiddenArea.cpp` | Fixed peripheral shading-rate images with exact state restoration; optional split DLSS centre/periphery and timing. | `src/render/Foveation.*`, `VrsMaps.*`, `HiddenArea.*` | **Adapt.** AMD-first Tier-2 VRS; foveated DLSS is a later NVIDIA option, not the baseline. |
| Frame generation — `src/Framegen/Presenter.cpp`, `Inputs.cpp`, `NativeInputs.cpp`, `Framegen.cpp`, `Generator.cpp` | Real depth/motion inputs, identity-matched neighbours, real-endpoint cadence, display pacing, synthetic depth policy and metrics. | `src/render/framegen/*` (late, optional) | **Adapt selectively.** Only after same-frame stereo and input capture are boring and stable. |
| VRIK/body — `src/Hooks/AnimPose.cpp`, `src/Anim/CharacterRig.cpp`, `WeaponRig.cpp`, `include/Anim/CharacterRig.hpp` | Runs after original pose application, identifies player by track buffer, FK + calibrated IK, caches one solve across engine passes, suspends for scenes. | `src/body/NativePoseWriter.*`, `BodySolver.*`; existing `src/game/ProxyPose.*`, `ProxyBody.*` | **Adapt architecture.** Prefer Jin's native rig; retain proxy math/self-tests as fallback. |
| FBT/calibration — `src/Fbt/Game/Body.cpp`, `Trackers.cpp`, `Calibration.cpp`, `README.md`; `externals/wrpuppets-fbt-ik` | Role-based waist/feet trackers, three-step calibration, hips/legs/spine solve inside the same pose gate. | `src/body/Fbt.*`, `Calibration.*`, `TrackerRegistry.*` | **Reuse library/adapt integration.** Optional after head+hands body is stable. |
| Held objects — `src/Anim/WeaponRig.cpp`, `src/Natives/HeldBody.cpp`, `EntityAttach.cpp`, `src/Anim/GraspPose.cpp`, `TwoHandGrip.cpp` | Separate weapon rig identification/remap, captured grips, hand/socket ownership and two-hand constraints. | `src/game/Equipment.*`, `src/render/WeaponRenderer.*`, `src/body/GripProfiles.*` | **Adapt/build.** Find GoT prop/socket transforms; a sword cannot merely follow a debug hand point. |
| Motion combat — `mods/cet/CyberpunkVRPort_Weapon/ordinary_melee.lua`, `mods/redscript/CyberpunkVRPort_Melee/vrport_melee.reds` | Tracks deliberate swing episodes and swept blade segments, then invokes native melee collision/damage/reaction/stamina. | `src/combat/SwingTracker.*`, `ContactArbiter.*`, `NativeCombatBridge.*`; existing `MeleePhysics.*` | **Port episode logic; build native bridge.** CP scripts are references, not a runtime to import. |
| Menus/HUD/cutscenes — `src/Hooks/MenuMode.cpp`, `src/Runtimes/HudQuad.cpp`, `include/Runtimes/HudLayout.hpp`, `src/Render/HudPanel.cpp`, `src/Lobby/*` | Native menu-state transitions select panel vs world; HUD channels/layouts have independent placement and lifetime handling. | `src/game/GameState.*`, `src/render/MenuLayer.*`, `HudRenderer.*`, `src/game/CutscenePolicy.*` | **Adapt.** First ship readable quads; add extracted HUD channels only if GoT exposes stable sources. |
| Settings overlay — `src/Overlay/ImGuiOverlay.cpp`, `VrOverlay.cpp`, `OverlayPanels.cpp`, `docs/vr-overlay-20260923.md` | Separate both-eye XR panel, controller ray/drag/scroll, desktop mirror after clean capture, fenced canvases, no world-input leakage. | `src/render/SettingsOverlay.*`, `src/xr/OverlayInput.*` | **Adapt.** Do not draw settings into game colour or framegen inputs. |
| Input/haptics — `src/Hooks/XInput.cpp`, `src/Runtimes/Haptics.cpp`, `HapticRouting.cpp`, `OpenXRFrameLoop.cpp` | Context-sensitive action-to-pad routing, menu/gameplay ownership, queued haptics on XR thread, tracking-loss handling. | `src/xr/InputRouter.*`, `Haptics.*`; retain `ViGEmGamepad.*` initially | **Adapt.** Centralise routes; later replace driver dependency with in-process XInput injection if proven. |
| Logging/telemetry/crash — `src/Core/Log.cpp`, `include/Core/Telemetry.hpp`, `src/Hooks/Dred.cpp`, `AftermathDiagnostics.cpp`, `src/Render/GpuStageProfile.cpp` | Bounded hot-path logging, explicit counters, early DRED, optional Aftermath/resource traces, CPU/GPU timelines. | `src/diagnostics/Log.*`, `Metrics.*`, `Dred.*`, `CrashDump.*`, `GpuProfiler.*` | **Adapt + build minidump/checkpoint dump.** No always-on census in production. |
| Test instrumentation — `tools/xr_probe/*`, `tools/vr_bench/stereo_check.cpp`, `vr_bench.py`, `tools/world_marker_tests/*` | OpenXR ABI capture, depth-reprojection stereo oracle, scripted trajectories and lossless frame-time rings. | `tools/xr_probe/`, `tools/vr_bench/`, `tools/stereo_check/`, `tests/` | **Reuse heavily.** Adapt capture schema and scenes, not the measurement standard. |
| Config/first launch — `src/Core/LauncherConfig.cpp`, `LiveControlsPoll.cpp`, `FirstLaunch.cpp`, `Paths.cpp`, `src/Overlay/LauncherDialog.cpp` | Typed persisted controls, resolution ladder, DEBUG master switch, one-shot backed-up game preset, sane paths. | `src/core/Config.*`, `Paths.*`, `FirstRun.*`, `tools/launcher/` | **Adapt.** Replace per-feature trigger text files with one schema and debug profiles. |
| Packaging/patch day — `scripts/build_dist.ps1`, `deploy_*.ps1`, `docs/patchday-runbook.md`, `tools/patchday/*` | Manifested game-root layout, generated uninstall, exclusions, zip verification, RVA/guard remapping and live validation. | `tools/package_release.ps1`, `tools/patchday/`, `dist/` | **Adapt.** No game assets, no user settings/saves, exact hashes and rollback. |

## 2. Target architecture

Keep one ASI and make ownership explicit. New directories are incremental extraction points, not a big-bang rewrite: move one proven seam at a time and keep the mono path runnable after every slice.

| Area | Responsibilities and narrow interfaces |
|---|---|
| `src/core/` | `Mod`: lifecycle `Boot → Probe → VRReady ↔ Degraded → FlatSafe`, init/shutdown order, feature registry. `GameBuild`: full SHA-256 plus PE timestamp/size and per-site byte guards. `Config`/`Paths`: typed, validated, versioned settings and atomic persistence. |
| `src/common/` | Existing `Ini`, math, bounded utilities. No engine offsets, OpenXR calls or per-frame file polling. |
| `src/platform/` | Existing D3D12/DXGI hooks split by responsibility: `DeviceHooks`, `CommandListHooks`, `QueueHooks`, `ResourceRegistry`, `DescriptorRegistry`, `PresentHooks`. Publish recording and submission events; no camera/body policy. Pattern signatures and per-site guards live in `BuildBindings.*`. |
| `src/game/` | `GameState`, `Rig`, `CameraLock`, `CameraReadback`, `ActorRegistry`, `Equipment`, `CombatBridge`, `CutscenePolicy`. Only this layer knows GoT object layouts and RVAs. `EnemyScan` becomes an opt-in discovery tool, not the runtime actor database. |
| `src/xr/` | `Session`, `FrameLoop`, `Actions`, `InputRouter`, `Haptics`, `Calibration`, `PoseBus`. `PoseBus` seqlocks one packet containing `originSerial`, `sequence`, `displayTime`, QPC stamp, head/grip poses and velocities, tracking flags and display period. Consumers never mix packets. |
| `src/render/` | `StereoRenderer` selects a path and composition mode. `IEyeProducer` implementations: `MonoPath`, `AerOsrPath`, `NativePairPath`; `ReplayPairPath` is research-only. `ImagePoseLedger`, `EyeCapture`, `Projection`, `Depth*`, `UpscalerViews`, `Foveation`, `BodyRenderer`, `WeaponRenderer`, `MenuLayer`, `SettingsOverlay`. |
| `src/body/` | `BodySolver` consumes the same `PosePacket` and rig snapshot as the camera. `IBodyPoseWriter`: `Validate`, `PassThrough`, `Apply`, `Restore`; implementations `NativeMatrixShadowWriter`, `NativeTrsWriter` (only if required), `ProxyWriter`. `Calibration` and optional `Fbt` own persistent anatomy/tracker data. |
| `src/combat/` | `SwingTracker` emits one episode per deliberate stroke; `HitboxRegistry` supplies current actor/body/weapon capsules; `ContactArbiter` produces contact outcomes; `NativeCombatBridge` is the only writer to game combat. `BowController` similarly separates physical draw from native projectile/damage. |
| `src/diagnostics/` | `Log` with per-subsystem levels and burst coalescing; lock-free metric rings; `Dred` enabled before device creation; `CrashDump` captures exception/RIP/thread, build ID, lifecycle checkpoint, state/pose/eye ledgers and last GPU markers. Local-only telemetry; explicit user action exports a support bundle. |
| `tools/`, `tests/` | Launcher, package/patch-day scripts, `xr_probe`, `vr_bench`, `stereo_check`, capture replay and deterministic math/state tests. Development probes are separate targets and never required by release. |

### 2.1 Frame contracts

- **`GameStateSnapshot`:** monotonic `stateEpoch`, `state`, `reasonMask`, `cameraOwner`, `bodyOwner`, `inputRoute`, `layerMode`, `stereoAllowed`, `loading`, `xrFocused`. Unknown/conflicting evidence fails to `External/Mono`, never to gameplay projection.
- **`EyeFrame`:** `serial`, `gameFrameId`, `simTick`, `poseId`, `originSerial`, `eye`, `drawnEye`, `colour`, `depth`, `motion`, `camera+fov+jitter`, `resourceGeneration`, `queue`, `fence`, `captureQpc`. A frame missing identity is not “estimated”; it takes the explicit stable/mono fallback.
- **`ImagePoseLedger`:** `Record(list, resource, EyeFrame)` at recording; `Reset(list)` drops unsubmitted labels; `Submit(queue, lists)` publishes them; resource/list private data invalidates recycled addresses; `ReadLatestStable` is the only stale-image fallback.
- **`BodyFrame`:** `poseId`, `rigGeneration`, root/head/socket transforms, animation ownership and weight. One solve per `(gameFrameId, rigSource)`; every eye and shadow pass replays that solve.
- **`CombatContact`:** swing episode, swept blade, target actor/part, relative velocity, simulation tick and dedupe key. Health values are evidence, not the damage API.

### 2.2 Data flow

```text
OpenXR thread: wait/begin → locate head+grips at one displayTime → PoseBus
                                      │
Game state probe + native rig snapshot ├→ GameStateSnapshot ──────────────┐
                                      │                                  │
                                      ├→ CameraLock (last safe pre-render)│
                                      │      native base + head eye + HMD │
                                      │                                  │
                                      ├→ BodySolver once/game frame       │
                                      │      native pose/proxy fallback   │
                                      ▼                                  ▼
                         Eye producer(s) → command lists → ExecuteCommandLists
                                      │                         │
                                      └→ EyeCapture + ImagePoseLedger ────┘
                                                         │
                        latest complete/stable EyeFrame + GameStateSnapshot
                                                         │
                  Body/weapon/HUD/settings render (correct depth and ownership)
                                                         │
                    OpenXR select projection OR world-pinned quad → xrEndFrame
```

Input follows the same state snapshot: `Actions → InputRouter → {native menu pad | locomotion | combat | overlay}`; UI click release is consumed before gameplay resumes. No subsystem independently polls FOV or a trigger file to choose its own mode.

### 2.3 State policy (authoritative, not heuristic)

| State | Camera | Body | Stereo / layer | Input |
|---|---|---|---|---|
| Boot/loading/main menu | Native; no VR writes | Off | Mono world-pinned quad | Native menu pad |
| Gameplay | Head-bone eye centre + one HMD packet | VR solve, native lower-body animation | Real projection when healthy; otherwise explicit mono | VR locomotion/combat |
| Pause/map/inventory | Frozen native; no head translation | Suspended/hidden per validated transition | Quad; no eye alternation | Raw menu pad, UI overlay optional |
| Cutscene/finisher/authored death | Authored camera restored | Authored animation, VR weight 0 | Mono theatre quad; stable anchor | Skip/menu only |
| Photo/external camera/horse/swim/climb | Explicit per-mode policy; default external | Native until a dedicated solver is proven | Mono until that mode passes stereo validation | Mode-specific route |
| XR unfocused/tracking lost | Stop writes; hold safe state | Fade, never T-pose | Last stable quad/dim; no fresh-eye claim | Release all held actions |
| Unknown or conflicting evidence | Restore native | Off | Mono quad | Native pad |

FOV+letterbox remains supporting evidence only. The fixed-world-position test in `FirstPersonMode()` is removed. Native menu/pause/cutscene flags and lifecycle callbacks are the primary sources; each transition logs `old → new`, evidence and epoch so false transitions are testable.

## 3. Milestones

Estimates are senior-engineer weeks, including evidence, not calendar promises. Research tracks have kill criteria so they cannot silently consume the project.

### M0 — Alpha hardening and measurement baseline (1–2 weeks; dependencies: current alpha)
- **Goal:** a quiet, deterministic mono baseline with build safety and repeatable evidence.
- **Deliverables:** build guard; typed config; debug profiles; always-on CBV/descriptor/rig scans default off; nonblocking capture fences; lossless Present/XR/GPU rings; baseline capture and `proxy_pose_selftest` automation.
- **Acceptance:** clean boot installs no probe dumps/scans, unknown-hash rehearsal leaves flat game working, no 200 ms Present wait, 10-minute menu/gameplay/cutscene capture has no mod-caused hitch; mono fallback works with every later feature disabled.
- **Evidence:** before/after CPU traces, hook manifest, config load log, baseline video + JSON.

### M1 — Camera lock, authoritative state and image-pose ledger (3–5 weeks; depends M0)
- **Goal:** real first-person 6DoF from Jin's head, with no rig feedback and exact image identity.
- **Deliverables:** `Rig`, `CameraLock`, `GameState`, `PoseBus`, `ImagePoseLedger`, rendered-pose readback, calibrated eye offset/recenter, native restoration on scene transitions.
- **Acceptance:** head-to-eye 6–14 cm neutral and <20 cm at validated extremes; 10 cm physical move gives 10 cm camera motion within 5 mm exactly once; 60 s yaw/pitch/translation soak has no drift; weight-0/no-write is byte-identical; >99.9% of 10,000 gameplay images have exact pose receipts and every miss falls back safely; 200 menu/pause/cutscene cycles select the table above.
- **Evidence:** replayed head/body/camera transforms, ledger miss/age counters, transition corpus, before/after captures.

### M2 — True stereo, depth and temporal correctness (6–10 weeks; depends M1)
- **Goal:** parallel, IPD-correct, off-axis stereo—never toe-in or duplicated mono—with depth and a production fallback.
- **Deliverables:** `StereoRenderer`, AER+OSR fallback, actual scene depth/motion capture, per-eye projection and FOV contract, stereo oracle, and a timeboxed **NativePair** investigation (GoT RTT/photo/secondary-view or view-dispatch seam).
- **Acceptance:** runtime IPD within 1 mm of request; both eyes share head epoch/projection semantics and body pose; no duplicate Present labels; depth-reprojection geometric agreement ≥95% on overlapping static geometry apart from documented view-dependent effects; 200 transitions never flash stereo in menus; per-eye temporal histories are independent or upscalers off; 30-minute AER capture has no systemic left-eye starvation/body doubling.
- **NativePair gate [Inference]:** within six weeks produce a same-`gameFrameId` second engine view with independent targets/history and stable capture. If no real second view exists, do **not** pretend D3D12 command replay is equivalent: ship AER+OSR only if the quality gates pass, retain mono fallback, and park native pair behind a written RE result.
- **Evidence:** `stereo_check` heat maps/metrics, eye age/fence/epoch logs, native-view GPU capture or signed RE kill memo.

### M3 — Native body and equipment (5–8 weeks; depends M2)
- **Goal:** look down and see Jin's actual animated body, armour and equipped weapons under the HMD.
- **Deliverables:** validated `BoneMap`; no-op native matrix-shadow writer; both arms/neck/spine from XR; game lower-body animation; depth-enabled renderer; head handling; native prop/socket equipment path; calibration; optional FBT thereafter.
- **Acceptance:** pass-through is byte-identical; 10 cm hand movement is 1:1 within 1 cm; bone-length drift <0.1%, no NaN/T-pose; torso/legs/armor visible without world-depth violation; katana/bow draw and sheath from tracked hand zones and stay attached in both eyes/shadows; cutscene/menu/finisher restores authored pose with weight-0 no-write; 30-minute locomotion soak has flat memory and <0.3 ms body CPU.
- **Proxy fallback:** permitted only after native writer failure is documented. It must consume the game pose read-only for lower body/equipment and gain depth; extracted assets remain user-generated and are never packaged.

### M4 — Combat hitboxes, native damage and physical bow (5–8 weeks; depends M3)
- **Goal:** replace the debug target and button-only approximation with real contacts and game-resolved outcomes.
- **Deliverables:** persistent handle-based `ActorRegistry`; bone-derived body/head/weapon capsules; swept melee episodes and dedupe; native damage/block/parry bridge; player damage path; physical bow visuals, nock/draw/release and native projectile/damage; combat haptics.
- **Acceptance:** a tracked cut drops enemy health exactly once per swing at the contacted part; no hit through a wall or behind the blade; whiff causes none; block/parry prevents the appropriate player damage and produces native reaction; arrow flight/drop, ammo consumption and game damage agree; 20-enemy encounter adds no unbounded heap scan and p95 combat CPU stays within budget.
- **Constraint:** prefer `CDamageArbiter`/native attack/projectile entry points found in RE notes. `SetCurrentHealth` is not a shipping damage mechanism; read-only health is verification only.

### M5 — Repeatable training scenario (2–4 weeks; depends M4)
- **Goal:** one save-independent dojo that proves every VR mechanic before performance tuning hides defects.
- **Deliverables:** reachable test scene/save or mod-owned arena, calibration station, sword dummy, moving sparring enemy, bow targets, reset/retry, guided prompts and machine-readable checklist.
- **Acceptance:** new user completes calibrate → draw/sheath → hit/block/parry → bow kill → menu/cutscene round-trip without desktop input; reset does not alter story progress; every check emits structured pass/fail evidence; the same scenario is the benchmark for all later milestones.

### M6 — Performance, foveation and optional frame generation (4–7 weeks; depends M5)
- **Goal:** stable 72 Hz on the RX 9070 XT reference route, then scalable quality elsewhere.
- **Deliverables:** hot-path allocation/scan removal, CPU/GPU stage profile, dynamic/render-scale presets, per-eye upscaler contexts, Tier-2 fixed VRS/hidden area, 64 fps cap diagnosis, and only then optional framegen.
- **Acceptance:** training + 10-minute mixed route p95 ≤13.8 ms and p99 within the agreed missed-frame budget at 72 Hz, 1% lows reported, 60-minute soak has flat resources; VRS shows a measured GPU win with no correctness/state restoration regression; every setting can return to the M2 baseline.
- **Framegen gate:** only NativePair with consecutive, matching per-eye colour/depth/motion/pose receipts. No framegen with AER/OSR. Generated midpoint is always followed by its real endpoint; generated frames omit depth unless a validated depth policy exists; visible ghosting/latency fails the feature, not the fallback.

### M7 — Menus, HUD, comfort and complete in-headset UX (3–5 weeks; depends M6)
- **Goal:** play the supported campaign loop without mouse/keyboard.
- **Deliverables:** readable map/inventory/quests/weapon wheel/stance/quick items, settings/calibration overlay, HUD channel policy, subtitles/theatre mode, comfort presets, controller/headset recovery and desktop mirror.
- **Acceptance:** every required action is controller-reachable and readable at the chosen panel distance; overlay input never reaches combat or framegen inputs; 200 pause/map/cutscene/death/reload transitions leave no stale layer or held button; fresh save, old save, tracking loss, sleep/wake, alt-tab and resolution changes recover.

### M8 — Same-caliber release candidate and packaging (3–5 weeks; depends M7)
- **Goal:** reproducible, supportable release rather than a developer ASI folder.
- **Deliverables:** launcher, safe install/uninstall, release zip + manifest + hashes + licences/notices, symbols archive, crash/support bundle, patch-day validator, documented compatibility matrix and known limits.
- **Acceptance:** clean-machine install and removal preserve saves/settings and contain no extracted game assets; unknown game build starts flat with an explanation; reproducible build/hash check passes; two OpenXR runtimes pass the full training route; 60-minute mixed soak and crash/device-removed drills produce actionable diagnostics; changelog/release evidence is complete.

## 4. Technical decisions

### 4.1 Stereo: engine views first, AER+OSR as honest fallback, not blind replay

CP's production hierarchy is clear in code: real same-frame engine stereo (`EngineStereo*`) or a real VRCAM second view; AFW/OSR is an explicit cheaper alternative with mono fallback. Its OSR needs colour, depth, source/destination cameras and history (`include/Render/Osr.hpp`), and its image label records which eye was actually drawn (`include/Render/Afw.hpp`). TS must copy those invariants, not CP's engine-specific implementation.

| Route | Verdict for GoT | Reason / early gate |
|---|---|---|
| **NativePair: engine RTT/secondary view or same-frame view dispatch** | **Preferred quality target [Inference: existence unproven].** Timebox six weeks inside M2. | Real culling, screen-space effects, motion vectors and temporal history per eye. Prove second distinct rendered image, target identity and same simulation tick before optimisation. |
| **AER + OSR** | **First supported stereo fallback.** | The current TS AER prototype already alternates rendered frames, but toe-in/translation does not produce reliable effective IPD. Use runtime parallel eye poses, real depth and previous-eye history; measure disocclusion, moving-body rejection and eye age. It is true stereo over time, not simultaneous stereo. |
| **D3D12 command-list double render/replay** | **Research only; not the default plan.** | Root state, barriers, transient resource aliasing, culling, async compute, upscaler contexts and simulation side effects all make “execute twice with another CBV” unsafe. CP's large native graph work is evidence of the cost, not a shortcut. |
| **Mono colour reprojection for both eyes** | **Menus/safety only, never parity.** | Cannot recover the other eye's hidden surfaces; acceptable as a quad, unacceptable as claimed stereo. |

No toe-in. Both eyes use parallel orientation, runtime eye translations and their own asymmetric frusta; the submitted frustum is the one actually rendered. Screen-space effects get a defect ledger and are corrected per eye or disabled, starting with motion blur/depth-of-field and any effect that assumes a monitor centre.

### 4.2 Camera injection: native base + head-bone anchor + readback

Follow CP's separation of concerns (`LocateCamera` for native base, `PatchCamera` for write, `FinalCamera` for rendered readback) and its one-sample rule, not its RVAs. TS's existing hooks at `+0x8072C0`, `+0xAB412E`, `+0xB2E7F9`, builder `+0xEF1D90`/return `+0xB2E6AC` are useful measurement seams, but the current fixed forward/lateral/up boom and manual target selection are not a lock.

1. Read Jin's world head/neck/root transforms from the validated 656-record palette and compute an eye socket from the head plus a persistent anatomical eye offset. This replaces the fixed boom; IK never re-applies that offset.
2. Preserve the untouched game base for heading and scene ownership. Compose `worldEye = nativeHeadEye + worldFromStage(HMD offset)` with the same `PosePacket` used by body and hands; do not derive next frame's base from a matrix already containing VR rotation.
3. Write at the last proven point after camera/animation evaluation and before the renderer consumes the transform. Keep the row-vector pose matrix and column-vector palette matrix as different types with unit-tested conversion.
4. Read the committed render camera back and match position/orientation/eye to the write ledger. If it is ambiguous or missing, revoke the stereo claim and use the stable/mono route; never label from the latest HMD cache at Present.
5. Menus/cutscenes/finishers return full ownership to the game. Any restore failure disables further writes for the session rather than integrating VR into the rig.

### 4.3 Body: native Jin pose first, proxy as a bounded fallback

CP modifies the game's pose buffer after original animation and replays one solve across multiple engine passes (`src/Hooks/AnimPose.cpp`, `src/Anim/CharacterRig.cpp`). That preserves clothes, lower-body animation, shadows and native attachments. TS should implement **Writer A (shadow world-matrix batch)** first: validate the 656 matrices and bone roles, redirect only the builder's source for controlled bones, leave gameplay animation untouched and make weight zero a no-op. Use local TRS writes only if gameplay genuinely must see VR bones; avoid in-place write/restore except as a debugger experiment.

The existing `ProxyPose`/`ProxyBody` math, JINPROXY loader and self-tests are valuable and should not be discarded. The proxy remains a validation mirror and contingency because `PROXY-BODY-PLAN.md` documents no animation clips, a headless neck issue and currently disabled depth. A production proxy needs a read-only native pose feed for lower body/equipment, correct depth and no T-pose. It is not a reason to skip the native writer.

Weapons are separate rigs/props. Prove the socket chain (candidates 645–647/652–654 or a separate prop transform), then give one owner per state: sheath → native body socket; draw transition → calibrated blend; held → hand grip; authored finisher → native animation. `src/Anim/WeaponRig.cpp` is the CP reference for identifying/remapping weapon bones and proving writes, not a drop-in GoT implementation.

### 4.4 Latency, pacing and depth

- One QPC-based telemetry clock and one display-time target per application frame. Raw head tracking is the default; adaptive head smoothing is not on the view path.
- XR submits every display cycle. If the game is slower, repeat the latest complete image **with its original pose**, letting the runtime reproject; do not withhold `xrWaitFrame` until a new game image arrives (CP `OpenXRFrameLoop.cpp` explains this failure).
- Capture colour/depth/motion on the queue that owns them with fences, not a private queue followed by a 200 ms CPU wait. Keep at least three leased frames so CPU render-ahead does not overwrite an unsubmitted eye.
- Find scene depth through DSV creation + `OMSetRenderTargets` + barrier/state tracking, as in CP `src/Hooks/DepthCapture.cpp`. Resolve R32G8X24-class packed depth by shader when needed (`src/Render/DepthResolve.cpp`); validate reversed-Z, near/far, jitter and game-cm-to-XR-metre conversion.
- Submit `XR_KHR_composition_layer_depth` only when colour, depth, camera, pose and queue identity match (`include/Runtimes/StereoDepthPolicy.hpp`). Menus and synthetic frames take the explicit no-depth policy.
- Frame pacing is measured, not a universal sleep: phase-lock only after the runtime clock is steady; record holds, real/generated/repeat submissions and p50/p95/p99. Reflex may be queried on NVIDIA, but never used to hide a wrong pose timeline.

### 4.5 Foveation and framegen feasibility

AMD-first order: remove hot probes and blocking copies → establish GPU/CPU timelines → render-scale/dynamic scale → per-eye upscaler history → Tier-2 fixed VRS → hidden-area masks where runtime-supported. `src/Render/FixedVrs.cpp` is the model for eligible-pipeline checks, shading-rate maps, resource retention and exact restoration. CP's foveated DLSS is a separate NGX option; do not make it an AMD dependency or split FSR blindly without an equivalent correctness/performance proof.

Frame generation is feasible only after NativePair supplies consecutive real pairs with independent depth/motion/history. Reuse CP's `CanInterpolate` identity checks, endpoint cadence and pacing concepts (`include/Framegen/FramePolicy.hpp`, `src/Framegen/Presenter.cpp`), not its engine resource offsets. It is optional polish, off by default until A/B latency and visual tests pass, and never stacked on AER/OSR or used to conceal an unstable base rate.

### 4.6 Combat and actor discovery

The runtime actor registry must be rooted in native creation/destruction, combat-manager or scene-enumeration seams, not repeated 1.5 GB heap scans. Known health (`+0x1970/+0x1974`), block (`+0x1980`), palette (`+0x278`, stride `0x40`) and pawn types 14–17 are validated starting evidence, not proof of hitboxes. Build capsules from named bones and validate them in a debug draw against the actual enemy silhouette and weapon.

Port CP's deliberate-stroke ideas from `ordinary_melee.lua`: history-limited physical speed, rearm hysteresis, episode dedupe, teleport/pause suppression and swept previous/current blade segments. Then bridge the actual contact to GoT's damage/block/reaction path, as CP's redscript invokes native melee rather than manufacturing a parallel health model. Bow uses the native projectile/damage route where possible; a custom ballistic visual may not silently deal separate damage.

### 4.7 Security, saves and distribution

Strictly offline single-player campaign. Do not load or arm in Legends or any online mode, do not bypass anti-cheat/platform checks and do not add networking; if an online-mode signal cannot be identified reliably, the safe policy is to disable game-memory writes outside a validated campaign state. All writes are scoped to camera/rig/equipment/combat and guarded per build/site. Keep flat↔VR save round-trip tests, never modify save files, and make every experimental memory writer opt-in.

Release no game meshes, textures, archives or extracted proxy assets. Users generate proxy assets locally from a legally owned install; native-body support avoids that requirement where possible. Third-party injection/render mods (GoTFix, ReShade, RealVR, other ASI/D3D12 proxies and Streamline replacements) are declared conflicts or tested explicitly—one camera owner and one loader proxy slot.

## 5. Risk register

| Risk | Early-warning test / signal | Mitigation / kill criterion |
|---|---|---|
| Camera rig integrates VR and drifts | 60 s static HMD/base comparison; residual after disabling writes | Preserve untouched base; last-seam write/readback; immediate fail-safe if residual grows or restore misses. |
| Wrong pose labels cause judder/motion sickness | Exact-receipt rate, pose-age histogram, live-vs-rendered angular error | Ledger and lifetime invalidation mandatory; >0.1% unexplained gameplay misses blocks stereo; stable/mono fallback. |
| AER eye starvation or temporal doubling | Per-eye age/freshness, alternating head sweep and moving-hand capture | Repair capture/eye identity first; NativePair preferred; if OSR cannot pass moving-body and 30-minute tests, mono rather than uncomfortable stereo. |
| Naive replay removes device | DRED breadcrumbs/page fault, debug layer, resource state mismatch | No production replay without complete pass census/private states and restore proof; stop on first unexplained removal. |
| Shared temporal history ghosts by IPD | Near-object alternating-eye comparison | Independent contexts or disable temporal upscaler/TAA; never ship known-shared history. |
| Wrong bone map/layout/double buffer corrupts Jin | No-op hash, rest lengths, head/ear/socket tests, alternating buffer audit | No writes until proof; native Writer A before TRS; proxy fallback; per-rig-generation revalidation. |
| No true enemy hitbox/damage seam | Debug capsules diverge; health does not change exactly once; phantom contacts | Handle registry + bone-part validation; native arbiter research; do not call direct health writes “combat complete”; keep button-assist labelled fallback. |
| State heuristic flashes wrong layer/input | Recorded 200-transition corpus, unknown evidence counter | Native flags primary, FOV/letterbox supporting only; unknown → mono/native input; no coordinate heuristic. |
| CPU cap/always-on probes defeats 72 Hz | Thread timeline, Present vs XR rates, hook costs, DirectStorage hitches | Debug off by default, O(1) hooks, no per-frame file I/O/scans, fix CPU/IO before adding GPU features. |
| Framegen adds latency/artefacts | A/B motion-to-photon and endpoint cadence, ghosting at blades/foliage | Late opt-in only; consecutive identity required; disable on misses, recenter, menus or AER; mono/native remains default. |
| Game patch invalidates offsets | Hash/signature/site guard rehearsal | Feature refuses independently; unknown build stays flat; patch-day remap + live validation before release. |
| Online-mode/platform exposure | Launch/state audit cannot prove campaign | No Legends/online support; disable writes when state is uncertain; no anti-cheat bypass or network functionality. |
| Assets/licences invalidate release | Package manifest and clean-machine audit | No extracted assets; generated-local proxy only; full MIT/notices; clean uninstall preserves user files. |
| Runtime-specific swapchain/depth failures | VDXR/SteamVR/Link matrix, format/timeout tests | Capability negotiation, safe colour formats, acquired-image retention, mono quad fallback and runtime-specific knobs. |

## 6. Reuse checklist and attribution

### 6.1 High-value code/patterns to port

- [ ] **Pose/resource identity:** `include/Camera/ImagePoseLedger.hpp`, `src/Camera/ImagePoseIdentity.cpp`, `include/Camera/RenderedPoseHistory.hpp`, `PoseIdentity.hpp`. Replace CP pose/fixed-point types with TS's `EyeFrame`; retain reset→record→submit→lifetime semantics.
- [ ] **Pacing primitives:** `include/Framegen/FramePolicy.hpp` (`PresentationPeriod`, `CadenceLock`, `PhaseLockedPacing`, `CycleClock`, `CanInterpolate`) and the runtime-paced repeat logic in `src/Runtimes/OpenXRFrameLoop.cpp`. Keep pure C++ pieces where possible.
- [ ] **Depth:** `src/Hooks/DepthCapture.cpp` discovery pattern, `src/Render/DepthResolve.cpp`, `include/Runtimes/StereoDepthPolicy.hpp`. Validate GoT's actual formats rather than assuming CP's.
- [ ] **OSR:** `src/Render/Osr.cpp` and `include/Render/Osr.hpp` are CP's MIT implementation written without OFXR GPL code. Retain that provenance; use OFXR material only as the same technique reference CP used, never as copied GPL source.
- [ ] **Foveation/resources:** `src/Render/FixedVrs.cpp`, `include/Render/FixedVrs.hpp`, `src/Render/CommandResources.cpp` and lifetime/lease patterns. `src/Render/FoveatedDlss.cpp` only for later NVIDIA work.
- [ ] **Upscalers:** `src/Stereo/UpscalerViews.cpp` per-eye create/configure/dispatch/destroy pattern; re-derive GoT SDK versions and ABI guards.
- [ ] **Body/IK:** `src/Hooks/AnimPose.cpp` post-animation ordering and per-frame solve replay, `src/Anim/CharacterRig.cpp` coherent camera/hand packets, `src/Fbt/Game/*` calibration/tracker integration. Reuse `wrpuppets-fbt-ik` under its own MIT notice; TS's existing `ProxyPose` stays the base two-bone solver.
- [ ] **Weapon proof/remap:** `src/Anim/WeaponRig.cpp` for separate rig identification, LOD remap and bounded proof writes; `src/Anim/GraspPose.cpp`, `TwoHandGrip.cpp` for grip state patterns.
- [ ] **Melee state machine:** `mods/cet/CyberpunkVRPort_Weapon/ordinary_melee.lua` and `mods/redscript/CyberpunkVRPort_Melee/vrport_melee.reds`. Port algorithms to C++; do not import CET/redscript or their game APIs.
- [ ] **HUD/overlay lifetime:** `src/Runtimes/HudQuad.cpp`, `include/Runtimes/HudLayout.hpp`, `src/Overlay/ImGuiOverlay.cpp`, `VrOverlay.cpp`; separate canvas, ray input, fenced lease and restore patterns.
- [ ] **Diagnostics:** `src/Core/Log.cpp` burst coalescing, `src/Hooks/Dred.cpp` early enable/dump, `AftermathDiagnostics.cpp` opt-in model, `include/Core/Telemetry.hpp` explicit shared counters, Release `/Zi` + `/DEBUG` with private PDB approach in `CMakeLists.txt`.
- [ ] **Tests/tools:** `tools/xr_probe/*` OpenXR API layer, `tools/vr_bench/stereo_check.cpp` depth-reprojection oracle, `vr_bench.py` scripted measurement structure, and small deterministic tool targets instead of shipping probes.
- [ ] **Packaging/config:** `scripts/build_dist.ps1` manifest/uninstall/zip checks, `docs/patchday-runbook.md` + `tools/patchday/*` guard/remap workflow, `src/Core/LauncherConfig.cpp` and `FirstLaunch.cpp` one-shot backup/preserve pattern.

### 6.2 Do not port

- CP RVAs, REDengine structures, RED4ext/CET/redscript hosts, Odyssey SDK spoof, VRCAM asset names, shader DXIL, game archives or any CP game content. They have no GoT meaning and some carry separate asset/licensing constraints.
- CP's global-variable/monolithic arrangement wholesale. Port the contracts and tested primitives; keep TS modules small and independently testable.
- GPL/reference-only code (OFXR-Bridge, 3Dmigoto, VRto3D where incompatible) or closed AFW binaries as a required dependency. Preserve TS's permissive-license boundary.

### 6.3 Licence obligations

CP is MIT, **Copyright (c) 2026 dariulone** (`LICENSE`). For every copied or substantially adapted file: retain the copyright and full MIT permission notice, add a short provenance header naming the source file and upstream commit `1337b43d466d10b1a9c83f241e08474f5edc5bd9`, and record the adaptation in `THIRD_PARTY_NOTICES.md`. Ship CP's MIT text with source and binary distributions, keep third-party notices for OpenXR/safetyhook/Zydis/ViGEm/wrpuppets-fbt-ik and recheck each vendored dependency's own licence rather than inheriting CP's top-level label blindly. Attribution is required; prominent advertising is not. Mark new GoT algorithms as new work while preserving upstream notices on the adapted portions.

## 7. First 10 concrete work items

1. **Add `src/core/GameBuild.{h,cpp}` and gate `src/loader/AsiMain.cpp` + `src/platform/Probe.cpp`.** Encode `ED0931B6F6D3CA3874BAF39EBC16D95FF0E93296891182F96C3A790DA7109F63` plus PE identity; check before every game-hook group. Add a pretend-unknown-build test. **Verify:** supported build loads normally; simulated unknown build installs no game hooks and reaches flat menu with one explanatory log.
2. **Add `src/core/Config.{h,cpp}` and revise `res/tsushimavr.ini` + `Probe::LoadConfig`.** Typed sections/defaults, `Debug.Master=0`, all CBV/descriptor/rig/enemy scans opt-in, atomic config writer. **Verify:** default startup emits no CBV/descriptor/rig/enemy scan work or trigger polling; enabling each probe is independently logged.
3. **Add `src/game/GameState.{h,cpp}` and remove `FirstPersonMode()`'s coordinate heuristic from `src/xr/HeadTracking.cpp`.** Implement the state table, transition epochs and reason mask; add `tests/game_state_tests.cpp`. **Verify:** recorded boot/menu/gameplay/pause/cutscene/loading/unfocused cases produce the expected camera/body/layer/input policy, including conflicting FOV evidence.
4. **Add `src/xr/PoseBus.{h,cpp}` and split pose publication out of `HeadTracking.cpp`.** One seqlocked head+grips packet per display time with QPC/origin/velocity and recenter invalidation. **Verify:** unit tests cannot observe head and hands from different epochs; a recenter invalidates old camera/body/image packets.
5. **Add read-only `src/game/Rig.{h,cpp}` extracted from `CameraProbe.cpp`.** Discover/validate hero palette, root/head/arms/socket roles, matrix convention and generation; dump one bounded proof snapshot. **Verify:** 656 records, measured arm lengths/head relations and left/right ear test pass on two alternating buffers; zero game writes in this item.
6. **Add `src/game/CameraLock.{h,cpp}` using the Rig head anchor and PoseBus; retire `camera_target.txt` and fixed boom as production inputs.** Preserve native base, convert both matrix conventions, restore authored states and add rendered readback. **Verify:** neutral/extreme eye distances pass M1, 60 s no drift, 10 cm translation is 1:1 once, cutscene restoration is byte-identical.
7. **Add `src/render/ImagePoseLedger.{h,cpp}`; instrument command-list reset/record and queue submit in `src/platform/Probe.cpp`; remove the 200 ms copy wait in `OnGameFrame`.** Track list/resource lifetimes and fenced leased captures. **Verify:** reset/reused-address tests pass, no capture blocks >2 ms in the normal route, 10,000-frame live run has ≥99.9% exact receipts and safe miss behaviour.
8. **Add `src/render/Projection.{h,cpp}` and `DepthCapture/DepthResolve.*`.** Drive off-axis frusta from `xrLocateViews`, discover actual scene DSV/state/format and implement only the required resolve. **Verify:** CPU unproject/reproject round-trip within tolerance; submitted FOV equals rendered FOV; depth is either valid per eye or explicitly disabled—never mismatched.
9. **Add `src/render/StereoRenderer.*` and the first `AerOsrPath` skeleton; remove toe-in from `CameraProbe`/`HeadTracking`.** Use runtime parallel eye poses/IPD, explicit eye receipts, stable mono fallback and capture schema compatible with `tools/vr_bench/stereo_check.cpp`. **Verify:** no duplicate Present advances, requested IPD is measured in the rendered pair, static-scene geometric agreement ≥95%, missing depth/pose produces mono rather than fake stereo.
10. **Add `tools/vr_bench/` replay/capture plumbing and `tests/camera_replay_tests.cpp`; record the M0/M1 golden route.** Scripted head trajectories and state transitions, lossless timing rings, pose/stereo metrics and heat maps. **Verify:** one command produces a repeatable pass/fail report for menu, gameplay, pause and cutscene; subsequent M2+ changes fail CI/regression review on metric or image divergence, not just build failure.

These ten items deliberately stop before body/combat expansion: they create the trustworthy camera/state/pose/stereo foundation on which every later feature depends.
