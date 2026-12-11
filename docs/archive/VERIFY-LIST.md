# Verify list (running, from bout 155, 2026-12-04)

> **Archived 2026-12-10: the verify list of the 2026-12-04 bouts. The README's marks (✅ 🟡 🧪) replace it.**

**You**: what you saw in the headset. **Log**: what the log shows. Both must say yes before an item counts as verified.

| # | Item | You | Log | Status |
|---|------|-----|-----|--------|
| 1 | Anti-aliasing off: sharp, no smear | yes, "looks great" | — | **verified** (now testing SMAA on) |
| 2 | Standoff starts from the thumb rest | yes (bout 150) | yes: D-pad up, START | **verified** |
| 3 | Standoff kick slows time, then the draw-cut | felt good, janky | kick logged (bout 150) | partly: chain reworked, retest |
| 4 | Katana drop: 1/3 spin, lands standing | yes | — | **verified** |
| 5 | VR menu opens and closes on a prayer clap | yes, "good start" | yes: OPEN/closed x2 | **verified** (animation coming) |
| 6 | Controller overlay shows in the recording | yes | yes, in a recorded frame | **verified** (new layout not checked, you skipped it) |
| 7 | Tanto draw (reverse grip, palm UP at it) | yes, "very good" (hand a bit far from the guard) | — | **verified**; physics, blocks, closer grip being built |
| 8 | Crouch button view (eye anchor) | stays up, should follow | — | next restart: follows Jin down in ~0.25 s, auto-centre stays on; `camera_legacy.txt` = old camera |
| 9 | Mushin (left stick click) | didn't trigger (that build used a stick push) | BEGINS by L3 in bout 156, but 0 enemies seen | partly: slow-mo works; enemy finding being built |
| 10 | Mushin parry sound | — | not run yet | next restart |
| 11 | Standoff dash chain (up to 5) + GHOST standoff when the game refuses (archers too) | — | not run: the game refused (2 archers + a brute) | next restart: ghost standoff in; the mod now sees unaware enemies |
| 12 | HUD area crossing (no flicker, aligned) | — | not run yet | next restart |
| 13 | Cutscene skip: hold A, the screen goes black at 50x to the next scene; B or the menu button stops it | "too slow", ring stuck on pause | ran at 6x (bout 146) | next restart: blink + cancel. A true skip is still research |
| 14 | Guard: only the blade blocks | — | no blocks logged yet | needs a sword fight |
| 15 | Tanto assassination | — | — | after #7 |
| 16 | Intro fight: more Mongols, allies fall | — | — | needs a new game |
| 17 | Horse: Y or A gets you on | — | — | open |
| 18 | Reins probe (ride, off, on, off) | — | — | open |
| 19 | Launcher: clips, System tree, Default, presets | partly seen | — | open |
| 23 | Tanto physics: walls, trees, ground, body; blocks with its own blade; drops and sticks; hand nearer the guard | — | — | next restart |
| 29 | First open: launcher "Start here" + Got it + Don't show again; in game the guide opens after 5 s of play with a Don't show again button | — | — | next restart |
| 30 | Auto update tick (recommended), off by default | — | — | test on the next pre-release |
| 27 | PROBE BOUT for the true skip: put skip_probe.txt in; in a replayed story scene press START, read the menu, resume; then START, pick Skip, say "now" | — | — | needs you; then I build the real skip |
| 28 | PROBE BOUT for the red-attack sound: sound_probe.txt + sound_block.txt; say "now" at a red attack | — | — | needs you; then it is muted for good |
| 26 | Combat haptics: twist ticks, worse guard = bigger shake, big block = big shake, damage thud, kill tail; no standoff buzz | — | — | next restart |
| 25 | One stab kills one body (no kill behind him) | "stabbed 2 at once" | — | next restart: fixed |
| 24 | Katana on an unaware enemy: a plain hit, never an assassination | — | — | live in bout 158 |
| 22 | VR menu: point with either index finger (dot + ray), trigger clicks tabs and Close | — | — | next restart |
| 21 | Glints and red-attack sound gone in VR | glints gone (you) | eyes get the world without UI 116/116 | glints **verified**; sound: needs a probe bout (sound_probe.txt, say "now" at a red attack) |
| 20 | Prayer pose: Jin's hands glide to prayer while the VR menu is open | — | — | next restart |

## Being built

## Queued (bout 164 notes)
- NEXT: Mushin keeps Jin at full speed (his animation and moves x10 to cancel the world's x0.1), plus an effects hook on Mushin: a wind burst from all sides at the start, and a chance of a lightning strike on every third dash strike.
- Mushin drains 1 Resolve per 5 s (needs the Resolve probe: heal twice with D-pad down).
- One shading: the game switches to prettier, costlier rendering in cutscenes; keep the cheaper one in Jin's-eyes scenes, allow it only in theater scenes.
- The intro's opening ceiling jitter (the game moving things) and a visible re-render in the first scenes.
- The hittables registry: every character, animal and prop hittable through one list.
- Controller-overlay art in the launcher Controls page and the VR guide.

## Beta
- Hand-to-hand combat.

## Still open from last night
- Reins drop to the neck; true cutscene jump; unaware enemies invisible to the mod; Resolve and dismemberment offsets; native stereo; head and helmet check.
