# Debug tools

How to run a debug bout, what to record, which script reads what came out, and what its
lines mean. Everything here only logs or reads: no diagnostic changes how the game plays.

| Tool | What it is for |
|---|---|
| The launcher's **Debug** tab | Every diagnostic switch, by group, with presets for a bout |
| `tools/debug/frame_time.py` | Where a bout's time went: pairs a second, the GPU and the game's thread, the game's images by the headset's loop rate, the frame-time lines ([FRAME-TIME.md](FRAME-TIME.md)) |
| `tools/debug/gpu_share.ps1` | What each program takes of the GPU while the game is played (Windows' own counters, no administrator) |
| `tools/debug/bout_report.py` | One page on a bout's log: crashes, hits and misses, hand-overs, guards, attackers at once, arrows, frame rate, what was not ready |
| `tools/debug/compare_bouts.py` | The same numbers for several bouts side by side (A/B tests) |
| `tools/debug/crash_report.py` | What a crash dump (`tsushimavr_crash.dmp`) says, read as data |
| `tools/debug/clip.py` | A clip (MP4, GIF, a sheet of 24 frames) of the video around a time of the log |
| `tools/debug/exe_diff.py` | What changed between two builds of the game, and which of the mod's offsets are in it |
| `tools/debug/selftest.py` | Checks the scripts (no game, dump or video needed) |

Run the scripts with `python -I` from the repository's folder. They need Python 3.10 or
newer; `pefile` and `capstone` for `--exe`/`--asi` and `exe_diff.py` (and `numpy` for
`exe_diff.py`), and `ffmpeg`/`ffprobe` for `clip.py`. None uses the network.

## A debug bout, step by step

1. **Pick a preset** on the launcher's Debug page (or tick the switches one by one), then
   **Save** or **Play**. A preset sets the whole list: its switches on, the rest off.

   | Preset | Switches | For |
   |---|---|---|
   | Combat bout | `hit_log`, `melee_tags`, `pair_trace`, `plan_probe`, `wave_trace`, `combat_trace`, `miss_mark`, `enemy_census`, `sync_marks` | Hits and misses, the enemies' guards and plans, the directors' waves |
   | AI bout | `wave_trace`, `pair_trace`, `plan_probe`, `enemy_census`, `sync_marks` | What the enemies are told and do: waves, plans, pairs, who is near |
   | Body bout | `record_states`, `combat_trace`, `jin_states`, `pose_trace`, `sync_marks` | Who has Jin's body, his states, the pose's latency |
   | All debug off | none | A player's setup |

   `pose_latency.txt` is not in the Body bout: it is a delay to try (frames between the
   camera update and its Present), not a log, and empty it is 0. `pose_trace.txt` is the
   measurement: 20 s of camera updates and presents in `pose_trace.bin`
   (`tools/analyze_pose_trace.py`).

   `plan_probe.txt` writes thousands of lines; leave it out of a long bout unless the plans
   are the question. `standoff_probe.txt`, `audio_probe.txt`, `sound_probe.txt` and `draw_trace.txt` are read
   when the game starts: set them before Play.

2. **Start the recording, then mark its start.** With `sync_marks.txt` on, the mod logs
   every switch file that comes or goes in the game folder. Make `recording.txt` there the
   moment the recording starts (the recording script does it in the same command), and
   delete it when it stops. The log then has `mark: switch recording.txt appeared`, and the
   scripts take that as the video's first frame (`--start auto`). Without it, give a moment
   seen in both, as `--start LOG=VIDEO` (`12:18:23.205=10:45.1`).

3. **Play the bout.** For a combat bout: fight a group, block and parry, let a few attack at
   once, try a finisher. **Press L3 right after any swing that should have hit**
   (`miss_mark.txt`): the mod writes the last 1.5 s of the blade and a verdict. A press
   while riding is not a mark (the reins press L3 too). Not more than one a second.

4. **Keep the log and the video.** Copy `tsushimavr.log` (the game folder; the older starts
   are `tsushimavr.1.log` and on) as `boutNN_log.txt` next to `boutNN.mp4`, and
   `tsushimavr_crash.dmp` if the game crashed.

5. **Read it:**

   ```
   python -I tools/debug/bout_report.py boutNN_log.txt --video boutNN.mp4 -o boutNN.md
   python -I tools/debug/crash_report.py tsushimavr_crash.dmp --exe GhostOfTsushima.exe --asi tsushimavr.asi
   python -I tools/debug/clip.py boutNN.mp4 --at 12:18:23.205 --start auto --log boutNN_log.txt --gif --bright
   python -I tools/debug/compare_bouts.py bout91_log.txt bout92_log.txt --per-minute
   ```

   `--exe` and `--asi` must be the builds that ran (the dump names both, with their
   timestamps; the report says when the one given is another build). The game's builds are
   kept in `build/gamebuilds/`.

## The Debug page

Shown only when `launcher_dev.txt` sits next to `TsushimaVR.exe` (players do not see it).

Every diagnostic the mod reads, off by default, never in the tested settings. Safe mode
sets them aside with the other extras. The list is `DebugSwitches()` in
`src/launcher/LauncherCore.h`; `launcher_selftest` checks that the mod reads each one and
that `tools/uninstall.ps1` removes it.

| Group | Switch | What it logs |
|---|---|---|
| Combat | `hit_log.txt` | Every hit that reaches a person or Jin: its flags and amounts (snapshots in `hit_snaps.bin`) |
| | `melee_tags.txt` | The reaction tags of the game's melee hits, the last foe's tags, and where each holds the other |
| | `pair_trace.txt` | How an enemy's move makes its target guard: move states, plans and pair rows |
| | `plan_probe.txt` | Every plan the game weighs for Jin (X, Y, abilities) with its rows |
| | `combat_trace.txt` | The combat arbiter's decisions (`CombatArbiter`, from the arbiter branch) |
| | `record_states.txt` | Jin and his last foe 20 times a second to `state_snaps.bin`; block points and moves in the log |
| | `gadget_probe.txt` | Jin's quick-fire tool, his ammo counts (and once on and at each load a table of every candidate: the three banks, the getter's, the horse's, his most), every ammo launched near him, and each change of his carried things (type, joint, model data, box; GADGET-RENDER-PLAN.md) |
| | `death_probe.txt` | Enemies dying within 15 m: the killing hit, life states, pose jobs, key joints at 30 Hz (`death_trace.csv`), the dropped weapon's fall; `write 20` raises a still corpse 20 cm for 1 s (docs/RAGDOLL.md) |
| | `corpse_probe.txt` | Dead enemies (deaths within 30 m, `range 60`): why each is still there, at every change and every 5 s (`every 1`), and one line when the game takes the body away: what took it and what changed first. Reads only (docs/CORPSE-LIFETIME.md) |
| | `enemy_weapons.txt` | Dead enemies' weapons (E0): at the death his weapon objects and the game's grip; when each is let go, its type, class, box, place, handle, drop group, parts; then how long it lies (`watch 120`, `every 1`); `pull`: each pull press says whether the force pull would take the nearest one (nothing is taken); `take` (E3): a grip at a dead swordsman's sword (katana, saber, elite sword), or a force pull at it, takes it into the hand: real hits (its share of the katana's), blocks and parries, thrown or dropped with the hand's motion; `turn`, `slide`, `damage` tune its grip and hit (docs/RAGDOLL.md, "Enemy weapons E3"). captures/ENEMY-WEAPONS-RESEARCH-2026-12-07.md |
| | `standoff_probe.txt` | Standoff states, and Y and D-pad up as they go up (read at start) |
| Enemy AI and directors | `wave_trace.txt` | The enemy directors' waves twice a second: each member's role and order |
| | `enemy_census.txt` | Every second: the enemies near Jin (below) |
| | `enemy_scan.txt` | One search of memory for characters near the view (used up; `enemy_scan_<tick>.txt`) |
| Body, hand-overs and IK | `movement_probe.txt` | One CSV line per move solve of Jin's to `movement_probe_<date>.csv` (every one in Mushin's focus and 2 s around it, one in ten elsewhere): the caller, flags, the time step (the game's and the one used), the move request, root motion, his position and velocities, the walk skill, the controller mode, the result; the controller mode's changes in the log ([MUSHIN.md](MUSHIN.md) "The move solve") |
| | `headwear_probe.txt` | Every 2 s, `headwear probe:` lines: the draws at both skips, Jin's draws by pass (the main view, shadows, other), what was hidden, the views he is drawn in; each of his part keys (face, hair, mask, helmet, other; built in or not), its index count, palette group, passes and the binder's calls (moving, pre-skinned); the whole table every 20 s. Read only ([HEADWEAR.md](HEADWEAR.md)) |
| | `tanto_probe.txt` | Every 2 s, Jin's carried things: type, joint, place, box, shared joints (TANTO.md) |
| | `jin_states.txt` | Jin's states as they change: who has his body (below) |
| | `pose_trace.txt` | 20 s of camera updates and presents to `pose_trace.bin` (used up) |
| | `rig_scan.txt` | Searches once a second for camera and rig objects near the head |
| | `bone_parent_probe.txt` | The bone parents of each new pose job |
| Input and markers | `sync_marks.txt` | `mark: N` every second, and each switch file that comes or goes (below) |
| | `miss_mark.txt` | L3 after a swing that should have hit (below) |
| | `input_probe.txt` | `inputprobe:` lines: the game's pad object (PadManager +0x1DDDB30) bits and pressed edges when they change, with the frame and tick; each btnk a move takes (ClearBtnkPressed) and by whom; the sticks' bytes (10 Hz); once a second on change NxInput's main pad, active device, forced mode, the 20 pad slots, XInput, keyboard flag, glyph family, btnk column and mode; the lag (frames, ms) from the mod's press to the game's frame; each new caller that reads NxInput directly (menus that skip the pad manager). Read only (read at start; OPENXR-INPUT-RESEARCH-2026-12-06.md section 5) |
| Rendering, audio and crashes | `draw_trace.txt` | The draw calls of a few frames to `draw_trace_<n>.log`, when the file is saved again in the game (read at start); with barriers, discards, copies and the depth targets' state at each present ([GAME-DEPTH-PLAN.md](GAME-DEPTH-PLAN.md)) |
| | `hud_trace.txt` | L3 writes the HUD split's passes from 3 s before the press to 5 s after it to `hud_trace_<n>.log` (read at start; [FLOATING-UI.md](FLOATING-UI.md)) |
| | `dred.txt` | D3D12's breadcrumbs (DRED), to name the GPU's last commands in a GPU crash |
| | `debug_overlay.txt` | The body's debug lines over the view in the headset |
| | `audio_probe.txt` | The game's audio listener and the sounds around it, once a second (read at start) |
| | `sound_probe.txt` | The game's Wwise events, RTPCs and states within 0.5 s of each slow motion (a perfect parry or dodge), and a summary line: the IDs for `mushin_sound.txt` (read at start; [GAME-SOUND.md](GAME-SOUND.md)) |
| | `combat_fx_probe.txt` | Read only. Each fight flag's rise and each L3: the frames from 1.5 s before to 2.5 s after (time scale, fight flag, census, fader alpha, the floats it follows) to `combat_fx_probe_<n>.log`, and a `combatfx probe: window` line. It also looks through memory for the game's radial blur: the floats that were 0 at rest, rose at the fight's start and were 0 again by +3 s (`combat_fx_probe_found_<n>.log`); the best are followed every frame from then on. Heavy: a short bout only ([COMBAT-ENTRY-FX.md](COMBAT-ENTRY-FX.md)) |
| Fallbacks to old code (these change how it plays) | `camera_legacy.txt` | Not a log: the old camera, as before the eye anchor (no crouch follow, the whole head hidden; [EYE-ANCHOR.md](EYE-ANCHOR.md)), for a ship that cannot wait for a fix |

### The newer probes (`src/debug/DebugTools.cpp`)

They read the game only, from a thread of their own ("TsushimaVR debug probes" in a dump),
and every line is capped per start. The enemies they see come from the directors' waves,
Jin's ring of incoming attacks, his attack target and his pair partner: those in a fight
with him (`MoreAttackers.cpp` hands them the directors).

**`sync_marks.txt`**

```
mark: 0 (sync marks start; 41 switch files now: anchors.txt, ...)
mark: 12 (frame 31544, 71 presented in the last second)
mark: switch recording.txt appeared (after mark 12)
```

The first line lists the switch files of the bout. The frames presented in a second are
the game's own frame rate.

**`enemy_census.txt`**

```
census: 4 enemies (nearest 2.1 m, 2 within 4 m), attacking 2 (told 3/4), incoming at Jin 3 (1 waiting),
        in a pair with Jin 0, downed 0, archers 1; most attacking at once in the last second 3
census:   2A3456 Spearman hp 120/120 guard 50 life 0 move 5 pair -1 role 0 order 4 2.0 m INCOMING ATTACKING
census:   2A3456 gone (dead, too far, or out of the fight)
```

`role` is the wave's (0 attack, 2 wait, 3 shoot); `order` what the wave tells him (3 attack,
4 attacking, 2 close in, 1 hold back, 0 nothing); `move` his move state (comp `+0x500`);
`pair` his pair state (comp `+0x10B0`, -1 none) and `WITH JIN` when Jin is his partner;
`guard` his block points; `life` 0 alive, 2 downed, 3 dead. A row is written when it
changes (the distance in half metres) or every 10 s; the count line when it changes or
every 5 s. "Most attacking at once" is sampled ten times a second.

**`jin_states.txt`**

```
jin: move -1, pair 2 (partner 2A3456), life 0, hp 157/200, action 1769, on foot moving at 0.4 m/s,
     target 2A3456, incoming 2; HELD in the pair of 2A3456 (Shieldman, pair state 2): the game moves him
```

A line when his move, pair, partner, life, horse, or the enemy whose pair holds him
changes. "HELD in the pair of" is what hands his body to the game (`fake_guard.txt`'s
pairs, commit 062bbb0). For a fight on the horse: `ON THE HORSE ... riding at N m/s`.

**`miss_mark.txt`** (needs the five lines in `RealHit.cpp`, below)

```
miss mark 3: L3 at 12:34:56.789; the last 1.5 s: 92 blade images, 1 swing(s) (41 to 41), 14 with rays,
             0 hit(s); fastest tip 1450 cm/s 0.42 s before; nearest enemy 1.9 m (2A3456 Spearman) 0.40 s before
miss mark 3:   -0.42 s swing 41 tip 1450 cm/s, run 0, tip (x y z) hilt (x y z), nearest 1.9 m, 6 rays, nothing
miss mark 3: verdict: the blade never came near an enemy: the nearest was 1.9 m from the tip ...
```

The image lines are each swing's start, every image with a hit or a refusal, the fastest
and the nearest, and one in 150 ms of the rest. The nearest enemy is measured flat, from
the tip to his feet. The verdicts:

| Verdict | Means |
|---|---|
| no swing images | `real_hits.txt` off, no katana in his hand, or `RealHit.cpp` does not feed the ring yet |
| a hit WAS made | there was a hit in the window: look at it in the log (blocked, no damage?) |
| a hit was REFUSED: *why* | the blade met him, and the rule named refused it (only a flick, Jin guarded just now, no health, an ally (his side is Jin's), ...) |
| no swing started | the tip never reached 300 cm/s |
| cast no rays | the swing was spent, or the blade jumped |
| no enemy was known near | none in the census or the world's list (AllFoesNear, since bout 160): nobody living within 20 m |
| never came near an enemy | the tip was more than 1.5 m (flat) from every enemy |
| the tip was at most N cm/s | near enough, too slow for a cut (550 cm/s where it meets) |
| its rays met nothing | near and fast: a ray or body-part miss, the one to look at in the video |

`bout_report.py` lists each mark with the refusals and guard lines of its 1.5 s.

Since bout 160 (fix/beach) the nearest enemy also comes from the world's list
(`AllFoesNear`, every living hostile person the game put in the world within 20 m, aware of
Jin or not), so a scripted Mongol fighting the samurai counts. The same list feeds RealHit's
target ring (`g_foes`: the swing's aim and the fake attack's tell, the nearest 8 within 9 m
every 300 ms), and `AlliesNear` (the same list, Jin's side) feeds the horde's count
(INTRO-HORDE.md).

Reading the bout-160 refusals:

- **no health**: the blade met a Mongol already at 0 health, still standing in his death move
  (19:54:46: CB5000 went to 0.00 at 19:54:44.385, cut again at 45.06 to 45.15; the nearest
  living enemy was 4.6 to 4.9 m away). The refusal is right; no hit was lost to it.
- **Jin guarded just now, against him**: a block by the blade alone (`block: no LB in time,
  so the mod meets it` at 19:55:02.089), then the counter-cut 200 to 350 ms later (1,029 and
  1,066 cm/s) was refused for the whole 600 ms. Now a guard with the blade (Met, Landed) keeps
  him off only `swing::kPhysicalNoHitMs` (150 ms), then a clearly meant cut (1,000 cm/s)
  lands; a parry keeps the whole 600 ms. And the mod's own LB for a plain block (often 600 ms
  before the attack lands) is no guard of the player's for `Meant` (`GuardFoes::OnlyBlocks`).

#### The lines `RealHit.cpp` needs (they come with the combat arbiter's merge)

`miss_mark.txt` is fed by `realhit::Update`. With `#include "debug/DebugTools.h"` at the top:

1. In `Why()`, first line: `debugtools::SwingRefused(why, target);`
2. In `Meet()`, in the "only a flick/poke" branch, before `return false;`:
   `debugtools::SwingRefused(g_swing.thrust() ? "only a poke" : "only a flick", target);`
3. In `Update()`, after the stereo-pair `return` (`if (g_lastKnown && most < 0.001f)`) and before
   the ray test: `debugtools::SwingImage(world[0], world[swing::kPoints - 1], g_swing.speed(swing::kPoints - 1), g_swing.active(), g_swing.spent(), g_swing.number(), g_run);`
4. After the `for` loop over the rays: `debugtools::SwingRays(count, hit);`

Each returns at once while `miss_mark.txt` is off.

### Not on the Debug page

- **Development switches** (`DevSwitches()` in `LauncherCore.h`): experiments and knobs that
  change how the game plays: the `camera_*`, `stereo_ipd`/`stereo_toe`, `proj_*`, `first_person*`
  and `proxy_*` files, `react_*`, `pair_react`, `aim_target`, `guard_break`, `guard_react`,
  `guard_window_block`, `hit_kind`, `hit_tag`, `parry_timing`, `parry_swing`,
  `ragdoll` (enemies' deaths as a ragdoll, docs/RAGDOLL.md phase B3: `probe` simulates and logs,
  `on` writes the corpse's pose; off without it),
  `pole_parry` (a pole's thrust: a still blade across its line is a soft parry, a small flick
  into the shaft a perfect one, LB at contact; `src/game/PoleParry.h`), `dodge_counter`
  (after a perfect dodge a swing at an enemy within 5 m asks the dash strike at once; on
  without it, `off`, `speed`, `reach`, `cone`, `slash_key`, `thrust_key`;
  `src/game/DodgeCounter.h`), `pose_latency`,
  `pose_test`, `body_test`, `body_yaw`, `neck_offset`, `ride_camera`, `ride_steer`,
  `horse_call`, `horse_gaze_steer`, `riding_hide`, `no_horse_*`, `no_pair_hold`, `no_square`,
  `no_thatch_hide`, `no_move_view`, `auto_center`, `bow_grips`, `cutscene_hold`,
  `cutscene_skip` (and the mark `cutscene_skip_muted` it leaves while a skip mutes the game;
  [CUTSCENE-SKIP.md](CUTSCENE-SKIP.md)), `dxbc_shaders`,
  `headwear` (parts of Jin's head out of the view only by hand: `face`, `all`, `kind`, own
  keys; [HEADWEAR.md](HEADWEAR.md)),
  `enemy_guards`, `enemy_defend` (real hits count toward enemies defending, on without it;
  [ENEMY-DEFEND.md](ENEMY-DEFEND.md)), `finisher_old_feel`, `focus_game`, `hand_mount*`, `legacy_camera_hooks`,
  `recenter`, `training_mode`, `unsupported_build`, `view_patch`, `no_driver_stack_fix`
  (the NVIDIA driver's threads keep the 64 KB stacks it asks for;
  `src/platform/DriverStack.h`), `no_steady_render` (steady render off even with
  `steady_render.txt`; [STEADY-RENDER.md](STEADY-RENDER.md)), `native_stereo` (since
  2026-12-09 a setting on the launcher's Picture page, "Both eyes in each frame (early test, not
  true native stereo yet)"; off with no file, and 0.2 renders with alternate eyes: `on` renders
  both eyes in one tick but makes leaf shadows flicker; read at
  start; [NATIVE-STEREO.md](NATIVE-STEREO.md); `native_stereo_try` is written by the mod, its
  crash guard for `on`'s first stretch, and `native_stereo_failed` says why `on` failed (the game
  closed; `on fallback` keeps playing in AER), shown once by the launcher),
  `mushin_wind` (Mushin's gust of the game's wind and the breath; on without it, `off` or its
  words; [MUSHIN.md](MUSHIN.md) "The wind"), `mushin_layers` (what keeps real time in Mushin's
  focus, `<layer> slow|real` lines; the defaults without it; [MUSHIN.md](MUSHIN.md) "Layers").
  `infinite_resolve` (Jin's Resolve stays at its maximum: the heal, the revive, the Ghost
  weapons and techniques and Mushin spend none; off without the file, its text not read, read
  twice a second. The game's Resolve setter `+0x8FB680` is hooked at its store `+0x8FB6AD` at
  the start, file or not, if the bytes match, and it logs Jin's changes either way:
  `resolve: Jin's Resolve a -> b of most (reason ...)`, and while on `resolve: infinite
  Resolve: kept at ...` and `... topped up ...`; [RE-NOTES.md](RE-NOTES.md) "Jin's Resolve").
  The rest of the switches added on 2026-12-06 are in the table below. `launcher_selftest` fails
  if the mod reads a switch that is in none of the three lists (settings, Debug, development).
- **Recording switches**, for videos of the game's window: the development switches
  `eye_tag.txt` (a 16 px square in the top left corner says which eye each image is, black
  left and white right, to cut an AER recording per eye) and `controller_overlay.txt` (a
  Touch controller in each lower corner with what the player presses filled in, the thumb
  rest too; [CONTROLLER-OVERLAY.md](CONTROLLER-OVERLAY.md)), and the setting
  `window_sparks.txt` (the sparks and gadget meshes in the window too). All three draw only
  in the window, after the image was copied for the headset. Read once a second; off
  without the file. For the headset's own view (the glows, jutsu, HUD, menus and lobby the
  window never shows), the development switch `xr_capture.txt` streams one eye to a pipe for
  `tools/rec_xr.ps1` ([XR-CAPTURE.md](XR-CAPTURE.md)).
- **Triggers** for the tools: `scan.trigger` (one memory scan), `hw.trigger`, `hw.stop` and
  `guard.trigger` (hardware and page-guard watches, [HW-WATCH.md](HW-WATCH.md)). They hold
  addresses, so they are made by the tools, not the launcher.
- `combat_records.txt`, `block_records.txt` and `pad_cmd.txt` are still removed by the
  uninstaller, but no code reads them any more.

### New switches (2026-12-06)

Each is a file in the game folder, read while the game runs unless it says otherwise, and
removed by `tools/uninstall.ps1`. "Dev" is the launcher's development list, "Combat" its Combat
tab; "Debug" the Debug page. **Tested** says whether the headset has seen it.

| File | List | Default (no file) | What it does | Tested |
|---|---|---|---|---|
| `skip_splash.txt` | Dev | **On**: the boot movie is skipped | `off` plays the splash again (safe mode plays it too). `flashbacks` plays the two short flashback movies again (the first kill from above, the first poison), which are stopped as they start; the log names every movie (`movie:`). Each boot's states are logged with the seconds since the launch ([MAIN-MENU.md](MAIN-MENU.md) "Straight to the title") | Yes (PR #49) |
| `main_menu.txt` | Dev | Off (shipped `vr on` since 2026-12-09) | The title menu cut down to Start, Load Game and Quit Game, with Options in the corner, and the cursor skip; `probe`, `skip` and rule lines ([MAIN-MENU.md](MAIN-MENU.md)) | Yes (bouts 193 to 198) |
| `auto_continue.txt` | Dev | Off | Loads the newest save from the title by itself, through the game's own load; `delay`, `presses` | Yes (bout 191) |
| `title_background.txt` | Dev | Off: the game's own title (the katana in the grass) | `legends` draws the title in the Legends red in the headset; empty or `game` is the game's. With `no_title_grade_pipeline.txt` the grade's pipeline is not made ([MAIN-MENU.md](MAIN-MENU.md) "The Legends background") | Not yet |
| `quiver_mesh.txt` | Combat | **On** | Jin's quiver moved onto the grab spot, the mod's arrows in its mouth as many as he has (at most 6); none left, a grip takes nothing. `off 1`, `move 0`, `mouth <cm>`, `arrows <n>`, `lift <cm>` ([LAUNCHER-SETTINGS.md](LAUNCHER-SETTINGS.md)) | Not yet |
| `gadget_probe.txt` | Debug | Off | Logs only: Jin's quick-fire tool, his ammo counts, and once on and at each load a table of every count candidate for craft items 0 to 18 | - |
| `enemy_defend.txt` | Dev | **On** | Real hits count toward enemies defending (after at most 2), with the second fix's tag, context-0 raise and react-mode fallback; `off`, `game`, or 1 to 9 (the hits); `defend:` log lines ([ENEMY-DEFEND.md](ENEMY-DEFEND.md)) | First fix inert (bout 206); the second not yet |
| `mushin.txt` (new words) | Combat | On in the tested settings | `toggle` (the default: a kick on, the next off) or `timer` (the old timed focus); `strike dive` (the default) or `strike x`; `dive key <hex>` ([MUSHIN.md](MUSHIN.md) "Settings") | The toggle yes; the dive refused by the game (falls back to X) |
| `mushin_wind.txt` | Dev | **On** | The focus's gust of the game's wind along Jin's gaze: `off`, `speed`, `least`, `gust`, `rise`, `hold` (`hold fixed` for the old 4 s), `ease`, `swirl` (the wind turning round Jin), `breath <hex>` and `leaves <hex>` (off until an effect ID is known), `mouth`, `radius`, `ring` ([MUSHIN.md](MUSHIN.md) "The wind") | The gust ran (bout 206) |
| `mushin_layers.txt` | Dev | The defaults: `jin`, `wind` and `leaves` real, the rest slowed | `<layer> slow\|real` lines for `jin`, `wind`, `leaves`, `particles`, `cloth`, `weather`, `audio`, `enemies`, `projectiles`; `momentum <cap> <seconds>` (x1.8 over 3 s; `momentum 0` off); `dash lift <cm>` (5; 0 to 30, `0` the game's height); `solve off` (Jin's moves on his own clock in the move solve, on by default: off, the old stretch after the collision) ([MUSHIN.md](MUSHIN.md) "Layers", "The move solve") | The wind's layer yes (bout 209); the rest not yet |
| `infinite_resolve.txt` | Dev | Off | Jin's Resolve stays at its maximum (above); Mushin and Kage-Kubi spend none while it is on | On in bout 213, not confirmed |
| `vr_input.txt` | Dev | The game's own pad object (PadInject, no driver; from 2026-12-15) | The VR controllers go into the game's own pad object (bits ORed at its edge step +0x53EE90, sticks at +0x53E790, triggers), merged with a real pad, frame-exact presses, the game kept in gamepad mode while they are live, no virtual pad (`direct`, the old word, is now the default); `vigem` (or `vigem on`): the legacy virtual pad through ViGEmBus instead (`vigem off` or no word: the game's own pad); the virtual pad only if the game's pad object is not found at all, never as a fallback for a stall (logged `input path: PadInject STALLED`, [xr/InputPath.h](../src/xr/InputPath.h)); with no pad device the player the mod keeps in gamepad mode stays connected (NxInput's IsPlayerConnected wrapped); a line every 10 s, `input path: live ...; presses in the last 10 s: direct N, PadInject N, ViGEm N; the game's pad steps so far N, stick steps N, sticks that reached it L x y R x y`; `ignore_blocked`: press even while NxInput says input is blocked. The right stick click's crouch always goes the direct way ([xr/PadInject.h](../src/xr/PadInject.h)). `horse_call_direct`, `heal_direct`, `assassinate_direct` `on`/`off` (on with no word, shipped on): the horse call, the gourd's heal and the mod's assassination are asked of the game by key, the old button only if it says no; `finisher_direct`, `counter_direct`, `dodge_counter_direct`, `execution_direct`, `end_suffering_direct`, `mushin_x_direct`, `heavy_direct` (the same, shipped on): the mod's own X and Y for the game's moves (the finisher, the counters, the X after a refused dive) are asked at the enemy by key, the X or Y only if it says no; the finisher's and execution's keys are learned from the game's plan for the first X ([game/DirectAsk.h](../src/game/DirectAsk.h)); `block_direct` (the same, shipped on): the game's guard for the mod's physical block, parry and deflect is asked of the katana by key and held by the mod, LB only if it says no or until its key is learned from the game's plan for the first LB ([game/DirectBlock.h](../src/game/DirectBlock.h)) | Not yet |
| `kage_kubi.txt` | Dev | Off (work in progress; the file, even empty, turns it on) | Kage-Kubi with the tanto and a tap of the right stick click: `off`, `range`, `cooldown`, `cost`, `fade`, `pair stab\|assassinate\|finisher\|heavy` (stab), `smoke`, `smoke cost`, `smoke time`, `smoke radius`, `smoke at target\|start\|both` (target), `smoke way spawn\|throw` (spawn), `smoke fuse`, `chain`, `head key`, `head row` ([KAGE-KUBI.md](KAGE-KUBI.md) "Settings") | Bout 213 (janky); the rework not yet |
| `iai.txt` | Dev | **On** | The Iai Flash: a draw that leaves the scabbard fast and across the draw line asks the game's perfect-parry counter at the enemy in reach. `off`, `speed` (cm/s, 800), `across` (deg, 30), `reach` (m, 2; 1 to 3), `cooldown` (s, 6), `cost` (Resolve, 0), `key` (hex, C35806AF769BB7FF), `kill`, `fallback own\|none` (own), `damage` (the fallback hit, 4), `probe`; the old `dash`, `hitch`, `slow`, `perfect`, `aim`, `strong`, `nodash` are ignored ([IAI-FLASH.md](IAI-FLASH.md)) | Not yet |
| `occupation_dump.txt` | Dev | Off | Read only: once per load (and Ctrl+F9, or L3+R3 held 1 s) every map location, nav painting and roster to `occupation_dump_N.log` and `.csv` in the game folder; `tools/occupation_diff.py` diffs two ([CRUNCH-OCCUPATION-RESEARCH.md](CRUNCH-OCCUPATION-RESEARCH.md) "Built") | Run: 638 locations, 308 with occupation missions |
| `crunch_occupy.txt` | Dev | Off | On each load, every location's Occupied-kind mission that is Unavailable or Locked is requested Available (the whole map under Mongol control); `dry`, `all` (risky), `shared`, `only`, `skip`, `kinds`, `delay` | Not run yet |
| `ki_levels.txt` | Dev | Off (a prototype: nothing without the word `on`) | Ki levels: the onryō's level from the worn gear's Ki, each enemy's from his place on the island, his class and the held place he stands in; a plain strike's damage and his hits on you scaled by the delta (perfect play ignores it); Ki sense's up, down or even mark over each enemy within 30 m while the focused hearing is held. `on`, `scale off`, `sense focus\|always\|off`, `sense_radius`, `bare`, `cap`, `hara`, `band`, `borders`, `class`, `fort`, `fortress`, `fort_radius`, `khan`, `jitter`, `even`, `dealt`, `dealt_down`, `taken`, `taken_down`, `opening` ([KI-LEVELS.md](KI-LEVELS.md)); `ki levels: ...` lines | Not run yet |
| `unlock_fast_travel.txt` | Dev | Off | Every location the game allows fast travel to is shown discovered on the map for the session, at runtime only: the save's task graph is handed the real values and the save folder is backed up first ([FAST-TRAVEL-UNLOCK.md](FAST-TRAVEL-UNLOCK.md)); `dry`, `kinds <Kind...>`, `skip <Kind...>`, `off`; a `fast travel: shown ...` line per location | Not run yet |
| `title_scene.txt` | Dev | Off | Legends' real menu scene behind the Ghost title: `probe` logs every warp request, world load and warp state path (with the world-mode byte, the fade's alpha and the skippable-scene slot); `legends` sends the title's warp to the island with Legends' menu mission; `mission` adds the mission to `ghost_title`; `flags`, `tries`, `bounce` ([MAIN-MENU.md](MAIN-MENU.md) "The Legends scene behind the title") | Not yet |
| `systemic_dump.txt` | Dev | Off | Read only (Big Crunch 0.2): once per load (and Ctrl+F10, or L3+R3 held 1 s) the systemic manager's pools, entries, proxies and live encounters, the roads and spawn sites near Jin, the director's classes near him and every task with its graph and running state to `systemic_dump_N.log` and `systemic_tasks_N.csv`; a light log of the manager's states and every spawn; `off`, `no_tasks`, `no_light`, `radius <m>` ([BIG-CRUNCH-0.2.md](BIG-CRUNCH-0.2.md) "Built: the systemic probe and Jin's buffs") | Not yet |
| `game_menu.txt` | Dev | Off | Read only: `probe` logs the game's 88 screens as they open and close, the menus' active state, the pause counts, the focus, the lit tab and Options page and every lit row with its texts; Ctrl+F10 writes `game_menu_dump_N.log` (every open screen's tree); `every <ms>`, `nodes <n>`, `text 0`, `hud` ([GAME-MENU.md](GAME-MENU.md)) | Not yet |
| `jin_buffs.txt` | Dev | Off | Jin only: `damage_taken <f>`, `guard_taken <f>` (the damage step's join +0x854533), `resolve_gain <f>` (+0x8E2A41), `stat <id or name> x\|+\|= <v>` (the stat getter +0x8EB23E), `log`, `off`; read live, hooked the first time the file is there | Not yet |
| `legends_enemies.txt` | Dev | Off | Legends enemies in normal fights: the game's enemies swapped to their Oni archetypes through SetArchetype +0x69DE50, and back on the killing blow or when the file goes; `chance <0..1>`, `only <archetype>`, `probe`, `off` ([LEGENDS-ENEMIES.md](LEGENDS-ENEMIES.md)) | Not yet |
| `no_hud_tint_guard.txt` | Dev | **On**: the hit tint guard (2026-12-07) | Read at start: turns off the guard that keeps a coloured tint the game draws in its UI pass (the low-health vignette after a hit) off the HUD's quads ([FLOATING-UI.md](FLOATING-UI.md) "Jin hurt: the red kept off the HUD") | Not yet |
| `no_title_grade_pipeline.txt` | - | Off | The title grade's pipeline is not made (as the other overlays' `no_*_pipeline.txt`) | - |
| `boot_menu.txt` | - | - | Retired 2026-12-07: ignored (the mod logs it) | - |

Since 2026-12-09 several of these ship on in the mod's own defaults (`src/core/ShippedDefaults.h`):
`main_menu.txt` as `vr on` (the VR main menu), `legends_enemies.txt` (the Oni looks on the mod's
Oni only), `hand_signs.txt`, `ghost_host.txt`, `debug_panel.txt` and more.

### New switches (2026-12-09, 0.2)

Development switches (`DevSwitches()`) that change play; what each ships with and its words are
in [STATUS.md](STATUS.md), "Live settings". Their logs and probes:

| File | Default | Probe or log |
|---|---|---|
| `story.txt` | Off | `probe`: every task's state change once a second (`story_probe_N.log`, `story_tasks_N.csv`); `voices`: each voice line the game loads, once ([STORY-STAMP.md](STORY-STAMP.md), [OWN-STORY.md](OWN-STORY.md)) |
| `battlefield.txt` | Shipped (`dead_spacing 30 dead_cap 16`) | `probe`: the dead pools and the objects near Jin, read only, in VR and flat (`battlefield_probe_N.log`; [BATTLEFIELD-DEAD.md](BATTLEFIELD-DEAD.md)) |
| `tutorials.txt`, `progression.txt` | Shipped `off` | `probe` logs the game's tutorial pop-ups / progression cards instead of acting |
| `prompt_stop.txt` | On with no file | `probe`: a prompt's time stop logged only ([ITEMS-AND-INVENTORY.md](ITEMS-AND-INVENTORY.md)) |
| `equipment.txt` | Shipped `on` | `probe`: the record logged, nothing applied ([EQUIPMENT-PERSISTENCE.md](EQUIPMENT-PERSISTENCE.md)) |
| `head_view.txt` | Shipped `on` | `probe` ([HEAD-SHADOW-PLAN.md](HEAD-SHADOW-PLAN.md)); `bow off` leaves the bow on the back in the view ([HEADWEAR.md](HEADWEAR.md) 8) |
| `menu_button.txt` | Shipped `vr`, `pause on`, `screen on` | the in-game menu's state in the log ([VR-MAIN-MENU.md](VR-MAIN-MENU.md)) |
| `flat_ff.txt` | `auto` with an empty file; read only with `flat_mode.txt` | the flat cutscene fast-forward (`flat_ff_selftest`) |
| `place.txt` | Off | `x y z [yaw]` moves Jin there once each time the text changes ([PLACE-JIN.md](PLACE-JIN.md)) |
| `perf_meter.txt` | Measures with no file; the word `off` stops it | perf/game-thread (2026-12-14): the mod's own time on the game's thread. Every 10 s one `perf: 10 s:` line: the ticks and ms a tick, the mod's total per tick (first half and native stereo's second render apart), the other threads' total, the meter's own cost, and the top 15 by their own ms a tick (calls a tick, worst ms). Slots: each feature row's `image`/`blend`/`body` hook, the hub's steps (`hub: ...`), Jin's pose steps (`pose: ...`), the mod's mid hooks (`<file>: <hook>`), the mod's ray casts, log lines, the heap tripwire's checks (`src/core/PerfMeter.h`, `perf_meter_selftest`). `off` also stops the frame-time meter (`frame time:` lines: the GPU's time on the mod's own lists, each thread's busy share); `lists` adds one pair every 10 s with the GPU's clock between the game's command lists ([FRAME-TIME.md](FRAME-TIME.md), `src/core/FrameTime.h`, `frame_time_selftest`) |
| `eye_redraw.txt` | The eyes are drawn when their picture changed, with no file | `always`: drawn every headset frame, as before 2026-12-28 (an A/B, live; `xr eyes: 10 s:`, [FRAME-TIME.md](FRAME-TIME.md), `src/xr/EyeRedraw.h`) |
| `xr_preview.txt` | Off; read at start | Both eyes read back every 45 drawn frames into `%TEMP%\tsushimavr\xr_preview.bmp`, and the `eye diff` line ([XR-PIPELINE.md](XR-PIPELINE.md)); it costs the GPU 62 MB each time |

**Recordings (2026-12-06):** the bout recordings now take the sound of every audio device, so
the game's sound is there whichever device it plays to (the session's recording setup;
`tools/record_game_audio.py` in the repository still records one device, WASAPI loopback).

**Only the game's sound (2026-12-06, after bout 220):** loopback of a device takes everything
the PC plays, so the owner's music got into bout 220 and the clip could not be posted. Record
bouts with `process_audio.exe` instead (built by CMake from `tools/process_audio/ProcessAudio.cpp`
into `build/bin`), which takes only the game's process tree, through Windows' process loopback
(Windows 10 build 20348+ / Windows 11), on whichever device the game plays to:

    build/bin/process_audio.exe --process GhostOfTsushima.exe --out bout221_game.wav
    python tools/record_game_audio.py bout221_game.wav --process GhostOfTsushima.exe   (the same)

It waits for the game to start, writes 48 kHz 16-bit stereo, and writes `OUT.start` as before
(the epoch of the first sample, `%.6f`). The silences are filled by the wall clock and each
packet goes where its timestamp says, so the WAV's length is the time recorded and it lines up
with the video. The header is rewritten every second (a crash leaves a playable file). It stops
on `OUT.stop`, when the game exits, or on Ctrl+C; `--pid N` instead of `--process`, `--verbose`
logs each gap placed. Tested without the game: a PowerShell playing a sound while another played
Alarm01 got only its own sound (Alarm01's match 0.003, the other's 0.815), sounds 28 to 38 ms
after the call that played them, and the length within 16 ms of the wall clock over 20 s (also
with every packet thrown away, `--test-drop-packets`).

## What the reports say

**`bout_report.py`** (Markdown, one page):

- **Crashes**: the exception, each stack frame named (with `--exe`: its function's start;
  then a name from `Signatures.h`, the port table, the comments in `src/` or `RE-NOTES.md`,
  or the nearest known name below), the registers, and the last lines before it.
- **Swings, hits and misses**: the swings (the highest swing number), real hits and their
  speed, why a blade that met someone did not hit, L3 presses and miss marks.
- **The enemies' answers**: fake attacks and their outcomes, paired reactions started.
- **Hand-overs of Jin's body**: each `finisher: START`/`END` span (finishers, counters, and
  the pairs that hold him), rolls, and how the game's moves ended. The pace in hand-overs:
  the seconds with more stretched steps than free ones (the game's own steps stretched, as in
  bouts 95 and 96), and the steps a pair moved him in, left as the game's (`CombatPace.h`).
- **Guards, blocks and parries**: each kind of block and parry; how long before the blades
  met LB went down (in the attack's window, or before it); for VR swings, what the game
  chose (Damage, Blocked, ...) with the enemy's guard window open or closed; and the blade
  meeting an open guard: the deflect started, or no pair planned, with the katana's current
  ability the evaluator saw (bouts 95 to 98: refused every time it was not the combat stance
  `B268C4A0500EBF05`). **Evades**: asked, evaded, did not, and why not.
- **Attackers at once**: from `wave_trace.txt` (members told 3 or 4, all directors
  together), from the census, and the most in each 10 s. After a VR hit on an enemy, whether
  another enemy's attack at Jin started within 3 s (the owner's group flow: the hit one
  guards, a buddy attacks), and the time between enemy attacks at Jin.
- **Arrows at Jin**: how many, hit, missed or deflected, the time between them, how many
  flew at once.
- **Deaths, drops, bow and gadgets, frame rate, buttons**, and each kind of "NOT ready",
  "not as expected" or "FAILED" line once.

With `--video`, each time also has the video's time `(v MM:SS.s)` for `clip.py`.

**`crash_report.py`**: the exception and the faulting module and offset, named; the
faulting thread's name and the values on its stack that point into modules (candidate
return addresses, from its stack pointer up); the threads with the mod on their stack;
the GPU drivers, overlays, XR runtimes, Streamline, the ASI loader and their versions; how
long the process had run. (A tester's stack overflow in `nvgpucomp64.dll` a few seconds
after the start was NVIDIA's shader compiler on the mod's DXBC shaders: the mod now hands
the driver DXIL, and `dxbc_shaders.txt` brings DXBC back.)

**`clip.py`**: `<name>.mp4` (1920 wide, under 9.5 MB for Discord), with `--gif` a GIF (640
wide, the highest frame rate that fits), and `<name>-sheet.png`, 24 frames with the moment
boxed in red, for a quick look. `--bright` is the curve of the clips of 2026-12-03. It also
counts the frames the recording repeated (a stutter in the recording, not the game).

**`compare_bouts.py`**: a table, a column a bout; `--per-minute` for bouts of different
lengths.

**`exe_diff.py`** (after a game update): the regions of code that changed or are new, named
by their text, the places where code moved, and the mod's known offsets in changed code (run
it with the build the mod supports as the old one). `--detail OLD:NEW` diffs two functions.
Then `tools/port_offsets.py` maps the offsets ([SIGNATURES.md](SIGNATURES.md)).
