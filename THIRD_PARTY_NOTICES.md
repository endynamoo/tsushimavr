# Third-party notices

Tsushima VR is MIT-licensed (see [LICENSE](LICENSE)). It uses, vendors or
adapts the following third-party work. Full license texts are in the linked
upstream repositories and, where vendored, beside the source.

## Vendored source

| Component | Location | License | Copyright |
|---|---|---|---|
| safetyhook | `externals/safetyhook` | BSL-1.0 | Copyright (c) 2023 cursey |
| Zydis (amalgamated in safetyhook) | `externals/safetyhook/Zydis.*` | MIT | Copyright (c) 2014-2023 Florian Bernd, Joel Höner |
| ViGEmClient | `externals/ViGEmClient` | MIT | Copyright (c) 2018 Benjamin Höglinger-Stelzer |
| AMD FidelityFX FSR 1 RCAS (the formula, written again) | `shaders/xr_blit_sharp.hlsl`, `src/render/Upscale.h` | MIT | Copyright (c) 2021 Advanced Micro Devices, Inc. |
| AMD FidelityFX FSR 1 EASU (`ffx_fsr1.h` FsrEasuF/SetF/TapF/Con and `ffx_a.h` APrxLoRcpF1/APrxLoRsqF1, adapted to straight HLSL; github.com/GPUOpen-Effects/FidelityFX-FSR, license.txt) | `shaders/xr_blit_easu.hlsl`, `src/render/Upscale.h` (Easu) | MIT | Copyright (c) 2021 Advanced Micro Devices, Inc. |
| AMD FidelityFX API layouts (`ffx_api.h`, `ffx_upscale.h`, SDK 1.1.x; structures only, no AMD code or DLLs) | `src/render/FfxApi.h` | MIT | Copyright (C) 2024 Advanced Micro Devices, Inc. |

## Bundled binary (in release zips, not in this repository)

| Component | How | License | Copyright |
|---|---|---|---|
| Ultimate ASI Loader v10.0.4 | `tools/dev_release.ps1` downloads `Ultimate-ASI-Loader-NoPDB_x64.zip` from ThirteenAG/Ultimate-ASI-Loader's GitHub release, checks its pinned SHA-256, and ships its `dinput8.dll` as `d3d12.dll` | MIT | Copyright (c) 2016 ThirteenAG |

It loads the mod. It is not part of the mod's source, and could later be replaced by our
own proxy DLL.

## Fetched at configure time

| Component | How | License |
|---|---|---|
| OpenXR-SDK (`openxr_loader`) | CMake `FetchContent` from KhronosGroup/OpenXR-SDK | Apache-2.0 |

## SDK headers

| Component | License |
|---|---|
| DirectXMath / DirectX-Headers (Windows SDK) | MIT |

## Adapted techniques and methodology

These projects are MIT-licensed. Patterns, signatures or algorithms adapted
from them retain the upstream MIT notice; no source is copied from projects
under incompatible licenses.

| Project | What we use | License | Copyright |
|---|---|---|---|
| [Lyall/GoTFix](https://github.com/Lyall/GoTFix) | Ghost of Tsushima pattern signatures, camera-FOV and cutscene/letterbox approach | MIT | Copyright (c) Lyall |
| [dariulone/cyberpunk-vr-port](https://github.com/dariulone/cyberpunk-vr-port) | Architectural reference and planned adaptation of OpenXR pacing, image-pose ledger, depth, OSR, foveation, VRIK and combat-episode patterns; the launcher's headset table and eye-shaped render sizes (`rust/crates/cvr-settings/src/launcher_presets.rs`: the idea, written again in `src/render/HeadsetResolution.h`) | MIT | Copyright (c) 2026 dariulone |
| [Lyall/GoTFix](https://github.com/Lyall/GoTFix) `resolution` place | the game's own resolution read (rdi, r9) for `resolution.txt`'s log (`src/platform/PatternScan.cpp`) | MIT | Copyright (c) 2024 Lyall |
| [Syncher-source/wrpuppets-fbt-ik](https://github.com/Syncher-source/wrpuppets-fbt-ik) | Planned full-body IK reference (not yet vendored) | MIT | upstream authors |

When a file is copied or substantially adapted from one of these projects, add
a provenance header naming the source file and upstream commit, and record the
adaptation here.

## Reference only — no code copied

GPL-licensed projects are read for technique only and are never linked, copied
or required at runtime:

- OFXR-Bridge (GPL-3.0)
- apex-compute/ANR (Apex Neural Rendering, the frame generation the Cyberpunk VR port ships
  unchanged): no licence file, so not used or redistributed
- 3Dmigoto (GPL-3.0)
- VRto3D (GPL-3.0)

Closed-source tools and binaries (for example Luke Ross's R.E.A.L. VR, PureDark
AFW, UEVR) are not used or redistributed.

## Game content

Ghost of Tsushima: Director's Cut is © Sony Interactive Entertainment and
Sucker Punch Productions. This project ships no game assets, archives, saves or
extracted data. Users must own the game. Ghost of Tsushima is a trademark of
Sony Interactive Entertainment; this is an unofficial, non-commercial community
mod, not affiliated with Sucker Punch, Nixxes, Sony or PlayStation.
