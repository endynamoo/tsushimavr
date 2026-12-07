# Iai Flash (居合): the draw that is the cut

2026-12-06, branch `feat/iai-flash` (from `test/rolling-4` 7ee9020). The owner picked it that
night: "a lightning draw-cut straight from the scabbard outside a standoff, so the draw itself is
the strike." **UNTESTED IN GAME**: built and checked offline (`iai_selftest`). The research is in
`build/housekeeping/captures/IAI-FLASH-2026-12-06.md`.

In iai the sword leaves the scabbard already cutting: the draw (nukitsuke) and the cut are one
motion. Here that is a skill with no button: draw the katana fast, with the blade already
sweeping across, and an enemy in front is struck.

## How it triggers

1. **The draw.** The blade comes free of the scabbard (NativeDraw: Sliding to Held). The hand
   that draws is measured against Jin (his model space, so running does not count), from 60 ms
   before it comes free to 150 ms after.
2. **Fast.** Its speed is at least `speed` (800 cm/s). For scale: Mushin's and the standoff's
   draw-cuts count from 300 cm/s; 51 Mushin draw-cuts logged in bouts 105 to 225 were 302 to
   1221 cm/s at their first image over 300 (median 329, 90th percentile 597). 800 is a snapping
   draw, not a casual one.
3. **Across.** The hand moves at least `across` (30) degrees off the draw line (the scabbard's
   axis as shown that image). A pull straight up the line is about 0 and is a plain draw; a
   sweeping cut out of the mouth is 40 to 90.
4. **Either hand.** The katana's hand (DualWield.h): the left hand's draw is the reverse one
   (tonight's grip rework); the same rules, and the log names it.
5. **May it strike?** Not inside Mushin or a standoff (there the draw is their draw-cut: their
   dash, their damage, their slot), not dead or down, in a cutscene or menu, on horseback, or
   while something has Jin's body (a game move, a finisher, Kage-Kubi, Mushin's strike); then the
   cooldown, then the cost.
6. **An enemy.** The nearest living enemy on the flat, 45 degrees either side of the gaze (the
   census Mushin and Kage-Kubi use), within `reach` (2.5 m), or `dash` (3 m) for a strong draw
   (`strong`, 1100 cm/s). No enemy: a plain draw, no cooldown spent.

## What it does

- **The hitch:** the world at x0.25 for 0.12 s, then x0.625 for 0.08 s (`hitch` 0.2 s,
  `slow`): the focus slot's third owner, after the standoff and Mushin (Mushin.h Arbitrate),
  worked out on the game's thread from the flash's time so it always ends on time.
- **A sharp pulse** in both hands (70 ms; 110 ms for a perfect one).
- **The mod's own hit** on him (RealHit.cpp IaiStep, the runner Mushin's own dash uses,
  TryOwnDash): at once if he is within the blade's reach (1.6 m on the ground), else Jin is
  pulled to him (roommove::SetDash) and hit as he arrives (or at 0.45 s; missed at 0.65 s).
  Through his guard, no game move: Jin keeps his body.
- **The damage:** `damage` (4) times the weapon's; a **PERFECT** iai, strong (1100 cm/s), 45
  degrees or more across and him within `aim` (20) degrees of the gaze, `perfect` (8) times. With
  a katana's 25 that is 100 or 200: the 6 times of Mushin's strike kills a basic enemy, so a
  perfect iai does; a brute or an armoured enemy takes the 200 and lives.
- **Dismemberment and gashes:** the hit goes to the dismemberment and the gashes as every real
  hit (ToDismember). A perfect iai counts as a firm cut (DamagePower.h kCutFirm, 2500 cm/s, power
  1) whatever the tip read, so a killing perfect one may take a head or limb; a plain flash
  passes the tip's own speed.
- **The cooldown:** 6 s from a flash that struck (`cooldown`). `cost 1` makes it spend Resolve
  too, as Mushin and Kage-Kubi do (mushin.txt's `resolve at`), none while
  infinite_resolve.txt is on. The default is free: the draw happens anyway, and a skill with no
  button should not empty Resolve on every quick draw.

Not done: the white edge flash on the blade. The overlay that could draw it (Highlight.h, the
scabbard's glow) has its orange in `shaders/highlight.hlsl`; a colour constant there is the way,
left for later so as not to touch the render path tonight.

No new control: it is Draw sword done fast. docs/CONTROLS.md has a row for it; the launcher's
Controls table and the VR guide (ControlsTable.h, VrMenuImage.h) do not, as the guide's Sword
page is full (`tools/vr_menu_image.py`: "a page is too full" with one more row).

## Settings (`iai.txt`)

A development switch: on with no file; `off` in it turns it off. Words on any line:

| Word | Default | Range | What |
|---|---|---|---|
| `speed` | 800 | 200 to 4000 cm/s | the drawing hand's speed at the exit |
| `strong` | 1100 | at least `speed` | a strong draw: the dash's reach, and perfect |
| `across` | 30 | 0 to 90 deg | off the draw line |
| `aim` | 20 | 1 to 45 deg | him off the gaze, for a perfect one |
| `reach` | 2.5 | 0.5 to 6 m | a flash's reach |
| `dash` | 3 | at least `reach` | a strong flash's reach (`nodash`: the same as `reach`) |
| `damage` | 4 | 1 to 100 | times the weapon's |
| `perfect` | 8 | at least `damage` | times the weapon's, for a perfect one |
| `hitch` | 0.2 | 0 to 0.6 s | the time hitch (0: none) |
| `slow` | 0.25 | 0.05 to 1 | the world's speed in it |
| `cooldown` | 6 | 0 to 120 s | after a flash that struck |
| `cost` | 0 | 0 to 10 | Resolve per flash |

## What to look for in the log

- `iai: iai.txt (none: the defaults): Iai Flash ON: ...` once at the start.
- Each draw: `iai: not a flash by the right hand: exit 640 cm/s, across 12 deg: too slow (needs
  800 cm/s and 30 deg across)`, or `... pulled straight along the scabbard, not across (the most
  across at 800 cm/s or more: 18 deg; needs 30)`. These say how to tune `speed` and `across`.
- `iai: FLASH by the right hand: exit 1340 cm/s, across 62 deg, on 1A2B... 1.8 m (8 deg off the
  gaze): PERFECT, 8.0x the weapon's; the world x0.25 for 0.20 s; the mod's own dash and hit;
  cooldown 6.0 s, free (cost 0)` as it triggers, then `focus: the game's clock slot ... for the
  Iai Flash's hitch` three times (0.25, 0.625, 1).
- `iai: FLASH by the right hand: exit 1340 cm/s, across 62 deg, on 1A2B... 1.8 m: 8x damage, a
  kill (PERFECT; 200.0 into 120.00 health, the weapon's 25.0; the mod's own hit on arrival 140 ms
  after the draw, through his guard; 0.00 left)` as it lands, then `dismember:` lines for a kill.
- `iai: the draw by the right hand (...) is a flash's, but inside Mushin: it is Mushin's
  draw-cut` in the focus; `... but still cooling down (3.2 s left)` (with a light tick);
  `... no enemy within 2.5 m in front (...): a plain draw`.

## In the headset

Draw normally: nothing new, one `not a flash` line. Snap the katana out across the body toward
an enemy 1 to 2.5 m in front: the world hitches, a sharp pulse, and he is cut (a basic enemy
dies only from a perfect one: strong, well across, looking at him). Try the reverse draw with
the left hand. In Mushin a fast draw stays Mushin's strike. If ordinary draws flash, raise
`speed` or `across`; if hard ones do not, the `not a flash` lines say which number to lower.
