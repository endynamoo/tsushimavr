# RE notes

Everything here is tied to the build in [BUILDS.md](BUILDS.md). Signatures are
findings, not yet production hooks.

## Probe (tsushimavr.asi) — what it observes

- `D3D12CreateDevice` export hook (safetyhook inline), then vtable hooks per
  interface table.
- Device: `CreateCommandQueue` (slot 8), `CreateCommandList` (12),
  `CreateDescriptorHeap` (14), `CreateConstantBufferView` (17),
  `CreateCommittedResource` (27), `CreatePlacedResource` (29).
- Queue: `ExecuteCommandLists` (10).
- Command list (per vtable): `SetGraphicsRoot32BitConstants` (36),
  `SetGraphicsRootConstantBufferView` (38),
  `SetGraphicsRootDescriptorTable` (32), `OMSetRenderTargets` (46).
- Factory: `CreateSwapChain` (10), `CreateSwapChainForHwnd` (15),
  `CreateSwapChainForComposition` (24). Swapchain: `Present` (8), `Present1` (22).

### Measured at the main menu (1600×900, 160 fps)

```
devices=2 queues=7 swapchains=1 listVtables=3
root CBVs: 12 distinct VAs, all inside tracked UPLOAD buffers (cbvUnknown=0)
root32:    two key groups only (root 0 offset 0, root 1 offset 0)
tables:    ~66k calls, every GPU handle matched a tracked heap
descriptor scan: ~1.05M descriptors read, 0 CBV-like (VA in upload map)
```

Reading descriptor memory directly (`{u64 BufferLocation; u32 SizeInBytes}`)
found no camera-like descriptor either, so the camera is most likely in a
DEFAULT-heap buffer (structured buffer / constant buffer copied per frame),
not in an upload heap.

### Root CBV contents

The 12 root CBVs hold small flag blocks (`1,1,0,0`, `0,0,0,1`, …), not matrices.
They are per-frame/utility constants.

## GoTFix signatures (commit 55ebc6a, 2024-05-21)

These are for the 2024 build; validate against `v1053.9.0623.1807` before use.

| Feature | Pattern |
|---|---|
| Resolution | `89 ?? ?? ?? ?? ?? C1 ?? 03 89 ?? ?? ?? ?? ?? 41 ?? ?? C1 ?? 03` |
| Letterbox flags | `83 ?? ?? ?? ?? ?? 00 7C ?? 48 ?? ?? 48 ?? ?? FF 90 ?? ?? ?? ?? 84 ??` (+0x9; `rdi+0x75A/0x75B`) |
| Cutscene FOV | `0F 28 ?? E8 ?? ?? ?? ?? F6 ?? ?? ?? ?? ?? 01` (`xmm6`, radians) |
| Aspect limit | `89 ?? ?? 84 ?? 74 ?? 84 ?? 74 ?? 48 ?? ?? ?? 48 ?? ?? ?? E8 ?? ?? ?? ??` |
| FOV slider limit | `74 ?? F3 0F ?? ?? ?? ?? ?? ?? 0F ?? ?? ?? 88 ?? ?? ?? ?? ?? 0F ?? ?? ??` (+0x2; `xmm0`) |
| Movie name | `F7 ?? ?? ?? ?? ?? 48 ?? ?? ?? 48 ?? ?? ?? 01 00 00 00` (`rsi+0x48` → char* +4) |
| Movie player | `0F ?? ?? 0F ?? ?? ?? 0F ?? ?? 73 ?? 0F ?? ?? 89 ?? ?? F3 0F ?? ?? F3 0F ?? ??` |

Next step is to scan for these in the current executable and, if the FOV
pattern still hits, log the registers at that instruction (camera `this` pointer
is likely in `rcx`/`rdx`).

## Memory scan (camera hunt)

The probe watches `scan.trigger` in the game folder. Creating the file makes a
background thread scan all writable committed memory for 4×4 matrices with an
orthonormal 3×3 basis and an affine last row/column; results go to
`scan_<tick>.txt` as `address|module|m0..m15`.

Protocol:

1. Stand still in gameplay → create `scan.trigger` → `scan_A.txt`.
2. Turn ~90° with the camera, stand still → `scan.trigger` → `scan_B.txt`.
3. `python tools/diff_scans.py scan_A.txt scan_B.txt` — the camera view matrix
   is the address whose basis rotates ~90° while its translation barely moves.

## Open targets

- Camera view/projection storage (DEFAULT heap or game object).
- Camera write function (post-update hook point).
- Player transform and skeleton pose buffer.
- Input path and the game's block/parry entry point.
- Cutscene/menu state flags (GoTFix's letterbox fields are a start).
- Pass census: which command lists contain the view-dependent scene passes.

## Camera transform — CONFIRMED (2026-11-21)

Found with the memory scan + an external write test (`tools/poke_matrix.py`).

- Candidate address in the first gameplay session: `0x203C90E81A0` (heap; changes
  every launch, so a stable pointer chain is required).
- Writing a +25° yaw into its 3×3 basis (translation row `m12..m14`, orthonormal
  basis) rotated the **whole view** into Jin's shoulder and up at the sky; a +10°
  poke on the neighbouring paired matrix (`0x203C90E7EA0`) changed it further.
  This is live camera state, not a prop.
- Restoring the original 64 bytes did **not** reset the camera: the rig integrated
  the written orientation. Recovery requires a save reload/restart — do not poke
  without expecting to reload.
- The object sits in a cluster of 4×4 transforms with translations ~
  `(6360, -675210, 780)` (cm-scale world). Neighbouring matrices are likely the
  camera rig / paired view matrices; the exact live one still has to be separated
  from its siblings.
- Working theory: write an HMD delta onto the game's camera transform **after** its
  update, and subtract the same delta from the state the game reads back, so the rig
  does not integrate the VR pose.

### Next probes

1. Pointer scan for the matrix address → stable pointer chain (module + offsets).
2. Identify the update function that writes the matrix (hardware breakpoint or
   static xrefs once a stable object base exists).
3. Test a per-frame write from the probe (held offset, not a one-shot poke) and
   verify no rig drift.
4. Repeat with the FOV mid hook (`module+0xA33211`) forced by a cutscene or photo
   mode to tie the FOV scalar to the same camera object.

### Held-offset result (same session)

`tools/hold_matrix.py 0x203C90E81A0 --yaw 10 --seconds 1.5` (read-modify-write
every 4 ms) produced **no visible change** in during/after screenshots, while the
earlier one-shot **absolute** 25° write moved the whole view and persisted. The
rig had been recovered to a normal third-person view with mouse look before the
hold test.

Interpretation: this address is **rig/target state**, not the final render view
matrix. A small per-frame offset is corrected by the rig before rendering; a
large absolute write corrupts the target and moves the camera. The renderer's
view matrix is derived elsewhere (likely the DEFAULT-heap constants the probe
could not read).

The pointer scan for the exact address found zero pointers; scanning the
containing allocation produced only arena self-references, so the object is
addressed as `base + offset` or through a custom allocator.

### Next: page guard

Build a page-guard/VEH probe that arms `PAGE_GUARD` on the 4 KB page containing a
chosen camera address and logs the first faulting RIP plus access type
(read/write). That identifies the code that consumes or writes the rig state;
then follow it to the derived view matrix and the camera update.

## Page-guard hit — camera matrix writer (2026-11-21, session 2)

Second launch, found the camera pair with the external matrix scan
(`tools/matrix_scan.py`): candidate `0x4E6C62A32C0` (small translation
~`(25, -1.7, 157)`) rotates with the mouse. Armed the page guard on it.

```
guard: write rip=00007FF7103AF068 (module+0xEDF068) fault=... thread=17992
guard: rax=000004E6C62A3080 rbx=00000021360FF560 rcx=000004E68E06C9D0
       rdx=000004E68E067570 rsi=000004E6C629C000 rdi=0x290 rbp=0x290
       r8=0x34 r9=0x7710 r13=0x160
stack: +0xEDF068 <- +0xB2E1BC <- +0xB2D9C9 <- +0xB2DD74
       <- +0x576FCA <- +0x5771A3 <- +0xEED5D6 <- +0xEEDB8F
```

Disassembly at the return address `module+0xB2E1BC` shows the call immediately
before it:

```
+0xB2E1AA  mov rdx, [rbx+0x168]
+0xB2E1B1  mov r8d, ebp
+0xB2E1B4  mov rcx, rsi
+0xB2E1B7  call 0x7FF7103AEEF0      ; module+0xEDEEF0
+0xB2E1BC  ...
```

`module+0xEDEEF0` is a **matrix/transform batch builder**: it writes 4×4 matrices
to `[rax-0x80]`, `[rax]`, `[rax-0x40]`, `[rax+0x40]`, … and the guarded camera
matrix is one palette entry (`rax=0x4E6C62A3080`, camera matrix at `rax+0x240`).
`rbx` is the source object: matrices at `[rbx+0]..[rbx+0x30]`, a count at
`[rbx+0xF8]`, and a buffer pointer at `[rbx+0xA8]`.

Next: disassemble the deeper frames (`+0x576FCA`, `+0x5771A3`, `+0xEED5D6`,
`+0xEEDB8F`) to identify the camera update that feeds this batch, then hook the
call site or the builder and intercept the camera palette entry.

## Builder return hook — result (session 3)

Hooked `module+0xB2E1BC` (the return site after the builder call). It fires
~2400 times per second; `ctx.rax` stays constant at a zero-filled object
(`0x37B4452E480`), and `[rax+0x240]` is all zeros. **`rax` at the return site is
not the palette base**, so this return hook cannot address the camera entry.

The builder prologue explains the destination:

```
+0xEDEEF0  mov rax, rsp
+0xEDEEF3  sub rsp, 0xD8
...
+0xEDEEF0+0x43  lea rax, [rcx + 0x80]
```

Destination base = `rcx + 0x80`. At the VEH hit, `rax = 0x4E6C62A3080`, so the
builder entry had `rcx = 0x4E6C62A3000`. The camera matrix is at
`rcx + 0x80 + 0x240`.

### Next experiment

Hook the builder **entry** at `module+0xEDEEF0`:

1. Save `base = rcx + 0x80` in a thread-local.
2. Test `[base+0x240]` for a camera-like matrix (orthonormal basis, non-zero).
3. At the call-site return (`+0xB2E1BC`), if the thread-local base is camera-like,
   apply the HMD delta to `[base+0x240]` and log `base`.
4. Filter out the other ~2400 calls per second: only the camera palette candidate
   gets the write.

If the entry matrix is uninitialized before the builder, mark the base by its
`rcx` range/shape instead (the palette buffer is a large committed block) and
verify with a one-shot guard.

## Camera control VERIFIED (2026-11-21, session 3)

The entry/return hook works. Live status in gameplay:

```
camera: status calls=98960 base=000002CDBC220080 readable=1 like=1
camera: status calls=99096 base=000002CDBC28C080 readable=1 like=1
```

Two camera-like bases alternate (double-buffered). Writing `camera_yaw.txt=10`
and targeting `0x2CDBC28C080` produced:

```
camera: applied yaw=10.00 to base=000002CDBC28C080 camera=000002CDBC28C2C0
```

Screenshots during/after show the whole view rotated (Jin moved left in frame)
and restored at yaw 0. This is usable camera injection for head tracking.

Live controls (next to the DLL):

- `camera_target.txt` — hex base address to modify.
- `camera_yaw.txt` — degrees; 0 disables.
- `camera_reset.txt` — clears the candidate list.

Open issue: the target base alternates between two buffers; the next hook
revision must apply the pose to both (or select dynamically) so every frame is
consistent.

## Next: hardware watch on the look-at target (2026-11-21, session 4)

Yaw/pitch written onto the palette camera at `module+0xB2E309` are ignored, and
writing `[rbx+0x98]+0xC0` crashed the game, so the view direction is produced
upstream from a look-at target. The page guard cannot see reads, so the probe
now has a hardware watch: `hw.trigger` arms DR0-DR3 on up to four data
addresses, resolves `rbx`/pointer expressions with `VirtualQuery`, and logs the
first unique RIPs with registers. Format, limits and the live procedure are in
[HW-WATCH.md](HW-WATCH.md); `tools/hw_watch_example.trigger` is ready to copy.

Candidate watch set for the next run:

```
rbx=caller            # object logged as "camera: caller rbx=..." every 2 s
[rbx+0x98]:8          # head of the camera-like matrix buffer
[rbx+0x98]+0xC0:8     # the entry that crashed when written
[rbx+0x20]:8          # candidate look-at target pointer A
[rbx+0x26]:8          # candidate look-at target pointer B
```

The hits for the last three slots name the code that consumes the target; hook
that code (or the field's writer) instead of the palette.

## Enemy targeting — health model CONFIRMED statically (2026-11-23)

String census + targeted xrefs (no full analysis; `tools/ghidra/XrefStrings.java`
scans RIP-relative LEA/MOV/CMP and data pointers, resolves functions via
`.pdata`). The exe carries ~1750 gameplay keyword strings: component names
(`CDamageArbiter`, `CCombatManager`, `CHealthMeter`), blackboard keys
(`TargetList`, `CurrentTarget`, `MeleeTarget`, `ENEMY_ROSTER`) and debug keys.

### The debug dump that gave the layout

`module+0x4E6740` (0x36A bytes) writes a damage-target debug record. Field
names and sources:

| key | source |
|---|---|
| `dmgadjhp` / `dmgadjblkp` | ints at record-B `+0x94` / `+0x98` (XOR-encoded) |
| `dmgtarget` / `dmgowner` | actor names via handle resolver `module+0x43BAC0` (`return [handle+8]`) |
| `dmgstepcurhp` | **float at actor `+0x1974`** (type gate below) |
| `dmgstepcurblkp` | actor `+0x1980` |
| `fKill` | `module+0x850460` lethal test |
| `dmgab` | actor `+0x9C8` -> 12-slot target ring (see below) |

### Health fields (build v1053.9.0623.1807)

- **actor `+0x1970` = max health (float), `+0x1974` = current health (float).**
- `module+0x69F3D0` = SetCurrentHealth: stores the new value, fires event `0x66`
  with (old, new), and pushes the value into the health-meter component reached
  via actor `+0xB8` (lookup `module+0x92D820`, meter setter `module+0xB36050`).
- `module+0x69F600` = SetMaxHealth: stores `+0x1970`, event `0x67`, clamps
  current health, meter setter `module+0xB36070`.
- `module+0x850460` = lethal test: damage record `+0x30` -> target actor;
  damage amount at record `+0x94` is XOR-decoded with the dword at
  `module+0x139D590`; kill when `0 < hp <= damage`.
- Actor type comes from **vtable `+0x20`**; combatants return **14..17**.
  A raw disp scan found 33 accesses to `+0x1974`; the only float store is
  `+0x69F3D0`, plus one imm32 init in the pawn constructor `+0x689840`.
- Pawn vtables (type getter `mov eax,14..17; ret` at vtable `+0x20`):
  `+0x112DBC0` (type 14, ctors `+0x689840` / `+0x68B3E0`), `+0x11728D0`
  (type 17, ctor `+0x823C80`), `+0x1202ED0` (type 15, ctors `+0x8DEA80` /
  `+0x8E0B50`). Unverified cluster: `+0x1295C98` / `+0x1295D58` / `+0x1295E18`.

### Targeting ring

From the debug dump: actor `+0x9C8` -> component with a 12-entry ring —
index at `+0x1668` (mod 12), count at `+0x166C`, entries stride `0x30` with a
qword at `+0x1688` (`-1` = empty) and an int at `+0x169C` (`0x7FFFFFFF` =
empty). This is the lock-on/target list the `dmgab` key formats.

### Name tokens (for later blackboard work)

The giant registrar `+0xE7060..+0x32ADE1` writes `{namePtr, 0, hash, -1}`
descriptors: `HEALTH_METER` -> `+0x18282D0`, `MELEE_TARGET` -> `+0x1851150`,
`ENEMY_ROSTER` -> `+0x18A3C20` and `+0x18A4060`. No direct code xrefs to the
descriptors were found (consumed via hash lookup, not by address). Component
pool registrar is `module+0x4D3950` (`CDamageResult` stride `0x210`,
`CDamageRec` `0x120`, `CCombatThreat` `0x40`).

### Opt-in probe: enemy_scan.txt

`src/game/EnemyScan.cpp` (namespace `tsv::enemy`, started from `probe::Start`).
Create `enemy_scan.txt` next to the DLL during gameplay; the file is consumed
and one bounded pass runs (1536 MB / 4 s / 300 k regions / 4 M object tests,
16 KB SEH-guarded chunks, `VirtualQuery` before every region, never writes):

1. Anchor = last eye pose (game cm). Sweep the private heap from the 1 TB arena.
2. Every qword pointing into the main image is an object start; keep it when
   `+0x1970/+0x1974` hold a plausible (max, current) float pair, or the vtable
   is a known pawn vtable (fallback: adjacent float-pair guess in the first
   0x2000 bytes).
3. Position = bone palette root (`+0x278`, or `+0x38` -> rig `+0x278`), same
   validation as the rig scan; keep actors within 30 m; `self=1` when a bone is
   within 60 cm of the head (Jin's own rig).
4. Log + write `enemy_scan_<tick>.txt`, then re-read every candidate after
   750 ms and mark `stable` / `changed` / `gone`.

Expected log lines:

```
enemy: watching enemy_scan.txt in <game dir>
enemy: scan anchor=(x,y,z) image=...
enemy: candidate obj=... vt=+0x112DBC0 known pos=(...) d=...cm hp=.../... blk=... hpoff=+0x1974 route=1 self=0 palette=...
enemy: pass regions=... bytes=...MB objects=... hpHits=... actors=... faults=... limited=... wrapped=... ...ms
enemy: recheck obj=... hp=...->... max=...->... d=...cm stable|changed|gone
enemy: wrote <game dir>\enemy_scan_<tick>.txt
```

Status: static confirmation only — the probe has not been run in-game yet.
Strongest lead for VR melee aiming: enemy world position from the palette root
(same structure the rig scan already validates for Jin) plus the `+0x1974`
health float for hit confirmation. A damage hook is not required: the game
applies its own damage when the virtual X attack connects.






