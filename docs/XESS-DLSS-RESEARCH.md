# XeSS and DLSS per eye: research (2026-12-14)

> **Built 2026-12-16** (branch feat/xess-dlss-per-eye): XeSS per eye, DLSS per eye on Streamline
> viewport 1, the DLSS-G hold-off in VR, and the launcher choosing by card. What was built and its
> logs: docs/UPSCALE.md "XeSS and DLSS per eye". Not built: the NGX fallback (section 3), PCL
> marker filtering (only if a tester's log shows Streamline complaining).

The owner, 2026-12-14: "Research how we can get XeSS and DLSS working for other systems as well."
Later the same day: "We can test with a swapper though, right, and that should at least make the
software correct?"

FSR 4 per eye already runs on the owner's RX 9070 XT under native stereo and "looks great"
(docs/UPSCALE.md "FSR 4 per eye", `render/UpscaleGame.cpp`, `render/Upscale.h` `EyeRouter`).
This note covers the same for XeSS and DLSS, plus their frame generation. **Research only: no
code was changed.** There is no NVIDIA or Intel GPU in-house, so everything here ships 🧪 until
testers confirm it.

Method: static reading of a **read-only copy** of `GhostOfTsushima.exe` (pefile + capstone, in
the agent's scratch folder), the version resources of the DLLs in the game folder (read in
place, nothing written), the mod's log, and the public SDK docs cited at the end. Addresses are
for the exe of 2026-12-03 (29,413,840 bytes); they are for orientation, and anything built from
them needs signatures like the rest of the mod.

## 1. How the game calls XeSS and DLSS

### What ships in the game folder

| File | Version | What |
|---|---|---|
| `libxess.dll` | 1.3.0.28 (Intel XeSS SDK) | XeSS super resolution only. No `libxess_fg.dll`, no `libxell.dll`: **no XeSS frame generation, no XeLL.** |
| `sl.interposer.dll`, `sl.common.dll`, `sl.dlss.dll`, `sl.dlss_g.dll`, `sl.reflex.dll`, `sl.pcl.dll` | 2.4.0 (NVIDIA Streamline, production) | Streamline with DLSS, DLSS frame generation, Reflex, PCL |
| `nvngx_dlss.dll` | 3.7.0 | the DLSS model |
| `nvngx_dlssg.dll` | 3.7.0 | the DLSS frame-generation model |
| `amd_fidelityfx_dx12.dll` | 1.0.1.41314 | FSR 3.1 (upgraded to FSR 4 by AMD's driver), already watched by the mod |
| `d3d12.dll` | Ultimate ASI Loader 10.0.4 | the mod's loader, not the system's |

The mod's log shows `sl.interposer.dll` and `libxess.dll` loaded in the owner's process on the
AMD card too.

### One entry point for all three upscalers

The game has a single upscaler object (its own logs name it "NxUpscaler"). Its vtable is at
`0x141116DA0`: slot 1 init (`0x14046A070`), slot 2 shutdown, slot 3 "is supported"
(`0x14046A730`, a byte per type), slot 5 optimal settings (`0x1404681E0`), **slot 6 Evaluate
(`0x1404693F0`)**. Evaluate switches on the type at `this+0x10`: **1 DLSS** (`0x140468D20`),
**2 FSR** (`0x1404696D0`, `ffxDispatch`), **3 XeSS** (inline `xessD3D12Execute`). Before it
dispatches, it compares the settings (mode, quality, input size, a few flags) with the last ones
and re-creates the upscaler's state when any changed.

**So XeSS and DLSS are dispatched from the very place FSR's `ffxDispatch` is**, on the same job,
after the same render. Everything EyeRouter assumes for FSR (a tick's left dispatch always comes
before the right render starts, docs/NATIVE-STEREO.md B5; "the first dispatch after the
right-render count moved is the right eye's") holds for both without change.

Every import is called through a `jmp [IAT]` thunk in `.text` (one per function, `0x1404B80AF` to
`0x1404B812D`), so the mod can watch them all the way it watches FidelityFX: by the game's own
import-table slots, never touching Intel's or NVIDIA's signed DLLs.

### XeSS (libxess.dll 1.3.0.28)

Imports: `xessD3D12CreateContext`, `xessD3D12Init`, `xessD3D12Execute`, `xessSetVelocityScale`,
`xessGetOptimalInputResolution`, `xessDestroyContext`. One call site each.

- **Create** (init, `0x14046A3C5`): `libxess.dll` is loaded, then
  `xessD3D12CreateContext(device, &this->xess)` (context at `this+0x98`). **There is no vendor
  check:** if the context is made, XeSS is marked supported (`this+0xB = 1`). The game logs
  `XeSS init, code = %d` to its own logger (not a file we have).
- **Init** (`0x140469EB5`, on the first Evaluate and whenever the settings change):
  `xessD3D12Init(ctx, &params)`, params built on the stack: output size from the dispatch, the
  quality (100..105 from the game's Upscale Quality; 106, "XeAA", when the AA is XeAA and no
  upscaler), init flags from the game's state (2 inverted depth, 1 high-res motion vectors,
  0x40, and 0x100 or 4 for the exposure path; read from the public flag list, confirm live),
  no pipeline library.
- **Execute** (`0x140469668`): `xessSetVelocityScale(ctx, x, y)` and then
  `xessD3D12Execute(ctx, cmdList, &exec)`. The execute struct, as the game fills it: +0x00 colour,
  +0x08 velocity, +0x10 depth, +0x18 exposure, +0x20 responsive mask (null), +0x28 output, +0x30
  jitter x, +0x34 jitter y, +0x38 exposure scale (1.0), **+0x3C resetHistory** (the game's reset
  flag), +0x40 input width, +0x44 input height, the rest zero.
- **Destroy**: `xessDestroyContext` at shutdown.

### DLSS (Streamline 2.4.0, and a direct NGX fallback)

Imports from `sl.interposer.dll`: `slInit`, `slShutdown`, `slSetD3DDevice`,
`slIsFeatureSupported`, `slSetFeatureLoaded`, `slGetFeatureFunction`, `slGetNewFrameToken`,
`slSetTag`, `slSetConstants`, `slEvaluateFeature`, `slFreeResources`, and
`D3D12SerializeRootSignature`. Through `slGetFeatureFunction` it fetches `slDLSSSetOptions`,
`slDLSSGetOptimalSettings`, `slDLSSGSetOptions`, `slReflexSetOptions`, `slReflexSleep`,
`slReflexGetState`, `slPCLSetMarker` (strings at `0x141116D60`..`0x141117A60`).

- **slInit** (`0x140423C61`): four features to load: DLSS-G (1000), PCL, Reflex, DLSS. The
  preference flags end without frame-based tagging (`eUseFrameBasedResourceTagging` cleared), so
  tags are global `slSetTag` tags or **local tags passed to `slEvaluateFeature`**. `-noStreamline`
  on the command line skips Streamline. The game checks `sl.interposer.dll`'s signature itself
  ("could not be found, or its signature could not be verified").
- **Support** (init `0x14046A070`): the DLSS block runs only when the game's GPU-vendor value is 3
  (NVIDIA). With Streamline up, `slIsFeatureSupported(kFeatureDLSS, adapter)`, logged
  `SL DLSS support: %s`. Without Streamline, the game **loads `nvngx_dlss.dll` and runs DLSS
  through NGX directly**: the NGX SDK is linked statically (its loader at `0x1404B8920` fetches
  `NVSDK_NGX_D3D12_Init/CreateFeature/EvaluateFeature/...` from the driver's `_nvngx.dll`).
- **Frame token** (`0x14046F45E`): `slGetNewFrameToken(&token, &frameIndex)` into a ring of three
  tokens, one per game frame index.
- **Constants** (`0x140807DFF`, in a render-view method at `0x1408075B0`, a vtable slot at
  `0x141223340`): `slSetConstants(consts, token, viewport)` with the view's matrices (camera to
  clip, clip to previous clip, ...), jitter, motion-vector scale and **`reset`** (from the view's
  camera-cut flag). **Viewport id 0**, hard-coded. This runs in the render's setup, so under
  native stereo it should run once per render: twice per tick with the same token (to confirm
  live with a counter; see 3).
- **Evaluate** (DLSS branch `0x140468D20`): `slDLSSSetOptions(viewport 0, options)` (mode,
  output size, sharpness, pre-exposure, HDR flag), then
  `slEvaluateFeature(kFeatureDLSS, token, inputs, 5, cmdList)` where `inputs` is **the viewport
  handle (id 0) and four local tags**: input colour (type 3), output colour (4), depth (0), motion
  vectors (1). The viewport handle's struct GUID is `171B6435-9B3C-4FC8-9994-FBE52569AAA4`
  (read from the exe; the same GUID in all three calls), the tag's is
  `4C6A5AAD-B445-496C-87FF-1AF3845BE653`.
  With Streamline down, the same function calls the NGX DLSS evaluate helper (`0x14046A740`)
  with the feature handle and the reset flag in the evaluate parameters.
- **Frame generation tags** (in the game's present, `0x140435081`): with DLSS-G on,
  `slSetTag(viewport 0, 4 tags: motion vectors, depth, HUD-less colour, UI)` just before Present.
  Swapchain re-creation when DLSS-G is toggled ("Swapchain recreation caused by enabling/disabling
  DLSSG"); with DLSS-G on, the game turns off v-sync and dynamic resolution and forces Reflex.
- **Free** (`0x14046F720`): `slSetFeatureLoaded` / `slFreeResources(kFeatureDLSS, viewport 0)`.

### What EyeRouter needs for each

| | FSR (today) | XeSS | DLSS (Streamline) |
|---|---|---|---|
| History lives in | the FSR context | the XeSS context | Streamline's per-viewport DLSS instance |
| Right eye gets | a twin context | a twin context | **viewport 1** |
| Eye decided by | `EyeRouter::Next` at `ffxDispatch` | the same, at `xessD3D12Execute` | the same at `slEvaluateFeature`; **plus** at `slSetConstants` (earlier in the render, see 3) |
| Reset per eye | `FfxApiDispatchDescUpscale.reset` | `exec.resetHistory` (+0x3C) in a copy | `Constants.reset` in a copy of the right render's constants |
| Frame time | yes (frozen clock fix) | not used by XeSS | not used by DLSS |
| Settings mirrored | `ffxConfigure` | `xessD3D12Init` (and re-init), `xessSetVelocityScale` | `slDLSSSetOptions` on viewport 1 too |
| Freed | `ffxDestroyContext` | `xessDestroyContext` | `slFreeResources(kFeatureDLSS, 1)` |

The rest of EyeRouter (stale, fresh after a pause, "no own previous camera", the ns-pairs-drop cut
rule, `sameEyeTwice`) applies unchanged. The previous-camera bank that native stereo turns on for
"FSR per eye" must turn on for **any** per-eye upscaler (DLSS's constants carry the previous
clip matrices, XeSS's motion vectors point at the previous image).

## 2. XeSS per eye

**How.** The FSR pattern, almost line for line:

1. `xessD3D12CreateContext` (import slot): after the game's call succeeds, make a second context
   on the same device (the twin). Log both results.
2. `xessD3D12Init`: after the game's call, call it on the twin with a copy of the same params.
   The game re-inits on every settings change, so this mirrors each one.
3. `xessSetVelocityScale`: remember the values and apply them to the context the next Execute
   goes to (the game calls it right before each Execute).
4. `xessD3D12Execute`: `EyeRouter::Next` decides the eye; right goes to the twin with a copy of
   `exec` whose `resetHistory` is the router's. Left stays on the game's context (also with the
   router's reset).
5. `xessDestroyContext`: destroy the twin with it.
6. A 5 s line like FSR's: left/right counts, resets, `right twice`, failures.

Declarations: our own minimal structs (the field order above, static asserts against the offsets
the game uses), not Intel's header. The XeSS SDK is under the Intel Simplified Software License
(binary use and redistribution, unmodified); we neither ship nor change `libxess.dll`.

**XeSS on the owner's AMD card.** XeSS super resolution runs on "all GPUs with SM 6.4 (DP4a)"
(Intel's README); the RX 9070 XT has it. The game has no vendor gate for XeSS (above), so **the
game should offer XeSS on AMD**, and `libxess.dll` is already loaded in the owner's process.
A quick live check needs no code: set Upscaling to XeSS (or AA to XeAA) in the game's menu, or
`vr_aa.txt` `xess`. With native stereo and today's single history it should show bout 244's
doubling, which is also the **control** for the per-eye test. On AMD it runs the DP4a path, which
is slower and a little softer than Arc's XMX path, so AMD can prove the routing and the picture
but not Arc's cost.

**Confidence:** high (same shape as FSR, a public context-based API, testable in-house).
**Effort:** about a day with the selftests; one headset session.

## 3. DLSS per eye

**How.** Streamline keeps one DLSS instance per viewport handle, and a viewport handle is "an
unique integer number which application has to choose" (Streamline Programming Guide). The right
render's calls move to viewport 1:

1. `slGetFeatureFunction` (import slot): for `slDLSSSetOptions` return our wrapper (and keep the
   real one). The wrapper calls the real one for viewport 0 and again for viewport 1, so both
   instances have the same mode, size and sharpness.
2. `slSetConstants`: decide the eye here. This call is in the render's setup, not in a job, so
   the simplest rule is "the n-th call with the same token is viewport n-1" (left first, the
   second render second), cross-checked with native stereo's right-render count. Right: a copy
   of the constants with the router's `reset`, sent for viewport 1. Two calls with one token and
   one viewport (today) mean the right eye's constants overwrite the left's; this is the first
   thing to confirm in a log.
3. `slEvaluateFeature`: `EyeRouter::Next` decides the eye (as FSR). Right: a copy of the `inputs`
   pointer array where the viewport handle (found by its struct GUID, never by position) points
   at our handle with id 1. The four local tags stay as they are (they are local to this call,
   so they need no move).
4. `slFreeResources(kFeatureDLSS, 0)`: also free viewport 1.
5. Checks: the router's eye at evaluate must match the viewport whose constants came last for
   that token; a mismatch is counted and logged (`dlss per eye: evaluate eye 1 but no viewport-1
   constants for token N`).

**The risks.**
- **Frame tokens:** both renders of a tick use one token (one game frame). That is Streamline's
  model for several viewports in one frame, so it should be fine; but if the second render asks
  for a new token (the frame index moves), each eye would be a separate "frame" with one
  viewport each, and the routing by count still works. The log must say which.
- **Reflex and PCL markers:** the second render may send the frame's markers again (simulation,
  render submit) for the same token. Reflex is already 0 in VR from the launcher (`ReflexMode`),
  but PCL markers still go. Duplicates are at worst a Streamline warning; if they are not, drop
  the second render's markers in a wrapper on `slPCLSetMarker`.
- **Present hooks:** with DLSS-G off, Streamline's swapchain proxy passes presents through. The
  mod's own present hook already runs under Streamline on every GPU (the interposer is loaded on
  the owner's AMD card), so nothing new here.
- **Streamline's checks:** the game verifies `sl.interposer.dll`'s signature, and Streamline
  verifies its plugins. Our hooks are only in the game's import table and in a copy of its
  arguments, so no signed file is touched. A second viewport is documented use.
- **VRAM:** a second DLSS instance at the eye's output size (a few hundred MB at 2688 x 2880).

**The NGX fallback** (`-noStreamline`, or Streamline failing): the game runs DLSS through NGX
directly, and NGX features own their history like FSR contexts. Per eye there would be a twin
feature handle (`NVSDK_NGX_D3D12_CreateFeature` with the game's parameters). The NGX loader is
linked into the exe, so the hook is on its fetched function pointers or on `_nvngx.dll`'s exports,
which needs signatures. Low priority: the Streamline path is what NVIDIA players run.

**Confidence:** medium (documented API use, but four call sites must move together and nothing
can be run on real DLSS here). **Effort:** two to three days with selftests, then tester rounds.

### DLSS frame generation (DLSS-G) in VR

Not possible in a useful way. DLSS-G "intercepts this present call with a Streamline proxy swap
chain" and needs its tags on "unique id 0", the frame index matching the presented frame, and
Reflex (Streamline's DLSS-G guide). It makes desktop frames between two game presents, which
breaks the mod's eye pairing exactly as AMD's frame generation did (docs/UPSCALE.md "Frame
generation in VR"). The headset already gets its frames from the OpenXR runtime's own
reprojection. **It must stay held off in VR**, like FSR FG:

- **Hold-off:** in the `slGetFeatureFunction` hook, return a wrapper for `slDLSSGSetOptions` that,
  in VR, sends a copy with the mode off (only after checking the struct's type GUID and version,
  as FrameGenPolicy checks AMD's layout; a call that does not read right is not sent on in VR).
  The launcher already writes `DLSSG=0` for VR; the wrapper is the guard against the game's menu.
  The debug panel's red DLSS-G line becomes yellow "held off".
- The game also forces Reflex and turns off v-sync and dynamic resolution while DLSS-G is on;
  with the hold-off those stay the game's choices as logged.
- **Confidence:** high for the hold-off itself, but it cannot run here (DLSS-G needs an RTX 40 or
  later). **Effort:** half a day with a selftest on the layout check.

## 4. XeSS frame generation

**The game does not ship it.** `libxess.dll` is 1.3.0.28 (super resolution only); XeSS frame
generation and XeLL came with XeSS 2 (`libxess_fg.dll`, `libxell.dll`), and neither is in the
folder or imported. Nothing to hold off. If a later game patch adds it, it is the same answer as
DLSS-G and FSR FG: held off in VR.

## 5. The launcher

The VR AA picker (`LauncherCore.h` `ChooseVrAa`) has one flag today, `kPerEyeHistory` (false), and
`perEyeFsr`. Proposed:

- **Per-upscaler flags**: `kPerEyeFsr`, `kPerEyeXess`, `kPerEyeDlss`, each true once that path is
  built, and the upscale words `xess per_eye`, `dlss per_eye` next to `fsr per_eye`.
- **Auto by vendor** (native stereo on):

  | GPU | Auto | Fallback |
  |---|---|---|
  | AMD RX 9000 | FSR per eye (FSR 4 from the driver) | SMAA |
  | AMD older, any other card | FSR per eye (FSR 3.1) | SMAA |
  | NVIDIA RTX | DLSS per eye (DLAA when `resolution.txt` is `eye` or 2160 lines) **once a tester confirms it**; until then FSR per eye, with DLSS per eye on the Picture page as 🧪 | FSR per eye, then SMAA |
  | NVIDIA GTX | FSR per eye (no DLSS) | SMAA |
  | Intel Arc | XeSS per eye (XMX) once confirmed; until then FSR per eye with XeSS per eye as 🧪 | FSR per eye, then SMAA |
  | Intel integrated | FSR per eye | SMAA |

  XeSS per eye is offered on every card as a 🧪 choice (DP4a); on AMD it is the owner's test path.
- **Fallback at run time:** if the twin context or viewport 1 cannot be made, the mod logs it,
  routing stays off (one history), and a WARNING says the picture will double; the game's AA
  cannot change while it runs. The launcher reads that line from the last log at the next start
  and picks the next fallback, saying why.
- Without native stereo (alternating eyes, mono) nothing changes: SMAA in stereo, the profile's
  own in mono.

## 6. The swapper as a test harness (owner's question)

"We can test with a swapper though, right, and that should at least make the software correct?"
Partly, yes. The swapper in question is **OptiScaler** (GPL-3.0): it takes a game's DLSS, XeSS or
FSR calls and runs another upscaler underneath (FSR 3.1 or FSR 4 on AMD), with DXGI spoofing so
the game sees an NVIDIA card, an optional `fakenvapi` for NVAPI checks (check its licence before
use), "experimental spoofing only for Streamline", and its own workaround for "DLSS 3.7's
signature check requirements" (OptiScaler's README, Features.md, Spoofing.md, Changelog.md).
It sits **under** Streamline at the NGX level: Streamline's `sl.dlss` creates an NGX DLSS feature
per viewport, and the swapper answers each one with its own upscaler.

**What it would prove (on the owner's AMD card):**
- That Streamline accepts our viewport 1 from the game's process: a second DLSS feature is
  created (our log, and the swapper's log should show two feature creations).
- That the right eye's evaluate, constants and options reach a separate history: with routing,
  the doubling is gone; without, it is there.
- Our call sequence end to end: counts per viewport, resets per viewport, no "evaluate without
  constants", the 250 ms stale and pause rules, destroy/free of viewport 1.
- That our hooks keep working with Streamline's checks in the loop (we never touch signed files).

**What it would NOT prove:**
- That NVIDIA's `sl.dlss` behaves the same on real hardware (its adapter checks, NVAPI, presets,
  how it keys per-viewport instances internally).
- DLSS's own picture, cost or VRAM for two instances.
- Anything about DLSS-G (DLSS-G does not run on AMD; the hold-off can only be selftested).
- That jitter, motion-vector scale and reset are read the way the DLSS model reads them: the
  swapper translates them, and may fix or ignore them.

**Risks:**
- **Masking:** the swapper may keep one context for all feature handles (a false fail), or
  re-derive jitter/MV scale/reset itself (a false pass). The **control** settles it: the same
  scene with `per_eye` absent must double under the swapper; if it does not, the swapper hides
  the problem and the run proves nothing.
- **Spoofing the vendor:** the game's DLSS gate needs vendor 3 (NVIDIA), so DXGI spoofing is
  required; the mod's own GPU line (`device: gpu=... vendor=...`) may then say NVIDIA. The
  launcher (a separate process) is unaffected.
- **Streamline's signature and adapter checks:** the swapper's Streamline spoofing is marked
  experimental; it may simply not get DLSS offered here. Fallback: `-noStreamline`, which tests the
  NGX path (twin handles), not the viewport routing.
- **Load order:** our loader is `d3d12.dll` (Ultimate ASI Loader); the swapper must go in under
  another of its supported names or as an ASI plugin. FSR 4 from AMD's driver may not apply to
  the swapper's own FSR (it brings its own FSR builds).

**Rules for it (test harness only):**
- Never shipped, bundled, downloaded or installed by the launcher, the installer or the
  uninstaller; never named in player-facing text. The owner installs it by hand into the game
  folder for one session and removes it after (a written checklist with its exact file names).
- **Clean room:** a black-box binary. Read only its user docs; never read, copy or port its
  source (GPL-3.0 would bind our code). Nothing in our code adapts to it, except one log line when
  a known swapper module is in the process (`upscale: a third-party upscaler swapper is loaded:
  per-eye results under it are a routing check only`), so no tester report is mistaken for proof.

**Recommended test plan (AMD, in order):**
1. **XeSS, no swapper** (real proof): baseline XeSS with native stereo (doubling expected), then
   `xess per_eye` (clean, 5 s line balanced, resets a handful).
2. **DLSS routing selftests** (no game): a fake Streamline in the selftest records every call;
   feed it the game's call order for one tick (constants L, constants R, evaluate L, evaluate R,
   with skips, pauses, cuts) and check viewport ids, the inputs-array rewrite by GUID, resets per
   viewport, options mirrored, frees.
3. **Swapper session** (routing check): swapper in, `dlss per_eye` absent: expect doubling
   (control). Then `dlss per_eye`: expect clean, two feature creations in its log, our 5 s line
   with both viewports. If the control does not double, stop: the run proves nothing.
4. **Swapper out**, checklist done, game folder back to its files.
5. **Testers on NVIDIA RTX** (🧪): DLSS per eye; DLSS-G on in the game's menu to see the hold-off.
   **Testers on Intel Arc** (🧪): XeSS per eye on XMX.

## 7. Feasibility, order and what we can check here

| Option | How | Confidence | Effort |
|---|---|---|---|
| XeSS per eye | twin context; Init, velocity scale mirrored; Execute routed by EyeRouter; reset in a copy | high | ~1 day + 1 session |
| DLSS per eye (Streamline) | viewport 1 for the right render: constants, options, evaluate's viewport input, free | medium | 2-3 days + tester rounds |
| DLSS per eye (NGX fallback) | twin NGX feature handle; hook needs signatures | medium-low | 1-2 days, only if testers run without Streamline |
| DLSS-G hold-off in VR | `slDLSSGSetOptions` wrapper, mode off after a layout check | high (cannot run here) | ~0.5 day |
| DLSS-G in VR | not possible usefully (desktop swapchain proxy, viewport 0, Reflex pacing) | n/a | none |
| XeSS frame generation | not in the game (XeSS 1.3) | n/a | none |
| Launcher auto by vendor | per-upscaler flags, fallbacks from the last log | high | ~0.5 day |

**Build order:** (1) XeSS per eye (testable today, shares all of EyeRouter); (2) DLSS-G hold-off
(small, closes the red line); (3) DLSS per eye on Streamline with its selftests, then the swapper
session; (4) launcher flags and auto by vendor, 🧪 for NVIDIA and Intel; (5) NGX fallback only if
a tester needs it.

**Checkable without NVIDIA or Intel hardware:**
- XeSS per eye end to end on the RX 9070 XT (DP4a).
- Selftests: the XeSS execute copy (reset), the Streamline rewriter (viewport GUID scan, ids,
  constants routing by token count, free), the DLSS-G layout check (mode forced off, unreadable
  calls not sent on), the launcher's choice table.
- Live counters on AMD without a swapper: how many `slSetConstants` per tick and per token, and
  on which thread (Streamline is loaded on AMD; the game only skips DLSS itself). This settles the
  frame-token question before any NVIDIA test.
- The swapper session above, as a routing check only.
- A software device (WARP) is not needed: the AMD card covers XeSS, and DLSS cannot run on it.

## Sources

- Intel XeSS SDK, README and LICENSE.txt (Intel Simplified Software License, October 2022):
  https://github.com/intel/xess
- NVIDIA Streamline, ProgrammingGuide.md (viewports, frame tokens, local tags, signature checks)
  and ProgrammingGuideDLSS_G.md (proxy swapchain, tags on id 0, Reflex): https://github.com/NVIDIA-RTX/Streamline
  (license.txt: MIT-style permission notice, NVIDIA 2023)
- OptiScaler README, Features.md, Spoofing.md, Changelog.md, LICENSE (GPL-3.0):
  https://github.com/optiscaler/OptiScaler (user docs only; no source read)
- fakenvapi: https://github.com/FakeMichau/fakenvapi (licence to check before any use)
- docs/UPSCALE.md, docs/NATIVE-STEREO.md, `src/render/Upscale.h`, `src/render/UpscaleGame.cpp`,
  `src/launcher/LauncherCore.h`
