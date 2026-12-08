# Standoffs in VR: plan

> **Retired 2026-12-08.** The scripted standoff was ripped out after bout 232 and replaced by
> the challenge: [CHALLENGE.md](CHALLENGE.md). `standoffs.txt` is no longer read. This page is history.

2026-12-02. Alpha item. Step 1 (the probe) is built, not run. Static reading and static disassembly only: nothing
here was run in the game. Marks: **[static]** read in the exe, **[guess]** inferred, not
seen live. Offsets are from the image base (the port to build 1110.1020 updated them).

## The owner's design, 2026-12-04: the thumb rest, then a chain of swings

This replaces the start below (the left stick click) and adds the chain. "Grip it and then
your thumb stays on the thumb rest, and that'll kick up a slow motion, and then we QTE through
enemies with VR motion swings. And we'll tween through the animations like we have been doing
for the finishers." The start is the left grip on the scabbard with the thumb resting on the
thumb rest for a beat (L3 never: it is the owner's test marker); the first strike stays as
built; after it, each real swing taps Y for the game's next chained kill, with the finishers'
ease. The mod has no slow motion of its own (no writer of the time scale is known). What is
built is in [STANDOFF-STATUS.md](STANDOFF-STATUS.md).

## The owner's direction, 2026-12-03 night: a VR quick-time event

"Implementing standoff with our scabbard + left stick, and it stays in VR while playing, like
a VR QTE." What is done is in [STANDOFF-STATUS.md](STANDOFF-STATUS.md).

1. **Start with the body.** The left hand holds the scabbard (the left grip, as today) and
   the left stick click pushes the hilt up with the thumb (NativeDraw's koiguchi, `thumb_`).
   When the player faces enemies who allow a standoff, that push becomes the game's start,
   D-pad up, and not a draw. Anywhere else it stays the start of a draw, as before.
   - *The game's start input* [static and from the flat game]: D-pad up near enemies. The mod
     already sends D-pad up from its stick combination (right stick click and left stick up,
     `StickShift.h`), and `SwordButtons` keeps the left stick click from the game while the
     scabbard is held, so the push reaches only the mod.
   - *"Enemies who allow it"*: within 15 m, within 45 degrees of where the player looks
     (the head's heading, `realhit::Gaze`), with `AllowStandOff` (0x20000) in their AI flags
     at `[person+0xB8]+0x218` when those can be read, and nobody already attacking Jin (his
     ring of incoming attacks): a fight is not a standoff. The enemies come from the mod's
     roster (`debugtools::NearFoes`: the wave directors' members and Jin's ring, target and
     partner). **Risk:** that roster is built for fights, so enemies who have not noticed Jin
     may be missing from it. Every push logs the roster's count. If it is empty when enemies
     stand in front, `any` in `standoffs.txt` lets every push with the sword in the scabbard
     send D-pad up, and the game decides. A better source (the game's own "standoff
     available" state: `IS_STAND_OFF_WAVE_APPROPRIATE`, or the helper's `+0xA0` state) is for
     the probe bout.
   - *Did the game start it*: the helper's phase leaves -1 within 3 s of the press. If not,
     the log says the game refused, and the draw by hand is free again.
2. **It stays in VR.** While the game starts or runs a standoff, its own cameras (the
   approach `ADD_STANDOFF_APPROACH_CAMERA`, the face-off, the strike) count as the player's
   camera (`KindOf` in CameraProbe.cpp, as `first_person_cameras.txt` does for chosen
   cameras). The view then hangs on Jin's head from the headset (HeadAnchor), and no flat
   screen opens. The floating UI (feat/floating-ui, merged into feat/alpha-next) opens its
   screen only for `CameraKind::Scripted` (`floatui::Why::Scripted`), so it does not take over
   either. Nothing on that branch has to change. `screen` in `standoffs.txt` keeps the old
   virtual screen for players who are uncomfortable.
3. **The QTE.** The wait is the koiguchi (the thumb holds the hilt up out of the mouth while
   the left hand holds the scabbard) and the right hand still on the hilt (Y held). The game
   plays the enemy's feints and his attack. The release is the real draw-cut (built before).
   - *Cues* (no screen prompts): a soft tick in both controllers at each step of the
     standoff (its helper's phase), and a strong pulse when an enemy near enters Jin's ring of
     incoming attacks: his attack is coming. A feint may enter the ring too [guess]. The
     game's own windup flag (`IS_TARGET_IN_STANDOFF_WINDUP`, a script field) is not found in
     memory yet. When it is, the pulse should follow it.
   - *A subtle highlight*: not built. The scabbard's highlight (`no_highlight.txt`) is the
     mod's way to show the target of putting the sword away, and the standoff should not
     reuse it. A faint glow on the hilt during the wait is left for later, if the cues are not
     enough.
   - **The game's timing window.** The game judges the release, not the mod. In the flat game,
     the player holds Triangle/Y and lets go when the enemy really attacks: too early (on a
     feint) loses, and too late he cuts Jin down. The length of the window is set by the
     enemy's standoff behaviour script (`STANDOFF_BEHAVIOR`, `STANDOFF_ATTACK_TIME`, his
     windup `IS_TARGET_IN_STANDOFF_WINDUP`, `BLOCKING_STAND_OFF_START_TIME`) [static names].
     Its numbers are not read from memory yet: **no millisecond value is known.** The mod
     logs what is needed to measure it in the bout: the time of the attack cue, of the
     release, and how long Y was held, against a win or a loss. The mod adds its own latency:
     one image of tracking (11 to 14 ms) and the pad's next update, and the draw-cut is
     recognised once the hand has moved 15 cm in at least 40 ms, about 30 to 50 ms into a
     fast draw: two or three of the game's frames at 60 fps, against a thumb on a button.

## What the game does (as far as the code shows)

In the flat game, D-pad up near unaware enemies starts it. Jin and one enemy face off. The
player holds Triangle/Y and lets go when the enemy attacks. Enemies can feint. A release in
time kills the enemy, and later skills chain more kills.

- **Pad input names** [static]. There is one enum of input reasons, a string table at
  `+0x17A20F0`: `PressAttack1` 0, `PressAttack2` 1, `HoldBlock` 60, `DownAttack2` 88,
  `AI` 117, `Switch` 118. These numbers fit what bouts 60-61 read live: the katana takes
  reasons 88, 60, 0 and 1, and its next step takes 0, 1 and 117 (FakeAttack.cpp). The
  numbers below come from that table **[guess, but they fit]**:
  `ReleaseAttack2` 30, `HoldAttack2` 59, `PressTriangle` 17, `ReleaseTriangle` 46,
  `HoldTriangle` 75, `DownTriangle` 104, `PressPadUp` 26, `HoldPadUp` 84.
  Attack2 is the heavy attack (Triangle on PlayStation, Y on Xbox). So the standoff
  strike is most likely the step for `ReleaseAttack2` (30) or `ReleaseTriangle` (46),
  and the game waits on `HoldAttack2` or `DownAttack2` before it **[guess]**.
- **Ability kinds** [static]. The value-to-name switch `+0x82A0B0` lists:
  Melee 1, MeleeTagTeam 2, Execute 4, **StandOff 8, StandOffSubsequent 0x10**,
  Ranged 0x20, Grenade 0x40, Dagger 0x80, Kata 0x100, MountedCharge 0x200, and others.
  The standoff's first strike and the chained strikes are separate ability kinds.
- **Engagement flags** [static]. The switch `+0x82AFA0` lists: Combat 1, SizeUp 2,
  **StandOff 4**, AnyStandOff 6, StareDown 8, **StandOffTarget 0x10**, Struggle 0x20,
  All 0x3F. These are likely flags on each person (Jin in a standoff, the enemy who is
  its target). Where they are stored is not known yet.
- **Enemies.** `AllowStandOff` 0x20000 is in the AI flags at `[person+0xB8]+0x218`
  (RE-NOTES.md). The script natives and fields include `STANDOFF_ATTACK_TIME`
  (`+0x127F2C8`, registered at `+0x2D3D91`), `IS_TARGET_IN_STANDOFF_WINDUP`
  (`+0x127F0E8`, at `+0x2D1AC6`), `TARGET_IN_STANDOFF` (`+0x1282960`, at `+0x321897`),
  `BLOCKING_STAND_OFF_START_TIME` (`+0x327785`), `STAND_OFF_TARGET`,
  `IS_STAND_OFF_WAVE_APPROPRIATE`, `IS_IN_STANDOFF_APPROACH_CAMERA` (code at
  `+0xCF8AC0`), `ADD_STANDOFF_APPROACH_CAMERA`, `STARTUP_STANDOFF_SEQUENCE`,
  `ON_STANDOFF_WIN`/`LOSE`, and `CompEventStandoffWin`/`Lose` [static].
  So the enemy's attack time, his windup and his feints come from his behaviour script
  (`STANDOFF_BEHAVIOR`, `CStandoffBehaviorNode`). The hero's release ability is then
  judged against his windup **[guess]**. The mod does not need to know the window: the
  game still judges it, and the real swing only decides *when* Y goes up.
- **CStandoffHelper** [static]. There is one static object at `+0x34983C0`:
  - `+0x98` is its phase, -1 or 0 to 5, with a jump table at `+0x73A1C8`.
    `+0x7396E0` is its update, called from `+0x73B4F4`.
  - `+0x9C` is the game-clock tick when the phase started (`+0x149EDF4`, 1440 a second).
  - `+0xA0` is its state, set by `+0x735C70` (`SetState(helper, state)`), with
    `+0xA8` and `+0xAC` beside it.
  - Phase 2 waits for a hero component (type 0x21E of `[LocalHero]+0x9C0`, field
    `+0x658` == 0x15) and for 1.5 s. Phase 3 acts after 3 s. Going between states ≤1
    and >1 pushes or pops a 0.5 s screen effect named "CStandoffHelper" (`+0x8B4D60`,
    `+0x8B4770`). That is likely the letterbox or fade **[guess]**.
  - In one branch it calls `+0x873320` (play an ability of a gadget) with key
    `0xD7D440FC6D06B4B3` and reason 117 (AI) on `[r13+0x9C8]`. That is likely the
    stance or enemy step of the face-off **[guess]**.
  - So "a standoff runs" = `phase != -1` **[guess, to check live]**.
- **The mod today.** `GameMove::Kind::Standoff` exists, but it presses **X**, and nothing
  calls it. `SwordButtons` drops X, Y and LB while the sword is stored. A stored sword is
  what a standoff starts with, so Y never reaches the game in VR today. D-pad up is
  reached by holding the right stick click and pushing the left stick (STATUS.md).

## VR design

1. **Start.** Keep the game's start: D-pad up, from the existing stick combination or a
   new pose. The pose: the left hand on the scabbard and the right hand on the hilt, held
   for 0.5 s near an enemy who allows a standoff (logged first, only offered later).
2. **Ready = hold.** While the game waits, the virtual pad holds **Y** when:
   - the right hand holds the sheathed hilt (`NativeDraw` "handle"), or
   - a drawn blade is held still (tip under `swing::kEnd` = 120 cm/s for 0.3 s).

   In this state `SwordButtons` lets Y through. The hand-made draw is frozen, as
   with `sword.moving`: the game draws for its strike.
3. **Release = a real fast swing.** Y goes up on the first frame that is either of these:
   - *iaido draw-cut* (sheathed): the right wrist moves ≥ 300 cm/s along the draw (away
     from the scabbard mouth), with ≥ 15 cm of travel in ≤ 150 ms;
   - *drawn*: tip speed ≥ `BladeBlock::kSoftSwing` (1200 cm/s).

   The grading is logged only, and changes nothing yet: tip ≥ `kPerfectSwing`
   (2400 cm/s), and the direction from `swingaim::Classify` (cut, not a thrust). A
   swing that is only a hand moving fast toward Jin's own body does not count
   (`SelfTouch`).
4. **Feints.** The mod does not model them. A swing during a feint lets Y go early, and
   the game punishes that as it would a thumb. The point is that the player's nerve is
   tested, not a timer of the mod's. Haptics are allowed on the enemy's windup (later,
   from `IS_TARGET_IN_STANDOFF_WINDUP`), but not as a cue to swing.
5. **Strike and chain.** After the release, the game has Jin's body: `FinisherGate`
   with control 0, as for finishers, using `GameMove` with a Y-based Standoff profile.
   For `StandOffSubsequent` the next enemy steps in. The player keeps or returns the hand
   to the hilt, or a still blade, so Y is held again, and the next fast swing releases.
6. **Comfort.** The approach and face-off camera is a scripted owner of
   `View::SetPose`. Today it lands on the virtual screen (`CameraKind::Scripted`). Log its
   return addresses. Then try the face-off owner in `first_person_cameras.txt`, so the
   view stays in Jin's head. Keep the screen as the fallback for the wide cinematic
   strike. There are no forced camera turns in 3D: if the game swings the camera around
   Jin, stay on the screen.

## Implementation steps

1. **Probe bout (one headset bout, `standoff_probe.txt`).** Logging only:
   - Read the helper `+0x34983C0`, fields `+0x98/+0x9C/+0xA0/+0xA8/+0xAC`, at 20 Hz.
     Log each change with the game clock, as `standoff: phase a->b state c`.
   - A mid-hook on `+0x735C70` (bytes `40 57 48 83 EC 30 8B 81 A0 00 00 00`) logs
     `edx` and the caller.
   - Turn on `plan_probe.txt` and `melee_tags.txt`. Jin's evaluated reasons and the
     ability keys show which reason (30 or 46) and which key is the strike.
     Name each reason from the table at `+0x17A20F0`.
   - In `ViGEmGamepad::Update` (log only), log Y and D-pad up going *up* as well as
     down.
   - Log `kJinAction` changes, and the `View::SetPose` owner RVA whenever it changes.
   - Add a standoff-phase field to the `record_states.txt` header. Diffing the records
     then finds the engagement-flags dword (values with 4 or 0x10).
   - In the bout, play three flat-style standoffs with the controller buttons: one
     clean, one released on a feint, one chained.
   **Built 2026-12-02 (not run yet).** `src/game/StandoffProbe.cpp`, pure part in
   `StandoffWatch.h` (`standoff_probe_selftest`). Off unless `standoff_probe.txt` is in the
   game folder at start (then deleting it stops the logs). It never writes game memory and
   changes no input. It logs, all as `standoff: ...`:
   - the helper's phase, state, `+0xA8`, `+0xAC` and phase start, read at 20 Hz and logged
     on any change, with the game clock, the ms since the phase started, the main camera's
     owner (SetPose RVA, player or scripted) and Jin's action;
   - every change of Jin's action, and every change of the camera owner while phase != -1;
   - `SetState(helper, state)`: a mid-hook at `+0x735C70`, only if its first 12 bytes are
     `40 57 48 83 EC 30 8B 81 A0 00 00 00` (read from the exe). It logs each new caller once,
     and every call that changes the state: the state before and after, caller RVA, phase,
     clock and thread;
   - the player's Y going down and up, and whether `SwordButtons` passed it to the game or
     DROPPED it (with the sword's stored/moving); `input: Y released` and
     `input: D-pad up released` beside the existing `pressed` lines (what the pad sends).
   Not done in this step: the `record_states.txt` header field.

   **Headset steps.**
   1. Put `standoff_probe.txt`, `plan_probe.txt` and `melee_tags.txt` in the game folder
      (empty files). Deploy, start the recording, start the game.
   2. Check the log start: `standoff probe: installed ... SetState hook installed` and
      `standoff probe: standoff_probe.txt: ... ON`.
   3. Find a group of unaware enemies. Start a standoff with D-pad up (hold the right stick
      click, push the left stick up). Hold Y (the controller button) and let go when the
      enemy attacks: one clean win.
   4. A second standoff: let go of Y on a feint (lose).
   5. A third one with the chain skill, if Jin has it: hold Y again for the next enemy.
   6. Also once with the sword stored in VR (hand off the hilt) to see if `SwordButtons`
      drops Y.
   7. Quit, delete the three files.

   **What to look for in the log.** `standoff: phase -1->N` when the standoff starts, and
   which phases follow (approach, face-off, wait, strike, win/lose), with their ms. Which
   phase is current at `the player's Y down` and `Y up` on the win and the loss: that is the
   "active" set for step 2. The `SetState` callers and states around start, win and loss.
   Whether Y was `DROPPED by SwordButtons` while stored. The camera owners logged on the
   phase changes (for step 3). From `plan probe` and `melee tags`: Jin's evaluated reason
   (30 or 46) and the ability key on the strike.

2. **Simplest working version (`standoffs.txt`, built 2026-12-03, not run yet: see
   [STANDOFF-STATUS.md](STANDOFF-STATUS.md)).** The switch is `standoffs.txt`, on by default.
   GameMove is not used for the strike: the strike has the body through `realhit::Finishing`,
   since the standoff's target is not known.
   - Active = helper phase in the set the probe shows as "waiting".
   - While active and ready (step 2 of the design), hold Y through a new
     `input::HoldY(ms)`/`ReleaseY()`, modelled on `HoldLeftShoulder`, and let it through
     `SwordButtons`.
   - On a release swing, let Y go at once and log the swing speed, way, and the ms since
     the phase changed.
   - Then start `GameMove` (Kind::Standoff). It must not press X: add a Y release path,
     so `Profile.pulls` is false and the body goes to the game.
3. **Comfort.** Add the face-off camera owner to the first-person list behind a switch.
   Test it.
4. **Start from the pose.** Add the hilt-and-scabbard pose that presses D-pad up, only
   when an enemy who allows standoffs is within about 10 m.
5. **Signatures.** Add signatures for `+0x34983C0` (from the `lea rcx` at `+0x728BF9`),
   `+0x735C70` and `+0x17A20F0` in `Signatures.h`, as for the other offsets.
   Add pure-logic self-tests for the hold and release logic (a `StandoffInput.h` with no
   game code).

## Risks

- The phase of `CStandoffHelper` may track only the approach or letterbox, and not the
  "waiting for release" moment. The fallbacks are the reason 30/46 evaluation timing
  from the plan probe, or the engagement flags found by diffing the records.
- The release may need `ReleaseTriangle` and not `ReleaseAttack2`. On the pad both are
  Y, so the first version works either way.
- Y held while the sword is stored could start a heavy attack, or draw outside a
  standoff. Only hold Y while the standoff is active.
- Fast hand moves to grab the hilt could release too early. The hilt must be held, and
  then still (under 120 cm/s) for 0.2 s, before Y counts as held.
- A paired strike with a pull or hand-back in its middle crashed once (bout 23). Never
  hand back during the game's strike.
- A cinematic camera in 3D can make players sick. The default stays the virtual screen.

## Headset test checklist

- [ ] The probe log shows the phase changes for start, face-off, strike, win, lose and
      chain. The release reason (30 or 46) and the key are found.
- [ ] The standoff starts from D-pad up (stick combination). The view is comfortable on
      the screen.
- [ ] Hand on the hilt, held still: the log says Y is held. No draw animation, no heavy
      attack.
- [ ] A fast draw-cut at the attack kills him. The log shows the speed, the way and the
      ms since the phase changed.
- [ ] A swing on a feint loses, as in the flat game, and Jin takes the hit.
- [ ] A slow draw does not release. Letting go of the hilt does not release.
- [ ] The chain: the next enemy, the hilt or a still blade again, a second fast swing,
      a second kill.
- [ ] After the standoff: the hand-made draw, blocks and real hits work as before. Y is
      not stuck.
- [ ] With a drawn blade held still, a fast cut releases too.
- [ ] Optional: the face-off camera in Jin's head. Is it comfortable or not?
