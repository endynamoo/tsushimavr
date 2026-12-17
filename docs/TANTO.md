# The tanto

> **Status (2026-12-10):** ✅ confirmed in the headset (README: the tanto in a reverse grip, sneak stabs, assassinations, the impale).

The owner, 2026-12-04: "Get the tanto 100% parity with the katana: grab the smaller white sword
like the katana. It should be really hard for it to interfere with the katana: the preference
should be the katana, unless you're crouched, then the preference is the tanto." And: "Use the
tanto to initiate assassinations: come up to an enemy and put it next to his neck, and play the
assassination animation. Choosing the animation closest to where your hand is can wait for the
beta." Later the same day: the tanto **does** damage in regular combat, less than the katana
(half by default), and gets **no finishers**; it is the backup blade for when the katana is
lost, or a challenge weapon.

Bout 156 (the owner, in the headset): "Very good." Then: "The hand should be a little closer up
against the guard when it grabs", and collisions and physics "copied one-to-one from the
katana": it must not pass through Jin's body, trees, the world or props, with the same weight,
recoil, sparks, blocks, and the drop and stick in the ground if it is lost.

`tanto.txt` in the game folder turns it on (the launcher's Sword tab makes it by default).
`tanto_probe.txt` logs what it needs confirmed. Code: `src/game/Tanto.h` (pure, tested by
`tanto_selftest`), `src/game/HeldBlade.h` (the blade in the right hand as numbers, the katana's
or the tanto's; tested by `held_blade_selftest`), `DriveTanto`, `PoseTanto` and `TantoProbe` in
`CameraProbe.cpp`, `TantoLook` in `RealHit.cpp`. The draw, the reverse grip and the
palm's way were seen in bout 156; **the physics below has not been seen in the headset yet.**

## What it does

- **Which blade a right grip takes** (`tanto::Choose`, `GrabChoice.h`; bout 155). Measured from
  the right wrist, as the katana's reach is. By the palm's way first: the palm **down** over the
  hilt is the katana, the palm **up** toward the waist the tanto (its reverse grip). Each thing
  in reach gets a score, lower wins: how far into its reach the hand is, plus how far the palm
  is from its way (0 facing it, 1 the opposite, 0.5 for a thing with none, as the gadgets),
  less 0.3 crouched for the tanto, less 0.1 for the katana (the old order, a tie-breaker).
  - The nearest gadget at his right hip is scored too: a gadget that wins is the gadgets' own,
    a blade that wins keeps the gadgets away (`swordFirst`).
  - The katana's hilt counts up to 10 cm past its reach: if it scores best there, the hand is
    on its way to it and the grip takes nothing (never the tanto).
  - Only one thing in reach: that one, whatever the palm.
  - Without the palm's way (the hand not tracked, or `grab_prefer.txt` with `off`), the order
    of 2026-12-04: standing, the katana in its reach first, neither just past it; crouched (the
    player's head 20 cm or more below standing), the tanto.
  - `grab_prefer.txt` (a development knob) changes the weights: `distance`, `palm`, `crouch`,
    `priority` and `margin` (0 to 5; 1, 1, 0.3, 0.1, 0.15). Two scores within `margin` are
    logged: `grab: right hand AMBIGUOUS: the tanto 0.52, the katana 0.60 (the palm's up ...)`.
  - Never while the right hand holds the katana, a gadget, or the bow is out.
  - A press that goes to the tanto is the tanto's until it is let go: the katana's draw, the
    gadgets and the game's RB never see it (as a gadget's press).
- **Draw**: the right grip at its handle takes it; pulled out along its sheath (60% of its
  blade) it comes free and turns into the hand in 0.16 s. It is held in a **reverse grip**
  (bout 155: all of the game's assassinations are): the katana's grip of the right hand
  (`hilt::SwordFromHand`) turned half way round, its handle's middle where the katana's
  fingers hold, its blade down out of the little finger's side (`tanto::ReverseInGrip`).
  `grip <cm>` moves the hand along its handle **toward the guard**: 2.5 cm from the handle's
  middle by default (bout 156: "a little closer up against the guard"), below 0 toward the
  pommel, never past the guard or off the handle's end (`tanto::HandOn`). The hand on its handle
  in the draw is the same reverse grip. From the take, Jin's
  drawn right hand is kept on its handle (the katana's anchor, `hilt::Grip`, with
  `anchors.txt`), until it has turned into the hand, and again on its way in.
- **How it is moved** (after bout 152): its thing is put on joint 637 while it is out (its
  `+0xF0`, as the game does for the katana's draw; `attach`), and 637 is moved, so its sheath
  (type 42, on its own joint 594) stays on the belt. It goes back on 594 in its sheath.
- **Hold**: the right hand closes on it as on the katana's hilt (the fingers' hilt pose).
- **Put away**: its tip at the sheath's mouth, in line (within 35 degrees), it goes in; slid
  in with the hand, and let go with most of it inside (40% or less out), it is put away. The
  sheath lights up like the scabbard while the tip is near its mouth (`no_highlight.txt` turns
  it off with the rest).
- **Let go anywhere else**: it **falls** where it is, as the katana does (`NativeDrop.h`: the
  three rays under it, its point stuck in soft ground when it goes in fast and straight enough,
  `no_blade_stick.txt` as for the katana). A grip near its handle takes it again (within 45 cm),
  and the **force pull** (below) brings it from further.
  Jin's death drops it from his hand; a load, fast travel or Jin alive again gives it back in
  its sheath (as the katana); riding or the bow out puts it back. `nodrop` in `tanto.txt`: it
  goes back to its sheath by itself instead, as before. While it lies on the ground the right
  hand is free for gadgets and RB.
- **Physics, as the katana's** (`HeldBlade.h`; bout 156: "copied one-to-one"). The katana's
  code is made from the blade's numbers (its pommel, hand, guard and tip along it, how thick it
  is there, its weight, where hits follow it) and its frame from the hand, and the tanto has its
  own: the handle's end at twice the handle's middle, the hand at `HandOn`, the guard at 0, the
  tip at its box's end (36 cm), a 2 cm guard and pommel, a 1 cm blade, the same fist. The
  reverse grip is all in its frame (`heldblade::FromHand`: the katana's grip turned half way
  round), so every stop, push and speed, found in the world from that frame, turns with it: its
  tip is below the fist, and it is pushed out away from what it meets. Only all the way in the
  hand (not while it turns into the hand, slides or goes in).
  - **Walls, trees, props and the ground** (`BladeTouch.h`, `TouchSword`; the blade's rays and
    planes, `blade_layers.txt`'s trees, `prop_hits.txt`'s props, `physical_sword.txt`): it stops
    and the hand goes with it, with a buzz, and sparks where it touches (`sparks.txt`).
  - **Jin's body** (`SwordBody.h`, `StopSwordAtBody`; `no_sword_body.txt`): his torso, legs and
    upper arms, and the left forearm and palm. Its sheath's path at his waist is left out (the
    katana's scabbard's path for the katana), so it still goes in there.
  - **Weight** (`NativeWeight.h`): it trails behind the hand as the katana does, round the
    hand, with `weight` in `tanto.txt` (0 to 2; 0.35 of the katana's: it trails less and comes
    back faster). `sword_weight.txt` scales both. Not while it touches something or is at its sheath.
  - **Recoil** (`Recoil.h`, `recoil.txt`): a met attack pushes it and the hand, round the hand
    on its handle, with the clash in the controller.
- **Blocks** (`BlockHit.cpp`, `physical_blocks.txt`, `game_parry.txt`): the blade that an attack
  must cross is the tanto's own, from just past its guard to its tip, below the fist in the
  reverse grip (`heldblade::SwingZ`), never the katana's. The same `Meet` and `ClassifySwing`
  (soft and perfect parries by its swing speed, which is its own tip's round the hand). Also
  with `damage 0`: it still guards.
- **Its joint while the katana is out** (`spare`): the katana's thing is on 637 whenever the
  game has it drawn: drawn, dropped where it fell, and also NativeDraw.h's Sheathed (drawn in
  the game, shown in the scabbard), read from its own `+0xF0` (`SwordDrawn`). Then the tanto,
  in the hand or on the ground, hangs on 639 (the left hand's, the bow's when the bow is out)
  instead, so that neither shows where the other is. Bouts 163 and 164 (the owner: "it becomes
  a katana and then my actual katana disappears"): Sheathed counted as in the scabbard, so the
  tanto was put on 637 with the katana; PlaceSword moved 637 to the scabbard and PoseTanto
  then to the right hand, and the katana showed in the hand with the tanto. Fixed (bout 164):
  - the joint is chosen once, as it is TAKEN (`tanto::AttachLatch`), and kept while it slides,
    is held, goes in or back, or lies where it fell, until it is in its sheath again;
  - if the katana still comes onto its joint (a game move draws it, or it is drawn while the
    tanto lies on 637), the tanto goes back to its sheath (`tanto: the katana came onto its
    joint ...: back to its sheath`) rather than share or switch;
  - the hands are exclusive: no tanto while the katana is drawn or the right hand is on its
    hilt (`TantoMayBeTaken`), and no katana by the right grip while the tanto is out of its
    sheath and not lying where it fell (`KatanaMayBeTaken`; DriveDraw treats that press as
    the tanto's). Each blade's put-away reads only its own sheath (the katana's only while it
    is in the hand, which the tanto then cannot be).
- **Haptics**: a tick in the right controller as it comes in reach (when the tanto is the
  pick), as it is taken, as it comes free, and as it is put away; a hit pulse on a real hit
  and on an assassination.
- **Real hits**: while it is in the hand its blade (its own length) is the one RealHit
  follows, with the katana's rules, at `damage` times the katana's damage (0.5). A hit that
  would be the game's finisher, counter or execution is the tanto's own hit instead.
- **Assassination**: crouched (or taken crouched and still out), with it in the hand, its tip
  within `neck` cm (20) of an unaware enemy's neck: the game's assassination button, once
  (`tanto: ASSASSINATE ...`). Jin's body is then the game's, as for a finisher
  (`gamemove::Kind::Assassination`), until the game's action ends or 3 s at most. The tanto
  goes back to the game at once (the game's own animation uses it). Once for each approach:
  not again until the tip has been away from every neck (by 15 cm more) for 0.5 s, and never
  within 2.5 s of the last. Never on an enemy who is aware of Jin.
- Games moves (finishers, pairs), death and riding put it back.

## The game's assassinations: only with the tanto in the hand (bout 219, UNTESTED IN GAME)

The owner after bout 219 (2026-12-06): "Mushin is being blocked by the assassination action. We
have to make sure that assassinations can only happen with the Tanto in your hand. That way we
can completely avoid this issue. When you're rushing through and you swing, all the momentum
dies because you end up doing an assassination instead of slashing through the enemy."

**What made them** [logs of bouts 213 to 219, 30 assassinations; static, build
v1053.9.1110.1020; confidence high]. Every one began 5 to 15 ms after the mod pressed X for
Mushin's strike at an unaware enemy (the dive refused, X instead: `docs/MUSHIN.md`). The game's
button dispatcher (`+0xB22530`) asks Jin's carried things in turn, sorted by their type
(`+0xB15280` compares `[[thing+0x28]+0x330]`), to plan the pressed button with the evaluator
(`+0xB0EDD0`, called at `+0xB2287E`). Near an unaware enemy the thing of **type 5** (on no
joint: the game's hidden tanto; the tanto at his waist is type 6) says yes with
`0F2E52D49C0F3A98` (25 times) or `0F2E52D4830016D5` (5 times), the stealth kills, and takes the
press before the katana (type 7) is asked. The same thing also starts the end-suffering
(`7C81438F87D68CB5`). On a no the dispatcher says "request failed" (`+0xB15480`), frees the plan
(`+0xB0A3C0`) and goes on to the next thing; the press is used only on a yes (`+0x5356B0` at
`+0xB228DF`), so it goes on to the katana's own X: its light attack.

**The gate** (`Tanto.h JudgeGameAssassination`, `FakeAttack.cpp RefuseAssassination`). After the
game's evaluator says yes to a plan of Jin's, the evaluate hook reads the ability his own row
starts (`OwnAbility`). If it is of the stealth kills' family (the key's upper half `0F2E52D4`, as
`74BF0879` is the light combo's and `C35806AF` the counters') it is refused unless:
the tanto is in the right hand (`realhit::RightHandNow`, the pose's feed in the last 100 ms), the
mod presses for one itself (`gamemove::Kind::Assassination`: the tanto's neck touch and
Kage-Kubi's `pair assassinate`, `fakeattack::AllowAssassination` for the press and 0.6 s), or no
VR pose feeds the hands (flat play keeps the game's own rules). The refused plan is freed by the
caller as any no is (the same way the end-suffering gate has refused X since bout 79: "refused, no
whiff"). Nothing else is touched: the end-suffering, the dive, the katana's own moves. The hook
is installed for this even without `fake_attack.txt`; the evaluator's bytes are checked first
(and it has a signature, `AbilityEvaluate` in [SIGNATURES.md](SIGNATURES.md)). The game's
on-screen assassinate prompt still shows; with the katana, X near an unaware enemy is a plain
cut.

**Log.** At the start: `assassination: the gate is in (... the evaluator +0xB0EDD0 found and
hooked)` (or `is NOT in`). Each verdict (the first five refusals, then once a second):
`assassination refused: katana in hand (the game's 0F2E52D49C0F3A98 on thing T, type 5, reason R;
refusal N): the press goes on to the katana's own X` (or `nothing in hand`), then
`assassination: after the refusal the press went to thing T (type 7, reason 0): its ability
74BF08798839B183 (the katana's light attack)`. Allowed ones: `assassination allowed: the tanto is
in the hand (...)`, `... the mod's own ...`, `... no VR pose feeds the hands (flat play) ...`.

**To check in the headset.** Mushin's strikes on unaware enemies: no `move: JIN ... starts move
key 0F2E52D4...` line and no stealth-kill animation; the `refused` line instead. Crouched with
the tanto at an unaware neck: still the assassination (`tanto: ASSASSINATE`, then `allowed: the
mod's own`).

## The force pull, and its sheath dropped (2026-12-06, UNTESTED IN GAME)

The owner, 2026-12-06 ~22:00, in the headset: "Tanto needs force pull and tanto scabbard should
also be grippable and droppable." Research: `build/housekeeping/captures/TANTO-PULL-SHEATH-
RESEARCH-2026-12-06.md`. Code: `Tanto.h ChoosePull`, `Scabbard.h SheathHold`, `DriveTanto`.

- **Force pull**, the katana's gesture: a grip, the tanto up to 2 m away, and it flies to the
  hand (as the katana's, `ForcePull`'s time law, at `pull` times the katana's force-pull speed:
  1.5, lighter). Bout 163 took the 2 m pull out ("a re-grip after sheathing force-pulled the
  dropped tanto from 1.3 m"), so beyond 45 cm the hand's **fingers must point at it** (within
  `aim`, 40 degrees) and the hand must not be at his body (within 30 cm of the katana's hilt, the
  tanto's handle or its sheath). Within 45 cm any grip takes it, as before.
- Either hand (the left with dual_wield.txt): it lands in the hand that pulled, in the grip that
  hand meets its handle with as it lay (`GripAtTake`, a catch: the thumb toward its guard is
  forward, toward its pommel reverse, across it its own reverse).
- **Never fights the katana's pull**: each hand's press goes to one loose thing (the katana for
  the right hand, its scabbard for the left, the tanto and its sheath for either): within 45 cm
  the nearest; beyond, the one the fingers point at most nearly. The katana's need no aim (a lone
  katana pulls exactly as before) and win a tie; `g_tantoYield` keeps DriveDraw's pull off a
  press that went to the tanto's thing.
- **Its sheath**: either hand takes it off the belt (the right one when its grip is nearer the
  sheath's middle than the tanto's handle, never near the katana's hilt). Held, it blocks and hits
  as before. Let go further than `sheathdrop` (35 cm, the katana scabbard's) from its place on the
  belt it **falls** (the three rays, `NativeDrop.h`, straight, no point; with the tanto in it, the
  tanto goes too); nearer, it goes **back on the body**. On the ground either grip takes it again,
  force-pulled the same way. A load, fast travel, Jin alive again, or riding: back on the belt.
  `sheathdrop 0`: as in bout 169 (tethered at 45 cm, never falls). The tanto can be drawn from it
  wherever it is (a hand, the ground), and put back into it.
- **Into a held sheath, tonight's rule** (the katana's, 548f17e): turned less than 90 degrees
  (was 110), only once the tip has been 20 cm from the mouth or 0.7 s in the hand since it was
  drawn or the sheath taken, and the escape needs the tip pointing in: holding the sheath never
  sheathes by itself. On the belt nothing changed.
- Both lie lit on the ground as the katana does (`highlight: the dropped tanto lit ...`).
- `tanto.txt`: `pull <x>` (0.5 to 3; 1.5), `nopull`, `aim <deg>` (10 to 90; 40), `sheathdrop <cm>`
  (0 to 100; 35).

Log: `tanto: force pull ON: ...`; `tanto: force pull ready: a right grip takes the tanto (130 cm,
its fingers 12 deg off it), before the katana's`; `tanto: force pull: PICKED UP by the left hand,
130 cm away, its fingers 12 deg off it, in 0.30 s` (or `(within reach)`); `tanto: force pull NOT:
the right grip 130 cm from the tanto, the hand does not point at it (its fingers 63 deg off it,
within 40 pulls)` (or `the hand is at his body`); `tanto sheath: TAKEN in the right hand (9 cm from
its middle), empty`; `tanto sheath: DROPPED (it falls) by the left hand at 210 cm/s, 52 cm from the
belt, 40 cm above his feet, with the tanto in it`; `tanto sheath: LANDED ...`; `tanto sheath: force
pull: PICKED UP by ...`; `tanto sheath: let go by the right hand 12 cm from the belt (within 35):
back on the body`; `tanto sheath: given back ...: back on the body`.

Headset test (record it):
1. Drop the tanto 1.5 m away. Grip with the hand at your side: nothing (`force pull NOT ...`).
   Reach the open hand toward it and grip: it flies to that hand. Try with the left hand.
2. Note the grip it lands in: thumb toward its guard as you reach = forward.
3. Drop both blades near each other; point at one and grip: that one comes.
4. Sheathe the katana, re-grip at the hilt with the tanto on the ground nearby: never a pull.
5. Take the sheath with the right hand, then the left. Hold it out at arm's length and let go: it
   falls and lands. Point at it and grip: it flies back. Let go near the belt: back on the body.
6. Tanto in the left hand, sheath in the right: put it away. Hold the sheath beside the drawn
   tanto, still, for a few seconds: it must NOT go in by itself.
7. Drop the sheath with the tanto in it; draw the tanto from it on the ground.

## Its sheath in the left hand (bout 169)

The owner: "We also need to be able to grab the tanto's scabbard, and it needs the same
functionality, all physical, where everything can bump into each other." (`src/game/Scabbard.h`,
`DriveTanto` and `PoseTanto` in `CameraProbe.cpp`.)

- **Taken**: a left grip within 14 cm of the sheath's middle takes it, if it scores best of
  the left hand's things (`scabbard::ChooseLeft`, GrabChoice.h's scorer: how far into each one's
  reach, with no way of the palm for any; the order breaks a tie: the katana's scabbard, the
  sheath, the bow, the gadgets). A gadget that claims the press (`GadgetHasGrip`) keeps it, as
  before; the bow out or held, riding, or the left hand on the hilt: not taken. A press that goes
  to the sheath is never the katana's scabbard's (DriveDraw), and the gadgets leave a left hand
  that holds it alone.
- **Held**: it keeps its place and angle in the left hand, as the katana's scabbard does, but
  never more than 45 cm from its place on the belt (a cord). The tanto put away into it, with the
  wider acceptance of the katana's (up to 110 degrees turned, its tip within 12 cm of the mouth's
  line and 8 cm before or inside the mouth; on the belt 35 degrees, 6 and 3 as before).
- **Let go**: it goes back to the belt (0.08 s, as the scabbard), also when riding, in a game
  move, when the bow comes out, or when Jin dies.
- **How it moves**: its own joint, **594**, carries the sheath (type 42) and the tanto while it
  is in it. The tanto is on 637 (or 639) whenever it is out (`attach`), so moving 594 moves only
  the sheath then, and the sheath with the tanto in it otherwise, which is right. The joint is
  `joint * inverse(home) * held` (`scabbard::MovedJoint`), written in PoseTanto. While it is
  moved, where it rests comes from the hips (its place on the hips, learnt while it rested), so a
  moved joint is never read back as its rest; the sheath's place on 594 is not learnt then
  either. With `attach 0` (the tanto moved by its own joint) the sheath is never taken.
- It is a collider for both blades, on the belt or in the hand (docs/SWORD-BODY.md), and a
  weapon in the hand (below).

## A held scabbard as a weapon (scabbard.txt)

The owner: a held scabbard is also a weapon, the way the tanto blocks and hits. On by default;
`scabbard.txt` in the game folder only tunes it (Scabbard.h):
`off` (no weapon), `noblock`, `nohits`, `blunt <x>` (the katana's scabbard's hit, of the
katana's damage: 0.15), `sheath <x>` (the tanto's sheath's: 0.08), `poke <x>` (the katana's
scabbard's poke along its axis: 0.3; the sheath pokes at `poke` times 0.08/0.15), `speed
<cm/s>` (how fast it must move to hit: 250).

- **Blocks** (`BlockHit.cpp`): the held one's segment (the katana's scabbard from its mouth to
  its end, the sheath from its mouth past the tanto's tip) is fed as a stand-in for the blade:
  alone when no blade is in the hand, else, for each enemy weapon, whichever of the two is nearer
  it is the one its attack must cross. The same `Meet`, `ClassifySwing` and physical LB block.
- **Blunt hits** (`RealHit.cpp BluntMeet`): three places along it and the line between its ends;
  while one moves at `speed` or faster, their rays (cast on the camera's thread, or on the
  game's threads an image later as the swing's: RayBatch.h). A person it meets (never an ally,
  an animal or Jin's horse) takes the katana's hit times `blunt` or `sheath`, or `poke` when it
  moves along its axis, far end first (80% of its speed). Each enemy once a swing (it ends when
  it slows to half `speed`). Its own attack id; no enemy guard, no finisher, no cuts and no
  dismemberment (not kept for LastHits). `blunt: the katana's scabbard hits <enemy> (...) at N
  cm/s: X (the katana's Y, times 0.15)`.

## Guesses (to confirm in one bout with `tanto_probe.txt`)

| What | The guess | Confidence | How the bout tells |
|---|---|---|---|
| Which thing is the tanto | carried thing type **6** | high (bout 152: on joint 594 at his front right, box Z -9.4 to 36.1, Y -3.4 to 3.4: a short blade) | - |
| Its joint | **594**, shared with type **42** (its sheath, as type 41 is the katana's on 592) | high for the sharing, medium that 42 is the sheath | the probe |
| The game shows it on 637 once its `+0xF0` says so | it does for the katana | medium | `tanto: ... shown N cm from where the mod put it (on joint 637)` once a second while it is out: about 0 to 3 cm means it works; `the game put it back on joint N` means the game resets it |
| Things on no joint | joint -1 (0xFFFFFFFF) and the identity: his inventory, not on his body | high | the probe says `on no joint` |
| Its frame | like the katana: blade along +Z, handle toward -Z, guard near 0 | medium | box Z (low negative, high 25 to 35) |
| Nothing else is on joint 639 with the bow away | the tanto hangs there while the katana is out (`spare`) | low to medium | with the katana dropped, draw the tanto: `tanto: put on joint 639 ...`; the scabbard must stay on his belt and the katana on the ground. If something else moves with it, `spare <joint>` |
| Its guard at its 0 | `kGuardZ` (its box: the handle -9.4 to 0, the blade 0 to 36.1) | medium | the hand against the guard with `grip 2.5`; if the fingers go over the guard or stop short, `grip` |
| The assassination button | **Y** (Triangle) | low to medium | `button x` or `button rt` in `tanto.txt` if Y does a heavy attack instead |
| Unaware | no list of the mod has him in a fight with Jin (the directors' waves, Jin's ring of incoming attacks, his target, his partner, the enemies Jin fought) | medium | the `tanto: ...'s neck N cm from the tip (alive, unaware, AI flags ...)` lines, against what the enemy did |
| His neck | 150 cm over his feet (Damage.h: 148 to 153); his skeleton is not read | medium | the same lines: the distance while the tip is at his neck |
| The game allows it then | not read: the mod presses only near an unaware enemy | - | whether the game plays its assassination, or a heavy attack (which would draw the katana) |

`attach <joint>` in `tanto.txt` picks the joint it is put on while out (637); `attach 0` moves
its own joint instead, which the mod refuses while its sheath is on it.

## The log

- `tanto: tanto.txt ON: ...` / `off`, `tanto probe: ...` every 2 s with `tanto_probe.txt`.
- `tanto: in reach (N cm, crouched: before the katana)`, `... the katana goes first`,
  `... standing: neither`.
- `tanto: TAKEN (...)`, `FREE, in the hand`, `its tip in the mouth`, `PUT AWAY by hand`,
  `let go ...: it goes back to its sheath by itself`, `back in its sheath`.
- `tanto: ESCAPE: its tip held at the mouth for 1.0 s, put away whatever its angle` (never
  stuck: its tip within 10 cm of the mouth, the grip down, for a second; NEVER-STUCK.md).
- `tanto: put on joint 637 while out (from its own 594, with its sheath)`, `back on its own
  joint 594`, `the game put it back on joint N: written again K times`.
- `tanto: IN THE HAND (moved), shown N cm from where the mod put it (on joint 637)`, once a
  second while it is out: the check that it really moves.
- With `attach 0` only: `tanto: its joint N also carries a thing of type T: it is NOT moved`,
  `its place on joint N is not learnt yet` (it learns where it sits while Jin stands still).
- `tanto: a real hit does X (the katana's Y, times 0.50)`.
- `swordtouch: ON (the tanto)` / `off, ... (the tanto)`, `swordbody: the blade stops at Jin
  himself: ON (the tanto)`, and the katana's touch lines (`touch:`, `swordbody: touching Jin
  ...`, `sparks:`) while it is the one in the hand.
- `weight: the tanto trailed up to N deg (weight W)`; `recoil: ...` as for the katana.
- `tanto: DROPPED (it falls) at N cm/s, H cm above his feet`, `tanto: LANDED ...` or
  `tanto: STUCK N cm in the ground, surface S`, `tanto: PICKED UP, N cm from the hand, in T s`,
  `tanto: where it fell: given back, in its sheath`.
- `tanto: put on joint 639 while out (...): the katana is on 637`; `tanto: the katana came onto
  its joint 637 while it was <state>: back to its sheath`. (`tanto: now on joint N` is gone: it
  no longer changes joints while out.)
- `tanto: <enemy>'s neck N cm from the tip (alive, unaware, AI flags ...): no assassination,
  <why>`, then `tanto: ASSASSINATE <enemy> ...` and `finisher: the game's assassination`.
- `highlight: the tanto's sheath ON` / `off`.

## Left to do (for parity)

- No wipe, and the left hand cannot hold it with the right (the katana's second hand).
- On Jin's death the katana now and then turns point-down to stand in the ground; the tanto
  falls as it is.
- The sheath does not turn on the belt (the katana's scabbard does). It falls when let go far
  away (2026-12-06). The hand that holds it does not close its fingers on it yet.
- A held scabbard's blunt hits ignore the enemies' guards and are never the game's guard
  breaks; no sparks of its own.
- Enemies' guards against its cuts (`EnemyGuard.h`) use the same blade, untested with it.
- Choosing the assassination closest to the hand: the beta (the owner).
- The katana's controls page has no tanto row yet (`ControlsTable.h`).

## Headset test (bout 157)

Record it (`record-every-test`), with `tanto_probe.txt`, `blade_layers.txt` (its probe on) and
`sync_marks.txt` in the game folder, and `tanto.txt` there (the launcher's default). Start on foot
with the katana in its scabbard, near a wall, a tree, a fence or crates, and later enemies.

1. **Grip.** Draw the tanto and look at the hand: is it now up against the guard (2.5 cm nearer
   than in bout 156)? Note more or less in cm (`grip`).
2. **Walls and props.** Push the tanto slowly into a wall, then a crate or fence: it stops at the
   surface and the hand stops with it, with a buzz; it slides along. Swing it fast at the wall:
   sparks, never through. `swordtouch: ON (the tanto)` in the log.
3. **Trees.** Poke a tree trunk and a bamboo stalk with its tip: it stops.
4. **The ground.** Crouch and push its tip into the ground: it stops on it, pushed up.
5. **Jin's body.** Bring its tip slowly to your own belly, thighs and right upper arm (as a
   reverse-grip stab at yourself): it stops at his body. Then hold the usual reverse-grip guard
   (the blade along the forearm): it must NOT be pushed about there. Put it away: it still goes
   in at his waist.
6. **Weight.** Swing it and stop sharply: it trails a little, less than the katana.
7. **Blocks.** Against an enemy, hold the tanto's blade (below the fist) across his attack:
   a block or parry, sparks, a push and a clash in the controller. Hold the fist alone where a
   katana's blade would be (above the fist): no block.
8. **Drop.** Let go of it away from its sheath: it falls and lands (or sticks point-first in
   soft ground when thrown down hard). Grip near it: it comes back to the hand. With the katana
   in its scabbard nearby, a grip on the hilt still takes the katana.
9. **The backup.** Draw the katana and let it fall (or have it knocked away), then draw the
   tanto: the katana stays on the ground, the tanto is in the hand (`put on joint 639`), and the
   scabbard stays on his belt. Pick the katana up again with the tanto put away.
10. **Damage.** A tanto cut does about half a katana cut (`tanto: a real hit does ...`), never a
   finisher.
11. **`nodrop`.** Add `nodrop` to `tanto.txt`: let go, it goes back to its sheath by itself.

12. **The sheath in the left hand (bout 169).** Reach across with the left hand to the sheath at
    the right front of the belt and grip: it comes into the hand (`sheath: the tanto's sheath
    TAKEN`). Move it about: it follows, and stays within about 45 cm of the belt. Draw the tanto
    from it, then put the tanto back into the held sheath at a slant: it goes in more easily than
    on the belt. Let go: the sheath goes back to the belt.
13. **The left hand's choice.** With the left hand near the katana's scabbard, grip: the
    scabbard is taken, never the sheath. With a gadget on the left nearer than the sheath, the
    gadget.
14. **Blocks and blunt hits.** Hold the katana's scabbard (or the sheath) in the left hand
    across an enemy's attack: a block. Swing it hard at an enemy: a small hit (`blunt:`), more for
    a poke straight at him; never a finisher, no cuts.

Report for each step: works / does not / looks wrong, with the time in the recording.

## A more magnetic sheathe (2026-12-10, UNTESTED IN GAME)

The owner, in the headset: "make the tanto a little bit easier to put in [the sheath] when you're
holding it upright. Right now it's a little bit weird, and the wrist twist, and that's fine
because you do have to twist the blade ... It just needs to be a little bit more magnetic."

- The catch is wider: the tip within 8 cm of the mouth's line (was 6), 14 with the sheath in a
  hand (was 12).
- The line is looser: within 45 degrees of the sheath's (was 35); 60 degrees off is still refused,
  so the blade must still be turned in.
- Once caught it is drawn on in at 30 cm/s while the grip holds it (DrawSheathe.h `pullIn`): held
  still at the mouth, it goes all the way in in about a second; pulling out against it still
  takes it back out. The katana has no magnet (its own machine).
- tanto.txt, read live: `sheathe_mouth <cm>` (2 to 20; the held sheath's is 6 more),
  `sheathe_align <deg>` (5 to 85), `sheathe_pull <cm/s>` (0 to 200; 0 is the hand alone).

**Log:** `tanto: sheathe: the mouth catches its tip within 8.0 cm of its line (14.0 with the sheath
in a hand), lined up within 45 deg, then drawn in at 30 cm/s ...` when the numbers change, and
each catch: `tanto: sheathe caught at 3.2 cm off the mouth's line, 28 deg off it (mouth 8.0 cm,
align 45 deg): going into its sheath, drawn in at 30 cm/s`.

## The sheath's anchors in a two-handed draw, and record the spot (2026-12-10, UNTESTED IN GAME)

The owner: "it's really janky to pull the tanto out of the scabbard when you two-hand it, and the
grab anchors aren't correct ... we need the scabbard grab anchor to be right at the mouth, and if
you want we could do the same thing and measure it in game ... And the hilt grab anchor needed to
be tightened up as well. And then the actual animation, when you're pulling out [of] the scabbard,
the grab anchor for the offhand that's holding the scabbard currently floats up to the hilt when it
should be at the top of the scabbard under the guard."

- **At the mouth:** the sheath held like the katana's hilt now has the fist's top finger right at
  its mouth (the fingers' middle 3.6 cm below it, was 4.1: ScabbardDef.h `kTantoSheathMouthRoom`
  0, was `kGuardRoom` 0.5). tanto.txt `sheath_grip <cm>` (1 to 15) sets it live.
- **The hilt tightened:** the drawing hand locks onto the tanto's handle as it slides in 0.06 s
  (was the katana's 0.12: DrawSheathe.h `anchorIn`). Its place on the handle (tanto.txt `grip`)
  is unchanged: the right hand's forward and reverse grips were verified today.
- **The off hand never floats:** while the other hand draws (from the take until the tanto has
  turned into the drawing hand, and while putting it back), the hand that holds the sheath is
  pinned to its own grip on the sheath, the last word on its pose (DrawSheathe.h
  `HolderPinned`). The cause of the float was not found in the log; if anything had moved that
  hand more than 2 cm it says so once a draw:
  `grab: the left hand kept on the tanto's sheath, anchor mouth at 3.6 cm below it, while the right hand draws (it had been moved 6.3 cm off its grip by an anchor this image)`.
- **Record the spot** (tanto.txt `spot`): hold a hand where it should be (on the sheath at its
  mouth, or on the tanto's hilt) and click the RIGHT stick (R3) while holding BOTH triggers. Each
  hand is logged in the sheath's frame (its mouth at 0, +Z toward its end) and in the tanto's
  (its guard at 0, +Z to its tip; in its sheath that is the sheath's frame):
  `spot: the left hand in the tanto's sheath (...): wrist (1.2, -3.4, 5.6) cm, fingers (...), thumb (...) | the left hand in the tanto (...): ... | the sheath's grip now: the fingers' middle 3.6 cm below its mouth`.
  Paste those into the defs next build. The chord is free: the jank mark is both sticks, R3 alone
  is the game's, and the triggers alone take nothing.

## The stab's own animation (2026-12-11, feat/stab-anim, UNTESTED IN GAME)

The owner after bout 293 (12:27:15, a Kage-Kubi blink to a Halberdman, a front tanto thrust into
his throat in the slowdown): "can you look at how I try to stab that guy in the neck? I wanted it
to play an animation from that kind of stab." The log said `a thrust at 767 cm/s into the NECK;
Jin 178 deg from the middle of his back ... the right trigger not held: LETHAL: the mod's killing
hit, no animation`: the lethal tanto asked the game's assassination only with the trigger.

`src/game/StabAnim.h` (`stab_anim_selftest`):

- **The kind** (`Classify`, from Backstab.h's part, his facing and the blade's way): THROAT (the
  neck from his front half), NAPE (from his back half), HEAD, HEART (the chest from the front, to
  40 cm under the neck), BELLY, BACK, ABOVE (the blade going down at 45 degrees or more into the
  neck, shoulders or chest).
- **The reason** (strongest first): Kage-Kubi's cut (a stab on its target in its window), he is
  down, unaware, his guard broken, or the stab kills (a lethal neck or head stab, or its own
  damage). With a reason the tanto asks the game's assassination whatever the trigger; a downed
  enemy gets the game's end of suffering (the hidden tanto's 7C81438F87D68CB5). Refused: the mod's
  killing hit, as before. The katana's thrusts are classified and logged; its finisher path picks
  the finisher, execution or end of suffering as before.
- **What the game offers**: the stealth kills are one or two ability keys on the hidden tanto
  (0F2E52D49C0F3A98, 0F2E52D4830016D5); the same key played from the front and from behind, so the
  paired clip for the side is the game's own pick. The mod chooses which key it asks first per
  kind (`anim <kind> <hex> ...`); the first stab logs the hidden tanto's rows once (`stab anim:
  probe:`) to find more stealth-kill keys.
- **Kage-Kubi**: the slowdown ends at once before the ask (his half of the pair would play at a
  tenth of the speed), and the run waits for the move as for a pair, then makes sure of his death.
- tanto.txt: `anim on|off`, `anim lethal on|off` (off: 2026-12-10's trade-off, a lethal stab
  without the trigger kills with no animation), `anim suffering on|off`, `anim <kind> <hex> ...`.

To check in the headset: a front throat stab, a nape stab, a heart stab and a Kage-Kubi stab each
log `stab anim: ... -> the game's ASSASSINATION` then `the game PLAYS its move` or `REFUSED`; which
clip plays from the front; the `stab anim: probe:` rows.

## In the saddle, and from the air (2026-12-17, UNTESTED IN GAME)

The owner, bout 369: "I should be able to jump off with my tanto and perform an air assassination.
Right now I can't grab my tanto on the horse."

**In the saddle** (`saddle on|off`, on). The log had the tanto TAKEN three times while riding (08:50:04,
:09 and :10) and each time `let go while sliding out` 31 to 55 ms later, the grip still down: riding put
it back in its sheath every image (`in.away`). Now riding puts back only one that lies on the ground
(`RidingPutsBack`). The other refusals were the belt's: docs/GRAB-SYSTEM.md "The right hand at the waist".
Let go in the saddle away from its sheath it goes back by itself; it never falls from the horse. It stays
in the hand through the leap off (A).

**The game's kill from above.** The abilities' keys are the game's name hash (`h = h * 101 + c`, 64 bits).
For a name of up to 9 letters that can be undone, and one spelling fits. Of the hidden tanto's 37 rows:

| Key | Name | |
|---|---|---|
| `0F2E52D49C0F3A98`, `0F2E52D4830016D5` | `dfg_light`, `dfg_heavy` | the stealth kills asked since bout 213 |
| `0F2E4D09AEDED8E2`, `0F2E4D0995CFB51F` | `dfa_light`, `dfa_heavy` | asked from the air now |
| `FB18AC3F2E06A654`, `FB18AC3F14F78291` | `dfa_super_light`, `dfa_super_heavy` | |
| `D315A920799DE33A`, `D315A920608EBF77` | `dfg_super_light`, `dfg_super_heavy` | |
| `001AAE9B0BD360BB` | `tackle_from_horse` | |
| `FD44C65464CB7FBB` | `dfb_ladder` | |
| `E141F803D7385CB8`, `93BD761A80F23DC3` | `shoji_kill`, `shoji_kill_fallback` | |
| `01D188D5B365482E`, `A9493D8649692401` | `dfg_chain_finisher`, `kunai_chain_finisher` | |
| `7C81438F87D68CB5` | `wounded_kill` | the end of suffering |
| `D6C6A41AFA547286`, `0F7ADCC1BE7042B2` | `fear_finish`, `fear_turn` | |

That `dfa` is "death from above" is a reading of the name (`dfg` played from the ground every time). No log
has one asked, so whether the game says yes in a VR leap, and from what height, is for the headset.

**The rule** (`src/game/AirAssassin.h`, `air_assassin_selftest`): with the tanto in the hand, off the horse
and off the ground, falling, the enemy nearest the landing point within `air pull` cm is the target. The
jump's forward speed bends toward them (`air accel`), one light buzz, no turn of the camera. From `air early`
cm over them the game's kill is asked, up to three times; at the contact (`air reach` on the flat, `air
above` over their feet, after a fall of `air drop` or more) once more, and if it says no the mod's killing
hit lands. A stab that meets them in the air asks the same at once, with no trigger held. Bosses and
duelists are left out. Once a flight. The game's kill runs as the lethal tanto's does (the tanto stays in
the hand, the view follows, the lock break protects, the move has its own time limits), and no fall damage
comes for 3 s after either kill.

Limits: the pull works in the jump skill's flight (a jump, the leap off the horse), not in a plain fall off
a roof, where only the contact and the stab count. An enemy in an attack of their own is not asked for (the
pair would not hold them): the mod's hit.

| Word in `tanto.txt` | Default | Meaning |
|---|---|---|
| `saddle on\|off` | on | taken and held in the saddle |
| `air on\|off`, `air stab on\|off`, `air land on\|off` | on | all of it, the stab, the landing |
| `air pull <cm>`, `air accel <cm/s2>` | 250, 900 | how far off the landing may be, how hard it is bent |
| `air reach <cm>`, `air above <cm>` | 100, 200 | the contact |
| `air early <cm>`, `air drop <cm>` | 350, 100 | asked from this far over them; the least fall |
| `air keys <hex> ...` | the two `dfa` | the game's abilities asked, in order (up to 4) |

## The air dash (2026-12-17; seen in bout 371, its strike by itself not yet)

The owner, bout 370: "When I Jump off the horse with rt held or when I'm in the air dash me into the enemy
with slow motion so I can hit the assassination/finisher but pick it up to real time when it connects."

In bout 370 each of the four leaps ended in "nobody struck: no enemy under the landing", with 2 or 3 living
enemies near: the pull above only bends a landing that is within 250 cm already.

**The rule** (`src/game/AirDash.h`, `air_dash_selftest`; `RealHit.cpp` AirDashStep), with the tanto, the katana or
an enemy's weapon in the hand and the right trigger held in the air (the leap off the horse, a jump, a fall off
a roof):

1. **Chosen.** The enemy looked at (within 25 degrees of the gaze's heading), else the nearest within 75
   degrees of it; within 12 m, at most 2 m above the feet, no wall in between (a ray from chest to chest).
2. **Leaping** (bout 372: "Make the air dash more of an arc that reacts to gravity so it feels more like a natural
   target instead of a fly to vampire attack"). A parabola under the jump's own gravity to a point 140 cm in front
   of them (95 with the tanto, 100 with the katana), 60 cm over their feet, about 900 cm/s over the ground in real time (0.45 to 1.1
   s): up first when there is time for it, and from high up a plain fall, never thrown down. There he falls on,
   to his feet; nothing hangs. The view never turns. In the jump's flight it is the flight's own velocity (`BigJumpGame.cpp` DashFlight at `+0xC214C6`, the
   air steer's damping set to 0), so the game's own sweep stops it at a wall. In any other fall the next place is
   written in the move commit (`RoomMove.cpp` AirDashCommit), with no sweep.
3. **Slowed.** The world x0.35 from the dash's start, at most 2 s of real time, through the focus slot as
   Kage-Kubi's slowdown is: the samurai and the hands keep real time.
4. **Struck.** The player's blade that meets anybody (through a guard) ends the slow motion at once. The tanto and the
   katana (bout 373: "give the katana the same assassination air dash the tanto has"): the game's kill from above
   (`air keys`), else the tanto's killing hit; the katana then: a cut that takes a part off is
   the player's own kill; else the game's finisher, by its key only (X in the air is the game's jump attack); else
   the mod's killing hit. A boss: the hit as any other.
   With no strike 0.12 s after arriving it strikes the chosen enemy by itself, the same way (bout 371: "I can
   do it with a stab but that should be easier if not automatic"; 3 of 11 dashes timed out after 3 swings each);
   never a boss. And the chosen enemy does not sidestep it.
5. **Missed.** The time runs out, the trigger is let go on the way, or something is in the way: real time eases
   back over 0.25 s and the samurai drops. No fall damage. One dash a flight, and the rules of "From the air"
   strike for nobody in the rest of it.

With a blade in the hand, the right trigger pressed or held in the air is the dash's until it is let go: kept from
the game (its RT) and from Chi-Homura's hold, whether anybody is in reach or not. With it released, "From the
air" above is unchanged.

**The blade in the kill** (`CameraProbe.cpp` ShowTantoInMove): the move holds its blade on joint 637, in the right
fist. The tanto hangs on 639 while the katana has 637, and the move leaves 639 1.7 m away, so his hands were empty
(bout 373). While the game has his arms the tanto's joint goes where the game's own pose has 637. Log: `lethal
tanto: in the game's kill the tanto (joint 639) is in his fist`.

| Word in `tanto.txt` | Default | Meaning |
|---|---|---|
| `air dash on\|off` | on | all of it |
| `air dash early <s>`, `air dash skip <s>` | 0.06, 0.35 | the kill starts with this much of the leap left; this much of its clip passes at 4 times the speed, on the two of them only |
| `air dash reach <cm>`, `air dash speed <cm/s>` | 1200, 1150 | how far an enemy may be; the leap over the ground, in real time |
| `air dash gravity <cm/s2>` | 1500 | what bends it (less: a longer hang, a higher arc) |
| `air dash slow <x>`, `air dash time <s>` | 0.35, 2 | the world's speed (1: none); the dash and the strike together, real time |
| `air dash stand <cm>`, `air dash stand_tanto <cm>`, `air dash over <cm>` | 100, 95, 60 | where it arrives |
| `air dash auto <s>` | 0 | the strike by itself, this long after arriving (0 at once, 4 never) |
| `air dash gaze <deg>`, `air dash wait <s>` | 25, 0.15 | what "looked at" is; after leaving the ground |
