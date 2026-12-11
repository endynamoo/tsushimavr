# The eye anchor

> **Status (2026-12-10):** Built and the default camera (`camera_eye.txt`). The camera anchor on top of it is ✅ in the README ([CAMERA-ANCHOR.md](CAMERA-ANCHOR.md)).

Status (2026-12-04): built, tested offline (`eye_anchor_selftest`, 82 of 82 selftests pass),
**not tested in the headset**. The default camera. `camera_legacy.txt` gives back the old one.

2026-12-05: on foot, the anchor bubble (docs/CAMERA-ANCHOR.md, `anchor_bubble.txt`, on by
default) now places the view from Jin's drawn neck base, rigidly; this resolver's spring still
runs but its result cancels there. It still places the view in the saddle and whenever the
bubble is off or has no fresh pose.

The owner, 2026-12-04: "Rework the camera probe: make the camera a child of a sphere that
sits inside [Jin's head], and call out everything we want from it", and "make sure we have
a toggle in case we have to ship the old camera system".

Code: `src/game/EyeAnchor.h` (pure logic), wired in `src/game/CameraProbe.cpp`
(`PlaceEyeAnchor`, `HideInSphere`, `PublishHeadOffset`, `TurnJin`'s auto-centre gate, and the
switches in `ControlThread`). Tests: `tests/eye_anchor_selftest.cpp`.

## Why

The view was placed by pieces that each moved it on their own, one after the other, in
`OnSetPose` and the pose job:

| Piece | What it did | Where |
|---|---|---|
| Head smoothing | his newest root plus the head's offset, smoothed over 0.25 s (first order) | `CameraMath.h HeadAnchor` |
| The game's moves | on his head, unsmoothed, sliding on in 0.06 s and off in 0.35 s | `MoveView.h MoveAnchor` |
| Riding | the eye's height smoothed again against the horse's root (0.2 s) | `CameraMath.h RideHeight` |
| Upright | his lean taken out of the head the view hangs on | `NativePosture.h UprightHead` |
| The game's crouch | the head held at his standing height (commit 8cdded3) | `NativePosture.h StandingHead` |
| The auto-centre | his body moved so his head is under the view | `CameraProbe.cpp CentreJin` |
| Hiding the head | the whole head block, joints 17 to 493, collapsed | `CameraProbe.cpp CollapseHead` |
| Parts near the eye | in the saddle and the game's moves, upper-body joints within 18 / 28 cm | `NearCull.h` |
| Cutscenes in his eyes | their own placement, with the far-shot handover | `CutscenePov.h`, `PoseCutscene` |

They fought. The crouch button first turned the auto-centre off (it needed standing hips) and
let the view follow his leaned head down ("the camera ramps down way too much and
auto-centering gets overridden"). 8cdded3 then held the view at standing height ("the camera
stays up when it should follow").

## The design

**One anchor.** A small sphere (8 cm, `eyeanchor::kRadius`) inside Jin's head: his head joint
(18, read before any edit, with upright and the body turn: `PublishHeadOffset`), plus the
calibrated eye offset (`eye_offset.txt`, forward and up). The headset's pose is applied
relative to it as before (`CameraMath.h ComposeView` with the recenter), so the player's own
head (room scale, a real crouch, leaning) adds on top of wherever the anchor is.

**Every mode only proposes.** A proposal is an offset from Jin's newest root (world axes, cm),
a weight (0 to 1), a priority, and time constants (horizontal and vertical):

| Mode | When | Proposes | Priority | Time (h / v) | Auto-centre |
|---|---|---|---|---|---|
| `foot` | always, with Jin readable | his head | 10 | 0.25 / 0.25 s | yes |
| `room` | room scale moved him under the player in this image (`RoomMove.h` total changed) | his head | 20 | 0.25 / 0.25 s | yes |
| `crouch` | the game's crouch on foot (hips 40 to 76 cm over his root to start, until over 82: `CrouchLatch`), and 0.6 s after it (`CrouchGate`) | his head, followed down (`CrouchHeight`) | 40 | 0.25 / **0.12 s** (`eye_anchor.txt`) | yes |
| `ride` | in the saddle | his head; the height smoothed again against the horse (`ride_camera.txt`) | 50 | 0.25 / 0.25 s, then RideHeight 0.2 s | yes (the saddle's own centring) |
| `climb` | the game climbs with him (`TurnJin`'s climb state) | his head | 60 | 0.25 / 0.25 s | **no** |
| `standoff` | a standoff runs (`Standoff.h Running`) | his head | 70 | 0.25 / 0.25 s | yes |
| `move` | one of the game's moves (`GameMove.h`), unless `no_move_view.txt` | his head | 90 | 0.02 / 0.02 s | no |
| `cutscene` | a cutscene seen from his eyes | placed by `CutscenePov.h` (its own path); noted in the log | 100 | at once | no |

The time constants keep what the old pieces did: a 0.25 s spring has the same lag for a
steady move as the old 0.25 s first-order smoothing, and smooths the walk's bob a little more.

**One resolver** (`eyeanchor::Resolver`):

1. **Blend.** The highest priority first, its proposals sharing by weight; what their weights
   leave (1 minus their sum) goes to the next priority down. The largest share wins.
2. **Smooth.** A critically damped spring on each axis, at the blended time constants, on the
   offset from his newest root (so a run or a room-scale step moves the anchor at once; only
   the head's offset is eased). It is solved exactly for each step, and it never crosses a
   target that has stopped: when the time grows (the crouch's rise handed back to on foot)
   its speed is cut to the new spring's, never the place. After a gap over 0.5 s (a menu, a
   load) it starts again on the target.
3. **Ride.** When `ride` wins, the height is smoothed again against the horse's root, as
   before.
4. **The auto-centre.** The winner decides whether it runs (`CentreAllowed`). On foot it also
   needs him upright: hips over the crouch, level, not rolling (`CentreGate`, the same as
   8cdded3's `UprightAllowed`). The crouch never turns it off.
5. **The log.** Once a second:
   `anchor: proposing foot crouch; winner crouch (foot 12, crouch 140 of 152 images); up to 3.1 cm from its target; auto-centre 152/152; eye offset 0.0 forward 8.0 up cm`.
   And `anchor: the game's crouch STARTS (hips 55 cm up, head 128 cm, standing 168 cm): the
   anchor follows his head` / `... ends` as the crouch button goes down and up.

**The crouch's gap (after bout 223, UNTESTED IN GAME).** Running, his hips sit at 81 to 82 cm,
on the old 82 cm line: the crouch started and ended several times a second (205 false starts in
bouts 218 to 223, 9 in three seconds of Mushin's run), each time the crouch's 0.12 s height
spring won over the on foot 0.25 s. The crouch now starts at or under 76 cm and ends over 82
(`EyeAnchor.h CrouchLatch`; the button's crouch holds 67 to 71). In the log: no `crouch STARTS
(hips 81|82 cm up)` while running.

**The crouch.** In the game's crouch the anchor follows his (upright) head down, at most
`crouch drop` (60 cm, `eye_anchor.txt`) under his learnt standing head, eased by the crouch's
spring: 0.12 s, about 95 % of the way in 0.28 s, never past his head. It rises at the same pace
for 0.6 s after the crouch. The real head height adds on top (the headset), and the auto-centre
keeps running throughout.

**Legacy is kept warm.** The old pieces still run every image (their results are used only
with `camera_legacy.txt`), and the resolver starts from the old pieces' anchor whenever the
switch comes from legacy, so switching either way does not jump.

## The toggle

| File | What |
|---|---|
| `camera_legacy.txt` | The old camera, untouched: HeadAnchor, MoveView, RideHeight, 8cdded3's crouch hold, the whole head hidden. Read every half second; the log says `anchor: the camera is the legacy (camera_legacy.txt)` or `... the eye anchor`. On the launcher's Debug page, last, under "Fallbacks to old code" |
| `eye_anchor.txt` | `<crouch time s> <crouch drop cm> <sphere radius cm> <margin cm>`, defaults `0.12 60 8 4`. A number left out or out of range keeps its default. A development switch |
| `eye_sphere_hide.txt` | Hide only what of his head reaches into the sphere (below). Off by default. A development switch |

**The default is the eye anchor.** It changes three things against legacy: the crouch follows
him down (the bug), the auto-centre is off in a climb and in the game's moves (the game has
his body there), and the vertical easing is a spring instead of a first-order lag. Everything
else proposes what the old pieces did. If the headset test below fails and there is no time
to fix it, ship with `camera_legacy.txt` (or flip `eyeanchor::kDefaultPath` to `Path::Legacy`).

## Gear near the eyes

**Now.** The whole head block (joints 17 to 493: the face, hair, helmet and mask) is
collapsed in play (`CollapseHead`), and in the saddle and the game's moves the upper body's
joints near the view are shrunk (`NearCull.h`).

**With `eye_sphere_hide.txt`** (`eyeanchor::SphereHide`, in `HideInSphere`): only the head
joints whose parts may reach into the sphere are shrunk: a joint within the sphere's radius
(8 cm) plus the margin (4 cm) plus how far a part reaches from its joint (6 cm), at the view
(the headset's pose included, as `CullNearEye` has it). It shows again 3 cm further out, so the
edge does not flicker. The skull (17) goes whenever any face joint goes: leaving it out of a
collapse stretched the face and hair (RE-NOTES.md). Without a fresh view it falls back to the
whole head. The log: `anchor: N of 477 head joints in the sphere hidden (...)`.

It is **off by default**, for two reasons that only the headset can settle:

- The head is one skinned mesh over these joints; shrinking some and keeping others can
  stretch the triangles between them (the face did, without joint 17).
- Joints are not meshes. The helmet and the hair hang on joints near the skull, so most of them
  fall in the sphere and still go; what this can show is only what hangs on joints further
  out. Showing the helmet whole and hiding only what is in the eyes needs the draws, not the
  joints (HEAD-SHADOW-PLAN.md A or B), or the game's own gear switch (below).

## Research: how the game shows the helmet and mask

Static, from the game's executable (image base 0x140000000; RVAs below are from it; nothing
was run). [static] is read from the disassembly, [guess] is not.

**The script commands** register a handler for each name; the handler's pointer is written
just before its name in the big registration function (+0xE7060 to +0x32ADE1) [static].
(That means HEAD-SHADOW-PLAN.md's two shadow commands are swapped: `SKIP_DRAW_IN_LOW_RES_SHADOW`
is +0xBFC240, bit 0, and `ONLY_DRAW_IN_FAR_SHADOW` is +0xBFBBE0, bit 1 [static].)

| Command (string) | Handler | Calls |
|---|---|---|
| `SET_DISPLAYED_GEAR_IN_SLOT` (+0x1284060) | +0xCFCD50 | +0x5903C0(obj, slot, kind, ptr, int) |
| `RETRACT_DISPLAYED_GEAR_IN_SLOT` (+0x1284080) | +0xCEF610 | +0x58F610(obj, slot): the slot to -1 |
| `SET_DISPLAYED_GEAR_IN_INFERRED_SLOT` (+0x12840A0) | +0xCFCD40 | +0x590390, then +0x8DD500(mgr, obj, kind, ptr, int) |
| `RETRACT_DISPLAYED_GEAR` (+0x12840C8) | +0xCEF600 | +0x58F5F0(obj, kind), then +0x8DCFB0 |
| `MIRROR_DISPLAYED_GEAR` (+0x1284048) | +0xCEF5A0 | +0x8D9990(mgr, from, to) [direction: guess] |
| `SET_DISPLAYED_LEGENDS_SKIN_IN_SLOT` (+0x12840E0) | +0xCFCD70 | +0x8DD710 (slots 0 to 5) |
| `RETRACT_DISPLAYED_LEGENDS_SKIN_IN_SLOT` (+0x1284108) | +0xCEF620 | +0x8DD710 with -1 |

Each handler takes the object in rcx and its packed arguments at rdx [static]. Other strings
for later: `SET_EQUIPPED_COSMETIC` +0x1280F80, `EQUIP_COSMETIC` +0x12816B8,
`HERO_HIDE_GEAR_SLOTS` +0x127B960, `CREATE_HIDE_GEAR_MOD` +0x126FFB0 (data fields, it seems).

**The native setter, +0x8DD580** [static]:
`void SetDisplayedGearInSlot(Mgr* rcx, Obj* rdx, int slot r8d, int kind r9d, void* p [rsp+0x28], int i [rsp+0x30])`.

- `Mgr` is a global at +0x34C4340; the wrapper +0x5903C0 loads it itself, so call that.
- Nothing happens for `slot > 0x18` or a null object.
- The object's record is in a hash table at mgr+0x2B88 (bucket count at +0x2BA4, buckets at
  +0x2BB0), keyed on the object's pointer: hash `(hi32 ^ lo32) % count`; a node has the key at
  +0, the value at +8, the hash at +0x10, the next at +0x18. A record is made only for a kind
  other than -1.
- A record holds 25 entries of 0x18 bytes, `{int kind, ptr, int}`. A changed one is stored and
  applied (+0x8DD0C0, +0x8D7730), then +0x8DCE30 may run.
- **A kind of -1 hides that slot's gear.**

**The slots** (a 25-name enum, in order [static]; that it is this table's numbering is a
[guess]): ArmorHead = 0, ArmorMaskHalf = 1, ArmorMaskFull = 2, ArmorChest = 3, ArmorAcc1-6 =
4-9, WeaponAssassin, WeaponSword, WeaponBow, Grapple, Ultimate, Quiver, ToolBag, Saya = 17,
SayaTanto, QuickFire, Banner, Saddle, Saddlebag, RoleAbility, MissionAbility = 24. So the
**helmet or hat is slot 0, the mask slot 1 or 2**. The Legends skins: Helmet 0, Mask 1, Body 2,
Saya 3, Emote 4, SwordSwingFx 5. Where the gear kinds' numbers start is not known statically.

**What the Appearance menu most likely ends in** [guess]: +0x8DC560 refreshes one gear item:
shown, it calls +0x5903C0(obj [g+0x108], slot [g+0x110], kind [[g+0x28]+0x60], ptr [g+0x138],
int [g+0x130]); hidden (byte [g+0x146], or byte +0xC0 of a lookup), +0x58F5F0(obj, kind)
instead; then +0x8F52B0(obj) either way.

**Signatures** (unique in the image [static]):

| Function | Bytes |
|---|---|
| +0x8DD580 the setter | `48 85 D2 0F 84 7A 01 00 00 48 8B C4 48 89 50 10` |
| +0x5903C0 its wrapper | `48 83 EC 38 8B 44 24 60 89 44 24 28 4C 89 4C 24` (the global's `lea` at +0x1A) |
| +0x58F610 retract a slot | `48 83 EC 38 44 8B C2 C7 44 24 28 FF FF FF FF 48` |
| +0x8DD500 inferred slot | `48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 30 49 63 D8 49 8B F9 48 8B F2 48 8B E9` |
| +0x8DCFB0 | `48 85 D2 0F 84 00 01 00 00 56 41 56 41 57 48 83` |
| +0x8DC560 refresh an item | `48 89 5C 24 08 57 48 83 EC 30 48 8B 41 28 48 8B F9 48 85 C0` |
| +0x8D9990 mirror | `4D 85 C0 0F 84 04 03 00 00 4C 89 44 24 18 55 41` |

### A "put on the helmet" gesture

The owner chose wiring over shaders. A sketch, on the game's thread (the main camera's
`View::SetPose` hook, where the anchor is placed):

1. Find Jin's record (the hash above) and copy entries 0, 1 and 2: the helmet's and the masks'
   `{kind, ptr, int}` as the Appearance menu set them.
2. **Take it off:** +0x58F610(obj, 0) (slot 0; 1 or 2 for the mask). The head block's joints
   then carry no helmet, and the sphere hiding could keep the rest of the head.
3. **Put it on:** a hand brought from above the head down onto the anchor's sphere (the
   controller within the sphere plus ~15 cm, moving down, grip held) calls
   +0x5903C0(obj, 0, kind, ptr, int) with the saved entry, then +0x8F52B0(obj) as the game does.
   The mask: the same with the hand in front of the face.
4. Off by default behind a switch, logged, like every gameplay feature before it is tested.

**What a live test must answer first:** is `obj` the hero pawn (`g_heroPawn`; the object has a
field at +0x40D0, so a large one: a pawn fits [guess]) — a breakpoint on +0x8DD580 while the
helmet is changed in Gear > Appearance shows rdx; do entries 0 to 2 hold the helmet and mask,
and what are `p` and `i` (a dye or variant, a tier); does the first show wait for the helmet's
mesh to stream in; does the game write the slot back (menu close, respawn, cutscene: through
+0x8DC560); which mask uses slot 1 and which 2.

## The headset test

Start from the launcher (TsushimaVR.exe), record the bout, then the test form. No
`camera_legacy.txt`, `eye_anchor.txt` or `eye_sphere_hide.txt` at first. In the log, the
start must say `anchor: the camera is the eye anchor`.

1. **Standing, on foot (1 min).** Walk, run, stop, turn. The view feels as before: no new bob,
   no lag. Log: `anchor: proposing foot; winner foot ...`, `auto-centre N/N`, the `centre: foot`
   lines as before.
2. **The crouch button, standing still (5 times).** Press crouch, hold 3 s, press again.
   - The view goes down with Jin smoothly in about a quarter of a second, does not dip under
     and come back, and stops where his head is (not at standing height, not lower than his
     head).
   - Standing up, it rises at the same pace, without passing his standing height.
   - Log: `anchor: the game's crouch STARTS ... ends`, `winner crouch`, `up to X cm from its
     target`.
3. **Crouch and auto-centre.** Crouched, step back and forth 30 cm for real, and lean. His
   body comes back under the view (his shoulders and hands stay with yours), as when standing.
   Log: `auto-centre N/N` with N the whole second, `centre: foot upright=1.00` while crouched.
4. **Crouch-walk and stealth (1 min).** Move crouched through grass; stand mid-move; crouch
   mid-run. No jump, no sudden drop. Then crouch for real (your own knees): the view goes
   lower still.
5. **The game's moves.** A finisher or a counter: the view stays on his head as before
   (`winner move`). After it, back without a jump.
6. **Riding (1 min).** Trot and gallop over a slope: the height as smooth as before
   (`winner ride`, the `ride:` lines).
7. **Climbing.** A ledge and a wall: as before (`winner climb`; the auto-centre count 0 while
   climbing).
8. **A standoff and a cutscene in his eyes.** `standoff` and `cutscene` show up in the
   `proposing` list; the view as before.
9. **The toggle.** Save `camera_legacy.txt` while standing: no jump; the log says `legacy`.
   The crouch button now holds the view up (8cdded3). Delete it: the anchor again, no jump.
10. **Gear (optional, after 1-9).** Save `eye_sphere_hide.txt`. Look down, up, left, right,
    with the helmet on and off (Gear > Appearance): no face, no stretched skin in the view;
    note what of the helmet, mask and hair shows. Delete it afterwards.

The form: comfort 1 to 5 for steps 1, 2, 4 and 6; the crouch's drop (too much, right, too
little); any dip under and back; did the auto-centre hold crouched; any jump at the toggle;
step 10's picture. If the crouch is too slow or too fast, `eye_anchor.txt` `0.08` or `0.18`;
if it drops too far, `0.12 30`.
