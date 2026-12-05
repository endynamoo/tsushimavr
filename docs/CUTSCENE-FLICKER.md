# Cutscene flicker (bout 173)

The owner, bout 173, the first mission: "During cutscenes, meshes disappear, or things
flicker, or things move around. Pretty much at any point in any cutscene there are
rendering fights."

Branch `fix/cutscene-flicker` (from `feat/alpha-next`). Built and selftested; **not
headset-tested**.

Tags: **[live]** seen in the log or the recording, **[static]** read from the exe (1110.1020),
**[guess]** not checked.

## Evidence used

- `build/housekeeping/build/launcher/build/clips/bout173.mp4` (60 fps, eye tag), its log and
  `bout173_start.txt`. The recording starts at **22:03:10.90**, so video time = log time
  minus 22:03:10.9.
- Cutscenes in the log (`cutscene: started/ended`): 22:04:39 (video 88 s, the opening ride,
  60% in his eyes), 22:07:29 (259 s, 139 s long, 12 switches), 22:10:24 (434 s, 17 s, all in
  his eyes), 22:13:39 (629 s), 22:14:06 (655 s), 22:14:46 (696 s), 22:16:41 (811 s).
- In his eyes the game's shot camera is often far from his head and pointing elsewhere:
  22:04:40 to 22:04:52 "head 11.6 m from the shot (132 to 167 deg off)" [live].

## The causes

### 1. The cutscene's near plane (NEAR_CLIP), made for the shot camera: FIXED

Confidence: **high** that the mechanism is real; **medium** that it is the main thing the
owner saw (the values a cutscene sets are not in the log; the new `near:` line will show
them).

- The game sets the main view's near plane on **every blend of its environment volumes**:
  `+0x61B8EC` loads a view, `+0x61B8F8` reads the blended set's `owner + 0x1B0`, `maxss` with
  1.0, and `+0x61B908` calls **View::SetNear `+0x8074C0`** (stores `view + 0x664`, rebuilds the
  projection through vtable `+0x150`) [static].
- `owner + 0x1B0` is entry 5 of the set (`0x110 + 5 * 0x20`); entry 5 is **`NEAR_CLIP`**,
  default **10 cm** (the name table `+0x181E2D0`, defaults `+0x181F9F0`) [static]. That is the
  10 cm near of RE-NOTES.md.
- Every `steady: the cutscene's volumes change ...` line of bout 173 while the view was in his
  eyes lists **`NEAR_CLIP`** (22:04:39 to 22:04:56, 22:10:24 to 22:10:41 ...) [live]. So the
  cutscene's volumes set their own near plane, shot by shot, for the game's camera, and the
  mod's eye view used it.
- From Jin's eyes this is wrong twice: a near plane pushed out for a far shot cuts away what is
  near him (his horse's head, people beside him, his own arms: "meshes disappear"), and it
  changes at the game's shot cuts while his eyes do not cut ("flicker").
- The cinematic code also calls SetNear itself (`+0xA3298E`, `+0xA32FEF`) [static].

**Fix** (`src/game/ViewNear.h`, `OnSetNear` in `CameraProbe.cpp`): a mid hook on SetNear's
first instruction (its 20 bytes are checked first). For the views the mod poses (the eye view
in play, and Jin's eyes in a cutscene: `OwnsView`), the near plane is the mod's own, whatever
the game asks; every other view (shadows, reflections, the game's shot on the floating screen)
keeps the game's. This is also the owner's **culling sphere**: nothing nearer than it to the
eye is drawn, so a view inside a mesh shows nothing instead of its inside.

`view_near.txt` (read live by the control thread; on without the file):

| Text | Effect |
|---|---|
| (no file) | on, **45 cm (the owner: three times the first 15)** |
| `near_cull <cm>` (or a bare number) | the near plane, 1 to 40 cm |
| `game_cutscene` | in a cutscene in his eyes, the cutscene's own near plane again (A/B for cause 1) |
| `off` | the game's near plane everywhere, as before this change |

The hands and the sword: the game's own near plane in play is 10 cm; 45 cm hides anything nearer, which may clip a hand or hilt held close to the face (`near_cull 15` was the first value).
(the HMD's lenses are about 2 to 3 cm in front of the eyes, a controller held at the face is
10 to 15 cm from them) [guess: not headset-checked]. If the hands or the hilt clip in the
headset check, `near_cull 10` is the game's own value and was fine in play.

Log: `near: View::SetNear +0x8074C0 hooked` at start, `near: settings (the defaults): ON, near
plane 15.0 cm ...`, and `near: the game asks X cm for the view (play | a cutscene in Jin's
eyes), it gets Y cm` at **each change** of what the game asks. That line answers the open
question: which near plane each cutscene shot asked for.

### 2. The cutscene's depth of field, focused for the shot camera: FIXED (switch)

Confidence: **medium**.

- `DOF_FOCUS_DEPTH` (25) and `DOF_RADIUS` (26) are in every cutscene line in his eyes [live];
  both are 0 by default (no depth of field in play) [static]. The focus is the subject's
  distance from the game's camera (11 m in the opening's ride), so from his eyes the near
  scene was blurred or sharp shot by shot.
- **Fix** (`SteadyRender.h` `kEyePins`, applied in `OnSteadyBlend`): in a cutscene in his eyes,
  `DOF_RADIUS` is held at 0, as in play, **independent of `steady_render.txt`**. On the floating
  screen the game's depth of field stays. **`cutscene_dof.txt`** keeps the game's in his eyes
  too. Log: `dof: in a cutscene in Jin's eyes, no depth of field ...` and, every 5 s while it
  writes, `dof: the cutscene's depth of field turned off N times in Jin's eyes`.

### 3. Steady render's pins (`+0x61B8DB` OnSteadyBlend): not the cause

Confidence: **high** that the pins do not alternate.

- The pins depend only on `g_povRunActive` and `CutscenePovActive()` (100 ms grace), not on
  the eye or the frame. In bout 173: `steady: gameplay quality in Jin's eyes: 4806 of 37239
  blends forced ... 0 not as expected; lately: LOD_ADJUST_ACTORS` at 22:10:24 and `5252 of
  37685` at 22:10:29: **446 blends in 5 s, all 446 forced** while in his eyes [live]. One value,
  every blend: no ping-pong.
- What it does change: `LOD_ADJUST_ACTORS` back to 1 at **each switch** between his eyes and
  the screen (by design, STEADY-RENDER.md), so a polycut actor may change LOD once at a
  switch. `no_steady_render.txt` is the A/B.

### 4. The game moves its actors per shot: authored, not fixed

Confidence: **medium-high**.

- A polycut places its actors anew for each shot: bout 164 moved Jin and the scene **34 m** in
  one image (STEADY-RENDER.md), and the POV snaps it as a cut (`CutscenePov.h`, over 60 cm in one
  image). In bout 173 the 22:13:39 cutscene logged **6 cuts** in 22 s [live]. Other actors that
  are out of the game's shot may be cheated too (placed only where the shot sees them) [guess].
- From his eyes this reads as "things move around". Only the screen hides it; the far-shot rule
  (12 m) and the dwell already send many such shots to the screen. Not changed here.

### 5. Exposure and lighting per shot: not fixed

Confidence: **medium**. `EXPOSURE`, `EXPOSURE_ADAPTATION`, the rim light and fog values are in
every cutscene line [live]; the volumes are blended **for the game's camera**, so when a shot
cuts to a camera far away, the light around Jin's eyes changes with it (seen in bout 164 at
18 s). Holding them at play's values would change the cutscene's look; left for the owner to
decide (a second pin list in `SteadyRender.h` would do it).

### 6. AER and temporal passes; the shot cut flag: lower confidence

- After its `SetPose` (`+0xA3365F`) the cinematic calls **`+0x806D80(view, 1, ...)` when
  `[rbx + 0xC0] & 1`** (`+0xA33709` to `+0xA33734`): it raises `view + 0x7D8` ("a camera cut",
  read by the renderer to drop its history) at the game's shot cuts [static]. In his eyes the
  view does not cut, so one image (one eye) may lose its temporal history at each game cut;
  and when the POV itself snaps (a cut over 60 cm), nothing tells the renderer. Confidence
  **low** that this is visible: TAA is off (SMAA), and clouds and volumetrics reproject the same
  way in play without complaints. Not changed.
- Frustum culling uses the mod's eye pose, not the shot camera's: `PoseCutscene` replaces
  SetPose's matrix (`ctx.rdx`), exactly as play does, before anything reads it [static, code].
  So "culled for the cinematic camera" is **not** the cause: confidence **high**. The FOV is the
  headset's in his eyes too (`OnSetFov` owns `g_povView`; the cinematic's narrow FOV goes
  through the same `+0x8073C0` at `+0xA33704`) [static].

### 7. The HUD split's clean-world copy: not the cause

Confidence: **medium-high**. Through the cutscenes the `hud split:` lines show every image
with its pair (`88 of 88 images had the pair; 0 gave the eyes the world without the UI`) and
the same pairing as in play (`image N shows entry N-2, copied at N-1`) [live]. No sign of an
older frame in one eye. `no_clean_world.txt` remains the A/B.

## Frame evidence

Tools (scratchpad, not in the repo): `scan.py` labels each frame's eye by the tag and lists
same-eye changes; `pair.py` finds the largest local same-eye change in a window and shows the
two same-eye frames with the other eye's frame between them.

- 88 to 98 s (22:04:39 to 22:04:49, the opening ride in his eyes): 268 eye changes in 480
  frames (the window shows about 45 game images a second); the same-eye change is small
  (median 1.1 of 255) until his horse starts at 95 s, then rises with the motion. The largest
  local same-eye changes (91.2 s, 95.3 s, 96.6 s) are the near, dark masses around his horse at
  the bottom and the edges, which come and go between two images of the same eye: consistent
  with a near plane cutting near geometry, but the recording cannot tell a near-plane cut from
  motion at 30 images per eye.
- 434 to 451 s (the 22:10:24 cutscene, all in his eyes): spikes at 437.0 to 437.5 s in both eyes
  together (motion, not a one-eye flicker).
- No one-eye-only flicker (the same change in one eye and not in the other) was found in the
  windows checked. That argues against cause 7 and against a per-eye pin (cause 3).

So the recording supports "the near scene changes between images" but does not prove which
cause. The headset check below is the test.

## Headset check

1. Replay the **first mission's opening ride** (the first cutscene, the ride along the beach
   with the banners; 22:04:39 in bout 173): it is 60% in his eyes with the shot 11 to 12 m
   behind him. Look down at the horse's head and to the riders beside him. Expected: the horse
   and riders stay whole, no near parts appearing and vanishing at the game's cuts.
2. The **third cutscene** of the mission (22:10:24 in bout 173, 17 s, all in his eyes, night): look
   at the people near him; no soft or sharp focus changing per shot (cause 2), no parts cut.
3. Hands: in play, bring a hand slowly to the face; it should stay drawn until about 15 cm
   from the eyes. Draw the sword and hold the hilt near the chin.
4. Walk into a wall or a character: inside them nothing should be drawn closer than 15 cm.
5. Log to read: `near: the game asks X cm ...` lines (the cutscene's own near plane per shot)
   and `dof: ...`.
6. A/B if anything is still wrong: `view_near.txt` with `game_cutscene` (cause 1 back),
   `cutscene_dof.txt` (cause 2 back), `no_steady_render.txt` (cause 3).
