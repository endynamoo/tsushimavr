# VR training scenario

> **Archived 2026-12-10: the early training scenario, which cannot be completed with the current code.**

> **Older than the current code, and it cannot be completed now.** The sword part (the
> target, its pip and its log lines) was an early prototype, and it was removed on
> 2026-12-01. Real hits (`real_hits.txt`) replace it, but are not part of this.

Create `training_mode.txt` next to `GhostOfTsushima.exe`.

## What it does

- Shows a **magenta sword target** at 1.2 m.
- Shows a **3-pip status strip** at the top-left:
  1. sword hit registered,
  2. bow release registered,
  3. both hands tracked.
- Logs a one-line instruction when enabled.

## Steps

1. Swing the right controller across the magenta target above 1.2 m/s.
   Expect `melee: hit speed=...` and `training: melee hits=N`.
2. Hold the right trigger, pull the controllers apart to draw, then release.
   Expect `bow: release draw=... speed=...` and `training: bow releases=N`.
3. Confirm both hand pips are green.

## Current scope

This is a VR debug range over the running game, not a game level. It exercises
tracked arms, sword sweep/impact, bow draw/release and the overlay. Game damage,
enemies and cutscene prompts are not part of it yet.
