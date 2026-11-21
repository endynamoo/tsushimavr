# Research notes

What is known, what we borrow, what we must not copy.

## 1. Ghost of Tsushima (PC) — technical facts

| Fact | Value / source |
|---|---|
| Port | Nixxes Software port of Sucker Punch's engine, released May 2024 |
| API | D3D12 |
| Upscalers | DLSS, FSR 3, frame generation |
| Anti-cheat | None (single player) |
| Modding surface | No SDK, no script extender; ASI/injector mods only |
| Existing mods | GoTFix (MIT), save converters, PSARC/asset tools, ReShade |
| VR | Only Luke Ross R.E.A.L. VR (closed source; free public build since March 2026) |
| Photo mode | Free camera — evidence the engine can render from an arbitrary camera |
| Cutscenes | Letterboxed cinemascope; GoTFix patches the letterbox flags |
| Input | Gamepad + keyboard/mouse; XInput path present |

### GoTFix findings (MIT, commit 55ebc6a)

GoTFix is an ASI plugin (Ultimate ASI Loader, usually renamed `d3d12.dll`) using
safetyhook mid hooks and pattern scans on the main module:

| Feature | Pattern | Notes |
|---|---|---|
| Current resolution | `89 ?? ?? ?? ?? ?? C1 ?? 03 89 ?? ?? ?? ?? ?? 41 ?? ?? C1 ?? 03` | `iResX = rdi`, `iResY = r9` |
| Letterbox flags | `83 ?? ?? ?? ?? ?? 00 7C ?? 48 ?? ?? 48 ?? ?? FF 90 ?? ?? ?? ?? 84 ??` +0x9 | `rdi+0x75A` controller, `+0x75B` keyboard |
| Cutscene FOV | `0F 28 ?? E8 ?? ?? ?? ?? F6 ?? ?? ?? ?? ?? 01` | FOV in `xmm6`, radians; aspect compensation |
| Aspect limit | `89 ?? ?? 84 ?? 74 ?? 84 ?? 74 ?? 48 ?? ?? ?? 48 ?? ?? ?? E8 ?? ?? ?? ??` | `rax = FLT_MAX` |
| FOV slider limit | `74 ?? F3 0F ?? ?? ?? ?? ?? ?? 0F ?? ?? ?? 88 ?? ?? ?? ?? ?? 0F ?? ?? ??` +0x2 | `xmm0` holds the slider factor |
| Movie name | `F7 ?? ?? ?? ?? ?? 48 ?? ?? ?? 48 ?? ?? ?? 01 00 00 00` | `rsi+0x48` → char* +0x4 |
| Movie player | `0F ?? ?? 0F ?? ?? ?? 0F ?? ?? 73 ?? 0F ?? ?? 89 ?? ?? F3 0F ?? ?? F3 0F ?? ??` | Crop/zoom per cutscene |

These are **starting points** for the camera hunt, not our final signatures: game
patches move them, and we need the view/projection matrices, not just FOV.

### What this implies for VR

- The engine has a free camera (photo mode) and a cutscene camera: a second view is
  plausible, which would be the highest-quality stereo path.
- The renderer is D3D12 with temporal upscalers: per-eye TAA/DLSS history is mandatory
  if we keep them; frame generation must be off in VR.
- GoTFix occupies `d3d12.dll`; our loader must either absorb it or coexist via ASI.
  See ADR-0001.

## 2. Reference projects

### 2.1 Cyberpunk VR Port — MIT, primary code donor

`github.com/dariulone/cyberpunk-vr-port` (pinned: `1337b43`, 2026-11-21). 353 MB of
source and engineering notes; the single most valuable reference for this project.

What it solved, and what we can reuse:

| Problem | Their solution | Reuse |
|---|---|---|
| OpenXR bring-up | `Runtimes/OpenXRManager.cpp`, `OpenXRFrameLoop.cpp` | Adapt (strip RED4ext) |
| Engine second view | render-to-texture camera component + VRCAM assets | Concept only (engine-specific) |
| Missing-eye reconstruction | `Render/Osr.cpp` — depth splat + resolve + fill, 0.44–0.61 ms | **Port directly** (MIT, written from OFXR docs) |
| Alternate frame warping | `Render/Afw.cpp` + PureDark plugin ABI | Optional |
| VRIK | `Anim/CharacterRig.cpp` + `wrpuppets-fbt-ik` | Adapt solver, new skeleton binding |
| Physical melee | `mods/redscript/..._Melee` + `Hooks/WeaponAim.cpp` | Design patterns |
| Haptics | `Runtimes/Haptics.cpp` (envelopes, priorities) | Port |
| HUD in VR | `Runtimes/HudQuad.cpp` | Port |
| In-headset overlay | `Overlay/*` (ImGui + D3D12) | Port |
| Virtual gamepad | `Hooks/XInput.cpp` | Port patterns |
| D3D12 introspection | `Stereo/DeviceHooks.cpp`, `CommandListCensus.cpp`, `Render/NativeConstantCapture.cpp` | Adapt |

Their hard-won negative results (read before repeating them):

- **Deferred-renderer wall**: shader/geometry stereo injection works for G-buffer but
  breaks every mono screen-space pass (lighting, SSAO, SSR, volumetrics, TAA, DLSS).
  For a deferred game, stereo must be per-eye for every screen-space pass or done at
  the engine's second-view level. (`docs/cp2077-deferred-stereo-wall.md`)
- **D3D12 replay census** (CP2077, RT off): 72–80 view-dependent passes, 35–40 distinct
  render targets, ~133k `ExecuteCommandLists` per snapshot across 4 queues. Naive
  full-rate replay = clone/rebind 35–40 RTs; tractable variant = sequential replay
  (let eye 1 finish, then re-execute with swapped camera and redirect final color).
  (`docs/cp2077-d3d12-replay-feasibility.md`)
- **AFW vs OSR** measured on a 5070 Ti: engine stereo 14.8 ms/frame, mono 7.3 ms,
  AFW 8.7 ms, OSR 0.44–0.61 ms for the made eye. (`docs/afw-20261103.md`,
  `docs/osr-20261104.md`)
- **Haptics** sound more important than they look: distinct envelopes for block
  (0.9/40 + 0.4/50) vs parry (1.0/20, gap 35, 0.75/25) make the difference legible.
  (`docs/haptics-20261017.md`)

**Lesson for us:** do not assume GoT is forward-rendered. Phase 0's pass census decides
whether simultaneous replay is a 20-pass job or an 80-pass job; AER+OSR is the safe
baseline either way.

### 2.2 Titanfall 2 VR (CircuitLord) — closed source, design reference only

The mod itself is closed/all rights reserved; only its installer is MIT. Publicly
documented features: stereo rendering, full-body IK, hand-tracked weapons, manual
reloads, gesture-activated Titan abilities, comfort options. Useful as a **UX
benchmark**: what players praise (embodiment, manual interactions) and what they
criticise (weapon swapping, ADS, motion sickness from wall-running). No code reuse.

### 2.3 UEVR / REFramework — engine-specific, concepts only

- UEVR: universal Unreal Engine VR injector; its camera discovery is UE-reflection
  based and does not transfer, but its stereo modes (native stereo, AFR, AFW) and its
  per-eye handling of TAA/SSR are instructive. License: source-available, not a clean
  permissive grant — **no code copied**.
- REFramework: MIT; RE Engine VR support. Its camera/VR patterns are engine-specific;
  reference only.

### 2.4 Stereo injection prior art

- **3Dmigoto** (DX11): command-stream capture, shader hunting, stereo shader patches.
  License unclear/no assertion — **reference only**.
- **geo-11 / 3D Vision**: driver-level per-eye duplication of every draw; the canonical
  clip-space stereo math (`x += separation * (w - convergence)`). Technique only.
- **VRto3D** (LGPL-3.0): OpenVR driver for SBS/TAB displays; reference only.
- **OFXR-Bridge** (GPL-3.0): OSR/AFW for VR; its docs describe the reconstruction
  approach the Cyberpunk port reimplemented cleanly. Do not copy code.

### 2.5 IK and embodiment

- **wrpuppets-fbt-ik** (MIT): engine-independent full-body IK for humanoid skeletons,
  used by the Cyberpunk port. Vendor as a submodule.
- **Final IK / VRIK** (Unity, paid): design reference, no code.
- **SteamVR Skeleton Poser** (Unity): hand-pose blending concepts.

## 3. License matrix

| Project | License | Can we copy code? |
|---|---|---|
| cyberpunk-vr-port | MIT | **Yes**, keep notice |
| wrpuppets-fbt-ik | MIT | **Yes** |
| GoTFix | MIT | **Yes** |
| safetyhook | BSL-1.0 | **Yes** |
| MinHook | BSD-2-Clause | Yes |
| OpenXR-SDK-Source | Apache-2.0 | Yes |
| spdlog / inipp / glm / ImGui | MIT | Yes |
| UEVR | source-available (NOASSERTION) | **No** |
| 3Dmigoto | no license asserted | **No** |
| OFXR-Bridge | GPL-3.0 | **No** (technique only) |
| VRto3D | LGPL-3.0 | **No** |
| Luke Ross R.E.A.L. VR | closed | **No** |
| Titanfall 2 VR mod | closed | **No** |

## 4. Open technical questions

1. Is GoT's renderer deferred, forward, or hybrid? Pass census will tell.
2. Does the engine expose a second view (photo mode) we can drive per eye while the game
   is live?
3. Where is the camera written, and can we own it after the game's update?
4. Is the player skeleton writable after animation evaluation, and what is the bone
   buffer layout?
5. Can we trigger the game's block/parry at an arbitrary frame, or must we synthesize
   the input?
6. Does DLSS/FSR accept a per-eye render scale (VRCAM-style) in this engine?
7. How does the game's audio listener follow the camera (does head rotation update it)?
8. What is the cost of the game's own HUD capture as a quad (resolution, format)?
