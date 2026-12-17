# Ibuki (息吹): the breath of life

> **Status (2026-12-11):** 🧪 built and checked offline (`ibuki_selftest`), **not yet seen in the headset**.

> *Breathe in the storm; let it fill you.*

Ibuki is the karate breathing technique: a deep, forced breath taken in a closed stance. Here it is
the skill that fills Ki.

## The owner's design (2026-12-11)

> "For that hand-to-hand skill that we made where you have your hands by your ribs. Let's make it so
> if you have your hands by your ribs and you just do grip and trigger, you can charge your Ki fast.
> Like just make it like a pulse and make a circular wind pulse start from the center of you and make
> it instant. Like the minute you do it the right way, it pulses one time and then it charges all your
> Ki. And you can only do that when you're missing Ki. Give that a cool name, and we'll make it a
> skill to charge Ki."
>
> "Make it so if you're holding a weapon, it doesn't do that, so that we don't cross our wires."

## How it plays

1. **The pose.** Raiken's rib chamber ([RAIKEN.md](RAIKEN.md): each fist 10 to 36 cm out to its
   side of the head, 28 to 60 cm below it, -10 to 20 cm ahead, scaled by the player's height; the
   ranges are `raiken.txt`'s) with both fists closed (grip and trigger) and **both thumbs off the
   thumb rests**. The thumbs are what tell Ibuki from Raiken: thumbs on the rests is Raiken's stance,
   thumbs off is Ibuki. One thumb on, one off is neither.
2. **Empty hands only.** Both hands must be free fists by both of the mod's tests: hand-to-hand's
   free fist (the fist gate's "FREE FIST") and `camera::HandFree`. A katana, the tanto, a taken
   weapon, a pole, a gadget, a rein or anything else grabbed in either hand and it never fires, and
   logs nothing about it.
3. **Held still.** 0.2 s (`hold`), each fist within 6 cm (`drift`) of where the hold began. A punch
   passing the ribs, or fists swinging back between punches, is never still that long.
4. **The breath.** Once per hold (let go and make it again for another):
   - Ki below its most: **Ki fills to full at once**, one strong pulse in both hands, the banner
     "Ibuki: Ki full" over the Ki readout, and the **wind pulse**.
   - Ki already full: a light buzz and "Ibuki: Ki is full". Nothing else.
   - `ki.txt off` (the game's Resolve): a light buzz and "Ibuki: ki.txt says off"; the game's
     Resolve is not filled.

No cooldown: the owner removed all of them. How strong this is (a full Ki bar for a breath, any
time it is not full) is the owner's call; `ki.txt` and `ibuki.txt` can tune it.

## The wind pulse

Two of the game's own effects, nothing shipped:

- **The grass pushed outward in a ring (not working, 2026-12-17).** No particle system by the names
  it tries exists ([GRASS-TOUCH.md](GRASS-TOUCH.md), "Why it never worked"). It could be written into
  the game's displacement map as grass touch now does; not built. As designed: Grass touch's displacement particle system
  (`grass_displacement`, the psys the game draws into its grass-bending map; [GRASS-TOUCH.md](GRASS-TOUCH.md))
  started as 24 emitters on a ring round Jin's feet, in his own frame, and moved outward every frame
  from 0.4 m to 5 m in 0.7 s (fast first, then slowing). The grass, flowers and bushes bend away
  from him as the ring passes. `effect <name|hex>` tries another psys first.
- **The world's wind gusts once round him.** The world has one wind direction (Mushin's wind,
  [MUSHIN.md](MUSHIN.md) "The wind"): for 1.5 s its speed rises to x5 (at least 8) with gusts x2,
  and its way turns one whole circle, then it eases back to the game's own. Ibuki's blend runs after
  Mushin's, so during its second and a half it wins.

## No thumb rest

On controllers without a thumb rest (2026-12-12, `game/ThumbSense.h`, `thumb_rest.txt`), the
sticks tell the two apart: the thumbs off the sticks are Ibuki, resting on them Raiken (a thumb
touching but pushing its stick is neither).

A controller with no thumb sensor at all (rest -1) cannot tell Ibuki from Raiken. There
Ibuki is **not offered** by default (the rib chamber stays Raiken's, as before) and the log says so
once. `nosensor` in `ibuki.txt` lets it fire there too: then the breath comes at 0.2 s and Raiken's
stance still begins at its own 0.3 s hold.

## ibuki.txt

Shipped empty (on, the defaults). Words, one a line:

| Word | Default | What |
|---|---|---|
| `off` | | turned off |
| `hold <s>` | 0.2 | the pose held still this long (0.1 to 2) |
| `drift <cm>` | 6 | each fist within this of where the hold began (1 to 30) |
| `nosensor` | | fire on a controller with no thumb-rest sensor too |
| `ring <0/1>` | 1 | the grass ring |
| `radius <m>` | 5 | the ring grows to this (1 to 15) |
| `time <s>` | 0.7 | ... in this long (0.2 to 5) |
| `points <n>` | 24 | the ring's emitters (4 to 48) |
| `wind <0/1>` | 1 | the world's wind gust |
| `wind_time <s>` | 1.5 | the gust's length (0.3 to 10) |
| `effect <name/hex>` | | a displacement psys to try first (up to 4) |
| `probe` | | the psys search logged in full |

## The code

- `src/game/Ibuki.h`: the settings, the pose (Raiken's `PoseInput` and ranges), the still hold, the
  breath's rule and the ring's and wind's shape. Pure, tested by `tests/ibuki_selftest.cpp`.
- `src/game/IbukiGame.{h,cpp}`: the XR thread's pose (called beside Raiken's stance in
  `HeadTracking.cpp`, its `free` both hand-to-hand's and `camera::HandFree`), Ki's fill
  (`ki::Fill`, source `ibuki`), the pulses and banner, and the game thread's ring and wind (the
  feature row's blend, after Raiken's).
- `src/game/Ki.h`: `Source::Ibuki` and `Pool::Fill`.

## Needs a live check

- The pose in the headset: the thumbs read off the rests in a natural fist, and Raiken and Ibuki
  never both fire.
- The ring: that `grass_displacement` is found, that emitters moved every frame bend the grass as
  they pass, and how it reads at 5 m.
- The wind: the gust's strength and turn.
