# 🧪 PSVR2 Sense controllers (experimental, needs a PSVR2 tester)

Built 2026-12-14 from a tester's PSVR2 video
(`build/housekeeping/captures/PSVR2-TESTER-ISSUES-2026-12-12.md`). There is no PSVR2 in-house, so
**everything here is 🧪 experimental and needs a PSVR2 tester**. It is never a beta gate. Nothing
changes on Quest, Index or other controllers unless the player picks it.

Code: `src/game/SenseControls.h` (the pure rules), `src/game/ControlsCard.h` (the card),
`src/xr/HeadTracking.cpp` (`UpdateSense`, `UpdateControlsCard`, the touch-buzz gate),
`src/game/CameraProbe.cpp` (the katana's grip and the draw's hand). Tests:
`tests/psvr2_selftest.cpp`.

## Which controllers are Sense controllers

`controller.txt` (launcher: Settings → Hands → 🧪 Controller):

| Pick | File | Meaning |
|---|---|---|
| Auto | none | PSVR2 if the OpenXR system name, the bound sources' names or the runtime name say PlayStation/PSVR, or the launcher's Headset pick is PlayStation VR2 (`resolution.txt`) |
| Sense (PSVR2) | `sense` | The controllers are Sense controllers |

The log says what was decided in one line: `sense: the controllers are taken to be PSVR2 Sense controllers (...)`.
`no_sense_fixes.txt` stops every fix below, even with Sense.

**Sense means the stick for the thumb-rest gestures.** Sense controllers have no thumb rest, so
set Controls → 🧪 Thumb rest to **No** (`thumb_rest.txt` `no`): the horse call, the one-hand seal,
Raiken, Ibuki, the challenge start and the map at the quiver then read the thumb resting on the
stick. It stays the player's choice: the mod never switches by itself, but with Sense (picked or
detected) and Thumb rest Yes, the mod logs `thumb sense: check: ... mismatch: thumb_rest yes but
this controller has no thumb rest` and the launcher shows **⚠ Check Thumb Rest Settings** under
Play (it opens Controls).

## What changes with Sense controllers (🧪 needs a PSVR2 tester)

| Issue in the video | Fix | Log line |
|---|---|---|
| The sword dropped again and again (12:06, 15:43, 16:38) | A grip that holds the drawn katana lets go only once its squeeze has been under 0.2 for 120 ms (before: the moment it fell under 0.5). Katana only. | `sense: the katana KEPT in the right hand through a grip dip`, `sense: the right grip let go of the katana after ...` |
| "I just touch it and I feel haptics" (36:13) | The touch buzz of a hand near or on something needs that hand's grip or trigger squeezed to 0.3 | `sense: touch buzzes held back ...` (every 10 s at most) |
| The sword drew into the left hand (21:47, 31:55, 38:23, 47:13) | Handedness Auto is Right: the left grip at the hip takes the scabbard, never the hilt | `sense: the katana's draw follows the right hand only ...`, `dual: the left grip at the katana goes to the scabbard ...` |

## For every controller

- **🧪 Handedness** (`handedness.txt`, Settings → Hands): Auto (no file: whichever hand grips the
  hilt, as before; Right on Sense), Right (`right`: only the right hand draws from the scabbard)
  or Left (`left`: only the left hand does). A force pull, a toss and a pass between the hands
  are not changed.
- **🧪 First-run controls card** (`no_controls_card.txt` stops it opening by itself): once, after
  20 s of play with the hands free, the in-game VR menu opens on Settings with a "First steps"
  card: the menu button (or the quick clap), Training yard, the Controls guide, recenter (hold the
  right stick in), crouch (tap the right stick in), the D-pad, the sword, the force pull, and the
  thumb on the stick on Sense. `controls_card_seen=1` in `tsushimavr_state.txt` keeps it from
  opening again; Settings → First steps card shows it any time. Log: `controls card: OPENED by
  itself after 20 s of play`.

## The D-pad (no change needed)

Touch controllers have no D-pad either: on every controller the D-pad is **hold the right stick
in, then push the left stick** (up, down, left or right; start the push within 0.8 s, or the hold
recenters). Sense controllers have both stick clicks, so this works on PSVR2 as it is. The guide's
row said "tilt left", which read as "push left only"; it now says "Hold R stick in, push L stick". Every D-pad
action also has a motion: the horse call (hand at the mouth, thumb on the stick on Sense), the
heal (the gourd at the mouth), the sheathe (slide the blade in) and the standoff (grip the
scabbard, left thumb on the stick on Sense).

## Crouch for seated players

A tap of the right stick click toggles crouch (the video, 40:43: "you press down the right
stick, you'll crouch": it works on PSVR2). Holding it 0.8 s recenters instead. With the tanto in
hand and an enemy in front, the tap is Kage-Kubi.

## Not in this change

The blurry picture (item 3: see the launcher's 🧪 Headset preset, PlayStation VR2, and
docs/HEADSET-RESOLUTION.md), the bow (8), hits (7), the tanto grab (9), flying (12) and
Bluetooth drops (15).
