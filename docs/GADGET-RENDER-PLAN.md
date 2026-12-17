# The gadgets "fully shaded with the game": plan

Written 2026-12-05. Nothing here was run in the game. Tags as in RE-NOTES: **[static]** read in
the exe (build v1053.9.1110.1020), **[live]** measured before (cited), **[trace]** from
`draw_trace_2.log` (2026-12-05 20:02, in the game folder), **[guess]** not checked.

## 0. What the owner wants, and what is there

The owner: the gadgets on Jin (the gourd, the kunai, the sticky and the smoke bomb), worn and
held, "fully shaded with the game". Today they are the mod's own meshes (`render/GadgetMesh*`,
`shaders/gadget_mesh.hlsl`; the game's models of the gourd and the kunai pair where
`gadget_models.bin` is there, balls for the bombs), drawn over each eye's finished image in the
headset:

- **Lit roughly:** by each eye's game image around them (five loads of `t1`), so they get
  darker in shade, but have no direction of light, no shadow of their own and cast none.
- **No game depth:** they have a depth buffer of their own with alpha-0 shapes of Jin's arms
  and torso (`kOccluderBall`, `kOccluderTube`), so his body hides them, but nothing else does:
  a gourd in the hand shows through a wall, a fence or an enemy.

Three ways were asked about: (a) the game's own models on Jin's skeleton, (b) our meshes with
the game's depth and lighting, (c) better approximations.

## 1. (a) The game's own models on Jin

### 1.1 How the game hangs a thing on Jin [static, live]

- An entity's place is its parent (`+0x38`), a joint (`+0xF0`, an int; -1 is the parent's
  root) and an "attached" byte (`+0xF4`), with its local place at `+0x120`. `GetPosition`
  (`+0x93C070`) reads exactly these: with a parent and the byte set, the local place times the
  parent's joint matrix (`[parent + 0x278] + (joint + 1) * 0x40`). The ammo classes (`CAmmo`,
  `CBomb`, `CGrenade`) use it too (RE-NOTES "Arrows in flight").
- Jin's **carried things** (`[Jin + 0x9C8] + 0x40`, vtable `+0x1208CB0`) are such entities: the
  mod already moves the katana between joints 592 and 637 by writing `+0xF0`, and the game
  draws it there, fully lit and shadowed [live, RE-NOTES "Carried objects"]. That is the
  mechanism (a) needs.
- **Their types are the weapon type enum** (its names' pointers at `.data +0x17B7830`): every
  type seen live matches it: 6 `Tanto` (joint 594), 7 `Katana` (592/637), 10 `Mediumbow`
  (joint 5), 13 `Quiver` (joint 5), 41 `KatanaSaya` (592), 42 `TantoSaya` (594). The rest of
  Jin's 19 slots, by the same table: 1 `BrutalStance`, 2 `QuickFire` (on joint 10, his chest),
  3 `Carry`, 4 `Challenge`, 5 `StealthKill`, 22 `Interact`, 23 `Heal`, 24 `Focus`, 25
  `GrappleRope` (joint 637; the "arrow" guess in RE-NOTES), 28 `Whistle`, 35 `Flute`, 37
  `HeroEmote`, 57 (past the names read).
- **Those slots are empty at rest.** In the tanto probe logs of bouts 152 to 161 (430 samples
  each) every one of them has a box of 0 (no model): only the katana (Z -23.7..85.6), the
  tanto (-9.4..36.1), the bow (-79.5..84.5) and type 57 (a 10 cm cube) have one [live]. Bout 39
  listed the same 19 things 0.3 s after a gadget's RB: nothing was added for the throw [live].
  So the game keeps a slot per use (`QuickFire`, `Heal`, `Throw` 12 is not in Jin's list) and
  fills it, if at all, only while it plays that use. Whether it does, and with what model, is
  what `gadget_probe.txt` now logs (section 4).

### 1.2 Which gadgets have a game model at all [static, from the asset work of 2026-12-03]

`tools/gadget_models.py` searched the unpacked meshes: there is no gourd, kunai or bomb prop
for Jin's hand. The gourd (`hero_wandering_armor_bottle.xmesh`) and the bound kunai pair
(`hero_ghost_throwing_dagger.xmesh`) exist only as parts of two armours' skinned meshes; the
bombs have no mesh (their textures are drawn by the effects). The thrown kunai and bombs are
ammo entities (`CAmmo`, `CGrenade`) that fly with what their prefab gives them.

### 1.3 So: (a) is not available today

- **The gourd and the bombs:** no model the game could hang on him. An armour part cannot be
  borrowed: it is skinned into the armour's own mesh, loaded with that armour.
- **The kunai:** only if the game itself puts a kunai model in a carried slot during its throw
  (1.1). Then the slot can be kept on a joint the mod poses (as the tanto's sheath, joint 594,
  is posed today), with the game's full lighting, shadows and depth. The probe answers it.
- **Spawning an ammo entity and parenting it** (`+0x38`, `+0xF0`, `+0xF4`) would give the
  thrown kunai's look, but means calling the game's spawn from the mod, keeping the entity
  alive, unlaunched and out of physics and AI: not safe to build without the game running,
  and not for the bombs or the gourd. Not chosen.

## 2. (b) Our meshes with the game's depth and light

### 2.1 Depth: ready to try [trace, static]

- `draw_trace_2.log` (2026-12-05) answers what `GAME-DEPTH-PLAN.md` waited for: the main
  view's depth (2560x1440 `D32_FLOAT_S8X24_UINT`, 1448 draws, cleared with flags 3 to depth 0:
  reverse-Z) is in **`NON_PIXEL_SHADER_RESOURCE` (0x40) at every present**, never aliased or
  discarded, no mismatched barrier, and its lists run on the game's one direct queue.
- Everything else is on main already: the read-only hooks that find the main depth
  (`render/MainDepth.cpp`, native stereo's), the copy at present into each capture slot
  (`FrameCapture.cpp`, `GameDepthCopy`), the shader's test against it (`gadget_mesh.hlsl`
  `t2`, `GameDepthInput`, `game_depth_selftest`).
- **Built now** (section 3): `game_depth.txt` turns them on for the gadget meshes alone.

### 2.2 Light: the game's own is not reachable yet

The game is deferred (an `R16G16B16A16_FLOAT` scene target with ~370 draws [trace 1]).
Drawing our meshes into its G-buffer pass would light and shadow them as the game's own, but
needs the G-buffer's targets and layout, the pass's root signature and its per-frame constants,
none of which are known; drawing into its shadow maps the same for the cascades. Weeks of
trace reading, and fragile across builds. Not now.

## 3. (c) and what was built: `game_depth.txt` (OFF by default)

- **The switch:** `game_depth.txt` in the game folder **when the game starts** (the depth hooks
  install only then). Optional text: the bias in cm, then near and far (`3 10 1e7` by
  default), and the lines `depth_state=0x40` (the measured state; change it only from a new
  trace) and `copy=buffer`. Deleting it while the game runs turns the depth test off.
- **What it does:** each present copies the game's main depth into the slot with that image
  (the same copy native stereo uses, state 0x40), and the headset draws the gadget meshes with
  it: a mesh pixel more than the bias (3 cm) behind the game's surface is not drawn. So a wall,
  a fence, an enemy, Jin's own hand and arm hide them. The occluder shapes stay until the
  headset shows they are not needed.
- **Not with native stereo** (its image is the middle view's): the meshes keep their own depth.
  The desktop window's meshes (recordings) are drawn before the copy, so they do not use it yet.
- **Log:** `game depth: game_depth.txt is there: ... depth_state=0x40 (measured, draw_trace_2)`,
  `native stereo: the main depth is ...` once found, `game depth: the gadget meshes are hidden
  behind the game's surfaces (its depth of the same image)`, and every 10 s
  `game depth: copies=N misses=M main depth found, the gadget meshes read it`.
- **Cost:** one 14.7 MB copy per frame on the present queue.

The image-based light stays: it already follows the game's shade on Jin's body. Better
approximations (a sun direction, a contact shadow from his body) are possible but are not "the
game's shading"; they wait for what the owner says after the depth test.

## 4. The chosen path

1. **Now: (b) depth**, behind `game_depth.txt`, off by default. It fixes the worst of "flat and
   showing through things" with no change to the game's frame.
2. **Find out (a) for the kunai** with `gadget_probe.txt` (read only): it now also logs each
   change of Jin's carried things: `gadget probe: thing <ptr> type <t> changed: joint <j>,
   data <ptr>, box LOADED/none X .. Y .. Z ..`. If a kunai (or any gadget) appears in a slot
   (type 2 `QuickFire`, 12 `Throw`, 23 `Heal` or 25) during the game's own throw or heal, that
   slot can carry the game's own model on Jin: keep it loaded and move it with `+0xF0` to a
   joint the mod poses, as the tanto's sheath. That is a plan of its own once the log shows it.
3. **The bombs and the gourd** stay the mod's meshes (no game model exists), with the game's
   depth and the image's light.

## 5. Headset checks

**Bout 1: the depth (`game_depth.txt` in the game folder before starting the game).**

1. Outdoors on foot. Take the gourd in a hand and hold it out at a wall or a tree: it shows in
   front; pushed into the wall it disappears where it goes in, not before.
2. Hold it behind an enemy or a fence post: hidden behind them.
3. Look down at the worn gadgets: whole, not cut by his armour (the bias, 3 cm; try `1` and
   `5` as the file's text if they are).
4. The sky and far hills never hide them; no flicker, black frame or frame-time change.
5. The log has the `game depth:` lines above with `copies` going up and `misses` 0.

**Bout 2: the probe (`gadget_probe.txt`).** Throw a kunai with the game's own RB (the right
grip away from the gadgets), then a smoke bomb, then heal with D-pad down. Read the `gadget
probe: thing` lines around each: a slot that gets `box LOADED` and new data during the throw
is the way to (a).

## 6. 2026-12-14: the root causes, and the fix (`fix/gadget-render`)

The owner: "Can we finish shading and fix the z-depth of the gadgets, with research, so we can
implement a root cause fix." `game_depth.txt` has been on by default since 2026-12-10.

### 6.1 How they are drawn (unchanged)

In the headset, after each eye's blit, over the finished game image (`HeadTracking.cpp`,
`gadgetmesh::Draw`): their own depth buffer (forward-Z, `LESS`), alpha-0 stand-in shapes of the
arms and torso (`kOccluderBall`, `kOccluderTube`), then each gadget, with the game's depth of the
same present at `t2` (reverse-Z, copied in `FrameCapture.cpp` from the main
`D32_FLOAT_S8X24_UINT` in state `0x40`), a pixel more than the bias (3 cm) behind the game's
surface left out. Lit by the eye's game image around them (five reads) times a direction term.

### 6.2 Why the depth was wrong [live, the owner's logs of 2026-12-13/14]

1. **Upscaling: no depth at all.** `maindepth::Acquire` took the main depth only when it was the
   presented image's size. Under the game's FSR quality modes the depth is the render size:
   `the game's own resolution is now 1792x1920, its output 2688x2880` and `the main depth is
   ... (1792x1920 format 20)` (12:05:18), after which every present missed:
   `game depth: copies=17794 misses=93921` (12:40). The same in four of today's runs (1976x2112
   under 2960x3168 too). So while upscaling the gadgets showed through every wall, fence and enemy.
   With native AA (the render size is the image's) the copy worked (`misses` ~150 at load only).
2. **The stand-in shapes** (bout 115) stayed on top of the game's depth: an 11 cm tube from the
   hips to the chest and 5-6 cm tubes for the arms, thicker or thinner than the real armour, hid
   belt and held gadgets where no arm was, or let them show where the arm was thinner.
3. **Recordings** drew the window's meshes before the depth copy, so they had none.
4. Not causes: the convention (reverse-Z, near 10 cm, measured), the eye (each present copies its
   own depth into its own slot: under native stereo's two renders each eye gets the depth of its
   own render; the old depth warp is the only mode without, and it is not used), the
   frame (colour, depth and the meshes' camera are of one present). Left: the TAA/FSR jitter puts
   the depth up to half a render pixel off the unjittered output; the 3 cm bias covers it inside
   a surface, at silhouettes it is under a pixel.

### 6.3 Why not (a), the game's own renderables

- The game's carried things never hold a gadget: `gadget_probe.txt`'s log of the owner's run of
  2026-12-13 (tsushimavr.9.log, 156 lines) shows only the katana (7), tanto (6), bow (10),
  quiver (13), the sheaths (41, 42) and the grapple (25, no model) change, through throws and
  heals. There is no prop for a kunai, gourd or bomb to hang on a joint (section 1).
- Drawing into the game's G-buffer needs its pass's root signature, targets and constants; the
  native stereo work (docs/NATIVE-STEREO.md B12/B13) has shown how much of that state the two
  renders share and how fragile it is. Not this week.

So (b) is the root-cause path: our pass with the game's own depth at every size, the game's own
surfaces instead of stand-ins, and the game's own light direction.

### 6.4 What was built (words in `game_depth.txt`, each on by default)

- `scaled=1`: the main depth is taken when it is the image's size, **or** the game's render size
  under its upscaler (not larger, at least a third across, the same shape within 1%:
  `gamedepth::DepthFitsImage`). The shader already reads the depth by its own size (stretched).
  The old depth warp (Part A) needs the image's size and checks it (`SlotDepthIsImageSize`).
  Log: `game depth: the main depth 1792x1920 for the 2688x2880 image: the game's render size
  under its upscaler, copied and read stretched (scaled=1)`, and `game depth: the gadget meshes
  are hidden behind the game's surfaces (its depth of the same image, at the game's render size
  under its upscaler, read stretched)`.
- `occluders=auto`: a draw that has the game's depth leaves the stand-in shapes out (the game's
  depth has his real arms, hands and armour). Without the game's depth they are drawn as before.
  `occluders=keep` draws them anyway.
- `light=game`: the direction term is the game's own directional light (the sun, or the moon at
  night): the time-of-day state `+0x14AD970`, `+0x90`, blended by `+0x65A830` from the sun
  `+0x10` and the moon `+0x70` (`render/SceneLight.h`, both places checked by their bytes at the
  first use). Turned to the sign that points up. The image's light around stays (it carries the
  game's shadow and exposure). Log once `gadget light: the game's directional light ... found`,
  and every 10 s `gadget light: the game's light raw (x, y, z), toward it (...)`.
  `light=above`: the fixed light, as before.
- Recordings: the depth copy is recorded before the window's meshes, which now use it too.

Cost: none new on the GPU (the same one copy per present; the render-size depth is smaller, 13.8
MB instead of 31 MB at 2688x2880 under FSR quality); a few fewer draws (the stand-ins); one 12-byte read per
image on the CPU.

### 6.5 Still approximate

The gadgets do not cast or receive the game's shadows: a gadget in a shadowed spot gets the
darker image around it, but no shadow edge across it. That needs the sun's cascades (shared with
native stereo's shadow work) or the G-buffer: beta+.

## 7. 2026-12-16: both eyes under native stereo (`feat/gadget-shading`)

The owner (queued 2026-12-14): "Gadget shading and depth: finish the shading on the body gadgets
(kunai, gourd, bombs, quiver) and fix their depth against the world and the body. Research first,
so the fix goes in at the root."

### 7.1 What the logs show [live, tsushimavr.log 2026-12-15 15:43-16:05]

- The game's depth is copied and read at every present since section 6: `game depth: the main
  depth 1792x1920 for the 2688x2880 image: the game's render size under its upscaler, copied and
  read stretched (scaled=1)`, then `copies=81127 misses=188` at 16:05 (the misses are loading
  screens). The light is the game's: `gadget light: the game's light raw (-0.050, -0.636, 0.770)`.
- Native stereo runs whole pairs per tick: `sync stereo: native_stereo.txt is there: on (...
  eyes=1 ...): BOTH EYES rendered in each tick (the left by the first render, the right by the
  second)`.

### 7.2 The root cause: the right eye drew the left eye's overlays [static]

With `eyes=1` (`syncstereo::PairsPerTick`) the camera hook (`OnSetPose`) runs once per tick, for
the left eye. The right eye's view was made from it (`g_secondEye = rendered`, then
`RecordSecondEye`): its camera and head were moved to the right eye, **but its overlays were the
left eye's, copied** (the comment there, "the right eye's image has the left one's pose", was
from the alternating eyes, where it was true). So in the right eye:

1. **Depth against the world and the body was wrong.** The gadgets were drawn at the left eye's
   pixels over the right eye's image, and tested against the right render's own depth at those
   pixels: a kunai on the forearm was compared with whatever the right eye sees 3.2 cm x (1 / its
   distance) of the image to the side, so it was cut where it should show and showed through the
   arm or belt where it should be hidden. With no disparity between the eyes its place in depth
   was also wrong (the two images agree only at infinity).
2. **The light differed between the eyes.** Each eye read the light from its own image at each
   pixel: what lies behind a held gadget differs between the eyes (parallax), and per pixel it
   showed through the gadget as light and shade.
3. The same held for the scabbard's highlight, the markers, the sparks and Chi-Homura's fire.

### 7.3 The fix

- **Each eye its own overlays** (`ProjectOverlays` in `game/CameraProbe.cpp`): the right eye's
  view projects all of them again with its own camera (`cameramath::EyeView(pairCentre, 1, ...)`),
  the same placed shapes, light and tick; the sparks and the fire keep one burst and one scene per
  pair (`ForPair`). Log: `gadget meshes: from now on native stereo's right eye projects its own
  overlays from its own camera (N pairs): meshes left L right R, the first one D px apart (of
  2000)`, again every 10 s.
- **One place for a shape's light** (`Instance::spot`, `gadgetmesh::ImageSpot`,
  `gadget_mesh.hlsl`): the light around a shape is read at its origin (ten reads, 3% and 6% of the
  image's height around it), not under each pixel, so what is behind it no longer shows through
  it. The sun or moon's direction (section 6) shades it on top.
- **Both eyes lit the same** (`game_depth.txt stereo_light=left`, default): the right eye's
  shapes read that light from the left eye's image of the same pair, at the place the left eye's
  read it (the right instance's `spot` zw is projected with the left camera). Only when both
  images of one pair are there; else each its own. Log once: `gadget light: the right eye's
  gadgets read their light from the LEFT eye's image of the same pair ...`.
- **No flicker on the armour, an even edge at the arm** (`edge=soft`, `fade=2`, defaults;
  `gamedepth::SoftKeep`): the depth test fades over 2 cm around the bias instead of a step, so a
  kunai flat on the bracer or the gourd against the belt does not flicker in and out with the
  game's jitter, and it is mixed over the 2 x 2 depth texels around each pixel, so the edge where
  his arm crosses a gadget is smooth at the game's render size (1792x1920 under 2688x2880), not a
  stair that moves each frame. `edge=hard` is the test before.

Cost: the right eye's overlays projected on the CPU once more per pair (42 shapes at most); ten
reads of the image per pixel instead of five, four of the depth instead of one. No new copies.

### 7.4 Still approximate

No shadow edge across a gadget (section 6.5). The game's frame generation (`game_fg.txt`) shows
made frames between the rendered ones; the overlays are of the rendered frame.

### 7.5 Headset check

Native stereo on, outdoors in the sun. Close one eye, then the other: the kunai on the left
forearm and the gourd on the belt sit in the same place on the armour in both, with the same
light and colour. Cross the right arm over the left forearm: the kunai hides behind it in both
eyes with a clean edge. Hold the gourd in front of a tree, then the sky: its light changes as a
whole, not in patches. The log has the two lines above.

## 8. 2026-12-16 afternoon: real shading, the hand in the depth, the game's arrow look (`fix/gadget-polish`)

The owner in the headset (session from 12:09, bout 358): "Gadgets need real shading - they look
flat", "Kunai Z depth buffer needs to be implemented - currently it doesn't respect VRIK depth and
game depth; looks flat", "Multi arrows need to be the same arrow mesh".

### 8.1 What was wrong [live, bout 358; static]

- **Shading.** One light per vertex (0.45 + 0.55 N.L) times the game's image around the shape,
  per channel. A dark texture (the game's kunai blade, `assets/gadget_models.bin`) came out black
  (bout 358 at 08:32: the three kunai between the fingers are black claws), steel had no shine,
  and the image's colour was taken as the light's: over grass every gadget went olive.
- **Depth.** The game's depth hides a mesh only where its surface is more than its bias (3 cm)
  in front, and the stand-ins of his arms are left out where it is used: a finger is under 2 cm
  thick, so a kunai between the fingers and the handle in the fist were drawn over the fingers.
  On a made frame (game FG) the depth read is the newer image's, but the meshes are held halfway:
  every depth edge was off by the camera's turn (the `fg overlays 10 s` line: 5 to 20 px on
  average, up to 100).
- **Arrows.** The extra arrows (`kArrowHeld`) and the quiver's (`kArrowShaft`) were plain tan
  cylinders; the game's nocked arrow beside them (bout 358 at 22:42) is black lacquer with gold
  bands, rust-red under barred white feathers. Their vanes were single quads, seen from one side.

### 8.2 What was built

- **Per-pixel shading** (`render/GadgetShade.h`, `shaders/gadget_mesh.hlsl`; the math is tested in
  `gadget_mesh_selftest`): the scene's light is the image around the shape as a grey card's
  (0.18), the game's own exposure, but only 0.3 of its colour; the eight reads around it weighed
  by the way each surface faces (a side to the sky is lit by it); the game's sun or moon (its
  direction `+0x90`, its colour from the sun's `+0x20` and the moon's `+0x80`, the brighter one's,
  static: the blend `+0x65A830` weighs them there) takes 0.3 to 0.6 of the light by how high it
  stands, by N.L; Blinn-Phong for its highlight and Schlick's Fresnel, the image as what the
  surface mirrors (the reads above or below for a reflection toward the eye: sky over ground).
  Steel (the vertices' new `m`: the kunai's blade and ring, an arrowhead; a file's kunai by its
  colour and its blade's height) reflects about half the light in its own grey, wood and cloth
  0.04. A held shape is shaded by its fist: a sphere's occlusion and shadow (`HoldIn`).
- **The hand in the depth** (`game/HandDepth.h`): while a hand holds a gadget, kunai or arrows,
  its five fingers (the IK's own joints and tips, read after the fingers are posed and kept in the
  frame of the hand's target, as the slots between the fingers) are drawn first into the meshes'
  depth as tubes, `kOccluderFinger`, also where the game's depth is used. The meshes keep their own
  depth among themselves (three kunai in a fan sort per pixel).
- **Made frames**: the game's depth is read where the newer image had the pixel
  (`GameDepthInput::movedX/Y`, the overlays' camera shift).
- **Arrows**: both arrow shapes rebuilt in the game's look (`ArrowLook`), barred vanes from both sides.

`gadget_mesh_selftest --render-lit <gadget_models.bin or -> <out.png>` draws six of them lit over a
sky and field, to compare (bout-free before/after frames).

### 8.3 Forged steel, not chrome (the owner's QA of 9217b007e, ~14:00: "metal too smooth, needs roughness")

Steel's roughness was 0.32 (Blinn-Phong exponent 188: a mirror with a pin highlight). Now it is
0.45 on average and varies over the blade between 0.35 and 0.58 (`GadgetShade.h`
`SteelRoughness`), from a value noise of the shape's own place: brushed streaks fine across the
blade and long along it, and forge marks about a centimetre across. Half of the sun's highlight is
an Ashikhmin-Shirley lobe brushed along the shape's Z (sharp along the grooves, wide across them);
what it mirrors is blurred by the roughness, and a rough surface mirrors at most 1 - roughness at
a grazing view (Lagarde's Fresnel). Its colour darkens in the forge scale and toward its edges as
seen. Wood, cloth, the gourd and the feathers keep 0.62. Placement and depth are untouched.

### 8.4 The mod's own kunai, and extra arrows that copy the game's (~15:10 to 15:35)

- "Give kunai your darker model with rough metal": every kunai the mod draws (worn, held, the
  multi-hold fan, lying) is now its own model in forged steel (`kKunaiOwn`, kept beside the models
  file's kunai). `kunai_model game` in torso_gadgets.txt draws the file's again (`own`, the default).
- "The shading should match more" (the extra arrows beside the game's nocked one): each extra
  arrow is the game's moved sideways (`MultiHold.h ChildToGame`), so each of its pixels reads the
  same point of the game's arrow in the eye's image (the shader projects the point less that step
  with the same rows) and takes the game's own lit colour there where it is alike
  (`GadgetShade.h CopyTrust`: about the same hue, a near-black one whatever its hue, within 16
  times as bright or dark). A read that misses (the sky past the arrow's edge, the grass) keeps
  the mod's own shading. Live words in multi_hold.txt: `arrow_match <0..1>` (0.9; 0 the mod's own
  shading), `arrow_tint <r> <g> <b>` and `arrow_brightness <x>` (each 0.2 to 3) over it.

### 8.5 Still approximate

- The light is read around the shape's origin in the image; an object half in a shadow's edge is
  lit as one. No shadow from the world on the shapes (the game's shadow maps are not read).
- The fingers' depth is a tube per bone (no palm): the back of the fist is the game's depth.
- The arrows are the mod's shapes in the game's colours, not the game's arrow mesh (no game file).
