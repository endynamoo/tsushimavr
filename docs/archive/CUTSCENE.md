# Cutscene handling

> **Archived 2026-12-10: merged into [CUTSCENE-POV.md](../CUTSCENE-POV.md#the-older-hold-and-its-triggers).**

Cutscenes seen from Jin's eyes, and which ones fall back to the screen:
[CUTSCENE-POV.md](../CUTSCENE-POV.md). This page is the older hold and its triggers.

## Mechanism

The camera hook suspends all HMD writes while a cutscene is active. Suspension
means: no yaw, no toe-in, no IPD translation, and no camera palette write — the
game's scripted camera runs untouched.

Two triggers:

1. **Manual hold** — create `cutscene_hold.txt` in the game folder. The control
   thread polls it every 500 ms.
2. **Narrow-FOV heuristic** — the GoTFix `cutscene_fov` mid hook at
   `module+0xA33211` records the current FOV in radians; FOV below `0.55 rad`
   (~31°) is treated as a scripted/cinematic shot.

## Verified

Manual hold toggles cleanly:

```
camera: cutscene hold ON
camera: cutscene hold OFF
```

The FOV hook is installed:

```
patterns: cutscene_fov hit at 00007FF70FF03211 (module+0xA33211)
patterns: cutscene_fov mid hook installed at 00007FF70FF03211
```

## Verified automatic hold (2026-11-21)

Starting New Game on build `v1053.9.0623.1807` produced:

```
camera: cutscene hold (fov=0.563 rad, manual=0, letterbox=0)
camera: cutscene hold (fov=0.694 rad, manual=0, letterbox=0)
```

FOV hook samples matched (`32.27°`, `39.76°`), so the narrow-FOV rule suspends
HMD writes during the intro. Letterbox stayed 0 in this intro; the rule remains as
a second automatic trigger for letterboxed cinematics.

