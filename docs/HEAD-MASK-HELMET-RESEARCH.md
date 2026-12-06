# Jin's head, hair, mask and helmet in first person: research and plan

Written 2026-12-06. Research only: no code changed, nothing run in the game. Static work on a
scratchpad copy of the exe (build v1053.9.1110.1020, the installed one, byte for byte), the
game's own meshes unpacked earlier in `C:\Apps\_tools` (game-derived, not in the repository),
`draw_trace_1.log` and `draw_trace_2.log` in the game folder, and the web. Tags as in RE-NOTES:
**[static]** read in the exe or its shaders, **[asset]** read from the game's meshes,
**[trace]** from a draw trace, **[live]/[screen]** measured before (cited), **[web]** from a
public source (linked), **[guess]** not checked.

## 0. What the owner wants

1. Jin's head, hair and face mask are drawn, so his shadow has them, but they never block or
   clip into the player's view.
2. The face mask sits under the eyes: at most its top edge barely shows at the bottom of the
   view.
3. A helmet shows only above the brow line.
4. **Hair:** "The hair you shouldn't see by default, but in heavy movement you should see
   strands flying around relative to the correct physics." Hidden at rest; only strands the
   game's own physics swings out of the head's space (a hard turn, a dodge, a run, wind) may
   come into view.
5. The mask can be taken off by hand: grab it at the face, it comes off as a held object, put it
   back to wear it.
6. The beta list: hair, mask and helmet toggles (A2-BETA-TASKS.md "Equipped armor/headgear/mask
   visible on the body and in shadows"; LAUNCHER-SETTINGS.md "Still to be built: showing Jin's
   mask and helmet when they are worn, with a choice to turn that off").

## 1. What the mod does today

| Piece | What it does | Main view only? | Where |
|---|---|---|---|
| `CollapseHead` | joints 17 to 493 (skull, face, and everything rigid on the skull: hair, helmet, mask) scaled to 1e-4 onto joint 12, every pose in play | **No**: the one pose buffer feeds every pass, so his shadow has no head | `CameraProbe.cpp` `OnModelPoseDone` (+0xB2E6AC), `g_hideHead` |
| `body_cull.txt` (b1) | instead of the whole head, only joints whose parts reach into a cone in front of the eye past the near plane are shrunk | No (only what is in the cone is missing from the shadow) | `BodyCull.h`, `ConeCull` |
| `eye_sphere_hide.txt` | head joints in a sphere at the eye shrunk | No | `EyeAnchor.h` `SphereHide` |
| `view_near.txt` | the mod's views get a near plane of 16.5 cm (growing to 34 cm looking down, `down_cull`) | **Yes**: per view; the shadow views have their own | `ViewNear.h`, `View::SetNear` +0x8074C0 |
| The anchor bubble | the eye is placed from joint 12: 14 cm forward, 30 cm up (his own eyes are about 9 forward and 18 up, so the camera is about **12 cm over his eyes**) | | `AnchorBubble.h`, CAMERA-ANCHOR.md |
| The collar cap | a dark dome over the neck opening, drawn by the mod (off by default since bout 186) | Yes (the mod's mesh) | `CollarCap.h` |
| Gadget meshes | the mod's own meshes over each eye's image, with the game's depth behind `game_depth.txt` | Yes | `render/GadgetMesh.*`; plan in `docs/GADGET-RENDER-PLAN.md` on `feat/gadget-count-shading` (6b199e6), **not on main** |

The README promises "Jin's head and helmet hidden from your own view". The cost is that his
shadow has no head (HEAD-SHADOW-PLAN.md 2), and the neck opening of his armour shows from above,
which is what the eye floor, `down_cull` and the collar cap are working around (CAMERA-ANCHOR.md,
bouts 183 to 194).

## 2. Findings

### 2.1 How the head, hair, mask and helmet are built [asset, static]

**The head mesh holds no hair or gear.** `hero_head.xmesh` has 30 submeshes, 6 per LOD for 5
LODs. At LOD1536 [asset]:

| Submesh | Indices | Skinned to | What it is |
|---|---|---|---|
| B08ACD5E2807DA27 | 82452 | 17, face joints 19-483, and 10, 12, 14-15, 498/500/545/547 | face, scalp and neck skin |
| 77D44908111FC626 | 14715 | 484, 486, 488-491 | teeth and tongue |
| BA5583BC33DA6BBE | 6624 | 492-493 | eyes |
| 46871E58EB6824B | 3996 | face joints | eyebrows |
| 569A40795588C8D9 | 2712 | face joints | eyelids or lashes [guess] |
| 553F272FD15580BD | 1596 | face joints | eyelids or lashes [guess] |

(ASSET-PIPELINE.md says the head file has the headgear and hair: it does not. The GLB built from
it was combined with other files.)

**The skull's joints** [asset, GLB skin 13 = the live palette order, BONE-MAP.md]: 17 is the
skull, with children 18, 484, 485, 492, 493. 18 is the face root, with 465 direct children
19-483 (a flat face rig). 484 upper teeth; 485 jaw, then 486 lower teeth, 487, and 488-491 the
tongue; 492 and 493 the eyes. **There are no hair joints, and no helmet or mask joints.** Every
helmet, hat, headband and mask is rigid on joint 17, apart from cloth parts (below). Hair,
helmets and masks are separate gear meshes: `hero_hair_ronin`, `hero_hair_sakai_rank1` (the
hair under that helmet), `hero_mask_half_menpo`, `hero_sakai_armor_rank1_helmet`,
`hero_ghost_mask_prop` (a prop of the Ghost mask), and about 150 more `hero_*` files.

**Gear is not a separate object: it is groups on Jin's own model** [static]. Applying a gear
switches named groups on the actor's model:

- +0x8D7440 applies one entry. The asset (+0x9D4D70) has variants at asset+0x50 (0x50 bytes
  each, count +0x58); the first min(tier, count) are applied by +0x8D86E0. Each variant has a
  list of groups to **add** (+0x08; AddGroup +0x587700), groups to **remove** (+0x18;
  RemoveGroup +0x58F150), material swaps (+0x28) and pairs for +0x591BB0 (+0x38). Every
  operation is logged in the record's undo list (record+0x288) so +0x8DD530 can undo it.
- A group (+0x58D4E0 FindGroup(actor, hash)) is a set of ranges: render mesh parts on
  `M = [actor+0x2E8]`, and ranges on +0x300, +0x450, +0x468, +0x470, +0x2F8 (what those are is
  not known), child objects to turn on or off, and a bit in the removed-groups bitset at
  actor+0x4E8 (+0x589190 IsGroupRemoved).
- **Render mesh parts:** M+0x70, 0x20 bytes each; byte +0x10 bit 0 is "hidden". M+0x98 is a
  stack of override layers (an int per part: -1 no opinion, 0 force shown, 1 hidden); +0x9D9230
  pushes a layer. The only other per-part state read in the draw path is a fade value with a
  timer at [+0x390] (+0x6EB64A, +0x6EB745) [static].
- So the helmet, mask and hair are mesh parts of Jin's model, skinned with his palette. Weapons,
  the scabbards, the bow and the quiver are the separate attached objects of actor+0x9C8
  (RE-NOTES "Carried objects").
- **Hair under a helmet is data**: the helmet's variant removes the hair groups and adds its own
  (`hero_hair_sakai_rank1`); the code has no hair or bald flag [static, the data part a guess].
  Undoing the helmet brings the hair back.

### 2.2 How the game shows and hides gear [static]

The addresses in EYE-ANCHOR.md ("Research: how the game shows the helmet and mask") are from the
**older build** (`C:\Apps\ghidra_projects\Got.exe`). Its signatures still match once each, at
these RVAs in 1110.1020:

| Old | Now | What |
|---|---|---|
| +0x8DD580 | **+0x8DD9F0** | SetDisplayedGearInSlot (the setter) |
| +0x5903C0 | **+0x590520** | its wrapper |
| +0x58F610 | **+0x58F770** | retract a slot |
| +0x58F5F0 | **+0x58F750** | retract by kind (jumps to +0x8DD420) |
| +0x8DC560 | **+0x8DC9D0** | refresh an item |
| +0x8F52B0 | **+0x8F5720** | queue the gear's properties (non-visual) |
| +0x34C4340 | **+0x34D9050** | the gear manager global |

**Kinds and slots.** A gear kind is an enum of 336 (names at +0x17C07F0; kind to slot-mask table
at +0x1214160, which confirms the 25 slots): kinds 0-105 (HeadHelmet01..105, HeadHelmetIntro;
hats and headbands too) are slot 0; kinds 106-145 (HeadMaskHalf01..40, the cloth half masks) are
**slot 1, ArmorMaskHalf**; kinds 146-160 (Oni masks, SOTC, Legends, TheEagle, EagleTribe, Cat,
Tengu, KibaFudo, Tsurimanako, Hashihime) are **slot 2, ArmorMaskFull**. Hair has no slot.

**The data:** the manager has 336 entries of 0x20 (`{def*, GearInstance** list, int count}`) and
the per-actor record hash at +0x2B88. A GearInstance: +0x28 def (def+0x60 kind, +0x64
attachment id, +0x78 look asset), +0x108 actor, +0x110 slot (-1 not shown), +0x130 tier, +0x138
the cosmetic or dye, **+0x146 a hidden byte**. Lookups: +0x8DAA80(mgr, slot, actor) the instance
in a slot; +0x8DAAF0(mgr, kind, actor) the instance of a kind. Jin is `[+0x34DBC30]`.

**The player's options:** the prefs block +0x1CF52B0 has **`mask_in_poly`** (+0x1CF5300; getter
+0x98B070, setter +0x996890) and `hide_bow_quiver` (+0x1CF5301). There is **no helmet or hat
option** [static]. `mask_in_poly` most likely is "show the mask in cutscenes" [guess on the
menu's words]: without it, in-engine cutscenes hide slots 1 and 2.

**HideGearMod: hiding gear without unequipping it** [static]. This is how the game hides the
masks in cutscenes:

- Class vtable +0x1214848, 0x190 bytes: +0x30 the actor, +0x38 active, +0x39 a byte per kind.
- +0x8F2220 **CreateHideGearMod(actor, slotMask, u64 tag)** returns it, already active (callers
  then add one to [mod+8]). The script command CREATE_HIDE_GEAR_MOD (+0xCEACD0) is the same;
  HERO_HIDE_GEAR_SLOTS is a 25-bit slot mask.
- +0x8DE950 **SetActive(mod, bool)** adds it to or removes it from the global list (+0x34DBA70,
  count +0x34DBA78), then +0x8DC020(mgr, actor, force) recomputes every instance's hidden byte
  from the list and re-applies (shown: +0x590520; hidden: +0x58F750, then +0x8F5720).
- Who uses it: dialogue and cinematic nodes (+0x8BBFA6: `HERO_HIDE_GEAR_SLOTS`, plus `|= 6`,
  both masks, unless `mask_in_poly` or the node's IGNORE_HIDE_MASK_PLAYER_PREF), polycuts
  (+0x8C3E75, mask 6), and +0x8BD8E0 (0x9000, the bow and quiver).
- Every path that shows gear checks the list again (equip +0x8DDD00, a model swap +0x58F920,
  changes to the list), so **a HideGearMod survives the menus, respawns and refreshes**, and
  sits next to the game's own cutscene mods (a slot is hidden while any active mod says so).
- Slot-mask bits for us: 1 = helmet, hat or headband; 2 = half mask; 4 = full mask.
- It hides the gear **everywhere**, shadows included: it is "not wearing it", not a view trick.

The raw path (retract +0x58F770, re-show) also works, but the game writes the slot back on its
own (equip, cosmetic change, tier change, a load refresh, a model swap, any HideGearMod change,
so every cutscene start and end), and re-showing by hand skips the hide mods. HideGearMod is
the right tool.

### 2.3 How the hair moves [asset, static]

- **Loose strands are cloth particles, simulated on the CPU.** Hair meshes use the body's 16-bit
  bone index stream; positive indices are joints, **negative ones (-2 to about -1166) are cloth
  particles** (the Blender toolkit turns them into joint 0, which is why the GLB looked
  rigid) [asset]. The vertex shader remaps an index below -1 as `base - 2 - idx` [static,
  shader].
- `hero_hair_ronin` (the Traveler's attire), LOD1536: the main hair mesh has 6819 vertices,
  3812 rigid on joint 17 and 3007 on about 1033 particles in about 166 strands (median 3 cm,
  longest 27 cm, from the front of the crown down past the cheek); the cap is rigid on 17.
  `hero_hair_sakai_rank1` (under the helmet): 1190 rigid, 2618 on particles, only at the nape
  and sides. The headband and some mask hairs use the same strand set [asset].
- At rest the particles are 5 to 19 cm from his eyes: the fringe 5 to 8 cm above and in front,
  the nape 15 to 20 cm away behind [asset].
- The renderer makes a GPU buffer **"ClothPos"** (+0x50906D; 1 MB, 12-byte stride: one float3
  per particle) next to **"Skin Mat"** (+0x508EE4; 8 MB, 48-byte stride: 3x4 skin matrices)
  [static]. The job kinds include JOBAK_Anim (2), JOBAK_CalcSkinMtx (6) and **JOBAK_Cloth (7)**
  (+0x12215D0). Cloth settings: CLOTH_STRETCH, SHEAR, BEND, DAMPING, ROOT_VELOCITY_DAMPING,
  AIR_DRAG, GRAVITY, MAX_STRETCH, MAX_DISTANCE, STRAIGHTEN, WIND_FACTOR, WIND_VECTOR_LOCAL,
  FLUTTER_*, SIM_LOD_DISTANCE; script SET_CLOTH_SIM_OVERRIDE and
  SET_CLOTH_MAX_DISTANCE_MULTIPLIER [static]. So: a particle sim with stretch and bend
  constraints, a "max distance from the skinned place" limit, and wind [guess on the details].
- The skeleton job (+0xB2E0B0 to +0xB2E7F9, the mod's hook inside it) does not call the cloth
  sim [static]. Cloth is its own job, probably after the pose, reading the world palette made
  from the buffer the mod edits [guess]. **Whether the strands follow the mod's edits of joint
  17 is the first thing to see live** (section 5).
- Swinging neck guards, tassels, headband tails and the menpo's beard are cloth particles too.

**So a per-joint rule cannot pick out "only the strands that swing out"**: there are no hair
joints, and the rigid hair shares joint 17 with the face, the helmet and the mask.

### 2.4 How skinning reaches the GPU, and the passes [static, trace]

- **Skinning is in the vertex shader**, bindless (SM 6.6 heap indexing): the VS reads a per-draw
  record from a ByteAddressBuffer (t1, space1) at the offset in **cb14[0].x** (8 bytes: root
  constants), and from it the heap indices of the bone indices, the weights and the 48-byte
  matrix buffer; up to 4 bones a vertex [static: `hero.xpps`, 129 VS / 402 PS, disassembled
  with dxc]. No skinning compute pass was found.
- So the main view and the shadows skin from the same matrices; a palette of the main view's
  own (BODY-CULL-PLAN.md b2) means redirecting that record (the cb14 root constant) in lists
  whose depth target is the main view's. Possible for ExecuteIndirect too, as long as cb14 is
  set on the CPU.
- The dirty byte in HEAD-SHADOW-PLAN.md is stale: the setter is +0x57A0A0, called at +0xB2E6D1;
  it is a "transform changed" flag (shadow cache or velocity [guess]), not a pose upload.
- **The traces probably miss most draws** [trace]: about 550 draws a frame, but the G-buffer
  list rebinds its 5-6 targets many times with no draw in between. Either draws go through
  cached method pointers that skip the patched vtable (NVIDIA Streamline's `sl.interposer.dll`
  is in the game folder) or through slots not hooked (BeginRenderPass 68, DispatchMesh 79).
  Neither trace has any of the head's or hair's index counts. **Any plan that has to find
  Jin's draws is blocked until the trace sees them** (section 4, step 6).
- Index counts to look for in the next trace [asset]: head 82452, 14715, 6624, 3996, 2712,
  1596; ronin hair 22800 and 13302; sakai hair 12603 and 11862.

### 2.5 Ways to clip for the main view only [static, web]

| Way | Main view only | Exists in the game? | Fits the goal |
|---|---|---|---|
| **The near plane** (`view_near.txt`, 16.5 cm) | yes, per view | yes, used today | a plane, not a sphere; with the eye at his eyes it removes the face, the mask, the rigid hair and the helmet's inside, and leaves what reaches past 16.5 cm: a crest, a hat's brim, **strands swung forward**. Clips the hands too (the gourd at the mouth, the bow string at the cheek) |
| **The game's near-camera stipple fade** | yes: only the main-view techniques have it (`vs_SetMaterial_techStipple`, `ps_SetMaterialMoving_techStipple`, `vs/ps_DepthOnly_techStippleDepthOnly`); the shadow techniques (`techShadowMap`, `ShadowMapSimple`) have no stipple | **yes** | a true sphere: `ps_DepthOnly_techStippleDepthOnly` computes `f = saturate(cb0[10].z * q + cb0[10].w)` from the squared distance to the camera, times a per-object factor (TEXCOORD1.x), and discards against a noise texture (t54). Driven by environment values **NEAR_STIPPLE_DIST (#104, default 200 cm), NEAR_STIPPLE_DIST_CLOSE (#105, 100 cm), DISABLE_NEAR_STIPPLE_FADE (#106, bool)**, and per object by DISABLE_STIPPLE_FADE. Not known: whether Jin, his hair (`techHairForwardCutout`, `HairTranslucent`) and his gear get the stipple technique, and who writes cb0[10].zw |
| A per-part or per-object "not in the main view" flag | | **no**: the part byte has only "hidden" (all passes); [M+0x38] bits 0/1 are the shadow LOD bits; no main-view bit [static] | |
| Clip distances, user or oblique clip planes | | **no**: no `SV_ClipDistance` in 1068 shaders, no clip-plane field, a plain reverse-Z projection (+0x8083A0) [static] | |
| A second palette for the main view (b2) | yes | buildable: VS skinning, redirect cb14's record [static] | per joint only: joint 17 carries the helmet, the mask, the rigid hair and the scalp, so it cannot show the helmet and hide the hair |
| A second ClothPos for the main view | yes | buildable the same way [guess] | per particle: moves strand particles inside a volume onto its edge, so only what swings out is drawn, exactly the hair requirement; needs the particle array found |
| Patching the game's pixel shaders (a sphere discard) | yes | DXIL patching and re-signing | not needed while the stipple exists |
| Stencil, skipping draws | | need Jin's draws, which the trace cannot see yet | |

**Reflections** [static]: the view kinds are only VIEW, VIEW_IMPOSTER, VIEW_SHADOW_MAP,
VIEW_VISIBILITY and VIEW_SPLIT_SCREEN; reflections are screen-space (SSR) plus baked probes. SSR
only reflects what is on screen, so "kept in reflections" is not possible for anything removed
from the main view, and was never possible for a head behind the eye. Shadows are what matter.

### 2.6 How others did it [web]

The shared pattern: **the shadow gets the whole pose, the main view a head-less one**. Nobody
keeps the shadow with one shared pose.

- **VRChat** renders three clones of the local avatar: a mirror clone and a shadow clone with
  the head at full scale, and the local clone with chosen bones scaled to about 0 (VRCHeadChop
  picks bones per view; staff advise 1e-5, not 0)
  ([wiki](https://wiki.vrchat.com/wiki/Avatar_Descriptor),
  [HeadChop](https://creators.vrchat.com/avatars/avatar-dynamics/vrc-headchop/)).
- **Cyberpunk 2077** first person: the visible body has `castShadows: Never`; a separate
  shadow-only proxy mesh (`t0_000_pwa_base__full_shadow.mesh`) on its own "shadow" rig casts the
  shadow, so V's shadow is bald and hatless (the "Shadow Hair" mod bakes a haircut in). Head
  items are hidden with `&camera=tpp`, empty FPP appearances or `invisible_in_fpp`
  ([redmodding wiki](https://wiki.redmodding.org/cyberpunk-2077-modding/modding-guides/items-equipment/first-person-perspective-fixes)).
  The local Cyberpunk port (CAMERA-ANCHOR.md 2) has no head to hide at all.
- **Unreal / UEVR:** `HideBoneByName` is a zero scale, shadow gone too; the usual fix is a
  second head mesh with `bOwnerNoSee` + `bCastHiddenShadow`; UE5's "World Space
  Representation" is invisible to the owner's camera but casts shadows. UEVR's UObjectHook
  toggles component visibility (shadow lost)
  ([UE docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/first-person-rendering),
  [UEVR](https://docs.uevr.io/usage/adding_6dof.html)).
- **Bonelab:** head and hair renderers in Unity's ShadowsOnly mode in first person.
- **Luke Ross (R.E.A.L. VR):** nothing public; his Horizon Zero Dawn mod has an option that
  removes Aloy entirely "so there isn't any orange hair swinging into the camera", shadow
  included ([UploadVR](https://uploadvr.com/horizon-zero-dawn-vr-mod/)).
- **Hair near the camera:** engines use a camera-distance dithered fade (Unreal's
  `CameraDepthFade`, dithered opacity). That is exactly what Ghost of Tsushima's own near
  stipple is.
- Ghost of Tsushima PC has "Hide bow and quiver" in Options > Visuals (the `hide_bow_quiver`
  pref above); helmet and mask are vanity gear; mods that remove helmet parts replace files in
  the psarc, shadow lost.

Our case is the VRChat one, with two differences: we cannot add clones (we do not own the
renderer), but the game has a main-view-only distance fade already, and a VS-skinned pipeline
whose per-draw record could be redirected for the main view.

## 3. The design

Three layers, each usable alone, cheapest first.

### Layer A: his head is the player's head (pose, no new RE)

Showing the head only works if the drawn head is where the view is. Today the eye is about 12
cm over his eyes and the head does not turn with the headset (nothing poses joints 13-17 to the
view; they were collapsed anyway). With his head shown, looking down from there sees the top
of his face, mask and hair.

- **Stop collapsing** in play (the `show_head.txt` path), and **pose the head to the headset**:
  in `OnModelPoseDone`, after the spine and arms, turn the neck (13-16, sharing the turn) and
  move the whole skull block (17-493, one rigid transform for all of its matrices, as the
  collapse does) so that his eye point (from joint 18, `eye_offset.txt`'s 8 cm up) lands on the
  view's eye and his head's axes on the headset's. Limit the neck's stretch (a few cm; what is
  left is the near plane's job) and the turn (a real neck: about 80 degrees each side).
- **Then move the eye back to his eyes**: `anchor_bubble.txt` `eye_up` 30 was raised (bout 192)
  to keep his collar outside the near plane while the head was gone and the neck opening open.
  With the head and neck drawn, the opening is closed, so `eye_up` about 18, `eye_forward`
  about 9 (his eyes), and `down_cull` and the collar cap may not be needed. Headset tune.
- Then the **shadow has his head**, turning as the player's does, with the helmet, mask and
  hair, and the hair's cloth swings with real head turns if the cloth follows the edited pose.
- What the view keeps: the near plane (16.5 cm) removes everything of the head within 16.5 cm
  in front of the eye: the face, the mask, the rigid hair, the helmet's inside and brim. What
  reaches past it shows: a crest, a wide hat's brim (seen at the top of the view, as a real
  one), and **hair strands swung more than 16.5 cm forward** (only the long front strands of the
  Traveler, Iki and Horizon hair can). That is the owner's hair rule, by the game's own physics,
  with no hair code at all. Strands at rest (5 to 19 cm, mostly behind or above the eye) never
  show.
- `body_cull.txt` (b1) stays as the safety net for anything else that pokes past the near plane
  in front of the eye (it then blinks out of the shadow while it is there).
- The mask's top edge is not seen in this layer (the owner allows "barely"; none is fine).

### Layer B: the game's near stipple (main view only, a sphere)

The near plane is a plane, and it also cuts the hands (the gourd at the mouth, the bow string
at the cheek). The game's near-camera stipple fade is a sphere and exists only in the
main-view shader techniques, so it never touches a shadow. If Jin's head parts can be put on
it:

- Pin NEAR_STIPPLE_DIST and NEAR_STIPPLE_DIST_CLOSE small (for example 20 and 12 cm) and
  DISABLE_NEAR_STIPPLE_FADE false, through the hook the mod already has right after the
  environment values are blended (`SteadyRender.h`, +0x61B8DB, `ApplyPins`).
- Make his head, hair and gear parts use the stipple (the per-object factor, TEXCOORD1.x, and
  whatever picks techStipple; DISABLE_STIPPLE_FADE is its off switch per object), and keep his
  hands and arms off it (so they are drawn up to the face).
- Then the near plane can come back down toward the game's 10 cm, and the head is removed by a
  sphere of about 12 to 20 cm around the eye in the main view only. A dithered edge is what the
  game shows for trees today; TAA smooths it. The mask's top edge, past the sphere at the
  bottom of the view, would then barely show, as the owner describes.
- Unknowns: who writes cb0[10].zw, who chooses techStipple per draw, whether hair's own
  techniques stipple, and whether the near stipple only applies to flagged objects (at 100 to
  200 cm by default it must, or every enemy near the player would dither).

### Layer C: palettes of the main view's own (only if A and B leave gaps)

BODY-CULL-PLAN.md's b2, made concrete by 2.4: in command lists whose depth target is the main
view's, redirect cb14's per-draw record for Jin's draws to a copy whose matrix index points at
a matrix buffer of ours (the culled pose), and likewise a ClothPos of ours where strand particles
inside a volume around the head are moved onto its edge (root to tip; a strand wholly inside
collapses onto its root; 2 cm of hysteresis). Per joint and per particle, never per pixel, so the
helmet still cannot be cut at the brow (it is rigid on joint 17); A and B do that part. Blocked
until the trace sees Jin's draws (2.4).

### The toggles (beta list): HideGearMod

One HideGearMod of the mod's own on Jin, made once on the game thread:
`mod = +0x8F2220(jin, bits, tag)`, `++[mod+8]`; `+0x8DE950(mod, 1)` hides, `(mod, 0)` shows. One
gear re-apply per change, nothing per frame. Made again when `[+0x34DBC30]` (Jin) changes or
`[mod+0x30]` goes null.

| Launcher setting (Body) | File | Default | Bits |
|---|---|---|---|
| Show his helmet or hat | `no_helmet.txt` hides it | shown | 1 |
| Show his mask | `no_mask.txt` hides it | shown | 2, 4 |

These hide the gear in the shadow too, as not wearing it would. "Show his hair strands" is a
Layer A or B setting (the near distance, or Layer C's volume), not a gear one: hair has no slot.

### Taking the mask off by hand

1. **Where:** a face place in his head's frame, from the eye: about 8 cm forward and 6 cm down
   (the mask's middle), reach about 10 cm. An empty hand only: a hand holding the gourd at the
   mouth drinks (TorsoGadgets.h), a hand holding the sword or the bow never takes it. The
   grab's palm should face the face (GrabChoice.h's palm term). Only with a mask worn (slot 1 or
   2 shown: +0x8DAA80(mgr, 1 or 2, jin) and its slot at +0x110 != -1).
2. **Take it:** grip pressed there: the mod's mask HideGearMod goes active (bits 2|4), so the
   game takes it off, the bare face in the shadow too. The hand now holds a mask (a held thing,
   like a gadget: the grip does not reach the game while it is held).
3. **Held:** drawn by the gadget-mesh painter in the hand, with the game's depth (`game_depth.txt`)
   and the image's light, as the gourd and kunai are (GADGET-RENDER-PLAN.md (b)). Its model: the
   game has none to hang on the hand (gear is groups on Jin's skinned model, rigid on joint 17,
   and cannot be moved off his head), so the mod's own mesh. A built-in shape per class (a
   half mask, slot 1; a full mask, slot 2) always works (no game-derived file needed:
   no-unshippable-dependencies); the game's own model when the player's machine has it, made by
   an extension of `tools/gadget_models.py` from the player's own copy (`hero_mask_*`,
   `hero_oni_mask_*`, `hero_ghost_mask_prop`), chosen by the worn kind (106-160; the names at
   +0x17C07F0, mapped to mesh files by a table built offline).
4. **Put it back:** the held mask brought to the face place (within 6 cm, grip let go): the mod's
   HideGearMod goes inactive and the game shows the mask again (the same one; nothing was
   unequipped). Let go anywhere else: it hangs on his belt (a torso place, taken again by a
   grip there), never lost. A death, a load or a cutscene keeps the state (the mod is in the
   game's list until the mod lets it go).
5. **The helmet** the same way, at a place over the head, taken with a hand from above and put
   back from above (EYE-ANCHOR.md's gesture sketch), bit 1. A helmet's hair comes back by
   itself when it is off (the variant's undo).

## 4. The plan, in steps

| # | Step | Build? | Needs | Answers |
|---|---|---|---|---|
| 1 | **Probe A** (section 5): the head shown, in the flat game and the headset; does the cloth follow the edited pose; what of the helmet, mask and hair the 16.5 cm near plane leaves | no: `show_head.txt`, `pose_test.txt`, `body_cull.txt` exist | a bout | whether Layer A works as is |
| 2 | **Layer A**: the head posed to the headset, no collapse, the eye back at his eyes; behind `head_follow.txt`, off by default; `body_cull.txt` b1 as the safety net | yes (a pure header + selftest, wired in `OnModelPoseDone`) | probe A | the shadow has his head; the view as today |
| 3 | **Gear probe** (read only): `gear_probe.txt` logs Jin's record entries 0-2 (kind, tier, cosmetic), the instances in slots 0-2 and their hidden byte, the active HideGearMod list (+0x34DBA70) and `mask_in_poly`, every second and at each change | yes (small) | | that the 2.2 layout holds live; which kinds the owner wears; what a cutscene does to the list |
| 4 | **The toggles**: the mod's HideGearMod, `no_helmet.txt` / `no_mask.txt`, launcher settings | yes | step 3 | the beta toggles |
| 5 | **The mask by hand** (then the helmet): the face place, the held mask (built-in shape first), back on at the face, the belt | yes | step 4; the gadget-mesh painter | the owner's gesture |
| 6 | **Layer B RE** then **probe B**: who writes cb0[10].zw; who picks techStipple, and the per-object factor (DISABLE_STIPPLE_FADE's field; the per-part fade at [+0x390]); then `near_stipple.txt` pins #104-#106 through SteadyRender's hook and, if found, puts Jin's head parts on the stipple | RE, then a small build | | whether the game's own sphere can take over from the near plane |
| 7 | **Trace v3** (read only), only if Layer C is needed: hook Dispatch 14, SetDescriptorHeaps 28, the root signatures 29/30, descriptor tables 31/32, root constants 33-36, root CBVs 37/38 and SRVs 39/40, IASetVertexBuffers 44, Begin/EndRenderPass 68/69, DispatchMesh 79; inline-detour D3D12Core's implementations (or count calls per slot) to catch callers with cached pointers; run with `show_head.txt` | yes | | where Jin is drawn; cb14 values; the ClothPos and Skin Mat addresses |
| 8 | **Layer C**, if A and B leave gaps: the main view's own palette and ClothPos | yes, heavy | step 7 | exact per-joint and per-particle culls |

## 5. The first live probe: probe A (no build)

Start from the launcher (TsushimaVR.exe), start the recording, then the steps; the test form at
the end. The game folder needs nothing new: only the switches below, saved and deleted while it
runs (they are read every half second).

**Flat third person first** (the mod's view off, or a cutscene camera that shows Jin's head),
Traveler's attire (the long front strands), then a helmet and a mask from Gear > Appearance:

1. Out of his eyes the head is not collapsed anyway (the hide runs only in first person). Note:
   the strands sit on his head as in the unmodded game.
2. Save `pose_test.txt` with `3 17 493` (raise the skull block by 1 m). **Do the hair strands
   go up with the head, swinging after it, or stay at his shoulders?** Delete it: do they fall
   back with physics, or snap? (The cloth reads the edited pose, or the game's own.)
3. Run, turn hard, dodge: the strands swing (a reference for the headset).

**Headset, in his eyes** (`show_head.txt` still there):

4. Standing, look straight ahead, up, left, right, then down slowly to 70 degrees. Note what
   shows: his face, the mask, the hair, the helmet (its brim, its crest), and where in the view.
   (Expected today: looking down sees the top of his head, because the eye is about 12 cm over
   his eyes and his head does not turn with the headset.)
5. Run and turn hard, dodge, gallop: do strands come into the view in front?
6. Save `body_cull.txt` (empty): the cone instead of the whole head. Repeat 4: what is left.
7. Delete both files: as today.

The form: for 1-2, a picture of what the strands did; for 4-6, what showed where (top, bottom,
the middle), how bad (1 to 5), and any stretching of the face or the neck. The log has
`camlock:`, `bodycull:` and `anchor:` lines.

What it decides: if the strands follow the edited pose (2), Layer A shows hair exactly as the
owner wants, by the game's physics, and step 2 can start. If they stay at the game's own head,
the head must not be moved away from the game's head (turn the camera to it instead), or the
strands need Layer C.

## 6. Risks

- **The cloth may not follow the edited pose** (probe A, 2): then moving the head to the view
  leaves the strands behind, floating. The fallback: move the eye to his drawn head, not the
  head to the eye (Layer A's "eye back at his eyes", with the head only turned).
- **Turning his head to the headset changes the game's look** (his face in cutscenes or photo
  mode must be the game's again: the same first-person gate as `g_hideHead` today), and may
  change where the game thinks he looks (aim assists, the bow) [guess]: only the drawn pose is
  edited, as for the spine.
- **The neck stretched** to bring his eyes to the view shows in his shadow; limit it, and let
  the near plane take the rest.
- **The near plane cuts long gear** (a straw hat's brim, a crest) with an open edge where it
  meets the plane; real hats show their brim, so mostly fine; Layer B smooths it.
- **HideGearMod lifetime:** the tag a cutscene passes is `[[node+0x28]+0x18]`; whether any tag
  works, how [mod+8] starts and how to release the mod safely are not known (a breakpoint on
  +0x8DE950 in a cutscene shows the game's own use). Whether a re-shown helmet takes a frame or
  more to stream in (STREAM_ONLY_ADDED_MESHES) is not known.
- **Calling the game's gear functions** from the mod: on the game thread only (the camera
  hook), behind a switch and logged, like every native call before it was tested.
- **The near stipple** may be off for Jin by design, or for hair's techniques; it dithers
  (TAA may show it as noise at the edge); its distances are global, so other flagged objects
  near the eye fade at the new distances too (at 12-20 cm, that is good).
- **The traces miss draws**, so every draw-level plan (Layer C, skipping draws, stencil) waits
  for trace v3.
- **Addresses:** EYE-ANCHOR.md's gear addresses and HEAD-SHADOW-PLAN.md's dirty byte and
  shadow-command handlers are from the older build; this document's are for 1110.1020 (the
  signatures below find them).

## 7. Signatures (1110.1020, each unique in .text)

| Function | Bytes |
|---|---|
| +0x8F2220 CreateHideGearMod | `48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 30 48 8B F1 49 8B D8 B9` |
| +0x8DE950 HideGearMod::SetActive | `48 89 5C 24 10 57 48 83 EC 20 0F B6 41 38 0F B6` |
| +0x8D60C0 HideGearMod constructor | `48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 49 8B D9 41` |
| +0x8DC020 recompute hidden gear (mgr, actor, force) | `48 8B C4 41 54 41 55 41 57 48 83 EC 60 4C 8D A9` |
| +0x8DC9D0 refresh an item | `48 89 5C 24 08 57 48 83 EC 30 48 8B 41 28 48 8B F9 48 85` |
| +0x8DAA80 the instance in a slot | `48 89 5C 24 08 44 8B DA 48 8B D9 83 FA 18 77 4A` |
| +0x8DAAF0 the instance of a kind | `81 FA 4F 01 00 00 77 30 48 63 C2 48 C1 E0 05 48` |
| +0x8D7BA0 apply a record | `40 53 55 56 41 54 41 56 48 83 EC 40 45 33 E4 49` |
| +0x8DD530 undo a record | `40 53 57 41 54 41 56 48 83 EC 28 4C 8D B2 88 02` |
| +0x8DD420 retract by kind | `48 85 D2 0F 84 ?? ?? ?? ?? 56 41 56 41 57 48 83` |
| +0x8F5720 queue the gear's properties | `48 89 74 24 10 57 48 83 EC 20 48 83 B9 D0 40 00` |
| +0x8DE560 set the cosmetic | `48 89 5C 24 18 57 48 81 EC C0 00 00 00 48 8B FA` |
| +0x8DDD00 equip | `48 89 5C 24 08 48 89 6C 24 18 48 89 74 24 20 57 41 54 41 55 41 56 41 57 48 81 EC D0` |
| +0xCEACD0 CREATE_HIDE_GEAR_MOD's handler | `48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B F2 41 F6 C0 02 75 10` |
| +0x58D4E0 FindGroup | `40 53 48 83 EC 20 48 8B 81 80 05 00 00 48 8B DA 48 85 C0 74 0A 48 8B C8 E8 ?? ?? ?? ?? EB 04 48 8B 41 28 48 05` |
| +0x589190 IsGroupRemoved | `40 53 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 48 85 C0 74 2D 44` |
| +0xA0F5E0 ObjectMod SET_REMOVE_GROUP_PARTS | `40 56 41 54 48 83 EC 28 48 8B F1 45 8B E0 48 8B` |
| +0x9D9230 push a part layer | `48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 54 41 56 41 57 48 83 EC 40 48 8B 41` |
| global +0x1CF5300 `mask_in_poly` (RIP-relative) | `80 3D ?? ?? ?? ?? 00 41 8B 9C 24 B8` |
| global +0x34DBA70 the HideGearMod list (RIP-relative) | `48 8B 15 ?? ?? ?? ?? 45 85 C0 7E 17` |
| table +0x1214160 kind to slot mask (RIP-relative) | `48 8D 0D ?? ?? ?? ?? 8B 04 99 8B C8` |

Also in 1110.1020: the shadow commands' handlers are `SKIP_DRAW_IN_LOW_RES_SHADOW` setter
+0xBFC730 / getter +0xBF8300 (bit 0 of [M+0x38]) and `ONLY_DRAW_IN_FAR_SHADOW` +0xBFC0D0 /
+0xBF8200 (bit 1); the environment values' names +0x181E2D0, types +0x1261B30, defaults
+0x181F9F0 (24 bytes each), so #104-#106 above.

The working scripts and shader listings are in the session's scratchpad (game-derived; not in
the repository).
