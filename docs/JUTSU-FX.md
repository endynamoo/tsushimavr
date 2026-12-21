# The jutsu effects in 3D (feat/jutsu-fidelity)

The owner, 2026-12-18: "All new jutsu shaders need the same 3d treatment the other shaders and gadgets
got. They look alright in the headset but look flat on recordings. ... And improve the fidelity of the
jutsu shaders so they have depth and beauty."

Status: built and checked offline (the preview tool below, on the software device and the graphics
card). **Untested in the headset.**

## What draws each jutsu's look

| Jutsu | What the mod draws | Painter, shader |
|---|---|---|
| Ikazuchi (lightning) | the bolts, forks, jumps, the aim's line | `render/Bolt.cpp`, `shaders/bolt.hlsl` |
| Iai Flash | the steel's trail and cut (colour 2 of the bolt) | `render/Bolt.cpp` (`game/IaiFx.h` builds it) |
| Chi-Homura | the fire along the blade, the aura | `render/Flame.cpp`, `shaders/flame.hlsl` |
| Onibi | the ghost fire's ball, its trail and burst | the same fire painter (`game/OnibiGame.cpp`) |
| Hitodama, Gofu's lights, Tsukumo, Urami, Bunshin | soul flames and spirit lights | the same fire painter, the `spirit` ramp |
| Gofu | the paper talismans | `render/Paper.cpp`, `shaders/paper.hlsl` |
| Gofu's burst, a block | sparks | `render/Sparks.cpp`, `shaders/sparks.hlsl` |
| Sumigakure, Kanashibari | the Shura realm (ink world, marks) | `render/Realm.cpp` (already read the game's depth: unchanged) |

Nothing here uses the game's own particle system; all of these are the mod's own.

## Why they looked flat on recordings

Recordings are the desktop (ffmpeg ddagrab), i.e. the game's own window: the game's swapchain image,
not the headset's. The headset's eyes get the mod's overlays on the headset's thread
(`xr/HeadTracking.cpp`, the eye loop: highlights, gadget meshes, paper, sparks, fire, lightning, the VR
menu); none of that reaches the window. For recordings, `window_sparks.txt` (on in the owner's folder)
has `render/FrameCapture.cpp` (`Submit`) draw the same painters into the game's backbuffer before it is
presented. There the gadget meshes and the Shura realm already read the game's depth of that very frame
(`slot.depth`) and the meshes the scene's light; **the sparks, the fire and the lightning did not**:
they were screen-space glows laid over everything, with no surface ever in front of them and no light
on anything round them. In the headset the two eyes' disparity still puts them at their depth, so they
"look alright"; on a flat recording only occlusion and light on the world carry depth, so they read
as stickers. (The highlights and blinks are not drawn into the window at all: that is for the XR-view
recording being built separately.)

Now the same painters get the game's depth in both places (headset: this eye's depth copy, as the
gadget meshes read it, a made frame's moved as theirs; window: the depth copied at that present), so
the headset and any recording of the window show the same 3D effects.

## The 3D treatment (render/FxDepth.h)

As the gadget meshes (`render/GadgetMesh.cpp`, `shaders/gadget_mesh.hlsl`; not changed, not shared):

- **The game's depth, per eye**: `capture::SlotDepth` of the eye's own frame (native stereo: each eye
  its own render), R32 reverse-Z; distance = `x / (d * y + z)` cm along the view's forward axis
  (`render/GameDepth.h`, near 10 cm, far 1e7 cm, the sky 0). Read where the pixel is, made frames
  moved back by the camera's turn (`movedX/Y`). Without a depth (switched off, the old warp) every
  pixel reads as the far plane: the effects show over everything and light nothing, as before.
- **Per-eye projection**: every effect was already placed in the world (cm, Z up) and projected with
  each eye's own camera (`SparkMath.h ToImage`); each now also carries its distance from the eye at
  each end of each segment/tongue (`Shown::ends`), on the same axis as the game's depth.
- **Soft depth (soft particles)**: a bolt's core is a tube of its radius, a tongue of fire a round
  body: their front surface fades out behind the game's nearer surface over about a radius, so the
  hand that holds the burning blade hides the fire's foot and a bolt goes *into* the enemy it strikes;
  their wide glow fades over a wider distance, so it wraps round what it strikes instead of being cut.
- **Light on the world**: the scene's 3D place at each pixel (its depth and the pixel's direction)
  against the effect's; the light falls off with that distance (`r^2 / (r^2 + d^2)`, held to 0 at the
  draw's box), added as a pool of the effect's colour: the struck enemy and the ground under a strike
  lit blue, a ring of firelight on the ground round the aura, the hand lit by Onibi's ball or the
  blade's fire, a parry's flash lighting the enemy. (Added, not multiplied with the image: blend
  factors are clamped to 1 on the headset's 8-bit images, so "image times (1 + light)" can not be done
  in one pass; a second pass per effect was not worth it.)
- **Cost rules kept**: no new full-screen pass, no allocation a frame (the depth's views are a ring
  in one heap), straight shader code (no loops, dynamic indexing or discard: the NVIDIA rule in
  `ShaderSet.h`), never a frame cap. The root signature holds 64 values with the depth's table taking
  one, so a draw now has 3 bolt segments (was 6), 2 tongues (was 4) or 3 sparks (was 6), each in its
  own box.

## Beauty

- **Lightning**: a thin white-hot core, a pale blue-white glow and a wide electric-blue halo that
  falls off like a lens's bloom (`1 / (1 + d)^2`, held to its box); the channel crackles across
  itself between its pinned ends (a new walk with each 40 ms jag, the same in both eyes) and is beaded
  brighter and dimmer along its length. The aim's line and the Iai steel stay steady (no crackle).
- **Fire**: the turbulence is two octaves of noise in the tongue's own frame (across it in its
  radiuses, up it in its length: it sits on the tongue at its depth, the same in both eyes), the finer
  warped by the first, rising through the body; the body is lit as a round volume (more fire seen
  through its middle); licks of brighter strands; three embers a tongue, each a short streak upward.
  The hash is sin-free (steady over the shader's whole 600 s clock).
- **Talismans**: shaded by their curl and flutter (the normal from the same bend the vertices take:
  turned from the eye is darker, edge-on darkest); seen from behind, the back of a sheet: the ink and
  seal show through faintly, mirrored, the paper a little warmer.
- **Sparks**: as they were, now behind what is nearer and with the flash lighting the bodies and
  blades round it.

## Before and after (the preview tool)

`tools/jutsu_fx_preview/jutsu_fx_preview.cpp` (built with the mod: `build\bin\jutsu_fx_preview.exe`)
draws each effect with the headset's own painters and shaders over a made-up dusk scene with a
game-like depth buffer: ground, two enemies (cylinders), a rock, the player's forearm and hand in front.
Left eye, 448 px, the software device. Left: before (test/beta f92d868e9), right: after.

| Effect | Image | What to see |
|---|---|---|
| Ikazuchi | ![](jutsu-fx/ikazuchi.png) | the fork goes behind the forearm; the bolt goes into the struck enemy; both enemies lit blue |
| Ikazuchi's aim | ![](jutsu-fx/ikazuchi_aim.png) | the line ends in the enemy, the near end behind the hand |
| Iai Flash steel | ![](jutsu-fx/iai_steel.png) | unchanged in the open (nothing in front of it) |
| Chi-Homura (black-red) | ![](jutsu-fx/chi_homura.png) | the hand hides the fire's foot; the blade's fire lights the hand |
| Crimson aura round an enemy | ![](jutsu-fx/fire_crimson.png) | the tongues behind the enemy are hidden by him |
| Fire on open ground | ![](jutsu-fx/fire_ground.png) | the pool of firelight on the ground |
| Onibi | ![](jutsu-fx/onibi.png) | the burst behind the forearm is hidden by it |
| Hitodama | ![](jutsu-fx/hitodama.png) | the soul inside the enemy is hidden |
| Hitodama, close | ![](jutsu-fx/hitodama_close.png) | the forearm lit teal by the souls round it |
| Gofu | ![](jutsu-fx/gofu.png) | the sheets' curl shades them (subtle face-on) |
| Sparks | ![](jutsu-fx/sparks.png) | after: the burst on the enemy's chest, its flash lighting him (before: an older place) |

Run: `jutsu_fx_preview <folder> [--prefix p] [--only name] [--both] [--size px]`; `--both` puts both
eyes side by side. `--hw --bench N` times the effect's draws on the graphics card at one eye's size.

## Cost

`jutsu_fx_preview --hw --bench 20`, the owner's graphics card, 2150 x 2304 an eye, the effect's draws
only (both eyes), the same views as the pictures:

| Effect | Before (ms) | After (ms) |
|---|---|---|
| Ikazuchi (3 bolts in their flash) | 0.193 | 0.367 |
| Ikazuchi's aim | 0.026 | 0.053 |
| Iai steel | 0.048 | 0.082 |
| Chi-Homura blade (12 tongues + core, close) | 0.259 | 0.463 |
| Crimson aura round an enemy | 0.091 | 0.094 |
| Fire on open ground (new view) | | 0.319 |
| Onibi (ball + burst) | 0.251 | 0.276 |
| Hitodama (7 souls) | 0.302 | 0.317 |
| Hitodama close (new view) | | 0.428 |
| Gofu (3 sheets) | 0.044 | 0.048 |
| Sparks (before 95 cm away, after 3 m: not comparable) | 0.329 | 0.030 |

The growth is the light's reach (a tongue's box from 4.5 to 6 of its radiuses, a bolt's from 12 to 14)
and the depth read. A first cut with a wider light (10 and 18 radiuses) and three noise octaves cost
0.99 ms for Chi-Homura; it was trimmed to the above. Lightning lasts 0.45 s a strike.

## Headset test

1. Chi-Homura: the fire's foot hidden by the hand that holds the blade; the hand and forearm lit orange.
2. Ikazuchi: the bolt goes into the enemy rather than over him; the enemy and the ground round him lit
   blue in the flash; the crackle; no box edges round the light.
3. Onibi in the hand: the hand lit by the ball; a burst behind a body hidden by it.
4. Hitodama / Gofu's lights: souls behind an enemy hidden; light on the hands.
5. Gofu: the sheets' shading as they flutter; from behind, the ink faint and mirrored.
6. A parry's sparks: the flash lights the enemy and the blades; sparks behind his arm hidden.
7. Recording (window_sparks.txt on): the same in the window.
8. Frame rate: no drop with Chi-Homura's aura on and the blade burning.
