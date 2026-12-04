# The tanto

The owner, 2026-12-04: "Get the tanto 100% parity with the katana: grab the smaller white sword
like the katana. It should be really hard for it to interfere with the katana: the preference
should be the katana, unless you're crouched, then the preference is the tanto." And: "Use the
tanto to initiate assassinations: come up to an enemy and put it next to his neck, and play the
assassination animation. Choosing the animation closest to where your hand is can wait for the
beta." Later the same day: the tanto **does** damage in regular combat, less than the katana
(half by default), and gets **no finishers**; it is the backup blade for when the katana is
lost, or a challenge weapon.

`tanto.txt` in the game folder turns it on (the launcher's Sword tab makes it by default).
`tanto_probe.txt` logs what it needs confirmed. Code: `src/game/Tanto.h` (pure, tested by
`tanto_selftest`), `DriveTanto`, `PoseTanto` and `TantoProbe` in `CameraProbe.cpp`, `TantoLook`
in `RealHit.cpp`. **Nothing here has been seen in the headset yet.**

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
  `grip <cm>` moves the hand toward its pommel. The hand on its handle in the draw is the
  same reverse grip. From the take, Jin's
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
- **Let go anywhere else**: it goes back to its sheath by itself (no drop yet, see below).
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

## Guesses (to confirm in one bout with `tanto_probe.txt`)

| What | The guess | Confidence | How the bout tells |
|---|---|---|---|
| Which thing is the tanto | carried thing type **6** | high (bout 152: on joint 594 at his front right, box Z -9.4 to 36.1, Y -3.4 to 3.4: a short blade) | - |
| Its joint | **594**, shared with type **42** (its sheath, as type 41 is the katana's on 592) | high for the sharing, medium that 42 is the sheath | the probe |
| The game shows it on 637 once its `+0xF0` says so | it does for the katana | medium | `tanto: ... shown N cm from where the mod put it (on joint 637)` once a second while it is out: about 0 to 3 cm means it works; `the game put it back on joint N` means the game resets it |
| Things on no joint | joint -1 (0xFFFFFFFF) and the identity: his inventory, not on his body | high | the probe says `on no joint` |
| Its frame | like the katana: blade along +Z, handle toward -Z, guard near 0 | medium | box Z (low negative, high 25 to 35) |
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
- `tanto: put on joint 637 while out (from its own 594, with its sheath)`, `back on its own
  joint 594`, `the game put it back on joint N: written again K times`.
- `tanto: IN THE HAND (moved), shown N cm from where the mod put it (on joint 637)`, once a
  second while it is out: the check that it really moves.
- With `attach 0` only: `tanto: its joint N also carries a thing of type T: it is NOT moved`,
  `its place on joint N is not learnt yet` (it learns where it sits while Jin stands still).
- `tanto: a real hit does X (the katana's Y, times 0.50)`.
- `tanto: <enemy>'s neck N cm from the tip (alive, unaware, AI flags ...): no assassination,
  <why>`, then `tanto: ASSASSINATE <enemy> ...` and `finisher: the game's assassination`.
- `highlight: the tanto's sheath ON` / `off`.

## Left to do (for parity)

- Dropping it (the katana falls where it is let go, NativeDrop.h): the tanto goes back.
- It does not stop at walls or at Jin's body (BladeTouch.h, SwordBody.h), has no weight
  (NativeWeight.h), no recoil, no wipe, and the left hand cannot hold it with the right.
- The sheath does not turn or come off his belt (the katana's scabbard does).
- Choosing the assassination closest to the hand: the beta (the owner).
- The katana's controls page has no tanto row yet (`ControlsTable.h`).

## Headset test

Record it (`record-every-test`), with `tanto_probe.txt` and `sync_marks.txt` in the game
folder, and `tanto.txt` there (the launcher's default). Start on foot with the katana in its
scabbard, away from enemies.

1. **Probe.** Stand still 5 s. The log has `tanto probe:` rows every 2 s. Note the row with
   `(the tanto?)`: its joint, `(SHARED)` or not, its place and box.
2. **Standing, the katana first.** Reach for the katana's hilt as usual and draw it: the katana
   comes out as before, never the tanto. Put it away. Reach for the hilt slowly, past the
   tanto's handle: still the katana (or nothing), never the tanto.
3. **Standing, the tanto alone.** Bring the right hand to the tanto's handle, away from the
   hilt (more than ~30 cm from it). A tick; grip and pull along its sheath: it slides out,
   comes free, turns into the hand, the fingers close on it. Does the sheath stay on his belt?
4. **Hold and swing.** Look at it in the hand: a reverse grip, the handle in the palm and the
   blade down out of the little finger's side, its edge outward? If it is too far up or down,
   note by how much (`grip <cm>`), and whether the edge faces the wrong way.
5. **Put away.** Bring its tip to the sheath's mouth, in line: the sheath lights up, it goes
   in with the hand; let go with most of it in: it is put away. Draw it again and let go away
   from the sheath: it goes back by itself.
6. **The palm's way.** Standing, put the right hand where both the hilt and the tanto are in
   reach. Palm DOWN: the grip takes the katana. Palm UP toward the waist: the tanto. Then the
   same crouched: the palm still decides; with the palm sideways, crouched takes the tanto and
   standing the katana. Near the gourd: palm down or up at the tanto takes the tanto unless
   the hand is much nearer the gourd. Note any `grab: right hand AMBIGUOUS` lines.
7. **Combat.** Draw the tanto and cut an enemy who is fighting Jin: he loses health (about
   half of a katana cut, `tanto: a real hit does ...`); a killing cut is never the game's
   finisher.
8. **Assassination.** Find an unaware enemy (not alerted). Crouch, draw the tanto, come up
   behind him, and bring its tip next to his neck. The game's assassination plays once.
   Then try an enemy who is fighting Jin: no assassination (`he is aware`).
9. **If nothing happens at the neck:** report the `tanto: ...'s neck` lines (the distance, and
   why not). If Y did a heavy attack (the katana drawn), put `button x` or `button rt` in
   `tanto.txt` and try again.
10. **Off.** Delete `tanto.txt`: the right grip at the tanto does nothing (or RB as before).

Report for each step: works / does not / looks wrong, with the time in the recording.
