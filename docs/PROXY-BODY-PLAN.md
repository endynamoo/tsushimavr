# Skinned Proxy Body — Fallback Plan

> **Status (2026-12-10):** Historical fallback plan (2026-11). Not the path taken: the mod poses the game's own Jin, and no game-derived mesh may ship ([ASSET-PIPELINE.md](ASSET-PIPELINE.md)).

Status: **prototype complete, design only**. No game source was changed, no
process was restarted, nothing was deployed.

Companion prototype: [`tools/ik_prototype/skinned_proxy.py`](../tools/ik_prototype/skinned_proxy.py)
(standalone, NumPy + the reference solver in
[`two_bone_ik.py`](../tools/ik_prototype/two_bone_ik.py); no glTF library).
Foreground design: [`docs/IK-BODY-DESIGN.md`](IK-BODY-DESIGN.md).

Target use: when the game's 656-record bone palette cannot be written safely,
render Jin's extracted body as a **self-owned skinned proxy** driven by the
OpenXR poses. The proxy has its own skeleton, skinning palette, and IK; it does
not write, and does not need, the game's bone palette.

---

## 0. Verdict

The fallback is practical and small:

| Item | Result |
|---|---|
| Canonical skeleton | 656 joints, rebuilt from GLB skin 13 |
| Rest pose vs inverse bind | max translation error **0.000157 cm**, max rotation error **1.75e-6** |
| Headless body, LOD2310 | **2,392 vertices / 3,559 triangles**, 13 parts |
| Rest skinning error | max **0.000161 cm** (float noise) |
| Neutral IK pose | wrist error **2.8e-6 cm**, elbow 106°, bone-length drift **<1e-5 %** |
| Head/neck HMD pose | forward error **0.001°** at 20° spine + 25° head yaw |
| Untouched lower body | **0.000161 cm** (rest-skin noise; legs do not move) |
| Part-seam gap | **0.107 cm** neutral, **0.150 cm** crush at LOD2310; **0.347 cm** at full LOD1536 |
| Runtime asset | **220,410 bytes** `.bin` for body LOD2310 (+4.9 KB manifest) |
| Python end-to-end | ~8.7 ms/frame at LOD2310; C++ estimate **<0.3 ms** CPU skin |

The honest limitation is animation: **the GLB has no animation clips**. The
self-contained proxy is a rest-pose + IK mannequin. It can look correct from the
waist up (arms, shoulders, torso yaw), but the legs stay in rest unless a
read-only game feed or a procedural gait is added. That is the main decision
point in §9.

---

## 1. What the asset actually contains

`C:\Apps\_tools\hero_runtime_firstperson.glb` (6,034,724 bytes, glTF 2.0,
Blender 4.5.48 exporter) is not one body mesh with one skin. It is a set of
per-part armatures and meshes:

| Skin | Joints | Meshes | LODs | What it is |
|---:|---:|---:|---|---|
| 0 | 655 | 5 | 5 | torso |
| 1 | 655 | 5 | 5 | torso overlay / sash |
| 2 | 655 | 5 | 5 | lower legs |
| 3 | 655 | 5 | 5 | upper legs |
| 4 | 655 | 5 | 5 | outer arms (both sides, wrists out to ±83 cm) |
| 5 | 655 | 5 | 5 | shoulders / neck |
| 6–8 | 655 | 5 each | 5 | left upper arm / forearm / hand layers |
| 9–11 | 655 | 5 each | 5 | right upper arm / forearm / hand layers |
| 12 | 655 | 5 | 5 | feet |
| 13 | **656** | **30** (6 per LOD) | 5 | head / face / eyes / teeth / tongue / neck |

Key facts, all verified by the prototype:

1. **Skin 13 is the only connected skeleton.** Its 656 joints are
   `Bone_0 … Bone_655`, the hierarchy has exactly two roots (`Bone_0` and
   `neutral_bone`), and composing its rest TRS reproduces the shared inverse
   bind matrices to 0.000157 cm. Skins 0–12 point at duplicated per-part node
   trees that look fragmented (558 apparent roots for skin 0); **do not use
   their node hierarchies**. Their meshes are still usable because their
   `JOINTS_0` values index a per-skin list whose entry *k* is named `Bone_k`.
   Remap by name into the canonical skin-13 palette.
2. **The body is T-posed**, arms straight along ±Y, wrists at y ≈ ±71 cm and
   hands out to ±83 cm. The static `jin_body.obj` is A-posed and has no
   weights; do not mix the two rest poses.
3. **All mesh nodes are identity transforms.** The vertex positions are already
   in bind-world centimetres. The prototype asserts this; a non-identity mesh
   node would require the full `inverse(meshNodeWorld) * jointWorld * IBM`
   formula.
4. **There are no animation clips, no textures, and one material.** The GLB is
   rest geometry + skin weights only.
5. **LOD names are activation thresholds, not triangle counts.** LOD1536 is the
   densest and LOD8209 the coarsest:

| LOD | Body only | Head only | Body + head |
|---|---:|---:|---:|
| 1536 | 10,203 v / 17,882 t | 20,489 v / 37,365 t | 30,692 v / 55,247 t |
| 2310 | 2,392 v / 3,559 t | 4,710 v / 7,400 t | 7,102 v / 10,959 t |
| 3337 | 1,128 v / 1,413 t | 2,114 v / 2,955 t | 3,242 v / 4,368 t |
| 4365 | 738 v / 836 t | 1,374 v / 1,767 t | 2,112 v / 2,603 t |
| 8209 | 433 v / 412 t | 774 v / 875 t | 1,207 v / 1,287 t |

The prototype defaults to **body only, LOD2310**. That is the headless body:
the face/head is intentionally omitted for first person, so the camera never
sits inside a head mesh. The visible outer neck is part of skin 13's head mesh,
not a separate body part; the body set ends at the shoulder opening, like the
static `jin_body.obj`. Skin 13 also has an inner neck/throat submesh (769 v at
LOD2310) that sits inside the head shell — it is not the outer neck, so the
prototype does not include it. Use `--part all` for mirrors, photo mode, and
visual validation.

Rest measurements used by the IK (cm):

```
left upper arm  29.180    left forearm  24.080
right upper arm 29.180    right forearm 24.080
hips z         100.65     head z        165.87
shoulder z     147.02     wrist reach   53.26
```

### 1.1 Relation to the live palette

This prototype is deliberately **palette-independent**: it owns its 656-joint
skeleton and never indexes the game's 655-entry palette. A separate live-dump
analysis on this machine (`docs/BONE-MAP.md`, generated 2026-11-21 by
`tools/map_glb_to_palette.py`) reports that the live palette is ordered like GLB
skin 13 joints 0..654: 634 of 654 parent edges reproduce the rest length within
0.5 cm, all 25 primary skeleton edges within 0.46 cm, and the arm chain is
498→499→505→513 / 545→546→553→561. The remaining ambiguities are coincident
zero-length twist bones (499/500, 505/506, 511–514 and mirror), not an order
difference; side labels still need the controller-to-ear test.

That evidence makes the optional **read-only per-bone shadow feed** plausible,
but the proxy does not depend on it. Ship the proxy on its own skeleton first;
only add the shadow feed after accepting the live-map evidence and re-running
the side test. If the evidence is rejected, the proxy still works with a
character-root anchor and the static lower body.

---

## 2. Pipeline

```
OFFLINE (tools/ik_prototype/skinned_proxy.py --export-runtime)
  GLB JSON + BIN
    -> canonical skeleton from skin 13 (parents, rest TRS, IBM)
    -> per-skin meshes for one LOD, remap JOINTS_0 by Bone name
    -> merge into one indexed mesh + part table
    -> proxy_body.bin + proxy_body.json (validated readback)

RUNTIME (once per game frame, before the eye loop)
  XR snapshot (HMD + grips, latched once)
    -> body anchor (character root, or HMD fallback)
    -> proxy pose = rest
       optional: read-only shadow of game root/hips (never the palette write)
    -> spine yaw  (<= 30 deg, low-pass)
    -> neck/head  (HMD orientation, cone-clamped)
    -> two-bone arm IK (per side; wrist target + pole)
    -> compose 656 world matrices (rotations only; rest T/S)
    -> skin matrices (column-vector: world * inverseBind;
                      row-vector upload: transpose, i.e. inverseBind * world)
    -> CPU skin positions + normals (4 weights)
    -> upload to MeshRenderer (phase 1: triangle soup + NDC;
       phase 2: indexed vertices + bone buffer + world-space VS)

RENDER
  existing off-center projection, same eye as the game copy
```

Frame rules copied from the main design:

- Latch XR poses once per game frame; never read controller atomics inside the
  solve.
- Apply IK once per skeleton per frame; dedupe by `(frameId, sourcePointer)`.
- Compute the proxy pose and skinning **once per frame**; both eyes draw the
  same body matrices. Only the view/projection differs per eye.
- Fade in 0.20 s, out 0.15 s. At weight 0 draw **nothing** (never the T-pose).
- Cutscene/menu/photo/finisher/climb/death/horse/swim → weight 0.
- If tracking is stale >50 ms, hold 250 ms, then fade.

---

## 3. Exact data to extract

From the GLB, only these fields are needed:

**Skeleton (skin 13):**

```
skins[13].joints[656]                 node indices -> names Bone_0..Bone_655
node.children                         parent table (canonical tree only)
node.translation / rotation / scale   rest local TRS
skins[13].inverseBindMatrices         accessor 656 x MAT4 (glTF column-major)
```

**Mesh (one LOD, selected skins):**

```
mesh.primitives[0].attributes.POSITION   VEC3 f32, bind-world cm
mesh.primitives[0].attributes.NORMAL     VEC3 f32
mesh.primitives[0].attributes.JOINTS_0   VEC4 u8/u16, per-skin index
mesh.primitives[0].attributes.WEIGHTS_0  VEC4 f32, sums 1.0
mesh.primitives[0].indices               SCALAR u16/u32, triangle list
```

`JOINTS_0` index *k* maps to canonical palette index parsed from the joint
node's name (`Bone_<k>`); `neutral_bone` maps to 655. The prototype verifies
every skin follows this naming and that every remapped index is < 656. This
asset has exactly four influences per vertex; if a re-export adds
`JOINTS_1`/`WEIGHTS_1`, compact to the top four and renormalize at build time,
because the runtime vertex struct is fixed at four.

**Do not extract:**

- The node hierarchies of skins 0–12 (fragmented; names/palette indices are the
  only useful part).
- Face bones 19–483, finger bones 516–537/564–585, and weapon sockets 645–654
  do not need pose data, but **keep them in the palette**: the body mesh has
  weights on a subset of finger bones (516–535 / 564–583) and the head uses 483
  face/neck joints. Leave them at rest; the hand then follows the wrist as a
  rigid unit, which is the intended first pass.
- Materials/textures/LODs other than the selected one.
- Raw `jin_body.obj` weights: it has none, and its A-pose differs from the GLB
  T-pose. Weight transfer would need a pose alignment first; not worth it.

**Runtime asset manifest:**

- bone map (role → palette index),
- rest arm lengths,
- part table (skin, first index, count, name hash),
- source LOD and counts,
- SHA-256 and matrix convention.

---

## 4. Runtime data model

The exporter writes little-endian DirectXMath-friendly data. Matrices are
**row-vector**: translation in row 3, and `v' = v * M`. This is the convention
used by `XMMatrixMultiply`, `XMVector3TransformCoord`, and the existing
DirectX code. The Python prototype transposes its column-vector matrices on
export; the readback test verifies `ibmRow * worldRow == identity` at rest,
compares a deliberately posed non-root joint against the column-vector
reference (`posed_skin_order_error == 0`), and rebuilds the left arm chain from
the binary's local TRS with `localRow * parentRow` (`compose_order_error`).
A swapped multiply order fails those checks even though the rest matrices
nearly commute.

### 4.1 File layout (`.bin`)

```
Header 64 bytes
  char     magic[8]        "JINPROXY"
  uint32   version         1
  uint32   headerBytes     64
  uint32   jointCount      656
  uint32   vertexCount
  uint32   indexCount      (indices, not triangles)
  uint32   partCount
  uint32   flags           bit0 u16 indices, bit1 normals,
                           bit2 no head/face mesh (neck allowed)
  uint32   lod             1536/2310/3337/4365/8209
  uint32   indexBytes      2 or 4
  uint32   reserved
  uint8    pad[16]

Bone[656] 128 bytes each
  int32    parent
  int32    pad0[3]
  float    restT[3]; float pad1
  float    restQ[4]        x,y,z,w
  float    restS[3]; float pad2
  float    inverseBind[16] row-vector, translation row 3

Part[partCount] 16 bytes each
  uint32   firstIndex
  uint32   indexCount
  uint32   skin
  uint32   nameHash

Vertex[vertexCount] 48 bytes each
  float    position[3]
  float    normal[3]
  uint16   joints[4]
  float    weights[4]

Index[indexCount] uint16 or uint32
```

Body LOD2310 is 220,410 bytes:
`64 + 656*128 + 13*16 + 2392*48 + 10677*2`.

UVs and vertex colors are intentionally dropped; the debug path is
flat-shaded. A textured Phase 2 would extend `ProxyVertex` by 8 bytes (one
`float2` UV) and update the stride to 56.

### 4.2 C++ structures

```cpp
#pragma pack(push, 1)
struct ProxyHeader {
    char     magic[8];        // "JINPROXY"
    uint32_t version, headerBytes;
    uint32_t jointCount, vertexCount, indexCount, partCount;
    uint32_t flags, lod, indexBytes, reserved;
    uint8_t  pad[16];
};
struct ProxyBone {
    int32_t parent;
    int32_t pad0[3];
    float   restT[3]; float pad1;
    float   restQ[4];           // x,y,z,w
    float   restS[3]; float pad2;
    float   inverseBind[16];    // row-vector
};
struct ProxyPart {
    uint32_t firstIndex, indexCount, skin, nameHash;
};
struct ProxyVertex {
    float    position[3];
    float    normal[3];
    uint16_t joints[4];
    float    weights[4];
};
#pragma pack(pop)
static_assert(sizeof(ProxyHeader) == 64);
static_assert(sizeof(ProxyBone) == 128);
static_assert(sizeof(ProxyPart) == 16);
static_assert(sizeof(ProxyVertex) == 48);
```

Loader checks, all fail-closed:

- magic/version/header size;
- `jointCount <= 1024`, `partCount <= 64`;
- `vertexCount < 65535` when the u16-index flag is set;
- expected file size = header + bones + parts + vertices + indices;
- parent index in `[-1, jointCount)`;
- weight sums within 1e-3 of 1;
- rest skin matrix `inverseBind * world` (row-vector) close to identity for the
  first few joints;
- SHA-256 matches the manifest.

### 4.3 Runtime pose

```cpp
struct ProxySkeleton {
    uint32_t jointCount;                    // 656
    int32_t  parent[656];
    XMFLOAT3 restT[656];
    XMFLOAT4 restQ[656];
    XMFLOAT3 restS[656];
    XMFLOAT4X4 inverseBind[656];            // row-vector
    uint32_t order[656];                    // topological order
};

struct ProxyPose {
    XMFLOAT4   localQ[656];                 // only rotations are animated
    XMFLOAT4X4 world[656];
    XMFLOAT4X4 skin[656];
    uint32_t   frameId;
};
```

Only the controlled bones (spine, neck, head, clavicle/upper/forearm/hand) are
written. Everything else, including the finger and face bones that some body
vertices are weighted to, stays at rest local rotation. That keeps the hand
rigid relative to the wrist and the face rigid relative to the head.

```cpp
struct ProxyInput {
    XrPosef  hmd;                           // stage space, metres; Cm() before use
    XrPosef  grip[2];                       // stage space, metres; Cm() before use
    bool     gripValid[2];
    XMFLOAT4X4 stageToBody;                 // rigid, cm (root <- stage)
    XMFLOAT4X4 bodyToWorld;                 // rigid, cm (world <- body)
    const ProxyTRS* gameTrs;                // optional read-only 656 records
    float    dt;
    float    weight;                        // 0..1
    bool     shadowFeedValid;               // optional read-only game pose
};
```

`ProxyTRS` is the game's 0x30 record shape (`float4 q; float4 p; float4 s;`);
the shadow feed reads it, never writes it.

Sizes: `656*64 = 41,984` bytes per `world`/`skin` array; `656*16 = 10,496`
bytes for `localQ`. The body asset plus runtime state is ~400 KB, dominated by
the 656 matrices, not the mesh. The body-only mesh uses 68 of the 656 joints;
compacting those would save ~75 KB but complicate the `--part all` mirror path,
so keep the full canonical palette.

Composition (row-vector):

```cpp
// world[j] = local * parentWorld
XMMATRIX local = XMMatrixScaling(s.x, s.y, s.z)
               * XMMatrixRotationQuaternion(XMLoadFloat4(&q))
               * XMMatrixTranslation(t.x, t.y, t.z);
XMStoreFloat4x4(&world[j],
    XMMatrixMultiply(local, XMLoadFloat4x4(&world[parent[j]])));
```

Skin matrix (row-vector; this is the transpose of `world * inverseBind`):

```cpp
XMStoreFloat4x4(&skin[j],
    XMMatrixMultiply(XMLoadFloat4x4(&inverseBind[j]),
                     XMLoadFloat4x4(&world[j])));
```

CPU vertex skinning:

```cpp
XMVECTOR p = XMLoadFloat3(&v.position);
XMVECTOR n = XMLoadFloat3(&v.normal);
XMVECTOR sp = XMVectorZero();
XMVECTOR sn = XMVectorZero();
for (int c = 0; c < 4; ++c) {
    float w = v.weights[c];
    if (w <= 0.0f) continue;
    XMMATRIX M = XMLoadFloat4x4(&skin[v.joints[c]]);
    sp += w * XMVector3TransformCoord(p, M);
    // Column-vector normal matrix: transpose(inverse(M3)).
    // Row-vector equivalent: n * inverse(M3).
    sn += w * XMVector3TransformNormal(n, XMMatrixInverse(nullptr, M));
}
```

The normal path is only needed if the proxy is lit; a flat-shaded debug path
can use the face normal after skinning and skip it.

---

## 5. Per-frame algorithm (C++ pseudocode)

```cpp
bool ProxyBody::Update(const ProxyInput& in) {
    if (!ready_ || in.weight <= 0.0f) return false;

    pose_.ResetToRest();                       // localQ = restQ
    if (in.shadowFeedValid)                    // optional, read-only
        pose_.CopyGameLocals(in.gameTrs);      // only after index proof

    // 1. Torso yaw: hips..chest, cumulative, <=30 deg.
    const float yaw = Clamp(LowPass(in.hmdYawBody, 150ms), -30, 30);
    ApplySpineYaw(pose_, yaw * in.weight);

    // 2. Neck/head: absolute HMD orientation, cone-clamped, 360 deg/s.
    ApplyNeckHead(pose_, in.hmdQBody, yaw, 70, 50, in.weight);

    // 3. Arms: solve in body space, then write upper/forearm world rotations.
    for (int side = 0; side < 2; ++side) {
        if (!in.gripValid[side]) { FadeArm(side, in.dt); continue; }
        Vec3 wrist  = MapGripToWrist(in.grip[side]);   // stage -> body cm
        Vec3 pole   = StablePole(side, pose_);
        SolveArm(pose_, side, wrist, pole, in.weight); // two_bone_ik math
    }

    // 4. Compose and skin.
    pose_.ComposeWorld(skeleton_);              // rest T/S, animated Q
    pose_.BuildSkinMatrices(skeleton_);
    SkinVertices(mesh_, pose_.skin, outPositions_, outNormals_);

    // 5. Upload. Phase 1: project to NDC triangle soup, reuse MeshRenderer.
    //    Phase 2: indexed VB + StructuredBuffer<float4x4> bone buffer.
    return true;
}
```

`SolveArm` is exactly the math already validated in
`tools/ik_prototype/two_bone_ik.py` and `docs/IK-BODY-DESIGN.md` §6:

- `L1`, `L2` from the live pose; reject >2 % drift.
- `d` clamped to `[max(0.12(L1+L2), |L1-L2|+0.5), 0.995(L1+L2)]`.
- Interior elbow angle clamped to `[8°, 172°]` by construction.
- Elbow pole projected onto the plane perpendicular to `S→T`; fallback world
  up; never NaN.
- Frame matching, not Euler decomposition: `match_arm_bone` maps the current
  bone direction and hinge hint to the solved direction and elbow plane.

Elbow pole: prefer the previous/rest elbow direction projected perpendicular to
`S→T`, low-passed; fall back to body down/out. Do not use the HMD up vector as
the pole — it flips when the player looks up and the elbows snap.

Clavicle assist is optional and not in the prototype: rotate 498/545 by at most
12° toward the wrist when the target is near the reach limit, then re-evaluate
`S` before solving. Leave it off until the fixed-clavicle version is validated.

The prototype's `apply_arm_ik()` is the line-by-line reference.

### 5.1 Mapping the XR poses to body space

OpenXR LOCAL/STAGE is right-handed, metres, `+X` right, `+Y` up, `-Z` forward.
The body asset is right-handed, centimetres, `+X` forward, `+Y` left, `+Z` up.

At calibration, build the body frame from the character root (preferred):

```
fwd  = normalize(horizontal(root.forward))      // world
left = normalize(cross(up, fwd))                // up = (0,1,0)
up   = (0,1,0)
bodyToWorld rows = { fwd, left, up, origin }    // origin = root ground point, cm
```

Then, in row-vector order (DirectXMath, `v' = v * M`), convert the XR poses to
centimetres **first** (`Cm()` scales the translation by 100; rotations are
unchanged). `stageToBody` and `bodyToWorld` are rigid transforms in
centimetres; the renderer's 0.01 m/cm conversion is separate:

```
p_stage_cm = Cm(p_stage)                     // metres -> cm
p_body     = p_stage_cm * stageToBody        // calibration constant
p_world_cm = p_body * bodyToWorld            // per frame

grip_cm    = Cm(gripPose)                    // stage cm
wristStage = wristOffsetLocal * grip_cm      // both cm
wristBody  = wristStage * stageToBody        // cm, for the IK
```

`stageToBody` is the calibration constant from `docs/IK-BODY-DESIGN.md` §5.1
(`T_root_stage`); do not re-derive it from the HMD each frame. Do not mix a
metres-space pose with a centimetres-space offset: convert once, at the latch.

If the character root is unavailable, use the HMD horizontal position and a
**low-passed** yaw as the body frame, and log `proxy: anchor=head`. The origin
is the HMD projected onto the stage floor; align the body's rest head height
(165.87 cm) to the calibrated eye height at the neutral pose. Crouch is not
tracked in Phase 1 — the body stays standing while the camera drops — so gate
this mode to standing free roam or add a procedural knee bend. This is the
debug fallback; it makes the body follow head turns, which is acceptable for a
first-person debug overlay but is the classic hand-swing artifact in a mirror.
Do not ship it as default.

HMD orientation in body space: `qBody = conj(qBodyToWorld) * qHmdWorld`, then
yaw/pitch/roll around body axes `+Z/+Y/+X`. The prototype's `apply_head()`
takes exactly these body-axis angles.

Optional shadow feed: copy **only** the 656 local quaternions from the game's
`0x30` TRS array into `localQ`; keep the proxy's rest translations and scales so
its bone lengths stay fixed. Never write the game array. Copying positions or
scales is unnecessary and would introduce drift if the game pose is scaled.

### 5.2 Headless body and the neck hole

The body-only proxy ends at the shoulders/neck (z ≈ 153.4 cm). From the eye at
z ≈ 165.9 cm, the opening is below and behind the camera; looking down more
than ~55° can expose the inside of the torso/neck shell. The visible outer neck
is part of skin 13's large head submesh (z 142.5–180.9 cm at LOD2310), not a
separate body part; the small skin-13 submesh with max z < 166 cm is an inner
throat/neck detail that sits **inside** the head shell, so including it alone
does not reconstruct a visible neck.

Options, in order of risk:

1. **Leave the body headless** (default). The static `jin_body.obj` also stops
   at z ≈ 155 cm, so this matches the existing first-person body extent. In
   normal forward view the opening is behind/below the camera.
2. **Cap the body-only opening** with an 8-triangle fan weighted like the
   surrounding top-ring vertices. At z ≈ 153 that ring is dominated by the
   clavicle 498/545 and their twist children (500/501/547/548); chest 10
   contributes a little. Sample the nearest ring vertices and copy their
   dominant weights, not the neck bones 17/18.
3. **Cut the outer head mesh below the jaw** (z ≈ 158–160), keep that neck
   shell, and cap the cut. This is an offline mesh edit and is the only option
   that gives a visible outer neck without the head; it is not in the prototype.
4. **Use `--part all` for mirrors/photo mode.** The whole head is correct when
   another camera views the body; it is not the first-person set.

The prototype does not generate a cap or a neck cut. The body-only set is the
minimal test asset; the cap/cut are integration-time mesh work.

### 5.3 T-pose guard

At weight 0, draw nothing. The body's rest pose is a T-pose; showing it for one
frame is a visible pop and is not the A-pose the player expects. On startup,
initialize the arm targets to a neutral arms-down/forward pose and fade in from
weight 0 only after the first valid grip pose. If grips are unavailable, keep
the proxy hidden and leave the existing static body/overlay in place.

---

## 6. Uploading to the existing MeshRenderer

The current `src/game/MeshRenderer.cpp` is a static OBJ path:

- `LoadObj()` builds a triangle soup (3 vertices per triangle) with position +
  face normal, in cm.
- `Initialize()` creates an upload-heap vertex buffer and a flat-shaded PSO
  (depth **disabled**, cull none).
- `Draw()` maps each vertex from body cm to the latched body origin, projects it
  to NDC with the eye's off-center frustum, writes the NDC positions into the
  mapped vertex buffer, and draws `DrawInstanced(vertexCount, 1, 0, 0)`.
- It is only called when `DebugOverlay()` is true.

### Phase 1 — reuse MeshRenderer as-is (recommended first integration)

1. Replace `LoadObj(jin_body.obj)` with `ProxyBody::Load(proxy_body.bin)`.
2. After the proxy skins a frame in body space, expand it to the existing
   triangle-soup layout (3 vertices per triangle, body-space cm positions and
   face normals) and hand it to MeshRenderer through a new
   `SetDynamicVertices()`. The existing `Draw()` keeps its body→NDC projection,
   anchor, depth/NDC culling, and PSO — one projection implementation, smallest
   diff.
3. Allocate the upload buffer for the chosen LOD:
   - LOD2310: 3,559 tris → 10,677 render vertices → 256,248 bytes at 24 B each.
   - LOD3337: 1,413 tris → 4,239 vertices → 101,736 bytes.
   - LOD1536: 17,882 tris → 53,646 vertices → 1,287,504 bytes (avoid per-frame
     upload at this LOD unless measured).
   The current OBJ path allocates 72,324 render vertices (24,108 triangles), so
   LOD2310 and LOD1536 both fit without reallocating; reallocate only if a
   higher-detail asset is added.
4. Keep the same root signature and PSO. No shader change.
5. Add an anchor parameter to `Draw()` (body origin + yaw, or a full
   `XMFLOAT4X4` bodyToWorld) so the body can sit under the player instead of
   1.2 m in front of the first head pose.
6. Lower the 0.10 m near-cull to the projection near plane (0.05 m); a
   first-person neck/shoulder can be within 10 cm of the eye and would
   otherwise vanish. Keep the |NDC| < 2.5 bound.

This gets a correct skinned silhouette in both eyes with the smallest diff. It
is still an NDC debug overlay: no depth, no world-space lighting, no occlusion.

### Phase 2 — indexed + bone buffer (production)

- Add a `SkinnedBodyRenderer` (or a flag inside `MeshRenderer`) with:
  - static index/vertex buffers (48 B/vertex, u16 indices),
  - a root signature with a `StructuredBuffer<float4x4> bones` SRV (656 × 64 B
    = 42 KB uploaded per frame) and a small constant buffer,
  - a VS that does the 4-weight blend and a world-space transform,
  - the same off-center projection as the game copy,
  - an optional depth buffer for self-occlusion.
- Upload only the 656 skin matrices; the mesh is static. This is 42 KB/frame
  instead of 0.25–1.3 MB.
- Draw indexed (`DrawIndexedInstanced`), 3,559 triangles at LOD2310.

Phase 2 is the shipping path. Phase 1 is the validation path and the rollback.

### Depth and occlusion

The existing PSO has `DepthEnable = FALSE`. That is acceptable for a debug
overlay but wrong for a body: an arm behind the torso draws on top, and the
body draws through world geometry. Before calling the proxy "shipping":

- give the overlay pass a depth-stencil target (or copy the game depth), and
- render the proxy with depth test/write on.

Until then, use the proxy for A/B validation, photo mode, and mirrors, not as
the default first-person body. This is the same limitation called out in
`docs/IK-BODY-DESIGN.md` §8.4.

---

## 7. Integration steps (smallest safe slices)

1. **Asset build (offline).**
   `python tools/ik_prototype/skinned_proxy.py --lod 2310 --part body --export-runtime <exeDir>\proxy_body`
   Ship `proxy_body.bin` + `proxy_body.json`. The tool verifies counts, IBM
   round-trip, and readback before returning. Add the neck cap as a mesh edit
   if the first-person down-look shows the opening (see §5.2).
2. **Loader only.** Add `src/game/ProxyBody.{h,cpp}`. Load, validate, compose
   the rest pose, skin once, log counts. No render, no hook.
3. **Rest render.** Feed the skinned rest mesh into `mesh::Draw` in debug
   overlay. The body is in T-pose; verify it matches the GLB in a mesh viewer
   and that the rest skin error is ~0.
4. **One arm, static.** Copy the neutral pose (no XR), solve the left arm only
   with a hard-coded target. Verify wrist/elbow and that the rest of the body
   is bit-identical.
5. **Both arms, live grips.** Map `grip → wrist` with the placeholder offset,
   fade in, run reach/fold. Verify hand error and clamps.
6. **Head / neck.** Add the HMD orientation, neck ladder, cone clamps.
7. **Torso yaw.** Add the low-passed spine yaw; verify legs do not move.
8. **Anchor.** Move from the 1.2 m debug anchor to the character root (or the
   low-passed HMD fallback), test turn/room-scale.
9. **Gating.** Cutscene/menu/photo/finisher/climb/death/horse/swim → weight 0;
   never draw the T-pose.
10. **Phase 2 renderer.** Indexed + bone buffer + depth. Only after Phase 1 is
    visually correct.
11. **Optional shadow feed.** Read-only game TRS/root; only after the bone-index
    evidence in `docs/IK-BODY-DESIGN.md` §12 and `docs/BONE-MAP.md`, plus the
    side/socket tests and a rest-world check (every game joint within 0.5 cm of
    the proxy's rest world). If rejected, keep the root-only feed and the
    procedural/idle lower body.

Config keys (polled, missing = defaults):

```
proxy_body.txt            0/1 master switch
proxy_body_part.txt       body|all (default body)
proxy_body_lod.txt        2310|3337|4365|8209
proxy_body_anchor.txt     root|head (default root)
proxy_body_weight.txt     optional manual 0..1
proxy_body_debug.txt      0/1 draw bones/targets
proxy_body_side_swap.txt  0/1 swap provisional left/right
proxy_body_neck_cap.txt   0/1 draw the cap
```

---

## 8. Validation metrics

The prototype's `--self-test` gates these (body LOD2310, four synthetic arm
targets: neutral, reach, fold, crush; 20° spine yaw, 25°/8°/3° head):

| Metric | Formula | Prototype result | Gate |
|---|---|---|---|
| `rest_skin_max` | max ‖skin(v) − v‖ at rest | 0.000161 cm | < 0.01 cm |
| `hand_error` | ‖wrist − target‖, reachable | 2.8e-6 cm | < 0.05 cm |
| `reach_error` | ‖wrist − clamped target‖ | < 1e-5 cm | < 0.01 cm |
| `upper_axis_error` | angle(solved upper, target) | 3e-6° | < 0.5° |
| `forearm_axis_error` | angle(solved forearm, target) | 3e-6° | < 0.5° |
| `length_drift` | per-frame bone length change | < 1e-5 % | < 0.1 % |
| `head_forward_error` | actual vs expected HMD forward | 0.001° | < 0.5° |
| `untouched_lower_body` | max leg/root vertex displacement | 0.000161 cm | < 1e-3 cm |
| `seam_gap_max` | duplicate-vertex distance after pose | 0.107 cm neutral / 0.150 crush | < 0.5 cm |
| `area_ratio_p01/p99` | posed/rest triangle area | 0.322 / 1.489 | 0.2 / 5.0 |
| `clamp_cm` (crush) | target distance pulled to `dMin` | 2.65 cm | > 0, no NaN |
| `elbow_interior` (crush) | interior angle at full fold | 8.35° | >= 8° |
| `degenerate_triangles` | rest-good triangles that collapse | 0 | 0 |
| `nan` | non-finite positions/normals | 0 | 0 |
| `solve_time` | C++ solve | (Python 8.7 ms) | < 0.3 ms CPU |

Full LOD1536 (body + head) also passes: 30,692 v / 55,247 t, rest skin
0.000161 cm, seam 0.347 cm, 0 degenerate. Head-only LOD2310: rest skin
0.000032 cm, head displacement 10.02 cm for the 25°/8°/3° test.

The crush case puts the wrist target 3.7 cm from the shoulder. The solver pulls
it to `dMin = 6.39 cm`, the interior elbow angle is 8.35° (a 171.7° bend), the
hand error is 2.65 cm, and there is no NaN or length drift. That exercises the
same clamp the two-bone unit tests cover, but through the full proxy pose and
skinning path.

In-game acceptance gates:

- **G1 math:** prototype `--self-test` passes; no NaN; clamps respected.
- **G2 load:** binary readback matches; rest skin matches the GLB; no T-pose at
  weight 0.
- **G3 arms:** 10 cm controller move → 10 cm hand move (within 1 cm); reach and
  fold do not pop.
- **G4 head:** head yaw error < 5°, head offset 6–14 cm, neck does not fold.
- **G5 anchor:** turn/room-scale does not detach the arms; log `anchor`.
- **G6 gating:** cutscene/menu/photo → no body draw; weight 0 screenshot diff 0
  relative to the static body state.
- **G7 soak:** 30 minutes; no drift, memory flat, solve < 0.3 ms.

C++ log line (1 Hz), mirroring the main design:

```
proxy: lod=2310 verts=2392 tris=3559 w=1.00 anchor=root
       handL=0.0cm handR=0.0cm elbow=74/74 headErr=0.0
       skin=0.08ms upload=148KB seam=0.11cm nan=0
```

---

## 9. Risks and mitigations

| # | Risk | Severity | Mitigation |
|---:|---|---|---|
| 1 | **No animation in the GLB** — lower body is static | High | Read-only root/hips or game TRS feed; procedural gait; or ship only the upper-body proxy and keep the existing lower-body path |
| 2 | **T-pose rest** — one frame of T-pose looks broken | High | Never draw at weight 0; initialize arms to a neutral down/forward pose; fade in after grips are valid |
| 3 | **Headless neck hole** visible when looking down | Medium | Cap the opening with the top-ring weights (clavicle/chest, not 17/18); or cut the outer head mesh below the jaw; or use `--part all` for mirrors |
| 4 | **Part seams** — split meshes, different weights | Medium | Offline weld by position, average weights; measured 0.107 cm neutral / 0.150 cm crush at LOD2310, 0.347 cm full |
| 5 | **Shoulder/elbow LBS collapse** | Medium | Area p01 0.32 at 106° bend; limit elbow bend, smooth weights, or dual-quaternion skinning for the shoulder |
| 6 | **No depth buffer** — arms draw through torso/world | High for visuals | Phase 1 is debug/photo only; Phase 2 adds DSV or depth copy |
| 7 | **Game palette order** | None for proxy-only; medium for per-bone shadow feed | Proxy owns its palette. Live evidence (`docs/BONE-MAP.md`) supports identity mapping; still re-run the side/socket tests before per-bone mirroring |
| 8 | **Head-anchored fallback swings arms** | Medium | Prefer character root; low-pass yaw; log `anchor=head`; never ship as default |
| 9 | **cm vs m / axis convention** | Medium | One `bodyToWorld` matrix; calibrate arm lengths 29.18/24.08 and hips→head 65.2 cm |
| 10 | **Hand orientation not solved** | Medium | Prototype leaves hand local at rest and fingers at rest; add grip→hand calibration (`docs/IK-BODY-DESIGN.md` §5.2) and an optional static finger curl |
| 11 | **Multiple clothing/armor layers z-fight** | Medium | Draw in part order or enable depth; validate in mirror mode |
| 12 | **Upload cost at LOD1536** | Low | Ship LOD2310/3337; Phase 2 uploads only 42 KB of matrices |
| 13 | **Game updates** | Medium | Proxy asset and loader are versioned; root/TRS read offsets are build-pinned; fail closed |
| 14 | **Asset redistribution** | Low | Extracted game geometry; local/personal build only |

The decisive risk is #1. If a convincing lower body is required, the proxy must
either (a) read the game's animated pose read-only, or (b) implement a
procedural gait. Neither is required for the first arm/head validation.

---

## 10. Open questions

1. **Character root source.** Where is the world-space root/hips transform
   exposed without touching the palette? `CameraProbe.cpp` has the rig scan and
   the transform-job probe; `docs/IK-BODY-DESIGN.md` §12 defines the proof, and
   `docs/BONE-MAP.md` now reports identity mapping from the live palette.
2. **Does the game already render first-person arms/body?** If so, the proxy
   must replace, not overlay, the existing first-person mesh; otherwise there
   will be doubled arms.
3. **Anchor policy.** Root/hips is preferred. If unavailable, is a low-passed
   HMD yaw acceptable for standing free roam only?
4. **LOD choice.** LOD2310 is 3,559 tris; LOD3337 is 1,413. Pick after measuring
   fill/overdraw in the headset.
5. **Neck cap ownership.** Offline mesh edit vs runtime fan. Offline is simpler
   and keeps the renderer data-only.
6. **Depth.** Can the overlay pass get a DSV without disturbing the game copy?
   If not, the proxy remains a debug/mirror feature.
7. **Shadow feed.** `docs/BONE-MAP.md` reports identity mapping for the live
   palette; treat it as evidence, not a proof of side labels. Do not map game
   bone *k* to proxy bone *k* until the ear test and socket tests pass.

---

## Appendix A — prototype commands and results

```powershell
# math / skinning self-test, body LOD2310, four arm poses
python tools/ik_prototype/skinned_proxy.py --self-test --all-cases

# full body + head, highest detail (slow in Python; use for validation only)
python tools/ik_prototype/skinned_proxy.py --part all --lod 1536 --all-cases

# export the runtime asset and manifest (220,410 bytes for body LOD2310)
python tools/ik_prototype/skinned_proxy.py --lod 2310 --part body `
    --export-runtime tools/ik_prototype/out/proxy_body_lod2310 `
    --json tools/ik_prototype/out/metrics_body_lod2310.json

# posed OBJ for Blender inspection
python tools/ik_prototype/skinned_proxy.py --lod 2310 --part body `
    --export-obj tools/ik_prototype/out/pose_neutral.obj

# list skins and LODs
python tools/ik_prototype/skinned_proxy.py --list
```

The exported `.bin` is ignored by `.gitignore` (`*.bin`, `out/`); the plan and
the tool are the tracked artifacts.

Example output (body LOD2310, neutral):

```
proxy mesh: LOD2310 parts=13 verts=2392 tris=3559 weight_sum=[1.000000,1.000000]
canonical skeleton: 656 joints, rest/bind max err=0.000157 cm
rest skin: max=0.000161 cm mean=0.000055 cm p99=0.000160 cm nan=0
left  reach=32.37 cm elbow=105.8 deg clamp=0.00 cm hand_err=0.0000 cm ...
right reach=32.31 cm elbow=106.0 deg clamp=0.00 cm hand_err=0.0000 cm ...
head forward error: 0.001 deg
untouched lower body max=0.000161 cm seam_gap max=0.1065 cm
SELF-TEST PASSED
```

## Appendix B — part and LOD reference

Body parts (skins 0–12), rest bounding boxes in cm, LOD8209 counts:

```
skin  name              bbox min                 bbox max               verts  tris
 0    torso             (-13.81, -20.09,  93.26)  ( 16.76,  19.98, 151.04)  39    48
 1    torso_overlay     (  9.42, -11.25, 109.95)  ( 14.72,  11.80, 144.42)  11    10
 2    lower_legs        ( -7.55, -23.70,  18.50)  (  7.59,  23.27,  47.23)  23    23
 3    upper_legs        (-11.16, -19.77,  43.76)  ( 16.53,  19.63, 104.26)  57    66
 4    arms_outer        ( -7.21, -82.44, 142.47)  (  4.53,  82.89, 150.89)  99    83
 5    shoulders_neck    (-12.52, -28.72, 132.20)  (  7.90,  27.53, 154.96)  25    21
 6    left_upper_arm    ( -8.88,  24.66, 140.32)  (  4.31,  41.20, 152.70)  12    10
 7    left_forearm      ( -9.22,  39.25, 141.94)  (  1.31,  62.17, 152.14)  17    19
 8    left_hand         ( -9.54,  47.08, 142.10)  (  1.14,  62.19, 152.45)  11    10
 9    right_upper_arm   ( -9.25, -41.26, 140.93)  (  3.35, -26.57, 152.93)  12    10
10    right_forearm     ( -9.23, -61.99, 141.96)  (  1.57, -39.18, 151.97)  18    19
11    right_hand        ( -9.10, -62.29, 142.42)  (  0.93, -46.98, 152.67)  12    11
12    feet              ( -7.37, -22.25,   1.28)  ( 18.41,  22.03,  20.05)  97    82
13    head_face         ( -8.47, -13.90, 142.59)  ( 15.90,  13.89, 180.98) (6 submeshes, 774 v / 875 t)
```

Bone roles (canonical palette indices):

```
root 0, hips 3, spine 4/5/7, chest 10, neck 12-17, head 18
left  clavicle 498, upper 499, forearm 505, hand 513
right clavicle 545, upper 546, forearm 553, hand 561
left  thigh 595, shin 596, foot 597
right thigh 616, shin 617, foot 618
weapon sockets 645-647 (left), 652-654 (right), neutral 655
```

## Appendix C — references

- [`tools/ik_prototype/skinned_proxy.py`](../tools/ik_prototype/skinned_proxy.py)
  — GLB reader, canonical skeleton, proxy mesh, pose/IK, skinning, metrics,
  runtime export, readback.
- [`tools/ik_prototype/two_bone_ik.py`](../tools/ik_prototype/two_bone_ik.py)
  — the reference two-bone solver and frame matching used by the prototype.
- [`docs/IK-BODY-DESIGN.md`](IK-BODY-DESIGN.md) — spaces, bone map, palette
  builder, writer A/B/C, clamps, bone-index proof, test plan.
- `src/game/MeshRenderer.cpp` — static OBJ /
  NDC debug renderer to extend (removed on 2026-12-03 with the stale body renderer).
- [`src/xr/HeadTracking.cpp`](../src/xr/HeadTracking.cpp) — OpenXR actions,
  grip poses, eye loop, `mesh::Draw` call site.
- [`docs/XR-PIPELINE.md`](XR-PIPELINE.md), [`docs/ASSET-PIPELINE.md`](ASSET-PIPELINE.md).
