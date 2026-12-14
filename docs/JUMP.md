# The big jump, the double jump and no fall damage (jump.txt)

> **Status (2026-12-10):** 🧪 experimental (README: Onryō's Leap). On in the shipped defaults (`jump.txt`); not confirmed in the headset.

The owner, 2026-12-10:

- "Let's also make Jin jump about 2.5 times higher, and then let him double jump 1 time higher
  after that, which will mean for right now, we're going to disable fall damage."
- "I just tried to jump with the tanto in my hand and it did an animation instead and it took my
  weapon state away. We need to fix that."

Build v1053.9.1110.1020 (November). **[static]** = read from the exe's disassembly (the capstone
listing of MOVEMENT-CONTROL-RESEARCH-2026-12-06); **[log]** = today's tsushimavr.log; nothing
here is **[live]** yet: every change below is untested in the headset.

## Jin's jump [static]

- The jump is `CJumpSkill` (class 0x220, vtable `+0x129ADD0`; think `vt+0x50` = `+0xC251F0`,
  move `vt+0x80` = `+0xC21340`, contact callback `vt+0x98` = `+0xC21220`). Its state is `+0x108`,
  set by `+0xC227F0(skill, state)` (stamps the game clock in `+0x10C`, then a jump table at
  `+0xC22F7C` for states -1..5).
- **Entering state 2 (the flight), `+0xC1DFD0`**, works out the launch velocity in `[rbp-0x50]`,
  starting from the skill's `+0x360`:
  - targeted jumps (a parkour landing spot, skill `+0x3C4` set) solve it with `+0xC230C0`;
  - a jump with a ready answer (`+0xA02930` true) keeps `+0x360`;
  - **the plain jump** (`+0x3C4` and `+0x60` both 0) sets the vertical to
    `sqrt(-2 x g x dh) + [skill+0x388]` (`+0xC1E2A5`..`+0xC1E324`), with `g` the skill's gravity
    (the z of `+0x80`, negative) and `dh` the height its data asks (`+0x6C`) above the ground
    found under him.
  - Then `+0xC1E332`: `Jin->vtable+0x178` (SetLinearVelocity, `+0x1E0`) makes it his velocity.
- **The flight (state 2's move, `+0xC213AD`)** reads his position (`+0x93C070`) and velocity
  (`+0x93FE50`) and calls `+0xC1B450` with the gravity `(0, 0, g)`: `p += (v + g dt/2) dt`,
  `v += g dt` (a curve at skill `+0xB0` only adds a horizontal drag; the vertical is the same),
  clips the velocity on the contact planes the callback collected (`+0x500`, up to 16), then
  `SetNextPosVel` (`+0x93DAA0`). No move solve, no root motion: a plain ballistic flight.
- So **the height goes with the launch's vertical speed squared**: x2.5 higher is the plain
  launch's vertical x sqrt(2.5) = x1.58. **A double jump** is a new vertical speed given to the
  flight's copy of his velocity (`r9` at `+0xC214C6`, the call to `+0xC1B450`): the step writes
  it back with SetNextPosVel, and the next update reads it from him again.
- [log] Today's jump at 14:31:05.646: root z 2490 -> 2517 -> 2549 -> 2573 -> 2577, a game jump
  of about 0.9 m. x2.5 is about 2.2 m; the double jump adds about 0.9 m from where he is.

## Fall damage [static]

- `+0x693290(person, drop cm)`: the fall's **level**, from a table per kind of person
  (`+0x68DE80`, entries of 0x18 bytes: level, the least drop, a damage curve at +8). Callers: the
  jump's state 3 (`+0xC26C03`: **level >= 3 makes a kill request**, `+0xC26C08 cmp eax, 3`), the
  hero skill (`+0x9003B9`, every update of a fall; `+0x900910` on landing), the stun
  (`+0xB818F5`, `+0xB8190D`), and others (`+0x8EEC58`, `+0xB839CC`, `+0xB862AB`, `+0xC8D314`,
  `+0xC8F853`, `+0xC98D08`, `+0xCFDF9E`).
- `+0x692700(person, drop, request out, flag)`: the fall's **damage**: the entry's curve at the
  drop; > 0 fills a damage request and returns true. Callers: the hero skill's landing
  (`+0x900979`: then its level goes to `+0x4538`), the stun's (`+0xB8192B`: a damage that kills
  makes the level 5) and `+0x695271`.
- **Off for Jin (`fall_damage off`)**: `+0x692700` returns false for him (no damage request), and
  `+0x693290` gives him, for a deadly drop, the level of the highest drop that is not deadly (found
  by halving through the game's own table, so it is always one of its levels): the landing
  animations stay, the death does not.

## The tanto after the jump [log]

What happened, in order (tsushimavr.log, 2026-12-10):

| time | line | what it is |
|---|---|---|
| 14:31:05.646 | `input: A pressed` | the jump |
| 14:31:05.861 | `gadget probe: thing 30FA8CF0000 type 25 changed: joint -1` | the game's jump takes the tanto off his hand joint; the mod puts it back (`joint 637` at 06.191) |
| 14:31:06.411 | `input: A pressed` | **a second A in the air** |
| 14:31:06.687 | `climb: START, the game has his body (hand 12 cm above the head)` | **the game's ledge grab / climb**: that A near a ledge, mid-jump |
| 14:31:07.882 | `climb: END` / `tanto: IN THE HAND (moved), shown 408.1 cm from where the mod put it (on joint 637)` | the climb is over; the tanto was still held (it rode the game's hand, 4 m along with him) |
| 14:31:09.746 | `vr menu (in game): SHOWN by the menu button` | the player opens the VR menu |
| 14:31:09.750 | `throw: the tanto released from the right hand at 42 cm/s` / `tanto: DROPPED (it falls)` | **the drop: 4 ms after the menu opened** |

- **The move that took him was the game's climb (a ledge grab) on the second A press.** The
  climb hands his arms to the game (CameraProbe.cpp's climb gate) but not the tanto's state: it
  stayed `Held` on joint 637 and was in the player's hand again when the climb ended. No game
  move reset it (no `tanto: one of the game's moves has Jin's body` line: that one is the
  finishers' and assassinations', `arbiter::GameHasBody`).
- **The drop was the VR menu.** While a menu has the pad, HeadTracking.cpp makes the pad neutral,
  and the mod's own grips (`g_gripTick`, `xr::GripHeld`: what holds every weapon) were read from
  that pad: the grip "let go" and the held tanto fell. The same at 14:14:26.225: the VR menu
  SHOWN, then `throw: the katana released from the right hand at 46 cm/s` 4 ms later.
- **Fixes:**
  1. `xr/MenuGrip.h`: the mod's grips are kept as they were before a menu took the pad, for as
     long as it has it; after it a kept grip stays held until the player's own grip is next seen
     down, then it is his again. So no menu drops a held weapon (the game's pad is still neutral).
  2. The press that is the double jump does not reach the game. Other presses in the air do, so
     ledge grabs still work; the tanto stays in the hand through them, as it did through the
     14:31 climb.
- Not from this jump, seen in the same log and left for now: `tanto: DROPPED (it falls) at 0 cm/s`
  right after the game's own pause menu closes (14:25:49.943, 14:30:33.113, 14:34:55.961): one
  sample, 0 ms, no hand speed: a different path (the game's pause, not the grip).

## The build

- `jump.txt` (shipped `on`): `height <x>` (2.5), `double on|off` (on), `double_height <x>` (1,
  times a plain game jump), `fall_damage on|off` (off). `off`: the game's own jump and damage.
- Hooks (BigJumpGame.cpp; 16 bytes compared at each first):
  - `+0xC1E2A5` mid: marks the plain launch (this thread, this frame);
  - `+0xC1E328` mid: Jin's launch: a new jump id; the plain launch's vertical x sqrt(height);
    `jump: x2.5 launch N cm/s (game's N)`;
  - `+0xC214C6` mid: the flight: "in the air" for the XR thread, and an asked double jump sets
    the vertical to a plain game launch x sqrt(double_height); `jump: double jump at N cm`;
  - `+0x693290` inline: the deadly level held for Jin; `+0x692700` inline: no damage for Jin;
    `jump: fall of N m, no damage (fall_damage off)`.
- The XR thread (HeadTracking.cpp, `bigjump::XrA`): a press of A while the flight updated within
  150 ms asks one double jump for that jump id and is kept from the game until let go
  (BigJump.h `DoubleGate`). A new launch is a new id: the double jump comes back on landing.
- Not while riding (the horse has its own `CHorseJumpSkill`), climbing (not the jump skill), in
  a game move (`arbiter::GameHasBody`) or a menu (its A never reaches the gate). In Mushin's focus
  only when the jump flies on his clock (docs/MUSHIN.md "The jump on his clock"); else not.

## To test in the headset

1. A jump on flat ground: about 2.2 m; the log's `jump: x2.5 launch`.
2. A in the air: one double jump (`jump: double jump at N cm`), a third A does nothing.
3. Jump off something high (over 15 m): no death; `jump: fall of N m ... (fall_damage off)`.
4. The tanto (and the katana) in hand: jump, double jump, open and close the VR menu: never dropped.
5. Near a wall with a ledge: the second A is the double jump, not the game's ledge grab.

## Speed through the jump (2026-12-10, after the first live test)

The owner: "It feels like you lose speed when you jump, when you should gain speed since you're
jumping so high ... physics-wise correct." [static] The flight's step (+0xC1B450) has a curve
branch (skill +0xB0) that pulls the horizontal velocity toward the skill's air-steer velocity
(+0x370) with an exponential: that is the bleed-off. The mod now measures his ground speed from
his place each image (so the arm sprint's stretch counts), and at a running take-off (over 150
cm/s) holds the flight's forward speed at max(ground x `carry`, the launch's) x `boost` (1, 1.25),
put back before each flight update, along the way he flies (the game's steering stays). A wall
(the game's contacts cut it under 30 %) lowers the hold to what is left. The double jump adds
`boost` again. Logs: `jump: carried N cm/s forward (+M boost; ...)`.

Falls: each landing of a jump logs `jump: landed N m below the top of the jump (fall_damage off)`,
and every fall-damage ask the game makes for Jin logs `jump: fall of N m, no damage`.

## The double jump's timing (17:53 bouts)

The double jump went 61 ms and 111 ms after take-off (the jump's own press or a bounce), so the
later presses got nothing. A press now counts only `double_after` (0.2 s) after the take-off,
after A was let go since it, and with him rising under `double_rise` (250 cm/s): near the top or
falling. A press that does not count goes to the game (so a press near a ledge still starts the
game's ledge grab or climb; the owner, 2026-12-10) and leaves the double jump for later;
`jump: double jump not yet (...)` once a jump. Only the press that is the double jump is kept
from the game. The flight also refuses an ask older than its take-off.

## The double jump turns to the gaze

`double_aim gaze` (default; `flight` keeps the way he flies): at the double jump his horizontal
velocity turns from the way he flew to the headset's gaze heading (the view's, flattened, as
realhit::Gaze has it each image), the shortest way round over 0.1 s, at the carried and boosted
speed; after that the game's own air steering has it again. `jump: the double jump turns N deg to
the gaze over 0.1 s`.

Live 2026-12-10 18:38 (`double_aim gaze`): "the double jump is kicking me to the left or to the
right", `turns 73 deg` / `74 deg` while looking straight along the run. The heading realhit::Gaze
holds is NativeSpine's GazeHeading, atan2(-left.x, left.y) of the composed view (rows forward,
left, up): that is atan2(forward.y, forward.x), the root heading's frame (CameraProbe's
atan2(world[1], world[0])) and his velocity's. The build took its forward as (-sin h, cos h), 90
deg round. Fixed to (cos h, sin h), pinned by a selftest (gaze along the run: a 0 deg turn); a turn
under 15 deg is not made; the line now gives both headings: `velocity heading H, gaze G`.
