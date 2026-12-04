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

- **Which blade a right grip takes** (`tanto::Choose`). Measured from the right wrist, as the
  katana's reach is.
  - Standing: the katana whenever its hilt is in its reach (19.8 cm). Just outside it (up to
    10 cm more), neither: a hand on its way to the hilt passes the tanto. Only clearly away
    from the hilt, or with no katana on his body (dropped, in the hand), is it the tanto.
  - Crouched (the player's head 20 cm or more below standing: the legs' drop): the tanto,
    when its handle is within its reach (12 cm), even with the hilt in reach too.
  - Never while the right hand holds the katana, a gadget, or the bow is out.
  - A press that goes to the tanto is the tanto's until it is let go: the katana's draw, the
    gadgets and the game's RB never see it (as a gadget's press).
- **Draw**: the right grip at its handle takes it; pulled out along its sheath (60% of its
  blade) it comes free and turns into the hand in 0.16 s, at the katana's own grip of the
  right hand (`hilt::SwordFromHand`), moved along the blade by `grip`.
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
| Which thing is the tanto | carried thing type **6** (RE-NOTES.md: "6 is probably the tanto (amount 20) [live, in one session]") | medium | the probe's row with type 6: on joint ~594, at his waist, a box about 30 to 40 cm long |
| Its joint | **594** (RE-NOTES.md: "A second pair on joint 594 may be the tanto and its sheath") | low | the probe's `joint` column, and `(SHARED)` |
| Its sheath on the same joint | not known: if it is, moving the joint moves the sheath too | - | `(SHARED)` in the probe, or `tanto: its joint N also carries a thing of type T: it is NOT moved`; or, if the sheath is part of his clothes, the sheath leaves his belt with the blade (see the headset test, step 3) |
| Its frame | like the katana: blade along +Z, handle toward -Z, guard near 0 | medium | box Z (low negative, high 25 to 35) |
| The assassination button | **Y** (Triangle) | low to medium | `button x` or `button rt` in `tanto.txt` if Y does a heavy attack instead |
| Unaware | no list of the mod has him in a fight with Jin (the directors' waves, Jin's ring of incoming attacks, his target, his partner, the enemies Jin fought) | medium | the `tanto: ...'s neck N cm from the tip (alive, unaware, AI flags ...)` lines, against what the enemy did |
| His neck | 150 cm over his feet (Damage.h: 148 to 153); his skeleton is not read | medium | the same lines: the distance while the tip is at his neck |
| The game allows it then | not read: the mod presses only near an unaware enemy | - | whether the game plays its assassination, or a heavy attack (which would draw the katana) |

If the joint is shared, `attach <joint>` in `tanto.txt` is an experiment: while it is out, the
tanto's thing is put on that joint (its `+0xF0`, as the game does for the katana's draw), and
that joint is moved instead; it is put back on its own when it is in its sheath again. Which
joint is free is not known: try none without the probe's list.

## The log

- `tanto: tanto.txt ON: ...` / `off`, `tanto probe: ...` every 2 s with `tanto_probe.txt`.
- `tanto: in reach (N cm, crouched: before the katana)`, `... the katana goes first`,
  `... standing: neither`.
- `tanto: TAKEN (...)`, `FREE, in the hand`, `its tip in the mouth`, `PUT AWAY by hand`,
  `let go ...: it goes back to its sheath by itself`, `back in its sheath`.
- `tanto: its joint N also carries a thing of type T: it is NOT moved`, `its place on joint N
  is not learnt yet` (it learns where it sits on its joint while Jin stands still).
- `tanto: a real hit does X (the katana's Y, times 0.50)`.
- `tanto: <enemy>'s neck N cm from the tip (alive, unaware, AI flags ...): no assassination,
  <why>`, then `tanto: ASSASSINATE <enemy> ...` and `finisher: the game's assassination`.
- `highlight: the tanto's sheath ON` / `off`.

## Left to do (for parity)

- Dropping it (the katana falls where it is let go, NativeDrop.h): the tanto goes back.
- The hand is not anchored to its handle during the draw, as the katana's is (anchors.txt);
  the blade slides along the sheath while the hand moves freely.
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
4. **Hold and swing.** Look at it in the hand: is the grip right (handle in the palm, blade
   out past the thumb)? If it is too far up or down, note by how much (`grip <cm>`).
5. **Put away.** Bring its tip to the sheath's mouth, in line: the sheath lights up, it goes
   in with the hand; let go with most of it in: it is put away. Draw it again and let go away
   from the sheath: it goes back by itself.
6. **Crouched.** Crouch for real (head down 20 cm or more). Hand at both the hilt and the
   tanto: the grip takes the tanto. Stand: the same place takes the katana.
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
