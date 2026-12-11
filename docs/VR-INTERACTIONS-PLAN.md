# VR interactions: plan

> **Status (2026-12-10):** Superseded by the interaction system: [INTERACTION.md](INTERACTION.md).

**Status 2026-12-08 (`feat/hand-interact`, not tried in the headset):** built behind
`hand_interact.txt` (off without it): a grip at the game's current interact holds Y, an open
hand pushed at a door's taps it, palms together at the chest near a shrine hold it; `probe`
logs every interact near Jin and what a grip would do, and presses nothing without `press`.
Code: `src/game/HandInteract.h` (rules, `hand_interact_selftest`), `HandInteractGame.cpp` (a
record-only hook on the game's interact notifier `+0x6AE4A0`), `HeadTracking.cpp`
`PlayInteract`. The research, the game's interact states and the headset steps:
`build/housekeeping/captures/HAND-INTERACT-RESEARCH-2026-12-08.md`. Some offsets below are from
an older build (the dispatcher `+0x7E05F0`, the name array `+0x17A7C78`); the research note has
the current ones.

**Walk-through traversals (`feat/auto-traverse`, not tried in the headset):** the owner, bout
232: squeeze-throughs should go by walking into them, with no prompt. `auto_traverse.txt` (on
without it; `off`, `probe` logs only, `setstate`, `hide`): when the game's CURRENT interact is
a traversal (its SInteractData's IS_NAVIGATION, CInteract `+0x2E4`; or a CCrawlspaceExit in
its chain; never a door's or a container's) and Jin walks into it for 0.2 s, Y is tapped once
per approach. Every prompt's facts are logged (`auto traverse: a prompt:`). Code:
`src/game/AutoTraverse.h` (`auto_traverse_selftest`), `HandInteractGame.cpp`,
`HeadTracking.cpp` `PlayTraverse`. Research:
`build/housekeeping/captures/AUTO-TRAVERSE-RESEARCH-2026-12-08.md`.

2026-12-02. Alpha item, not started (ALPHA-CRITERIA.md). The goal: the hand does what the
game's prompt asks (pick up, loot, open, pray), instead of a button. Static reading and
read-only string and xref searches of the exe only. Nothing here was run. Marks:
**[static]** read in the code or the exe, **[log]** in a bout log, **[guess]** inferred.
Offsets are from the image base.

## What the game has [static unless marked]

- **One interact system for everything.** Components `CInteract`, `CInteractMod`,
  `CSharedInteract`, `CPromptSite`, `CUiPrompt`, `CUseObjectComponent`, `CDoor`,
  `CTandemUsable`, `CLootNpcsComponent`, `CFoxChaseComponent` (in the 3,919-name array at
  `+0x17A7C78`: `CInteract` is entry 411 at `+0x17A8950`, `CPromptSite` 410, `CUiPrompt` 259,
  `CUseObjectComponent` 313, `CDoor` 227). Interact mods: `TalkInteractMod`,
  `RescueInteractMod`, `LootWithInteract` / `LootWithIntmod`.
- **Events:** `InteractActivate`, `InteractDeactivate`, `InteractCurrent`,
  `InteractApproach`, `InteractBegin`, `InteractCancel`, `InteractComplete` and the
  `InteractMod*` ones, side by side in a name array (`InteractCurrent`'s entry at
  `+0x17A5DE8`), and `OnInteract*` handlers, `HeroInteractBegin` / `HeroInteractComplete`,
  `CompEventUseObjectStart` / `End`. Events go through the dispatcher `+0x7E05F0(component,
  id, ...)`, looked up by hash (RE-NOTES "Where the game's block is decided").
- **Each interactable's data** (registered by `+0xE7060`): `INTERACT_DISTANCE`,
  `INTERACT_Z_LIMITS`, `INTERACT_MAX_ANGLE_DEGREES`, `CHECK_INTERACT_BOUNDS_ADVERTISE` /
  `_ACTIVATE` / `_INTERACT`, `INTERACT_HOLD_TIME`, `INTERACT_HERO_STATES`,
  `DEFAULT_INTERACT_OFFSET`, `PROMPT_TEXT`, `KEEP_PROMPT_TRIGGERED_AFTER_USED`, and
  `FaceInteract`, `MatchInteractHeading`. So the game picks the current one by Jin's
  distance, height and heading, shows its prompt, and some need a hold [guess, from the
  names].
- **Activities in the names:** `HonorShrine`, `ShrineClimb`, `FoxShrine`, `FoxPet`,
  `FoxChase`, `CompleteHaiku` / `HaikuMenu`, `CompleteBambooGame` / `BambooStrike1-5`,
  `SwordKitShrine`, `GiftShrine`, `WindCosmeticShrine`, `BonusChest`, `LootDropped`,
  `LootCommon` and others, `BreakDoor`, `UseObject`. (`ChestSamurai`, `ChestRonin` and the
  like are probably clothing pieces, not loot chests [guess].)
- **The button.** The input reasons have `PressTriangle` (17) and `HoldTriangle` (75) apart
  from the heavy attack's `PressAttack2` (STANDOFF-PLAN.md). So interactions most likely wait
  on Triangle, **Y** on the virtual pad [guess]. The keyboard has its own `u_action_interact`.

## Check this first: Y may already be blocked

`SwordButtons.h` drops X and Y while the sword is put away (`stored`) or moving, so that
they cannot draw it [static]. If interact is Y, then with `anchors.txt` on a player cannot
pick up or open anything with the sword in the scabbard [guess]. The standoff probe's
`NoteY` already logs `DROPPED by SwordButtons` (`standoff_probe.txt`); no bout has logged it
yet [log]. In the next bout, press Y at a pick-up with the sword put away. If nothing
happens, this is a bug for the alpha on its own: pass Y while a prompt is up (below).

## How a hand would do it (the same path as the gadgets)

- **Pose thread** (as `MeasureGadgets`, CameraProbe.cpp): each controller's grip point
  against the interact place, in the world or in Jin's model space.
- **Input thread** (`PlayInteract` in HeadTracking.cpp, after `PlayGadgets`, before
  `PlayHorseCall`, so after `SwordButtons` and not dropped by it): a pure machine in
  `src/game/VrInteract.h` (built as `src/game/HandInteract.h`), with a selftest like `torso_gadgets_selftest`.
- **The gesture:** an open, empty hand reaches the place; squeezing the grip presses Y and
  **holding the grip holds Y**, so hold prompts (loot, pray) work with no timing of our own.
  Let go: Y up. A light tick when the hand is in reach, a firmer pulse on the press.
- **Who comes first:** the sword, the bow, the gadgets, then interactions. A grip used here
  does not go on as LB or RB until it is let go (as for the gadgets).
- **Gates:** sword stored and not in a hand, the bow put away, no enemy near (`CombatPace`'s
  `FoeNear`, 15 m), not riding. In a fight Y is the heavy attack.

## Finding the current prompt and its object

1. **Gated reach, no reverse engineering** (fallback): press only when the hand reaches out
   at least 35 cm from the chest (past the gadget places, which are 16 to 30 cm away), below
   the eyes, and the gates hold. The game chooses the object. Risk: with no prompt, Y with
   the sword put away may make Jin draw and attack [guess].
2. **The game's current interact** (wanted): an `interact_probe.txt` (logging only) that
   hooks `+0x7E05F0` and logs, for a few seconds after a change, the events sent to
   components that are not pawns: id, hash, component, its owner (`[component+0x10]+0x10`, as
   in `OwnerOf`), and the owner's matrix at `+0x150` (as for Jin, RE-NOTES "Moving Jin")
   [guess for objects]. Walking up to a prompt and away should show
   `InteractCurrent`/`Activate` and `Deactivate`. Then a write watch on what holds the
   current one gives a field to read every frame. Ghidra xrefs to the type id of `CInteract`
   (411, if the entry is its id [guess]) through the component lookup `+0x92D820` are the static way to the same field.
3. **Reach to the object:** with its place known, the hand must be within about 30 cm of
   it (or of its `DEFAULT_INTERACT_OFFSET`), and the gesture presses Y only then. No press
   without a current prompt, so no draw by mistake.

## Smallest useful slice for the alpha

Pick-ups, loot and doors by reaching and gripping. Step 1: the Y check above and
`interact_probe.txt` in one bout. Step 2: `vr_interact.txt` (off by default, "<reach cm>
<out cm>"): with the current interact found, method 3; if not by Thursday, method 1 behind
the setting, with the Y bug fixed (pass Y while the reach gesture holds). Shrines, haiku,
bamboo strikes, hot springs and the fox stay on Y: their menus and button games follow.
Later: palms together to pray, stroking the fox (`FoxPet`), pushing doors.

## Logging for one headset bout

- `interact: vr_interact.txt ON (...)`; once a second while a hand is in reach: `interact:
  RG 22 cm from the object (prompt current: yes/no, enemy near: no, sword stored: yes)`.
- `interact: RG grip -> Y down` / `Y up after 1.4 s`; `interact: not pressed: <gate>`.
- From the probe: `interactprobe: event <id> hash <h> to component <c>, owner <o> (vtable
  <v>) at (x, y, z), 180 cm from Jin` on each new event name, and when a current one changes.
- The standoff probe's Y lines, to see whether `SwordButtons` dropped a Y.
- **The bout:** walk to supplies, a body to loot, a door, a shrine. At each: Y on the
  controller first (the check), then reach and grip. Walk past without reaching. Then near
  an enemy camp: reach and grip must not press. Record it.

## Risks

- **Y is the heavy attack and may draw the sword** with no prompt [guess]: the gates and
  method 3 are there for this.
- **The prompt follows Jin's heading** (`MatchInteractHeading`, angle limits); his body
  follows the head, so the player may have to look at the object.
- **Two prompts close together:** the game's current one wins, which may not be the one the
  hand is at. Method 3 only presses when they are the same.
- **Animations:** the game's pick-up or door animation fights the mod's arms; the hand stays
  with the controller, so the game's motion may not show.
- **Grip clashes:** the right grip is also RB and the sword, the left LB and the scabbard; a
  grip at the hilt or a gadget place never interacts.
- **Hold times and cutscenes:** a hold prompt that starts a scene leaves Y held: let go of Y
  when the game's main view changes to a scripted camera.
