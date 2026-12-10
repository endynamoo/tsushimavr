# Game builds

Signatures, hooks and offsets are only valid for the exact executable recorded
here. A game patch invalidates them until re-validated.

## Current development build

Pinned since 2026-12-03 (`src/core/ModSwitches.h` `kPinnedLabel`, `kPinnedSha256`, `kPinnedSize`;
the port: commit 849f74b3, `docs/port/offsets-0623.1807-to-1110.1020.tsv`):

| Field | Value |
|---|---|
| Build string (window title) | `v1053.9.1110.1020` |
| Steam build | 26564530 (2026-12-03) |
| Exe | `GhostOfTsushima.exe` |
| Size | 29,413,840 bytes |
| SHA-256 | `4181189DA80A4761C1C07614F3F0A3B5B2545F93E9557FEC6BB086E6465B9680` |

## The previous build (until 2026-12-03)

| Field | Value |
|---|---|
| Build string (window title) | `v1053.9.0623.1807` |
| Exe | `GhostOfTsushima.exe` |
| Size | 29,324,752 bytes |
| Timestamp (UTC) | 2026-11-21 10:16:43 |
| SHA-256 | `ED0931B6F6D3CA3874BAF39EBC16D95FF0E93296891182F96C3A790DA7109F63` |
| Store | Steam, `Ghost of Tsushima DIRECTOR'S CUT` |
| Install path | `C:\Program Files (x86)\Steam\steamapps\common\Ghost of Tsushima DIRECTOR'S CUT` |

### Modules observed in-process (2026-11-21)

- D3D12 with app-local `D3D12\D3D12Core.dll` and system `d3d12.dll`
- AMD AGS (`amd_ags_x64.dll`), FidelityFX (`amd_fidelityfx_dx12.dll`)
- NVIDIA NGX: `nvngx_dlss.dll`, `nvngx_dlssg.dll`
- Intel XeSS (`libxess.dll`)
- NVIDIA Streamline: `sl.interposer.dll`, `sl.dlss*.dll`, `sl.reflex.dll`, `sl.pcl.dll`
- DirectStorage: `dstorage.dll`, `dstoragecore.dll`
- `GFSDK_SSAO_D3D12.win64.dll`
- Crash reporter: `crs-client.dll`, `crs-handler.exe`

### Graphics state used by the probe

- Window: 1600×900 borderless windowed (registry), HDR off
- Swapchain: `DXGI_FORMAT_R10G10B10A2_UNORM` (28), 2 buffers, flip discard,
  flags `0x802`
- D3D12: feature level 12_1 (`0xB000`), 1 node, UMA=0
- GPU: AMD Radeon RX 9070 XT, 16 GB, driver `2026.04.17`
- Queues seen: 7 (direct, compute, copy, video decode/process)
- Devices seen: 2 (main + secondary)

## Validation log

| Date | Build | Probe | Result |
|---|---|---|---|
| 2026-11-21 | `v1053.9.0623.1807` | 0.1 (root CBV + descriptor tables) | Runs; 12 root CBVs, 0 descriptor-table CBVs, camera not yet located |
| 2026-12-03 | `v1053.9.1110.1020` | the port (849f74b3) | Every offset moved by `tools/port_offsets.py`; `signatures_selftest` checks the signatures in the exe ([SIGNATURES.md](SIGNATURES.md)) |
