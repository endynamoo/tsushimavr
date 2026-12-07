# The "Entered combat" effect in VR

The owner (2026-12-07): the game's combat-entry effect "smears all of the view [...] I do like
how it gives you a bit of that anxiety of like, oh no, I'm in combat. So maybe if we smoothed
out the smeariness and we just made it really fast, like maybe 200 milliseconds, 400
milliseconds."

The plan (the research, `captures/COMBAT-ENTRY-FX-RESEARCH-2026-12-07.md`): turn off only the
game's radial blur in play, and give the "oh no" back with the mod's own short edge pulse,
through the comfort vignette's pass. The game's lens switches (`ScreenEffects`,
`MotionBlurScale`, `Vignette`, `DOFQuality`) are all 0 for VR already and the smear still
plays, so none of them is it.

## The probe: `combat_fx_probe.txt`

Development, read only, off with no file and in safe mode (`src/game/CombatFxProbe.h`,
`CombatFxProbeGame.cpp`; on the launcher's Debug tab).

**Where the radial blur lives is not known from the exe.** The visual settings' field names are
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
