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
| `combat_fx.txt` | development; one word a line or on one line: `ms 300` (150 to 1000), `strength 0.55` (0 to 1), `tint 0.35 0.02 0.02` (0 to 1 each), `rearm 10` (2 to 120 s), `inner 30` and `outer 55` (degrees, 10 to 85), `off` |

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

## The game's radial blur: still on

Turning off only the game's radial blur in play (the research's phase 2) waits for the probe
bout: the exe gives no place to write (above), and writing a float found live without the
owner's bout to confirm it is not safe. Until then the game's own smear still plays, with the
pulse over it; `no_combat_fx.txt` takes the pulse away.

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
