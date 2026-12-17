# A blade meets a body (`blade_body.txt`), and a shield's board (`shield_stop.txt`)

> **Status (2026-12-17):** built, self-tested, NOT seen in the headset. Every number below is a first guess
> and a live word.

The owner, 2026-12-17: "It has to be wrong what we need is collision with weapons so stabs and slashes dont go
through." And: "something took down the brute when I hit his shield".

`src/game/BladeBody.h` (pure: the shapes, the contact), `src/game/BladeBodyGame.cpp` (his bones, the log),
`CameraProbe.cpp StopAtBodies` (the drawn hand), `RealHit.cpp` (what the blow did). Selftest: `blade_body_selftest`.

## What moves

Only the DRAWN weapon and the hand that holds it, as at a wall or the player's own body. The view, the
samurai's body and the player's real hand never do. A hit is still judged by where the PLAYER has the blade
(`Unstop`): a stopped blade could otherwise never hit. His bone gives under the blade by `hit_react.txt`'s own
writer (`BoneGive.h`), at the same point, for as long as it presses: the contact and the reaction are one thing.

## The order, each image

1. The other held weapon (`WeaponCollide.h`). 2. Enemies' shields. 3. Enemies' bodies, from where the shield
left the blade: so a blade on the board never reaches the man behind it. 4. The samurai's own body. 5. The world.

## The shapes

15 capsules on the 17 bones `BoneGive.h` names (no feet), and two across him (shoulder to shoulder, hip to hip),
from his drawn pose (`[person+0x278]+0x40`, world matrices). Their thickness is `BoneGive.h kBones` (chest 15 cm,
head 9, upper arm 5, forearm 4, thigh 8), times `grow`, and for a brute times `brute`. Only enemies within 3 m,
at most 6, and only those whose chest is near the weapon are tested.

A fast blade crosses a whole man in one image (2000 cm/s is 60 cm). So the blade is walked from its last place to this
one in steps of 3 cm, his bones with it, and the FIRST bone it meets is the contact.

## One contact

One weapon has at most one, on one bone, kept in that bone's own frame, so it goes with him.

| Kind | When | How it is held | Let go |
|---|---|---|---|
| slash | the edge lands, `slow` or faster | not past `shallow`..`deep` cm under the skin, by the blow's speed and then its power; along the skin it lags by `drag` | pulled back out; past the limits |
| stab | the point lands, going along the blade | free along its line down to `stab` cm (the guard at most); sideways the blade turns round the wound, `stiff`; drawn out no faster than `draw` | drawn out; past the limits |
| press | slower than `slow`, or his guard took the blow | on the skin | taken away; past the limits |

**The limits:** the hand `most` cm from the player's, the blade turned `turn` degrees, or `hold` seconds with the
blade more than 8 cm from where the player has it (a blade that merely rests, or stays in a wound, is not timed). Past the
first two it is dragged along at the limit for 0.15 s more. Then it glides back to the player's hand (0.12 s) and
does not stop at that man again until it is clear of him.

In the selftest a full slash (120 degrees, 2700 cm/s) ends with the blade 48 degrees and the hand 12 cm from the player's, so it
is `hold` that ends it. The blade turns round the hand first and moves it second (`BladeTouch.h kTurnLength`, 30 cm), as at a wall.

The hits are not changed: a swing whose drawn blade is held in one man still hurts the next one the player's own blade meets.

**A blow that kills, or takes a part off, passes.** The hit is judged one image after the blade is drawn at him, so
the kill is guessed first: if the last blow that landed on him would finish him now, the blade is free from the
start. A kill that was not guessed frees it at the next image (it glides through in 0.05 s).

**An enemy who walks or swings into a still blade** pushes it at most 12 cm, then it passes.

## Never

In a finisher or any move of the game's, while it has the samurai's arms, in Mushin, in the Iai and counter
dashes, in the air dash, while the weapon is being pulled to the hand or is at its sheath, on horseback; on allies,
animals, the downed and the dead; on an enemy in a pair.

## `blade_body.txt` (shipped, empty: these numbers); live

| Word | Default | Sensible | What |
|---|---|---|---|
| `most <cm>` | 35 | 15 to 60 | the hand from the player's |
| `turn <deg>` | 95 | 45 to 110 | the blade from the player's |
| `hold <s>` | 0.6 | 0.2 to 1.2 | held back that long at most |
| `slow <cm/s>` | 250 | 100 to 500 | under it, it is a press |
| `full <cm/s>` | 1800 | 1000 to 3000 | the speed of a deep cut |
| `shallow <cm>` | 2 | 0 to 5 | a light cut |
| `deep <cm>` | 8 | 3 to 14 | a full cut (never past 0.8 of the bone's thickness) |
| `drag <share>` | 0.5 | 0 to 0.9 | how much it lags along the skin |
| `stab <cm>` | 35 | 10 to 70 | how deep a point goes |
| `stiff <share>` | 0.6 | 0 to 1 | how hard the wound keeps the blade's way |
| `draw <cm/s>` | 150 | 50 to 1000 | how fast it comes out |
| `give <cm>` | 5 | 0 to 12 | how far his bone goes under the blade (needs `hit_react.txt`) |
| `grow <x>` | 1 | 0.8 to 1.4 | his shapes |
| `brute <x>` | 1.25 | 1 to 1.6 | a brute's, times this too |
| `buzz <share>` | 0.5 | 0 to 1 | the drag in the hand |
| `off` | | | none of it |

## The shield's board

The plate (`WeaponCollide.h Plate`) follows the shield the game draws, so it follows the arm, guard up, down or
broken. It now stops the HIT too (`shieldstop::Meets`): when the way from the hand to where the blade met him, or that
place's own way this image, goes through the board, or the drawn blade is held at it, the blow is his shield's
(`guard_stagger.txt` wears it as any other). A swing round the board crosses nothing and lands.

- `low 1` is the default now (it was 0: "his guard down, a swing goes by", and bout 376's brute lost 57 health at 188 cm).
- `broken 1`: the board of a broken guard stops the blade too, wherever his arm has it; 0: not (as it was).
- `most 45` and `hold 1` are the hand's, as above. They were the blade's depth past the board, and a full swing
  was let through in its second image.
- Never in slow motion, Mushin, Kanashibari's realm, the dashes or a pair: those blows pass, as before.

**It had never met a shield in the game.** Six sessions' logs (2026-12-17, 11:02 to 12:45, shield bearers within 2 m) have its
ON line and not one contact, nor the line it writes for the first shield it finds. The same logs show the other links
whole: the people near (`BodyViewGame.cpp` lists the same brute by the same call), his holder and its list, and the
shield's kind. What is left is its box or its holder's pointer, and both were refused without a word [inferred, not seen].
So: the tall and the round shield have the game meshes' measured sizes now (`BackSlot.h`), the box only for other
kinds; the owner is asked as RealHit does; and every 10 s with people near a line says how many shields were found
and what was refused. The first shield's line has its box.

## Log

- `blade in body: the katana: a slash on <person>'s chest at 54 cm along: 1480 cm/s, power 0.82, 5.6 cm deep; held 0.42 s, the
  hand up to 13.0 cm back, the blade 41.2 cm and 63 deg; let go: turned too far`
- `blade in body: the last 10 s: ...`: the contacts by kind, why they were let go, and the cost.
- `shield stop: swing 58 at <person>: the board of <bearer> (type 18) was met first: the hit is refused`
- `shield stop: the last 10 s: 2 people near, 1 shield(s) found; refused ...`

## Not known until the headset

- Whether 0.6 s is long enough to feel and short enough not to feel stuck.
- The tall shield's board is a ridge, not a plane: up to 15 cm off at its middle or its edges (`face`).
- A blade let go past a man glides through him: there is no way round him for it.
