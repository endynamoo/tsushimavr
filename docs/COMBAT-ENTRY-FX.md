# The "Entered combat" effect in VR

> **Status (2026-12-10):** 🟡 built and on, not confirmed in the headset (README: the dark-red edge pulse; the game's fight-start blur held off).

The owner (2026-12-07): the game's combat-entry effect "smears all of the view [...] I do like
how it gives you a bit of that anxiety of like, oh no, I'm in combat. So maybe if we smoothed
out the smeariness and we just made it really fast, like maybe 200 milliseconds, 400
milliseconds."

The plan (the research, `captures/COMBAT-ENTRY-FX-RESEARCH-2026-12-07.md`): turn off only the
game's radial blur in play (built: below), and give the "oh no" back with the mod's own short edge pulse,
through the comfort vignette's pass. The game's lens switches (`ScreenEffects`,
`MotionBlurScale`, `Vignette`, `DOFQuality`) are all 0 for VR already and the smear still
plays, so none of them is it.

## The pulse: on by default

`src/xr/CombatFx.h` (pure, `tests/combat_fx_selftest.cpp`), drawn by the comfort vignette's pass
(`Comfort.h` `WithSting`, `render/Vignette.cpp`, `shaders/vignette.hlsl`; `HeadTracking.cpp`
`UpdateCombatSting`, `VignetteShape`). Once per fight entry, the edges of the view close in for
300 ms, dark with a slight red, the middle clear: up in 50 ms, held 60 ms, eased back to nothing
by 300 ms. The ring is round about where each eye looks (each eye's own frustum), clear inside
30 degrees, at its full strength (0.55) from 55 degrees out, and the same in both eyes (one value
a frame). Nothing in the middle of the view moves. No haptics: that is the owner's call.

The research's ring (clear to 45 degrees, full from 70) is not used: a headset shows about 45 to
55 degrees to each side, so it was all but outside the view (0.02 of its darkness at 50
degrees). This one gives about 0.8 of it at 50 degrees.

| File | What |
|---|---|
| no file | on: 300 ms, strength 0.55, tint 0.35 0.02 0.02, rearm 10 s, ring 30 to 55 degrees |
| `no_combat_fx.txt` | no pulse, and the game's own effect as it is (the setting, Movement tab) |
| `combat_fx.txt` | development; one word a line or on one line: `ms 300` (150 to 1000), `strength 0.55` (0 to 1), `tint 0.35 0.02 0.02` (0 to 1 each), `rearm 10` (2 to 120 s), `inner 30` and `outer 55` (degrees, 10 to 85), `off`, `keep_blur` (the game's blur back), `blur_watch 3` (below) |

**The trigger** is the game's fight flag on Jin (`roommove::GameFight`, Jin `+0x5AC & 0x20`).

- **One pulse per fight.** After a pulse the next waits until the flag has been down for
  `rearm` seconds, so a flicker of the flag or a horde's waves give one pulse.
- **The bow.** The flag also rises when the bow is drawn, with no enemy anywhere
  (`docs/FLOATING-UI.md`; bout 226: 146 ms after `bow: LG took the bow`). A rise within 1.5 s of
  the bow held, with no census enemy within 20 m or attacking, is the bow's: no pulse. If an
  enemy shows up while that flag stays up, it is a fight after all, and the pulse comes then.
- **Not in play** (a cutscene, a menu, the map): no pulse, and that fight's pulse is used up.

**The caveats.** An unaware camp is not in the census, so drawing the bow near one gives no
pulse; a fight that starts with the bow drawn and no enemy near pulses only once an enemy is in
the census. The flag's rise may lead or lag the game's own smear: the probe measures it.

The log: `combat fx: a fight's start gives a 300 ms pulse ...` (at the start and on each change),
`combat fx: a fight starts (the game's fight flag; nearest census enemy 12.0 m, 1 attacking):
the edge pulse, 300 ms`, and `combat fx: the fight flag rose, no pulse: <why>` (at most every
5 s).

## The game's radial blur: held at 0 in VR play

`src/game/FightBlur.h` (pure, `tests/fight_blur_selftest.cpp`), `src/game/FightBlurGame.cpp`,
called first in `CameraProbe.cpp OnSteadyBlend`.

**Where it lives [static, 2026-12-09].** The exe has one screen radial blur: the environment
parameters 160 to 164 (`RADIAL_BLUR_CENTER`, `_MIN_RADIUS`, `_ELLIPSE_XY_RATIO`, **163
`RADIAL_BLUR_STRENGTH`** "Strength of the radial blur effect.", **164 `RADIAL_BLUR_MAX`**). No other
radial, zoom or combat blur is among the exe's strings, and the lens switches are 0 for VR already.
The 353 parameters are not read by name from a static table: `+0x61B5A0` blends them every frame
from a sorted list of weighted layers (each 353 entries of 0x20 bytes, the weight at layer
`+0x2C34`) and copies the result to the owner's `+0x110`; that copy is the hook steady render, the
foliage, Mushin's storm and the Legends red already write after (docs/LEGENDS-WORLD.md). A timed
"fight start" look is then a layer blended in and out, and whatever pushes it, holding 163 and 164
at 0 after the blend removes it from what the post pass reads. Who pushes the layer was not found
(nothing in the exe passes 163 to a getter of the set; the fight barks such as `CombatStart` are
AI speech).

**The hold.** Each blend, every set (owner) seen: RADIAL_BLUR_STRENGTH and RADIAL_BLUR_MAX are
written 0 when the pulse is on (no `no_combat_fx.txt`, no `off`, strength above 0), there is no
`keep_blur` in `combat_fx.txt`, the headset is on, no cutscene (the game's own camera keeps its
look) and Jin's view is in play (an image of play within 0.5 s: not a menu or a load). Only an
entry of its own number and type Float is written; the names 163 and 164 are checked against the
exe's table first (another exe: nothing written). The next blend writes the game's values afresh,
so there is nothing to restore. The mod's edge pulse stays as it is.

| `combat_fx.txt` word | What |
|---|---|
| `keep_blur` | the game's radial blur as it is (the pulse stays) |
| `blur_watch <n>` | fight starts watched, 0 to 10 (3) |

**The watch: automatic, read only.** The game's own set (before any write of the mod) is noted
every 250 ms in play. When the fight flag rises in play, the note from about 1.5 s before is the
base, and the notes after it and every blend to 3 s after the rise are compared with it. It logs
every parameter that moved: base, peak and when, first and last move, and "back: rose and fell",
the rise-and-fall ones first, then RADIAL_BLUR_STRENGTH's course at 100 ms steps. Up to 3 fight
starts a session (a bow's flag counts as one: a control); it stops after the first where the radial
blur moved. Two sets at most are watched (the first two owners).

    fight blur: watch 1 (set 0x...): a fight's start, the game's own values from 1500 ms before to
    3000 ms after (190 samples): 4 parameters moved; RADIAL_BLUR MOVED (held at 0 in the headset)
    fight blur: watch 1: RADIAL_BLUR_STRENGTH 0 -> 0.42 (at +120 ms; moved -80 to +640 ms; end 0,
    back: rose and fell)
    fight blur: watch 1: RADIAL_BLUR_STRENGTH by ms from the rise: -1500:0 ... +100:0.31 ...

And, on the first set, each run of the game's blur (strength above 0):
`fight blur: the game's radial blur starts (strength .., max ..): held at 0`, then
`... ends after N ms (peak strength .., max ..; held at 0 all along)`.

**What is left to confirm (the first fight in VR).** The log shows whether RADIAL_BLUR moved with
the fight. If it did and the owner sees no smear: done. If it did not move, the smear is a pass of
its own, and the watch's other moved parameters (or the probe below) point at it; `keep_blur` is
then moot. If it moved and the smear is still seen, the post pass reads another set (the watch
names the set's owner) or a copy made before the hook.

## The probe: `combat_fx_probe.txt`

Development, read only, off with no file and in safe mode (`src/game/CombatFxProbe.h`,
`CombatFxProbeGame.cpp`; on the launcher's Debug tab).

**The fallback, if the watch above shows RADIAL_BLUR not moving** (written before the blended set was known as a place to write). The visual settings' field names are
at `+0x181E2D0` (353 of them; 160 to 178 are the "Radial" group, 163 `RADIAL_BLUR_STRENGTH`),
their descriptions at `+0x181EE00`, and their CamelCase names in the engine's name table
(`+0x17BCBC0`, 6418 to 6436). Nothing in the exe maps a field to a place in memory: no code reads
the name table by its base, and no static table holds the names' indices with offsets. The
settings are data, read by name. So the probe finds the place live:

1. **At rest** (5 s of calm play: Jin's view, no fight flag, the game's time at 1; again every
   3 minutes), it notes every float that is exactly 0 in the game's memory: private read-write
   pages up to 256 MB a region and the game's own data, 1.5 GB at most, and only pages already
   in memory (`QueryWorkingSetEx`: nothing is paged in or made). Logged as
   `combatfx probe: the rest noted: ...`.
2. **At a fight's start** (the flag's rise, +100 ms) **or at L3** (at once), it looks which of
   them rose (0.01 to 100). A page where more than 64 rose is a reused page, left out.
   `combatfx probe: look N (...): X floats rose from 0`.
3. It reads those again at +0.5, +1, +1.5, +2 and +3 s. **The ones at exactly 0 again by +3 s
   rose and fell with the fight**: a radial blur's strength does that. They are ranked: in more
   looks first (counted over the whole bout), then those with a neighbour within 32 bytes that
   did too (the blur's strength and max are fields 163 and 164), then the bigger rise.
   `combatfx probe: look N, +3 s: ... best <address>: 0 -> X (peak at +N ms, back to 0 at +M
   ms)`, with the best 24, their course and the 32 floats around each in
   `combat_fx_probe_found_<n>.log`.
4. The best 16 are then read **every frame** in the windows that follow.

**The windows.** Each fight flag's rise (a rise within 1 s of its fall is the same fight) and
each L3 writes the frames from 1.5 s before to 2.5 s after it (more triggers in it extend it, to
8 s at most) to `combat_fx_probe_<n>.log`: ms from the trigger, frame, the game's time scale,
the fight flag (Jin `+0x5AC & 0x20`), whether it is Jin's play, the nearest census enemy (m) and
how many attack, the full-screen fader's alpha (`+0x14AFF80 +0xC`), and the floats followed.
One line in `tsushimavr.log`:

    combatfx probe: window 3: the fight flag rose at 12:03:03.751 (1 triggers); best float v0
    (0x...): 0 -> 0.42 (peak at +120 ms, back at +640 ms); time scale min 1.00; fader alpha max
    0.00; flag up after it; combat_fx_probe_3.log

**Limits.** Looking through memory takes about a second on the probe's own thread (below normal
priority), so an L3 pressed late may miss a short smear; the flag's look starts 100 ms after the
rise. A value the game keeps in a freshly made object, or in a page that was not in memory at
rest, is not found. If nothing is found, the fallback is the GPU side: `Probe.ini` `[Probe]
DumpCbvs=1` and `tools/diff_cbv.py` (the research, section 4).

**The owner's probe bout** (started from TsushimaVR.exe, recording on; turn on
`combat_fx_probe.txt` on the Debug tab, and `hud_trace.txt` too):

1. Walk openly into a camp and let them **spot** you; don't draw. When the smear starts, press
   L3 once.
2. Start a fight by **attacking** an unaware enemy with the sword. Press L3 once.
3. **The control:** draw the bow with no enemies near. Press L3 once.
4. **A perfect parry** (the slow motion's screen effect). Press L3 once.

Done when the windows name the floats that move, their peak and duration, and whether the
flag's rise leads or lags the smear.
