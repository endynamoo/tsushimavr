# The first mission's flashback and the tutorial that "hung"

> **Status (2026-12-10):** Historical. The 0.2 spirit start completes the prologue under the black, so this flashback no longer plays in a new game ([STORY-STAMP.md](STORY-STAMP.md)).

Bout 174 (2026-12-04, the first mission from a new game; log, video and game sound in
`build/clips/bout174*`). The owner: "We need to fix the tutorial battle with little Jin and his
uncle so that it's in VR", and "something happened with the standoff where it just hung".

## What the log and the video show

| Time | What happened | What the mod did |
| --- | --- | --- |
| 22:46:15 | The flashback loads: young Jin and Lord Shimura spar under the red maple (sparring, then the parry, the dodge and the health card) | `camlock: jin palette ... (slot 3)`: young Jin's pawn has the hero's class and palette. But every `camlock:` line until 22:54 says `anchor=boom`, and each cutscene says `Jin's skeleton is not posed ... posed 264125 ms ago` (the last pose was the grown Jin's, before the load) |
| 22:49:51 | The health card stops the game's time (`slow motion: the game's time scale is 0.00`) | A got through; the time ran again 5.5 s later |
| 22:52:15 to 22:53:38 | The flashback's last cutscene | `in Jin's eyes 0.0 s (0%)`: refused, the skeleton was not posed |
| 22:53:40 to 22:54:02 | A pre-rendered movie and the load back to Komoda beach | `menu, map or loading (camera not posed for a while)`: correct, `patterns: movie player running` |
| 22:54:02 | The grown Jin again, the night battle on the beach | `anchor=jin`, his body, the sword: all fine |
| 22:55:16.7 | The game stops its time (scale 0.00) with **"Point (L) to target enemies with your sword attacks."** (video frame at 2175 s), sword drawn, three skirmishers ahead | Jin's pose stops with the time, so the view fell back to `anchor=boom`; the player pressed B, A, LB, LT, Y and X once (the stick was pointed right, not at them) and swung the sword, which did nothing |
| 22:55:28.8 | START: the pause menu ("restart from last checkpoint") | `menu, map or loading (camera not posed for a while)` to the end of the log at 139 fps: the pause menu, not a hang of the mod's |

**Since (2026-12-09, 0.2):** with the spirit start (`story.txt` `stamp`, [STORY-STAMP.md](STORY-STAMP.md))
the prologue is stamped Complete at the beach ride's dismount, so the training flashback is not
played; the spirit start uses the same 655-joint test to check it brought back the grown Jin
(young Jin has 634) before the view comes back. The tutorial pop-ups are off (`tutorials.txt`
`off`, shipped), and the game's time stops for a card are lifted by `prompt_stop.txt`
([ITEMS-AND-INVENTORY.md](ITEMS-AND-INVENTORY.md)).

There was no standoff in this bout (no `standoff:` lines, and none in the video). What
"hung" was the targeting tutorial above.

## Cause 1: young Jin's skeleton is not the grown Jin's (high confidence)

`OnModelPoseDone` (CameraProbe.cpp) takes Jin's pose job by its output (his palette + 0x40,
which matched: `jin palette ... slot 3`) and then only if it has the grown Jin's **655
joints**. Young Jin's job has another count, so it returned there: no head for the camera
(`PublishHeadOffset`), no hidden head, no arms, no sword. `ReadHero` then had no fresh head,
and since the head had been hidden before (`hidden=70291`), it said no: the view hung on the
game's chase camera (`anchor=boom`) for the whole flashback, and the cutscene POV refused.

The exact count is not in this log (it was never logged). The next run logs it once:
`hero: Jin's skeleton has N joints: ...`.

### The fix: the view on his head (`src/game/HeroRig.h`)

For a hero rig that is not 655 joints, `PublishForeignHead` reads joints 0 to 18 and takes
joint 18 as his head only if it looks like one (`herorig::Check`): the top of the body chain
(within 20 cm of its highest joint and above the hips), 70 to 210 cm above his root, and within
60 cm of his hips across. That holds if the rig keeps the grown one's body chain at its start
(hips 3, neck 12, skull 17, head 18), as the game's human rigs seem to (the face, arms and the
rest come after). If it does not hold, nothing changes from before: the view stays the game's.

With a head:

- the view is in young Jin's eyes in play (`camlock: ... anchor=young jin (the view only)`),
  room scale and the eye anchor as for the grown Jin, but 12 cm further forward
  (`herorig::kEyeForwardCm`), because his head is not hidden on this rig;
- none of the mod's body: no arms, legs, hidden head, sword, touches, steps, horde
  (`bodyHero` in the camera path is false). The sword is not "known", so X, Y, LB and LT
  are the game's as on a pad, and the flashback's sparring is played with the buttons the
  game's prompts show;
- cutscenes stay on the game's camera (the floating screen): `g_rawHead` is not published
  from this rig, since a cutscene in his eyes without a hidden head would show the inside of
  his face.

Not done (needs his rig from a live run): his own joint map, to hide his head and give him the
player's arms; then the cutscenes in his eyes too.

## Cause 2: the game waits with its time stopped, and the mod's sword is swung, not pressed (medium-high confidence)

The targeting prompt stops the game's time and waits for an attack toward the stick. With
the mod, an attack is a real swing, and a swing reaches the game only through Jin's posed
body, which does not move while the time is stopped. The one X the player pressed reached the
game (`input: X pressed` is logged after the mod's filters), but with the stick pointed away
from the enemies. The mod did not block it, but nothing told the player that X is the
attack here, and the swing they made did nothing.

The owner's guess, Y held back by `SwordButtons` (the standoff tutorial asks for Y held),
was right in kind: with the sword put away and its pose known, Y and X are kept from the
game unless pressed twice quickly. It did not happen in this bout, because the sword was
drawn and the pose had stopped, but any prompt that stops the time while the pose still
runs would have had it.

### The fix: `src/xr/FreezePrompt.h`

While the game's time scale is 0 and the headset still shows play (the camera hook runs: a
pause menu reads 0 too, but its camera stops), for at least 0.5 s:

- the sword's buttons are the game's (the input sees the sword as not known): X, Y, LB and
  LT reach it as on a pad;
- a swing of the right controller (1.6 m/s, then under 0.5 m/s before the next) presses X
  for 150 ms: the game's attack, toward where the left stick points.

The log says `freeze: the game stopped its time in play ...`, `freeze: a swing (... m/s)
pressed X for the game` and `freeze: the game's time runs again`. `blockhit::GameTimeScale()`
reads the time scale afresh for the input thread.

## Tests

`build\bin\hero_rig_selftest.exe`: the rig's verdicts (grown, a child's head, too few,
unread, joint 18 too low, too high, off the hips, under the top of the chain, crouched) and
the freeze (settling, one press per swing, re-arming, a swing under way when it stopped, no
freeze in a menu or with an unknown time scale, a hand lost and back).

## The headset check

From the start of the first mission (a new game, or the first chapter's checkpoint before
the flashback): play the flashback and the beach.

1. In the flashback's sparring: is the view in young Jin's eyes (not behind him), and do the
   game's prompts (attack, parry with LB, dodge with B) work with the buttons? Look for
   `hero: Jin's skeleton has N joints` and `anchor=young jin` in the log.
2. On the beach, at "Point L to target enemies with your sword attacks": point the left stick
   at an enemy and swing (or press X). The game should go on.
3. The standoff tutorial, when it comes: hold Y, let go on the enemy's attack.

## The ping-pong of 2026-12-10: an enemy taken for Jin (fixed, untested in the headset)

The owner: "something is causing Jin to ping pong in the headset, like his mesh is Z fighting".
From the fifth world load of the session on (13:49:09) the log had `hero: Jin's skeleton has 650
joints` and `... 655 joints` every ~10 ms (24,867 lines), and `anchor: bubble NOT USED` /
`bubble IN USE` flipping several times a second. The cause: the pose hook takes a job as Jin's
by its output (one of his palettes + 0x40), and his palettes were kept in a ring of four that was
never emptied. Each load adds a palette (`camlock: jin palette ... (slot 0..3)`, one per load), so
after four loads the ring held three palettes of worlds gone; the allocator gave one of those
addresses to an enemy's palette (650 joints is an enemy rig, as in `ragdoll: ... the 650-joint
rig`), and his job was taken for "another rig" of Jin's. The first 650 came 7 ms before the new
palette was even read (13:49:09.633 vs .640), and at the next load no new palette was logged at
all (its address was already in the ring).

The fix (`HeroRig.h`): `PaletteRing` ties the palettes to the pawn they were read from (another
pawn empties the ring) and forgets a palette not seen for 1 s when a new one comes; `RigFilter`
lets a non-655 job be Jin only if it is young Jin's 634, the flashback can still be ahead (not
after the spirit start's stamp), no 655 job came for 0.5 s, and it came 10 times in a row. A 655
job always wins at once. Ignored jobs publish nothing and are logged at most every 10 s, with a count.
