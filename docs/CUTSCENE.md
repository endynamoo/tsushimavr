# Cutscene handling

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

## Pending

The narrow-FOV threshold has not yet been sampled against a real in-engine
cutscene on this save; the hook is silent in menus. Once a cutscene sample is
captured, the threshold will be tuned or replaced by the letterbox flag.
