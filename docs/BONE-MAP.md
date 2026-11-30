# GLB armature -> live 655-bone palette map

Generated 2026-11-21 21:38 by `tools/map_glb_to_palette.py`. Read-only analysis;
no game code or process memory was modified.

## Verdict

**The live 655-entry palette follows the GLB skin 13 joint order (0..654) on the IK-relevant body chain, and is consistent with that order across the full array.** The earlier hypothesis that the game order differs is not supported by the live dump: 634 of 654 parent edges (96.9%) reproduce the GLB rest length within 0.5 cm, and all 25 primary arm/spine/leg edges reproduce it within 0.46 cm.

The arm chain is therefore:

```
left   498 -> 499 -> 505 -> 513      clavicle -> upper arm -> forearm -> wrist
right  545 -> 546 -> 553 -> 561      clavicle -> upper arm -> forearm -> wrist
```

Proposed parent/child chains (GLB joint order; the live palette uses the same
indices):

```
0 root
└─ 3 hips
   ├─ 4 -> 5 -> 7 -> 10 chest
   │  ├─ 12 -> 13 -> 14 -> 15 -> 16 -> 17 -> 18   neck -> head
   │  ├─ 498 -> 499 -> 505 -> 513                left arm
   │  └─ 545 -> 546 -> 553 -> 561                right arm
   ├─ 595 -> 596 -> 597                          left leg (read-only)
   └─ 616 -> 617 -> 618                          right leg (read-only)
```

The candidate-shoulder/wrist variance seen in a pure triple search is real but is a **coincident-bone ambiguity**, not an order difference: 499/500, 505/506, 511/512/513/514 and their right-side counterparts sit at the same world position (zero-length twist or socket bones). Length matching cannot separate those indices; the GLB branch structure + palette order does. The live attack evidence that moves 505 and 553 is consistent: those are the forearms, 499/546 the upper arms and 513/561 the wrists.

GLB skin 13 has 656 joints; palette entry 655 (`neutral_bone`) has no live
counterpart. The other 13 skins duplicate 655 joints and are not used here.

## Inputs and dump format

- GLB: `C:\Apps\_tools\hero_runtime_firstperson.glb`
- Skin: 13 of 14; joints: 656; inverse bind matrices: 656; nodes: 9281
- Palette dump: `tools/palette_dump_655.json` (local)
  - source: `live ReadProcessMemory of GhostOfTsushima.exe`
  - palette: `0x48F6E850000`
  - captured: `2026-11-21T21:19 local`
  - pid: `20004`
  - layout: `bone i at palette + (i+1)*0x40; row-major 4x4; translation m[12..14]; game world cm`
- Dumps evaluated: 2

Dump convention used by the probe and this tool:

```
bone i translation = 4x4 row-major matrix at palette + (i + 1) * 0x40
                     translation = m[12], m[13], m[14]   (game world, cm)
```

JSON format: see the module docstring. A `parents` array is recognized;
the current dumps do not include one, so the matcher infers edges from the
GLB tree. Text dumps are `index x y z` per line.

## Arm-chain candidate scoring

Each candidate is scored by the three rest lengths, the elbow angle, the number of non-axis points around the wrist (hand cluster cue), and a small order tie-break. The table is deduplicated by position; `class` lists every index at that position.

The graph match treats each arm as the GLB path `clavicle -> upper -> forearm -> wrist`. The three parent edges must reproduce the GLB rest lengths (13.43 / 29.18 / 24.08 cm), the two sides must be mirror-consistent, and the wrist position must carry the hand cluster. The full 655-node tree is then checked edge by edge under the selected mapping; a candidate that breaks a node's parent length is rejected.

| side | clavicle | upper | forearm | wrist | lengths (cm) | len err | elbow deg | hand pts | wrist class | score |
|---|---:|---:|---:|---:|---|---:|---:|---:|---|---:|
| left* | 498 | 499 | 505 | 513 | 13.42/29.18/24.10 | 0.034 | 95.2 | 15 | {511,512,513,514} | 0.0035 |
| left  | 498 | 504 | 505 | 513 | 12.94/29.47/24.10 | 0.799 | 95.5 | 15 | {511,512,513,514} | 0.7693 |
| right* | 545 | 546 | 553 | 561 | 13.45/29.19/24.12 | 0.068 | 109.3 | 17 | {559,560,561,562} | 0.0335 |
| right  | 545 | 551 | 553 | 561 | 13.14/29.63/24.12 | 0.780 | 109.1 | 17 | {559,560,561,562} | 0.7459 |

`*` = selected. Duplicate positions are collapsed to one row; the selected
row is the member whose index matches the GLB joint (and whose GLB branch
has the hand subtree).

## Resolved arm map

| side | role | GLB joint | live index | parent | rest edge (cm) | live edge (cm) | edge error (cm) | live class | index conf |
|---|---|---:|---:|---:|---:|---:|---:|---|---:|
| left | clavicle | 498 | **498** | 10 | 18.113 | 18.113 | 0.000 | {498} | 0.99 |
| left | upper | 499 | **499** | 498 | 13.430 | 13.416 | 0.014 | {499,500} | 0.87 |
| left | forearm | 505 | **505** | 499 | 29.180 | 29.182 | 0.002 | {505,506} | 0.99 |
| left | wrist | 513 | **513** | 505 | 24.080 | 24.098 | 0.017 | {511,512,513,514} | 0.88 |
| right | clavicle | 545 | **545** | 10 | 18.119 | 18.107 | 0.012 | {545} | 0.99 |
| right | upper | 546 | **546** | 545 | 13.430 | 13.448 | 0.018 | {546,547} | 0.87 |
| right | forearm | 553 | **553** | 546 | 29.180 | 29.187 | 0.007 | {553,554} | 0.99 |
| right | wrist | 561 | **561** | 553 | 24.080 | 24.123 | 0.042 | {559,560,561,562} | 0.88 |

Each `rest edge` / `live edge` value is the parent -> bone distance, not the bone's own child length: the arm segment lengths are 13.43 cm (clavicle), 29.18 cm (upper arm) and 24.08 cm (forearm).

Role confidence is 0.99 for the clavicle/upper/forearm/wrist **classes**. The lower index confidence on 499/546 and 513/561 is only about which coincident member is the canonical one, not about where the arm is. The exact indices are resolved by the palette order and the GLB branch (513/561 own the finger subtree; 500/547 are the upper-arm twist children; 511/512/559/560 are leaf twists).

Confidence summary: **0.99** that each arm role maps to its coincident class, **0.87-0.88** for the exact upper/wrist member inside that class, and **0.97** for the full 655-entry order (96.9% of all edges and 100% of the primary edges within 0.5 cm).

## Full-order validation

Identity mapping (GLB joint *i* -> palette entry *i*) gives:

| metric | all parent edges | primary skeleton edges |
|---|---:|---:|
| edges | 654 | 25 |
| within 0.1 cm | 418 (63.9%) | 23 (92.0%) |
| within 0.5 cm | 634 (96.9%) | 25 (100.0%) |
| median error | 0.038 cm | 0.033 cm mean |
| p90 error | 0.337 cm | - |
| max error | 118.705 cm | 0.456 cm |

Live parent array: not present in this dump. The order is verified by edge lengths instead; add `parents` to the dump to make the check hierarchical.

Random-permutation control: 200 shuffles match 4.6% of edges on average (max 10.6%), versus 96.9% for identity. The order is not a coincidence of repeated bone lengths.

The decisive set is the 25 core edges (spine, neck, arms, legs). The dense face/cloth block has many sub-centimetre bones (all-edge p90 0.337 cm); its identity order is consistent with the dump, but positions alone cannot uniquely distinguish every face bone. No arm, spine or leg decision depends on that block.

The all-edge outliers are not order errors. They are:

- root-attached sockets and scene bones (parent 0: 637, 644, 645, 651, 652) whose edge is not a fixed bone length;
- cloth/shoulder helpers (541/542/589/590) whose bones scale in animation;
- zero-length twist bones (rest length 0) and leg chains that can be scaled by ~1.05 in some poses.

Primary skeleton edges (spine, neck, both arms, both legs):

| edge | rest (cm) | live (cm) | error (cm) |
|---|---:|---:|---:|
| 3 -> 4 | 1.280 | 1.277 | 0.003 |
| 4 -> 5 | 5.540 | 5.678 | 0.138 |
| 5 -> 7 | 11.220 | 11.219 | 0.001 |
| 7 -> 10 | 12.820 | 13.276 | 0.456 |
| 10 -> 12 | 21.770 | 21.773 | 0.003 |
| 12 -> 13 | 2.580 | 2.574 | 0.006 |
| 13 -> 14 | 2.410 | 2.409 | 0.001 |
| 14 -> 15 | 2.490 | 2.484 | 0.006 |
| 15 -> 16 | 2.520 | 2.521 | 0.001 |
| 16 -> 17 | 2.440 | 2.434 | 0.006 |
| 17 -> 18 | 3.998 | 4.013 | 0.016 |
| 10 -> 498 | 18.113 | 18.113 | 0.000 |
| 498 -> 499 | 13.430 | 13.416 | 0.014 |
| 499 -> 505 | 29.180 | 29.182 | 0.002 |
| 505 -> 513 | 24.080 | 24.098 | 0.017 |
| 10 -> 545 | 18.119 | 18.107 | 0.012 |
| 545 -> 546 | 13.430 | 13.448 | 0.018 |
| 546 -> 553 | 29.180 | 29.187 | 0.007 |
| 553 -> 561 | 24.080 | 24.123 | 0.042 |
| 3 -> 595 | 14.959 | 14.936 | 0.023 |
| 595 -> 596 | 40.120 | 40.106 | 0.014 |
| 596 -> 597 | 41.020 | 41.026 | 0.006 |
| 3 -> 616 | 14.966 | 14.967 | 0.001 |
| 616 -> 617 | 40.120 | 40.111 | 0.009 |
| 617 -> 618 | 41.020 | 41.003 | 0.017 |

## Symmetry

| role | left edge | right edge | rest L/R (cm) | live L/R (cm) | live diff (cm) |
|---|---|---|---:|---:|---:|
| clavicle | 10->498 | 10->545 | 18.113/18.119 | 18.113/18.107 | 0.006 |
| upper | 498->499 | 545->546 | 13.430/13.430 | 13.416/13.448 | 0.032 |
| forearm | 499->505 | 546->553 | 29.180/29.180 | 29.182/29.187 | 0.005 |
| wrist | 505->513 | 553->561 | 24.080/24.080 | 24.098/24.123 | 0.025 |

Maximum left/right rest difference: 0.006 cm. Maximum live difference: 0.032 cm. Mirror check: direction error 0.010 (1 - mean cosine), midpoint plane RMS 0.097 cm.

## Constant-length check across captures

The arm lengths are the invariant fingerprint. Values from every dump:

| dump | L clav | R clav | L upper | R upper | L forearm | R forearm |
|---|---:|---:|---:|---:|---:|---:|
| 2026-11-21T21:19 local | 13.416 | 13.448 | 29.182 | 29.187 | 24.098 | 24.123 |
| 20:53:51.899 | 13.435 | 13.405 | 29.180 | 29.179 | 24.131 | 24.143 |

Standard deviation across captures: L clav 0.009 cm, R clav 0.022 cm, L upper 0.001 cm, R upper 0.004 cm, L fore 0.017 cm, R fore 0.010 cm. The arm edges are constant to hundredths of a centimetre; the leg edges are not used as a fingerprint because some poses scale them by about 1.05.

## Ambiguities and how to break them

1. **Upper arm 499/500 and 546/547.** 500 is the zero-length twist child of 499;
   547 is the zero-length twist child of 546. They share a position, so length
   matching ties. Use the GLB parent relation (505's parent is 499, 553's is 546),
   the palette order, or sample rotations: a twist rotates about the arm axis.
2. **Forearm 505/506 and 553/554.** 506/554 are zero-length twist children at the
   elbow. The live attack probe moves 505/553, which selects the forearms.
3. **Wrist 513 vs 511/512/514 (and 561 vs 559/560/562).** All sit at the same
   position. 513/561 own the finger subtrees in the GLB; 514/562 own a 50 cm
   socket child (515/563). Use the branch shape or add parent indices to the dump.
4. **Cheap confirmation.** Add 10 deg to 499 and 513 (one frame, restore): the
   upper arm and the whole hand should move. The same poke on 500/511/512/514
   should move only a twist or a socket, not the hand. This is the IK-BODY-DESIGN
   §12.4 single-bone test applied to the two residual index classes.
5. **Side labels.** `+Y` is called left, following the GLB rest frame. The palette
   order does not prove the game's semantic side; keep the controller-to-ear swap
   test from `docs/IK-BODY-DESIGN.md` before committing a left/right label.

If a dump includes a `parents` array, the tool can validate the mapping
against it directly and the coincident-index ambiguity disappears.
`tools/scan_rig_parents.py` is the starting point for finding that array
in the rig object.

## Recommended constants

```cpp
struct ArmMap { uint16_t clavicle, upper, forearm, wrist; };
constexpr ArmMap kArmMap[2] = {
    {498, 499, 505, 513},   // +Y side, called left provisionally
    {545, 546, 553, 561},   // -Y side, called right provisionally
};
```

Treat these as verified for the **order**, with the exact-member caveat above.
Do not scatter the indices; keep one `BoneMap` as in `docs/IK-BODY-DESIGN.md`.

## Reproduce

The GLB, palette dumps and `bone_map.json` are local files, and are not part of this
repository. Make them from your own copy of the game.

```
python tools/map_glb_to_palette.py --dump tools/palette_dump_655.json \
    --dump tools/palette_dump_205351.json \
    --report docs/BONE-MAP.md --json tools/bone_map.json

# Harvest the 655-bone rigmap dump from the running game's log:
python tools/map_glb_to_palette.py --from-log --write-dump tools/palette_dump_log.json
```

Machine-readable result: `tools/bone_map.json` (local). Its `mapping` array has one record
per GLB joint (656); joint 655 (`neutral_bone`) has `live: null`. Generated by
`tools/map_glb_to_palette.py`; no game process was written to.
