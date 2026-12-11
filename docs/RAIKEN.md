# Raiken (雷拳): the thunder fist

> **Status (2026-12-11):** 🧪 built and checked offline (`raiken_selftest`), **not yet seen in the headset**.

> *Mushin quiets the blade. Raiken lets the storm into the hands.*

## The owner's design (2026-12-11)

> "Let's do a skill for the hands. Where if you do the trigger and the grips, and then you put the
> thumb rest, and you put your hands at your ribs ... like a karate stance. It puts you in Mushin
> but for your hands and the effects are identical to Mushin but you don't one hit kill, you can
> just punch as fast as you want and Jin responds with a flurry of punches and dashes into enemies
> at the same time when attacking."
>
> "Let's give your whole body an electricity FX to show the mode is different."

## How it plays

1. **The stance.** Both hands closed fists (grip and trigger), holding nothing, the thumbs on the
   thumb rests (on a controller that reports them; one without the sensor is not asked), and each
   fist chambered at its own side of the ribs: 10 to 36 cm out to the side of the head, 28 to 60 cm
   below it, -10 to 20 cm ahead of it. Held 0.3 s. The ranges come from the owner's capture
   (`build/housekeeping/captures/RAIKEN-POSE-2026-12-11.md`: 20 and 24 cm out, 44 and 41 cm below,
   2 and 6 cm ahead) and scale with the player's height from `calibration.ini` (the owner's 146 cm
   is x1; 0.75 to 1.35). Fists together in front of the chest (the seal stance's clap) are not it.
2. **It begins.** 1 Ki once (`ki.txt cost raiken`, no drain, as Mushin now): Mushin's own focus
   (`Mushin.h Focus`, its Raiken mode), so everything is identical: the world at x0.10, Jin at his
   real speed and sprint, the storm and its lightning, the wind's gust, the breath and the layers.
   A deep pulse in both hands and the focus's sound. Not enough Ki: the usual refusal (two short
   pulses and the banner).
3. **The flurry.** No draw-cut and no one-hit kill: every punch is the fists' own hit (its damage
   by its peak speed and the hand's closure, its stagger and knock-down; any speed counts), and
   Jin's arms are your arms, so he throws exactly as many punches as you do. A punch aimed at an
   enemy out of the fist's reach (beyond 1.2 m, within 8 m, within 40 degrees of your gaze or of
   the fist's way) dashes Jin into him (Mushin's own dash: Jin alone pulled to him, no game move)
   and lands as he arrives. A landed dash punch keeps the chain open 1.5 s: the next punch prefers
   another enemy. Each landed dash punch may call the focus's lightning on him.
4. **The electricity.** While it runs, the game's own particle systems are started on Jin's joints:
   two on each fist, one on each forearm, upper arm and shin, the chest, the spine and the hips. A
   one-shot that ends is started again every 0.25 s; all of them are stopped as it ends.
5. **It ends.** The stance again, held **1 s** (a fist chambered between punches is no exit), a
   weapon in either hand, Jin's death, a cutscene, a menu or a challenge. Mushin's own kick (left
   grip on the scabbard, L3) still ends it too. The stance while Mushin's own focus runs does
   nothing (a light buzz).

## raiken.txt

On while it is there (the mod ships it empty); `off` in it turns it off. Its words, one a line:

| Word | Default | What |
|---|---|---|
| `hold <s>` | 0.3 | the stance held this long to begin |
| `hold_off <s>` | 1.0 | ... and this long to end, while on |
| `forward <min> <max>` | -10 20 | each fist ahead of the head, cm |
| `side <min> <max>` | 10 36 | each fist out to its own side, cm |
| `below <min> <max>` | 28 60 | each fist under the head, cm |
| `height <cm>` | 0 | the player's height for the ranges (0: calibration.ini's) |
| `thumbs <0\|1>` | 1 | the thumbs must rest on the thumb rests where reported |
| `reach <m>` | 8 | the flurry's dash reach |
| `cone <deg>` | 40 | the dash's aim, either side of the gaze or the fist's way |
| `chain <s>` | 1.5 | the chain stays open this long after a landed dash punch |
| `nodash` | | the fists' own hits only |
| `fx <0\|1>` | 1 | the electricity on Jin's body |
| `fx_name <name\|hex>` | | a game particle system to try first (up to 6) |
| `fx_every <s>` | 0.25 | a one-shot effect is started again after this |
| `probe` | | the electricity's search logged in full |

## The code

- `src/game/Raiken.h`: the rules (the settings, the stance, its hold, the dash's target, the chain,
  the joints); `tests/raiken_selftest.cpp`.
- `src/game/RaikenGame.{h,cpp}`: raiken.txt and calibration.ini (the control thread), the stance (the
  XR thread, `HeadTracking.cpp UpdateRaikenStance` after the fist gate), the electricity (the game's
  thread, the feature row's blend).
- `src/game/Mushin.{h,cpp}`: the focus's Raiken mode (`FocusInput.raikenKick`, `End::RaikenPose`,
  `End::RaikenWeapon`, `mushin::RaikenOn()`), its Ki row (`Ki.h Ability::Raiken`).
- `src/game/RealHit.cpp`: the flurry's dash (`RaikenDashAsk`, `RaikenDashStep`; `RaikenDash` is the
  one call that starts it) and no one-hit kill for Raiken in Mushin's damage.

## The electricity's particle systems

[data] A search of the game's `core_common.sprig` for the hashes of about 1.2 million candidate
names (lightning, thunder, electric, spark, storm, glow and their `fx_` forms) found these, which
are the defaults, in order: `lightning_02` to `lightning_06` and `glow_flash` (twelve named parts of
one effect, a lightning effect's, at file `+0x393FB70`), `sparks_burst`, `sparks_start` and
`embers_burst`. Which of them are particle systems Jin's tables or the global scan hold is only
known in the game: a name that is not one is passed over, every one found is used (up to three),
and the log says which (`Raiken: electricity psys ... found in ...`). With none found Raiken runs
without it and says so; `fx_name <name|hex>` names another (for example one a `probe` of grass
touch or Chi-Homura lists).

[static] The start is grass touch's (`GrassTouchGame.cpp`, the same code checked by the same bytes):
TriggerPsys `+0x747E30` on Jin, a count kept on the instance, placed on the joint (`+0xF0`, `+0xF4`,
`+0x110`, `+0x120`, notify `+0x93FD30`), stopped with StopPsys `+0x74DC30` and released `+0x7E0560`.
Decap's spray (`+0x5A3760`, `+0x849830`, `+0x74D730`, the joint attach `+0x58AD60`/`+0x93E340`) keeps
no count, so an effect started that way could not be stopped at the exit; an instance whose kind
keeps no count here is stopped at once and not used. Every call is in `__try`.

## With the punch dash (feat/punch-dash)

The punch dash (`PunchDash.h`, being built beside this) is the same pull and landing in real time,
outside any focus; its gate refuses inside Mushin's focus. When it is merged, Raiken's flurry
should become its `PunchDashAsk` with Raiken's gate (in the focus allowed): `RaikenDash` in
`RealHit.cpp` is the one place to switch.

## Test sheet

1. Out of a fight, both fists (grip and trigger) with the thumbs on the rests, fists at the ribs for
   a moment: a deep pulse, the world slows, the storm; the log says `Raiken: BEGINS by the stance`
   and the Ki spent. Look at your hands: is there electricity on Jin's fists and arms? (The log's
   `Raiken: the electricity on Jin:` line says how many and which.)
2. Fists together in front of the chest (the seal stance) or a guard at the face: no Raiken.
3. In Raiken, punch an enemy close by as fast as you can: every punch lands, none kills at once.
4. Punch toward an enemy 2 to 8 m away: Jin dashes into him and the punch lands; punch at the next:
   the chain goes on.
5. Chamber a fist at the ribs between punches: Raiken stays on. Hold the stance a full second: it
   ends, the electricity stops, the sky clears.
6. Draw the katana in Raiken: it ends.
7. With 0 Ki: the stance is refused (two short pulses, the banner).
