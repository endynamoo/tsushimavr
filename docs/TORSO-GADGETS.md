# Gadgets and healing on the body (design)

> **Status (2026-12-10):** ✅ gadgets on Jin's body are confirmed in the headset (README). The map scroll is 🧪.

The owner, 2026-12-02: "start designing the XR physical systems on the torso to access
gadgets and healing gourd." The player reaches to a place on Jin's body, takes the thing
with the grip, and uses it with the hands: the gourd is drunk at the mouth, a kunai or a
bomb is thrown. It works like the sword (drawn from the left hip with the right grip,
`NativeDraw.h`) and the bow (taken with the left grip over the left shoulder, arrows with the
right grip at the right hip, `BowGrips.h`): the pose thread measures the hands against
places on Jin's body in his model space, and the input thread runs a pure state machine and
drives the game through the virtual pad.

A first slice is built, off unless `torso_gadgets.txt` is in the game folder: the gourd
(the game's heal), the kunai, the sticky bomb and the smoke bomb (the game's throw, each
selected first, §10). Nothing here has been seen in the game
yet. Numbers are starting points for the headset.

## 1. What the game has

| Tool | The game's control | In the inventory (craft item kind) | Known |
|---|---|---|---|
| Heal (Resolve) | D-pad down, a press (bout 96: the pad's D-pad down healed; up did not) | none: it spends Resolve (Jin `+0x43A4`, found statically on 2026-12-06: RE-NOTES.md "Jin's Resolve") | the button is believed, not seen; the mod can send any D-pad direction (`torso_gadgets.txt`'s 4th number) |
| Kunai | RB (R1) throws the selected ghost tool | 15 `AmmoThrowingDagger` | the throw is believed, not seen with the mod's RB |
| Sticky bomb | the same | 17 `AmmoStickyBomb` | |
| Smoke bomb | the same | 16 `AmmoSmokeBomb` | |
| Black powder bomb | the same | 14 `AmmoConcussionBomb` or 13 `AmmoFireBomb` (not known which) | |
| Wind chime, firecracker | the same | 12 `AmmoBell`, 11 `AmmoNoisemaker`, 10 `AmmoFlashBomb` (probably) | |
| Darts | the same | 6 to 9 (`DartNormal`, `DartHallucination`, `DartWeakening`, `DartInstantPoison`) | |
| Grappling hook | the game's prompt at a grapple point | none | the button is not known |

- **Choosing the ghost tool:** the game's own wheel. We believe it opens while RB is held
  (time slows) and the right stick picks; this has to be seen in the headset. Today the right
  grip away from the sword is plain RB, so the player can already open it. The game's
  selected-tool slot is not found in memory.
- **The counts** are craft items (RE-NOTES.md "Arrows, darts and bombs in the inventory"):
  Jin's count of kind *k* is at bank `+8 + k*4` of the inventory at `+0x1CF52B0`, in one of
  three banks (`+0xC50`, `+0x2F40`, `+0x4AE0`), picked by the byte `+0x1D865F8` (see "None
  left" below). `infinite_arrows.txt` with "all" keeps them from going down.
- **What Jin carries** is the list of things at `[Jin + 0x9C8] + 0x40` (`FindThing`): the
  katana is type 7 (joint 592 stored, 637 drawn), probably the tanto 6, the bow 10 (joint 5
  stored, 639 out), probably the quiver 13 (joint 5, at his hips) and the arrow 25 (637).
  No gadget is in it at rest. Whether the game adds a kunai or a bomb to it for its throw is
  not known; the first slice logs the list 0.3 s after each throw to find out.

## 2. The body map

Everything is measured from Jin's joints in his model space, so the places move with his
body: from the **chest** (joint 10, along its own axes, so they lean and twist with him) or
from the **hips** (joint 3, along the chest's heading made level, so the belt turns with him
but does not tip). Offsets are cm forward, left, up. The distance is from the controller's
grip (the middle of the hand), not the wrist.

Seen from the front, the player looking down:

```
                 his left                    his right
  shoulders   [bow behind]                [quiver, other option, behind]
  chest       KUNAI (chest strap)         sticky bomb (chest pouch, high)
  stomach                                 black powder bomb (chest pouch, low)
  belt        [hilt, scabbard: the sword] GOURD (right of the buckle)   [quiver: hip, behind]
  forearm     darts (on the left forearm, taken with the right hand)
  belt back   wind chime (back left)      smoke bomb (middle of the back)
```

| Thing | Place | From | Offset (cm) | Hands | Built |
|---|---|---|---|---|---|
| Healing gourd | on the belt, right of the buckle | hips | 16, -9, 2 | either | yes |
| Kunai | on the chest strap, left of the breastbone | chest | 14, 9, -6 | either (the right hand draws across the body) | yes |
| Sticky bomb | in the chest pouch, right, high | chest | 14, -9, -4 | either | no |
| Black powder bomb | in the chest pouch, right, low | chest | 14, -9, -20 | either | no |
| Smoke bomb | on the belt at the back | hips | -15, 0, 6 | either | no |
| Darts | on the left forearm | left wrist | -8 along the fingers | right | no |
| Wind chime | on the belt, back left | hips | -13, 11, 4 | either | no |
| Grappling hook | none (see §4) | | | | no |

- **Kept clear:** the left hip and the front of the belt to its left (the scabbard and the
  hilt: the sword's reach is about 20 cm for the right wrist and 24 for the left), the right
  hip a little back (the quiver, 25 cm), and behind both shoulders (the bow, 45 cm, and the
  other quiver). Their spots hang on the same anchors as the gadgets (`kBowSpot`,
  `kHipQuiver` and `kShoulderQuiver` in `BowGrips.h`): the bow's and the shoulder quiver's on
  the chest, the hip quiver's on the belt.
- **Seated:** the built places are all in front, at the chest and the belt, where a seated
  player reaches without the chair in the way. The ones at the back are for standing play and
  can wait.
- **Reach:** 12 cm (`torso_gadgets.txt`'s 1st number). Places are 16 to 30 cm apart, and the
  nearest place in reach wins. Smaller than the bow's 30 cm because there are more places.

## 3. Taking, and who comes first

- A hand near a place, with its grip open and empty, gets a light tick (0.15 for 12 ms).
  Squeezing the grip there takes the thing (0.55 for 35 ms). From then on that grip does not
  reach the game (LB or RB) until it is let go, as for the sword and the bow.
- **The sword first:** a hand in the sword's reach (the hilt or the scabbard) takes those,
  as now. **Then the bow:** while the bow is in the left hand, both grips are its own; the
  left hand in the bow's reach and the right hand in the quiver's reach take the bow and the
  arrows. **Then the gadgets.** A grip pressed anywhere else is LB or RB for the game, as now.
- **Both hands** may take anything (the darts only the right). With the sword in the right
  hand, the left hand can still take the gourd or a kunai: the sword is held by its grip, so
  the right hand cannot take anything until it lets go. With the bow out, nothing is taken.
- **None left:** when the count is known and 0, the grip at the place gets a dry buzz (0.25
  for 150 ms), takes nothing, and RB is not pressed. The counts are not read yet (§7), so for
  now everything can be taken and the game decides.
- Once taken, a thing stays in the hand until the grip is let go, wherever the hand goes.

## 4. Using them

- **Healing gourd** (2026-12-03, the owner: "use a resolve to heal yourself by placing it by
  your mouth and pressing the trigger": "RG/RT or LG/LT"). Take it with either grip, bring it to
  the mouth (14 cm from a point 9 cm below and 7 cm in front of the eyes; a light pulse says it
  is there) and **press the trigger of that hand** (RT for the right, LT for the left): the
  mod presses the heal (D-pad down, 150 ms), one heal per press, at least 1 s apart, with a firm
  pulse. Holding it there alone heals nothing. While the gourd is at the mouth, that trigger
  does not reach the game (no attack, aim or draw), and a press begun there stays held back
  until it is let go. The bow, when it has a trigger, comes first. The game refuses a heal
  without Resolve, as with the pad.
- **Kunai.** Take one and throw it: let go of the grip while the hand moves at 1.8 m/s or
  more (the fastest in the last 0.12 s counts, as a throw slows at the release). Then the
  mod presses RB for 90 ms, the game's throw of the tool it has selected. Let go slower and
  it is put back. Two throws close together make two presses, 60 ms apart.
- **Bombs** (sticky, black powder, smoke): the same throw, overarm or underarm. Until the
  throw follows the hand (below), the game decides where a bomb lands, so a smoke bomb thrown
  at the feet may land ahead.
- **Darts:** the same, with a short flick. **Wind chime:** the same, a soft toss (a lower
  speed for it).
- **Grappling hook:** not on the body. At a grapple point the game shows its prompt; the
  plan is to throw from the right hand toward it (a throw whose line is within 30 degrees of
  the point presses the game's button). Needs the button and the point first.

**Which tool the game throws.** Done since 2026-12-03 by way 1 below (§10): the mod
makes the thrown tool the game's selected one, then presses RB. Before that, RB threw the
tool the game had selected, and the first slice relied on the player having chosen the
kunai on the game's wheel. Three ways forward, in this
order:

1. **The game's selected slot**, found in memory (a write on the wheel's choice, or the
   script's), and written before the press. Instant and silent. Needs a watch while the
   wheel is used.
2. **The wheel through the pad:** hold RB, push the right stick to the tool's direction, let
   go, then tap RB. Costs about half a second, slows time and shows the wheel, but needs no
   reverse engineering: only the directions, from one look at the wheel.
3. **One place per family** if neither works: a single "tool" place that throws whatever is
   selected, and the wheel left to the player.

**The aim.** The game aims its throw itself, at the view's middle or a nearby enemy. In VR
the view is the head, so a throw toward where the player looks goes the right way. The log
gives the hand's line against the view to see how far apart they are. Later, as for the
arrows, the launch (`+0xBA9B30` and the ammo's launch, RE-NOTES.md "Arrows in flight") can be
given the hand's line and speed.

**Cooldowns and counts.** The game's own: a throw it refuses does nothing, and the press is
lost. The mod adds only the 2 s between heals.

## 5. What is seen

- **First slice:** nothing is drawn in the hand. The fingers close on the grip as they do
  now; the game plays its own throw and its own kunai or bomb flies. The game probably
  animates Jin's arm for it, which the mod's arms override, so the throw may look like it
  comes from his body.
- **Later:** if the game adds the thrown thing to Jin's things for its throw (the log after
  each RB says), put it in the hand while it is held, as the sword is put in the hand (joint
  637 or the left hand's). Otherwise draw a small mesh in the hand with the mod's own mesh
  renderer (`MeshRenderer.cpp`). The gourd has no model in the game that is known: a simple
  mesh, hung on the belt and in the hand.
- **On the body:** the places show nothing at first (only the tick). A small mesh at each
  place, or the game's pouches if Jin's model has them, would help players find them.

## 6. The first slice (built)

- `torso_gadgets.txt` turns it on, read every poll like the other settings: "<reach cm>
  <throw m/s> <drink s> <heal 0 D-pad up / 1 down (the default) / 2 left / 3 right> <mouth cm>", all
  optional (12, 1.8, 0.5, 0, 14). Removing it turns it off.
- The belt (the gourd, the smoke and the sticky bomb) hangs from the waist, not the hip joint
  (fix/belt-height, 2026-12-14): joint 3 raised by the player's eye-to-belt drop (0.36 of the
  standing eye height in `calibration.ini`, Jin's own without it), about 10 to 11 cm. Add
  `belt_up <cm>` after the numbers (or alone) to raise it more, or lower it with a negative
  number (within 30). Logs: `gadgets: the belt raised ...` on a change, and `gadgets: the belt
  line ...` every 10 s (over his feet, below his eye, and over your floor).
- The logic is in `src/game/TorsoGadgets.h` (the map, the places, the speed of the hand, the
  machine), checked by `torso_gadgets_selftest` (86 checks). The pose thread measures each
  controller's grip against the places (`MeasureGadgets` in `CameraProbe.cpp`, after the
  bow's), and the input thread runs the machine after the sword and the bow (`PlayGadgets` in
  `HeadTracking.cpp`); the throw's speed and the mouth are measured in the room, from the
  controllers and the head.
- Logs: `gadgets: torso_gadgets.txt ON: ...`; once `gadgets: places in Jin's model space:
  ...`; once a second while a hand is near: `gadgets: reach: LG N cm from the gourd and M
  from the kunai; RG ...`; then `gadgets: RG near the gourd`, `gadgets: RG took the gourd`,
  `gadgets: RG brought the gourd to the mouth`, `gadgets: drank: heal pressed (D-pad up for
  150 ms)`, `gadgets: kunai thrown at N m/s by RG, A deg right of the view and B up: RB
  pressed`, `gadgets: RB down for the throw` / `up`, `gadgets: RG let go of the kunai at N
  m/s (1.8 throws): put back`.
- What came of a press: `gadgets: Jin's health X at the heal press, Y 1.5 s later (HEALED /
  no heal seen)`; after a throw, Jin's things 0.3 s later (`bow: carried (0.3 s after a
  gadget's RB)`), and `gadgets: the kunai count in the inventory's three banks ...: a b c at
  the throw, d e f 1.5 s later`, which tells which bank is Jin's.

## 7. Risks and unknowns

- **The buttons:** whether D-pad up heals, and whether RB throws the selected tool, when the
  mod sends them. Holding D-pad right to put the sword away never worked when the mod sent it
  alone, only with the right stick as well (RE-NOTES.md "Carried objects"); a short D-pad
  press may need to be longer, or the heal may be a hold. The heal's length can be changed in the code (`healMs`).
- **The selection:** how the game's wheel opens and where the kunai is on it; whether the
  game's selected slot can be found.
- **The places:** whether the chest (joint 10) and the hips (joint 3) are where the player's
  chest and belt are. The player's hands are placed from the eye, at their real size, so a
  much taller or seated player may find the belt higher or lower than Jin's; the reach lines
  say how far. Joint 3's own axes are not used (not measured).
- **Ticks in a fight:** a free left hand passing the chest strap ticks each time. If it is too
  much, tick only while the hand is slow.
- **The aim:** the game throws at the view or at its target, not along the hand.
- **The look:** whether anything is seen in the hand, and whether the game's throw animation
  fights the mod's arms.
- **The counts and Resolve:** not read yet, so no dry buzz for now; the game's refusal is
  silent.
- **The quiver** at the right hip is 31 cm from the gourd with Jin at rest (and 28 from the
  smoke bomb), the bow's spot 36 from the kunai. The quiver's reach (25 cm, from the wrist)
  and the gourd's overlap; the nearer one goes first (`GourdFirst`). The kunai's place is
  inside the bow's reach (45 cm), so a left hand at the kunai is at the bow while the bow's
  grips are on, and the bow goes first.

## 8. Steps for the next test

1. `torso_gadgets.txt` empty in the game folder. Expect `gadgets: torso_gadgets.txt ON: ...`
   and, once in the game, `gadgets: places in Jin's model space: ...`.
2. **The game's own tools first, without the mod:** hold the right grip away from the sword
   (plain RB) for a second. Does a wheel open? How is the kunai picked (the right stick, the
   D-pad)? Pick the kunai, then tap the right grip: does Jin throw one? Then press D-pad up
   (hold the right stick click and push the left stick up, StickShift): does Jin heal? Say
   which buttons it took, and send a clip of the wheel.
3. **The gourd.** Reach to the belt, right of the buckle: `gadgets: RG near the gourd` and a
   light tick. Squeeze: `gadgets: RG took the gourd (N cm ...)` and a firmer pulse. Bring it to
   the mouth and hold: `gadgets: RG brought the gourd to the mouth (N cm)`, gulps, then
   `gadgets: drank: heal pressed (D-pad up for 150 ms)` and, 1.5 s later, `gadgets: Jin's
   health X at the heal press, Y 1.5 s later (HEALED)`. Try it hurt (after a hit), and with
   the left hand. If no heal is seen, try `0 0 0 1` (D-pad down) and the other directions in
   the file's 4th number.
4. **The kunai.** With the kunai chosen on the game's wheel, reach across to the left of the
   chest, squeeze, and throw toward an enemy: `gadgets: kunai thrown at N m/s by RG, A deg
   right of the view and B up: RB pressed` and `gadgets: RB down for the throw`. Did Jin throw
   one, and where did it go? A slow let-go: `put back`, and nothing thrown. Then the counts
   line and the `bow: carried (0.3 s after a gadget's RB)` list.
5. **Who comes first.** With the sword in the right hand, take the gourd with the left hand
   and drink. Reach for the sword's hilt and the quiver as before: those must still work, and
   no `gadgets: ... took` line may come from them.
6. **The places.** Say where the hands were when they took, or where they should have: the
   `gadgets: reach` lines give the distances. Send the log and a clip.

## 9. The order to build it in

1. The first slice (built): the gourd and the kunai, the game's selection, the game's aim.
2. The headset checks above: the heal and throw buttons, the wheel, the places, the counts'
   bank, what the game shows in the hand.
3. Selection: the selected slot (watch it while the wheel is used), or the wheel through the
   pad. Then the bombs and the smoke on their places, each selected before its throw.
4. The counts (the right bank) and Resolve (a watch on the heal's spend): the dry buzz.
5. Something in the hand: the game's own thing if it appears in Jin's things, or a mesh; and
   small marks at the places.
6. The throw along the hand: the ammo's launch given the hand's line and speed, as for the
   arrows.
7. Darts on the forearm, the wind chime, and the grappling hook thrown at its point.

## 10. Bombs, the selected tool and the aim (2026-12-03)

Found statically (RE-NOTES.md "The ghost tools"); not seen in the game yet.

- **Places.** The sticky bomb in the chest pouch, right, high (chest 14, -9, -4) and the
  smoke bomb right below it (chest 14, -9, -20), both built. The black powder bomb is on the
  map at the back of the belt but not built: the game never makes it a quick-fire tool (it
  has no unlock there), so RB cannot throw it; `gadget_probe.txt` is there to find its own
  throw.
- **Selecting.** The game's quick-fire tools are 18 the kunai, 19 the smoke bomb, 20 the
  sticky bomb (21 the Way of the Flame). Jin's tool is CHero `+0x6D4`; his saved choice is a
  dword of the inventory, which the game makes his tool every frame if he has it. On a
  throw the mod writes the choice, waits until `+0x6D4` reads the same (a frame or two),
  then presses RB; after 150 ms it presses anyway and says so. The game's HUD shows the
  change, as with its own keys. Since bout 103 the player's own choice is put back after
  the throw (see "After bout 103"); before, the thrown tool stayed, as if picked on the wheel.
- **The aim.** Every ammo's launch ends in `+0xBA9C70`, where its velocity is already set.
  Within 1.5 s of a throw's RB, the first ammo launched within 4 m of Jin is turned along the
  hand's line at the let-go (the room's heading as the arms use it), at the game's own
  speed, and its arrival is set to 0 so the game does not steer it back to its target (as
  the bow's arrows). If the hand's line is within 12 degrees of the game's (it was thrown at
  the game's target), the game's own line is kept. 150 ms later the log says how far it went
  and how far from the line it was sent along.
- **Speed.** On 2026-12-02 no throw reached 1.8 m/s (the fastest let-go was 1.8 and was put
  back), so the default is now 1.2 m/s, with the fastest of the last 0.2 s (was 0.12 s).
- **Settings** (`torso_gadgets.txt`): "<reach cm> <throw m/s> <drink s> <heal 0 up / 1 down
  / 2 left / 3 right> <mouth cm> <aim 1 along the hand / 0 the game's> <keep degrees>",
  defaults 12 1.2 0.5 0 14 1 12.
- **`gadget_probe.txt`** (logs only): Jin's quick-fire tool and saved choice when they
  change, his ammo counts (craft items 6 to 18 in all three banks) when they change, and
  every ammo launched within 4 m of him (its class, the code that launched it, its line and
  speed, its target). When it goes on and at each load, one table of every place a count
  could be, for craft items 0 to 18: `gadget probe: craft item 15 AmmoThrowingDagger banks a
  b c, his (the getter's) n, the horse's h, his most m`. His most 0 is a gadget not his yet
  (the game will not select it either).

### Headset steps

1. `torso_gadgets.txt` (empty) and `gadget_probe.txt` (empty) in the game folder. Expect at
   start `gadgets: the ammo's launch hooked`, then in the game `gadgets: the game's
   quick-fire tool found` and `gadget probe: Jin's quick-fire tool is ... his saved choice
   ...`.
2. Change the tool on the game's own wheel: a `gadget probe: Jin's quick-fire tool is ...`
   line for each change (this proves the addresses).
3. Kunai (chest, left): take, throw at an enemy. `gadgets: kunai thrown at N m/s`, `gadgets:
   RB pressed for the kunai's throw after N ms: the game took the tool`, `gadget probe: an
   ammo launched ...`, `gadgets: the kunai's launch found (...): ...`, `gadgets: the kunai
   150 ms after its launch: ...`. Did Jin throw one?
4. Sticky bomb (chest pouch, right, high), then smoke bomb (below it): `gadgets: asked the
   game for StickyBomb (20) before RB`, the probe's tool line, `RB pressed ... the game took
   the tool`. Did the HUD switch, and did that bomb fly? "did NOT take the tool in time"
   means it is not unlocked, or the address is wrong (step 2 tells which).
5. Throw well to the side of where you look: `... N deg apart: turned along the hand`, and
   150 ms later a small "deg from the line" if it kept flying that way. If thrown things fly
   badly, put `12 1.2 0.5 0 14 0` in `torso_gadgets.txt` (the game's aim).
6. The black powder bomb with the game's own controls only (no grips): select it and throw
   one. Say which buttons it took; the `gadget probe: craft item ...` and `gadget probe: an
   ammo launched ...` lines show what it spent and what launched it.
7. A slow let-go of a bomb: `put back`, nothing thrown.

### After bout 66 (2026-12-03)

The owner could not see or take anything: the log has 139 "near" lines (hands 4 to 12 cm
from the sticky bomb and the kunai) and not one take, and nothing says why. Now:

- **A marker.** A free hand within 30 cm of a built place shows that place as a short
  upright orange bar (8 cm, the scabbard highlight's look, drawn over the image): faint on
  the way, bright in reach. A hand holding a thing shows the bar at that hand. Log:
  `gadgets: marker shown on the sticky bomb (in the chest pouch, right, high)`.
- **A firmer tick** on coming within reach (0.35 for 25 ms; was 0.15 for 12 ms).
- **Reach 15 cm** (was 12; hands hovered at 11 to 12).
- **Why a press took nothing**: a grip pressed within twice the reach of a place that takes
  nothing logs `gadgets: RG pressed N cm from the sticky bomb (...) and took nothing: <out of
  reach / the sword has that hand / the bow is held / the hand is at the bow or the quiver,
  which come first>`.
- The tool selection needs no HUD: the log says which tool the game had and took.

### After bout 68 (2026-12-03)

The markers showed and a sticky bomb was thrown, but untargeted it floated.

- **The throw's physics.** The mod had written the hand's line into the ammo's `+0x370`,
  which is its gravity, not its velocity (RE-NOTES.md "A thrown ammo's velocity and
  gravity"). Now the velocity goes through the game's own setter (`+0x1E0`). The gravity is
  left alone. The speed is the game's own, its throw's (`+0x780`), or the 8th number
  (m/s, default 14), whichever is most.
- **On the armour.** The places moved forward, to 21 cm from the chest joint (20 for the
  smoke bomb) and 22 from the hips: at 14 and 16 the markers were inside him.
- **The same highlight elsewhere.** With no gadget near a free hand, the bow on his back
  (left hand) or the quiver (right) is marked, from within 30 cm. It is bright when the
  grips take it. A dropped sword or scabbard is lit along its length: faint within 6 m of
  a hand, bright within the force pull's 2 m. `no_highlight.txt` turns that off.

### After bout 71 (2026-12-03)

- **The sword goes first.** In bout 71 the right hand took the sticky and smoke bombs (20
  takes) on its way to the hilt. Now a gadget is not taken in either of these cases, and the
  press goes to the draw:
  - the hand is within the sword's grab reach (19.8 cm to the hilt from the right wrist,
    24.2 to the scabbard from the left);
  - the hand is nearer the sword than any gadget.

  The log says `gadgets: RG N cm from the hilt, M from the nearest gadget: the sword goes
  first`.
- **Bout 155: the right hand by the palm's way** (`GrabChoice.h`, TANTO.md). With the right
  hand tracked, the katana's hilt (palm down), the tanto (palm up) and the nearest gadget (no
  way of its own) are scored by nearness and the palm's way, and the winner decides: a gadget
  that wins is taken (after it settles), a blade that wins keeps the gadgets away. The left
  hand, the bow and the quiver keep the rules above; the reins are only near the hands on the
  horse, where nothing else is.
- **A hand must settle.** A take needs the hand within reach for 120 ms (the 9th number),
  so one passing by takes nothing (`took nothing: the hand only passed by`). Reach is back
  to 12 cm.
- **The bow and the quiver.** In bout 71 the grips refused them in three ways:
  - out of reach: the left wrist was 50 to 75 cm from the bow (45 takes), the right 26 to
    48 from the hip quiver's spot (25 takes);
  - "the scabbard goes first", at 33 to 48 cm from the bow;
  - the sword was out.

  The scabbard now goes first only when the hand is nearer it than the bow. Their marker
  is measured from the wrist, as the grips are. It is bright in their reach and wins over
  a gadget there.
- **The hilt** in the scabbard on his body is lit as a free right hand comes within 35 cm,
  bright within its reach (`highlight: the hilt lit`).

### After bout 103 (2026-12-03)

The owner: "smoke bomb should act like black bomb where it can be thrown". The log and the
exe (RE-NOTES.md "Where a bomb sets off") say:

- **The smoke follows the bomb.** The game spawns a bomb's trigger effect, the smoke bomb's
  smoke, where the bomb is when it sets off. It does not use the target or Jin's place. The
  mod's smoke bomb was turned along the hand (33 degrees down, at the game's 2500 cm/s) and
  was still moving 2.4 m out 156 ms later, so its smoke rose wherever it set off after that:
  a few metres out at most, because the throw went down into the ground (it came down about
  1.5 m out). Where exactly was not logged.
- **The smoke at Jin's feet was the game's own throw.** Nine more smoke bombs fell straight
  down at Jin's feet in the next 30 s, none thrown by the mod. Each followed a right grip
  that took nothing: that grip is plain RB for the game. The mod had left the smoke bomb as
  the game's choice, so every such RB threw it the game's way.
- **Now the player's own choice is put back** after a throw: 300 ms after its launch is
  found, or 2.5 s after its RB if none is. A grip that takes nothing then does what it did
  before the throw (the kunai in bout 103). A choice changed in the meantime (on the wheel)
  is left as it is. Log: `gadgets: asked the game for SmokeBomb (19) before RB; ... its saved
  choice ThrowingDagger (18)`, then `gadgets: the game's quick-fire choice put back to
  ThrowingDagger (18), the player's own, after the throw ...`, or `... changed after the
  throw ...: left as it is`.
- **Where each bomb sets off is logged.** At the launch: `gadgets: the smoke bomb's smoke is
  set to appear where the bomb sets off ...: on the line it was sent along it first comes
  down to his feet's height N m from him at (x, y, z), T s after the launch ...; its
  triggers: on impact ON/off (+0x7AC, s), when stuck ..., on damage ..., when stopped ...,
  sticks ...; a fuse in N s / no fuse (+0x7B0)`. The bomb is then followed until it sets off:
  `gadgets: the smoke bomb set off N ms after its launch at (x, y, z): its smoke is there, N m
  from Jin ... and N m from where it was set to come down; the touch that set it off at (...)
  / no touch recorded; its triggers: ...`. If it goes before it is seen to set off: `... gone
  ... last seen at ...`. The landing point ignores drag and bounces (`LandingPoint`,
  `torso_gadgets_selftest` 219 checks).

**Next bout.** Throw the smoke bomb overarm, well ahead and a little up, then once down at
the ground. Then squeeze the right grip away from everything a few times.

- The `set off` line should be metres out for the overarm throw. `its triggers` says how the
  game sets it off: on impact, when stopped, or a fuse.
- If the smoke still shows at Jin, compare the time of the smoke in the video with the
  `set off` line and any `gadget probe: an ammo launched ... pitch -90.0` (the game's drop,
  with `gadget_probe.txt`).
- After `quick-fire choice put back`, a grip that takes nothing should drop no smoke bomb.
- The choice is part of the inventory, which the game saves. If the first `asked the game`
  line says `its saved choice SmokeBomb (19)`, bout 103's choice was probably saved, and
  that is what gets put back. Pick the kunai on the game's wheel once to clear it.

## 11. None left: not on him (2026-12-05)

The owner: "when Jin has 0 of a gadget (the kunai, the sticky bomb, the smoke bomb), its
model on his body must not render and must not be grabbable, until he gets more".

- **The count is read every frame** from the inventory, the same dword the game's own setter
  writes and its HUD counter shows: `[+0x1CF52B0 + bank + 8 + kind*4]`, the bank picked by
  the byte `+0x1D865F8` (1: `+0x2F40`, 2: `+0x4AE0`, else `+0xC50`), the kind 15 the kunai,
  16 the smoke bomb, 17 the sticky bomb (RE-NOTES.md "Jin's gadget counts: the game's own
  getter"). Static: no pointer to follow, no hook needed. **The path is followed from the
  game's own count getter** (`+0x8E3B80`, else by its signature; `src/game/GadgetCounts.h`),
  once at the start: `gadgets: Jin's gadget counts found through the game's count getter`.
  Not found: every gadget is shown, as before (a count not known is shown).
- **Bout 202's "NOT found"** came from the old check, which compared the setter's bytes at
  `+0x52C9C9`: the mod's own arrow count hook (`+0x52C9D1`, always installed) had already put
  its jump there, so the check never passed. The address was right.
- **None left:** its place is left out (no reach, no mesh, no tick), and the gadgets' machine
  skips it too (`TorsoGadgets.h` `OnHim`), so a grip there takes nothing and is not held back:
  it reaches the game as it would anywhere else. One already in a hand stays there until it is
  thrown or put back. The gourd is not counted (its charges are the game's heal).
- **infinite_arrows.txt "all"** still shows a gadget with none left, and taking it gives one
  (`TopUpGadget`, now written in Jin's own bank only).
- **Log:** `gadgets: counts (first read|on load|changed): kunai N, sticky bomb N, smoke bomb
  N (the save-slot byte B, the bank +0x...)` whenever Jin is read, a save loads or a count
  changes (with or without `torso_gadgets.txt`). With the gadgets on: `gadgets: kunai 4,
  shown` at the first reading, `gadgets: kunai 3 (was 4)`, `gadgets: kunai 0, hidden`,
  `gadgets: kunai 2, shown`. Each change the game makes, from the
  count hook: `gadgets: the game sets the AmmoThrowingDagger count 1 -> 0; the mod reads 1
  there (the same dword)`. `NOT the same` would mean the bank is read wrong.

**Headset check.** Throw every kunai (or sticky or smoke bomb) until none are left: the one on
the forearm disappears with the last throw and a grip there does nothing of the gadgets'.
Pick up or buy more: it is back. The log has the lines above, with `the same dword`.

### 11a. Paid with Ki (2026-12-17)

🧪 The owner: "Make gadgets cost ki so there's always a gadet option available. 1 ki per gadet or arrow
or kunai or smoke or black bomb or gourd", and of the kunai: "Fan should be 5 since we have 5 and all
5 cost 1 ki, but 1/5th for individual." The rules: `src/game/GadgetKi.h`; the game side:
`GadgetKiGame.cpp`; the prices: `ki.txt` `cost arrow 1`, `cost kunai 0.2`, `cost smoke 1`, `cost bomb
1`, `cost gourd 1` (0: free), live. `gadgets ammo` brings the ammunition (and the heal's Resolve)
back; so does `off`. `free` makes all of it free. infinite_arrows.txt does not (as
infinite_resolve.txt does not free the jutsu).

| Use | May it be used | Paid |
|---|---|---|
| An arrow | the grip at the quiver, RT for one more, and again at the string | as the game's scripts take it off the count, 15 to 30 ms after the shot and only if one flew (reason `10882B3D60B3A521`); a multi-nock's extra arrows as each is made |
| A kunai, a smoke bomb, a sticky bomb | the grip at its place, RT for one more kunai | just before it is made at the hand; given back if nothing was made. Thrown the old way (RB): off the count, as an arrow |
| Any other bomb, a dart | the game's own way | off the count, as an arrow |
| A drink | the gourd at the mouth, and its trigger there | just before the game is asked for the heal; given back if it says no |

- **Nothing is half spent.** Taking a thing out and putting it back costs nothing, nor does a kunai
  dropped without a throw. What both hands hold is counted together: with 1 Ki and a bomb in the left
  hand, the right takes no kunai. A volley throws as many as can be paid; the rest stay.
- **Too little Ki:** the jutsu's own refusal (the Ki readout, two short pulses; there is no sound for it
  yet), and the thing stays in its place. If other arts took the Ki after the arrow was nocked, the
  shot still flies and the game's own ammunition pays for it.
- **The counts stand still.** The setter's hook puts the old count back for each use Ki paid for;
  pickups still add to it. A gadget at 0 is there again if the game says the player has learned it
  (its own permission for the quick-fire tool); one never learned stays hidden. What the hand throws
  needs no count, so those zeros stay zeros in the save.
- **In the save:** the counts as they were. One thing may be added: the game nocks no arrow at 0, so a
  bow out of the arrows it is set to gets one (after the save folder is backed up), and keeps it. The
  old throw (RB, only if the direct one fails) gets one the same way. Both are ordinary counts of 1.
- **The heal's Resolve** is not charged on top: it stays as it was. Under one Resolve, where the game
  refuses a heal, it is raised to one for the ask and put back in the same call.
- **Not charged:** enemies, allies and echoes (they have no count of the player's); the ghost kunai,
  Onibi and Kage-Kubi's smoke (their art has paid); the training yard (nothing is used up there).
  Kemuri costs its own 1 Ki now and takes no smoke bomb.
- **Kunai lying about** can still be taken back; they give nothing, as the throw took none.
- **What is shown:** a full row of kunai and a full quiver. The HUD's ammunition corner is not shown
  by default (`game_hud.txt`); with it on, its numbers stand still.
- **The fan of five** (`multi_hold.txt` `kunai_max 5`, it was 3): four fingers have three gaps, so the
  4th kunai is beside the index finger, against the thumb, and the 5th beside the little finger, one
  level fan of 48 degrees. Thrown, they leave 8 degrees apart (`kunai_fan_deg`), 32 in all.

**Log:** `ki: Kunai paid 0.2 (1.00 -> 0.80, keys 0/5)` and `gadget ki: Kunai: a kunai thrown (one of
those held together)`; an arrow: `ki: Arrow paid 1 (...)` and `gadget ki: Arrow: the game took 1
ArrowNormal (6 -> 5, reason 10882B3D60B3A521, the bow's shot): Ki paid, the count stays 6`; a drink:
`ki: Gourd paid 1 (...)` and `resolve: a drink paid with Ki: Resolve stays 4.00`. Refused: `gadget ki:
Arrow refused at the quiver: nothing left the hand, nothing spent` and `ki: Arrow REFUSED: not enough
Ki (have 0.40, need 1, keys 0/5)`.

## 12. Let go and it flies (2026-12-06 night)

The owner: "All gadgets need to be dejanked and release/trigger when you let go of the grip
button. Right now it happens very delayed for all gadgets, we gotta speed it up."

**Why it was late** (the logs b181, live2 and 2026-12-06 00:39, and bout 103): the let-go was seen
at once, then the mod asked the game for the tool and waited for it to take it. It never did
(`+0x6D4` is not the quick-fire tool), so every throw waited the whole 150 ms: `RB pressed for
the kunai's throw after 156 ms: the game did NOT take the tool in time`, four times of four. RB
was then held for 90 ms, and the game played its own quick-fire throw, which launched the ammo
620 to 890 ms after RB. About 0.8 to 1.05 s in all, the same for the kunai, the sticky bomb and
the smoke bomb (the black powder bomb, the firecracker and the rest are not on him yet).

**Now** (RE-NOTES.md "A gadget thrown from the hand"): the let-go fast enough to throw is made at
the hand on the game's next frame, with no tool asked for and no RB. The game's own ammo is made
where the held gadget was drawn, Jin is made its owner (its hits are his), the kunai gets his
KunaiDamage, and it is launched along the hand's line at the game's own speed (at least the 8th
number, 14 m/s). A bomb is also primed to go off where it first comes down (the sticky a second
later), in case the made bomb has no trigger of its own. Its count goes down through the game's
own adjust, so the HUD's counter follows. The player's quick-fire choice is never touched.
If the game's code is not found, or the game makes nothing, it is thrown the old way. The 10th
number of `torso_gadgets.txt` at 0 also keeps the old way.

**Log:** at the start `gadget throw: the ammo's owner setter found +0xBAC540 ... a gadget let go
is made at the hand on the game's next frame`, and `gadget throw: the game's count adjust found`.
Each throw: `gadgets: kunai let go at N m/s by RG, ...: made at the hand on the game's next frame`
and `gadget: kunai released at grip-up +N ms, velocity (x, y, z) cm/s = N m/s along the hand
(...): CBullet <address>, owner Jin (+0x5A0), its hit Jin's KunaiDamage N; launched yes, started
yes; kunai 5 -> 4 (the game's adjust: the HUD follows)`. A quarter second later `gadget throw: the
ammo 18 made 250 ms ago ...: waiting|GONE ...; started yes`. When it cannot: `gadget: ... NOT made
at the hand (why): thrown the old way`.

**Headset check.** Throw each of the kunai, the sticky bomb and the smoke bomb at an enemy.
- It should leave the hand as the grip opens; `+N ms` should be under 30.
- It flies where the hand threw it. The counter on the HUD goes down by one each throw.
- A kunai that hits an enemy hurts him. A sticky bomb sticks and goes off; a smoke bomb smokes
  where it lands.
- Look for `launched NO`, `started not yet` in the 0.25 s line, `owner NOT Jin` or `its hit NOT
  set`: each says which part did not take.

## 13. The kunai: every let-go releases one, arcs into the nearest enemy (2026-12-15)

The owner's spec (2026-12-15): no dud throws; every kunai arcs from the hand into the nearest
enemy (heavy aim assist, a visible curve); arrow speed; at most 5, one model per kunai; a kunai let
go without a throw drops and can be picked up; kunai are always recovered from downed enemies.
Pure logic in `src/game/KunaiArc.h` (tests/kunai_arc_selftest.cpp); the game side in
CameraProbe.cpp (`ThrowReleasedGadgets`, `KunaiTick`).

- **Why throws were duds** (read from the code; the logs of 12-14/15 hold one throw, made): a kunai
  let go while its hand was not tracked, or whose fast part was over 200 ms before the grip opened,
  was put back on the forearm unseen; a tracking blip during the swing wiped the hand's history; and
  a let-go whose held mesh had not been drawn in the last 150 ms went to the old RB throw, which
  throws nothing while the game's quick-fire tool is another. Now: the history survives 300 ms of
  lost tracking, a kunai's throw counts the fastest 350 ms, a let-go under the throw speed DROPS the
  kunai (never put back), and the throw is made at the hand's last grip place, else the chest.
- **Target**: the nearest living hostile (`AllFoesNear`) whose chest is within `kunai_range` (25 m)
  and `kunai_cone` (90 deg) of the throw's line. None: straight along the throw (game gravity).
- **Arc**: a quadratic curve from the hand, its control point along the throw at half the distance,
  its end on his chest (followed each frame as he moves; `kunai_assist` blends the end between the
  straight throw's point and him). Each game frame the kunai's velocity is set (the game's own
  setter, vtable +0x178) so it is on the curve by the next frame; past its end it flies on into him.
- **Speed**: the game's arrow speed read at each of Jin's arrow launches (OnArrowLaunch), 55 m/s
  until one is seen; `kunai_speed <m/s>` overrides.
- **Count**: capped at `kunai_most` (5); one half-size kunai model per kunai on the left forearm,
  less the one in a hand. A recovery adds one through the game's adjust (written straight when the
  game keeps its own most).
- **Recovery**: a flight that came within 90 cm of its enemy's chest stays in his body; once he is
  down, walking within `kunai_recover` (1.5 m) of him takes it back (automatic: no reaching into a
  body on the ground), or a grip within 80 cm of him. A body the game removes leaves its kunai on
  the ground. A dropped or missed kunai lies on the ground: a grip within `kunai_hand` (25 cm) takes
  it, or walking over it once Jin has been 2 m away (a drop at the feet stays down).
- **Log**: `kunai: thrown ... released YES/NO ... target ... arc ...`, `kunai: let go WITHOUT a
  throw ... DROPPED`, `kunai: flight ... ended ... HIT/MISSED`, `kunai: recovered one ...`.

### 13a. The hand on the kunai (kunai_pose.txt, 2026-12-17)

The owner (bout 368): "the kunai are correct but we need poses for grabbing the kunai and holding the
kunai." Until then the holding hand was open. `src/game/KunaiHand.h` (tests/kunai_hand_selftest.cpp)
lays a pose over the open hand and the fist (PoseFingers), and nothing over them with no kunai held or
near; the kunai do not move.

- **When**: `reach` (the empty hand within `reach_cm` and the grab system's hover on the kunai), then on
  the grip the closing (hold1's shape, until the take or `close_hold_ms`), `hold1`, `hold2`, `hold3` by
  how many are held, `release` for `release_ms` at the let-go, then the player's own fingers.
- **The shapes** are fitted, not guessed: the hand at rest (the skeleton's bone lengths) against the
  kunai's places (`KunaiPose`; `HeldPlace` for one), 0.0 to 0.3 cm of air where a finger holds and none
  through a handle or a blade; the selftest keeps them so.
- **Words**, read live: `<pose>_<finger> <bend1> <bend2> <bend3> <spread>` and `<pose>_thumb <out>
  <down> <twist> <bend2> <bend3>` (degrees; bends close, spread and out go toward the thumb's side, down
  toward the palm), pose `reach hold1 hold2 hold3 release`, finger `index middle ring little`;
  `reach_cm` 16, `ease_ms` 100, `grab_ms` 80, `open_ms` 50, `release_ms` 140, `close_hold_ms` 400. The
  word `off`: the open hand, as before.
- **Log**: `kunai pose: the right hand: reach|hold1|hold2|hold3|release|the player's own fingers (...)`
  at each change; the shapes in use at the start and whenever a word changes.

### 13b. Arrows on the kunai's arc (2026-12-16)

The owner, in the headset: "Arrows should get the same kunai treatment so it has that same auto aim
magic." Pure logic in `src/game/ArrowAim.h` (tests/arrow_aim_selftest.cpp); the arc and steer are
KunaiArc.h's own (`MakeArc`, `Steer`), now carrying each projectile's gravity and most speed. The
game side is CameraProbe.cpp: `OnArrowLaunch` and `MakeMultiNock` queue each arrow Jin looses,
`ArrowAimTick` (after `KunaiTick`) aims and steers it.

- **Target**, on the arrow's first update on its line: of the living hostiles within
  `arrow_aim_range` (40 m) whose head (or chest) lies within `arrow_aim_cone` (8 deg) of its line,
  the one the player looks at (within 10 deg of the view's middle), else the nearest. Each arrow of
  a multi-nock fan looks within `arrow_aim_fan_cone` (12 deg) of its own line and takes an enemy no
  earlier arrow of the fan took (all taken: it shares the nearest). Point blank (under 1.5 m) and
  out of reach of its speed: not taken.
- **Arc**: from where the arrow is, along its line, into his head joint (`arrow_aim_target head`)
  or his chest's middle (`chest`), followed each update. Its speed and gravity are the arrow's own
  (the draw sets its speed): it bows over the line by its own drop, a weaker draw lobs higher, and
  the steer never drives it past 1.25 times its speed or turns it back.
- **Let go** (it flies on by itself) when he is down or gone, more than 12 deg past the cone, or it
  passed him. The launch nudge (ArrowAssist.h) is not used while the aim is on.
- **Words** in `vr_bow.txt`, after its numbers: `arrow_aim on|off`, `arrow_aim_cone <deg>`,
  `arrow_aim_fan_cone <deg>`, `arrow_aim_target head|chest`, `arrow_aim_range <m>`.
- **Log**: `bow: arrow aim ON ...` (the settings), `bow: arrow aim: ARROW ... TAKES ...` or `... NO
  target ...`, `... let go after ...`, `... ended after ... HIT/MISSED ...` (judged from the game's
  hit place), and every 10 s while arrows flew, `bow: arrow aim: the last 10 s: ...`.

## Worn on a forearm: it rides the sleeve (fix/forearm-kunai-twist, 2026-12-16)

The owner (headset): "When I mentioned the kunai math I meant for when it rotates around my wrist
BEFORE I pick it up - I have to guess where it's going to go." The wrist anchor (the kunai and the
darts on the left forearm, the map scroll on the right, a shield slung on the left forearm until 2026-12-17, then on the back) took
its roll from the back of the hand, the controller's whole roll. The skin and the sleeve follow
the forearm's skinned joints (505, 508, 509, 510; `ForearmTwist.h`), which turn by only their
share of it (10% at the elbow, then 25/50/75% of the rest), so at the kunai's middle the arm
turned by about two thirds of the hand's roll and the kunai slid round it by the other third
(bout 360: a left twist of -79 deg as the right hand took it; -179 for minutes in bout 362: 25
to 60 deg, 3 to 7 cm, off the skin).

Now the anchor's up is the forearm's own top from the posed skeleton: the back (left -Y, right
+Y) of the two skinned joints around the worn things' middle, 9 cm up from the wrist, blended by
place (`forearmtwist::WornBack`), kept with the posed elbow each image (`PosedArm`). The reach,
the grab's segment, the multi-hold's source and the meshes all use that frame; the throw is the
hand's, as before. Without a posed arm it falls back to the back of the hand.

**Always in view** (bout 363, the owner: "Always stays behind the forearm"). With the left hand
turned palm up (the log's twist -98 as the right hand hovered it) the skin's top, and the kunai
with it, faced down and away; the frames show the fan of kunai sticking out from under both edges
of the arm, and the game's depth rightly hid the rest behind it. So the kunai rides the skin only
within 45 deg of the eye's side of the forearm (round its line); past that it slides along the
skin to stay at that edge (`torsogadgets::FaceTheEye`, the gadgets' own body only: the eye from
the view in his model space). It is never behind its own arm, so the game's depth test is left as
it is: the other hand, its fingers and the world in front still hide it.

- **Log**, once a second while the kunai is worn: `kunai roll: worn on the left forearm at A deg
  round from the elbow's joint, the skin under it ... S, the hand H (the twist's total T); the
  kunai D deg off the skin ... (it rides the skin); slid X deg to stay on the eye's side`. D stays
  about 0; H moves by the whole roll; `SLID` when it was kept in view.
- **Tests**: `forearm_twist_selftest` section 5 (the hand rolled -90..+90: the kunai within 1
  deg of its spot on the skin, turning the twist joints' way by less than the hand; the old
  anchor drifted over 20 deg), section 7 (the forearm's top all the way round: the kunai within
  45 deg of the eye's side, unmoved inside it, as far up the arm and 6.5 cm from its line),
  `map_scroll_selftest` (the scroll rides the sleeve).

## The map scroll (`map_scroll.txt`, 2026-12-09)

The owner: "When we grab that scroll, the map opens up." Off with no file (the launcher's
Hands tab, "Map scroll"); `game/MapScroll.h`, `tests/map_scroll_selftest.cpp`.

- **`forearm`** (or an empty file): a rolled scroll lies on Jin's **right** forearm, the kunai's
  place on the left forearm mirrored (6.5 cm from the forearm's line, rolling with the sleeve: see
  "Worn on a forearm" below), 5 cm further up the arm so its 14 cm lie along it. The **left** grip closed
  on it (within 10 cm of it anywhere along it, nearer it than any gadget, the left hand not
  holding the scabbard, the bow or a gadget) takes it: a firm pulse and the game's map, unless a
  game screen is up already. While held it is drawn in the left fist and that grip is not LB (nor
  in the game menu). Letting go puts it back and presses B while a game screen is still up (none
  when the player closed the map already); let go before the menu came, B waits for it (1.5 s).
- **The way to the map** (2026-12-16, `MapScroll.h` MapOpener; the VR menu's Map row asks the
  same): START (the game menu), then LB every 0.35 s until the map's own screen (36 WorldMap) is
  up, 8 at most (Map is the first tab, so LB reaches it from any tab). The pad's BACK was sent
  before: the owner, 14:40 in the headset, "The map scroll on the right arm is actually focus
  mode". The game's btnk table (`+0x1130200`, build v1053.9.1110.1020) has the pad's BACK, raw
  bit 18 (the touch pad's press, the Xbox View), as btnk 21 `Focus` (the focused hearing) and btnk
  88 `OpenPaintingMap` (keyboard only); in play the Focus takes it. While the tabs are walked the
  VR inventory leaves the Gear tab alone. Log: `map:` lines (each step, with the time since START).
- **The focus grip** (2026-12-16, `game/FocusGrip.h`; the owner: "a grip at either side of the
  headset"): a free hand closing its grip at either ear (within 13 cm of it in the headset's own
  frame; not on the face's middle line, not more than 4 cm behind the ear, not 10 cm under it or
  9 over it) taps BACK, the game's focused hearing, with a soft tick; letting go taps it again
  (`focus_end tap`; `focus_end release` only lets go). Not with that hand holding anything, not a
  left grip with the sword out (its guard), not in a menu or a scene; a left grip the bow took (its
  spot is at the left side of the head) is the bow's; the back slot leaves a grip the focus took.
  The grip is kept from the game's LB and RB and from the gadgets while held. On with no file;
  `focus_grip off` in `map_scroll.txt` turns it off. Log: `focus grip:` lines (each start, end,
  refusal with its reason, every 10 s while held).
- **`quiver`**: no scroll. The right hand at the quiver (the bow grips' quiver reach, behind the
  hip) with **only** the right thumb on its thumb rest for 0.3 s opens the map (again: B closes
  it). Any trigger, grip, A, B or stick click cancels the count and blocks it until the thumb is
  lifted, so an arrow's grab is never held up.
- **The model:** the mod's own (`gadgetmesh::kScroll`: paper on dark rods, a red cord). No
  scroll, letter or makimono prop was among the unpacked game meshes on 2026-12-09; a
  `gadget_models.bin` with shape 5 replaces it, as the kunai's.
- **Needs** `torso_gadgets.txt` (the scroll is placed by the gadgets' pose step) and, for
  `quiver`, `vr_bow.txt` with its grips.
- **Log:** `map scroll:` lines (the mode, the scroll's place once, each take, let-go and press,
  and the game's screens up), `map:` lines for the way to the map.
