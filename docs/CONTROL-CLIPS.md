# Control clips

The launcher's Controls page shows each control as a card: a short looping clip of the action on top, the name and the gesture under it (the owner, 2026-12-04: "Draw sword, and above it the GIF of drawing the sword"). This is the list of every control, its clip file and what to record, so that the missing ones can be recorded in one session. The names are `clip` in `src/launcher/ControlsTable.h` (checked by `controls_guide_selftest`); a control without a clip (`-`) or whose clip is not there yet shows the recordings' controller overlay in its place (both controllers, L and R, the parts it uses lit: `src/launcher/ControlArt.h`), or a figure for a motion of the body; a card with a clip shows the overlay under the clip.

## Recording

1. Put `eye_tag.txt` (and `window_sparks.txt`) in the game folder before starting the game: each window image gets a 16 px square in its top left corner, black for the left eye and white for the right.
2. Record the desktop at 60 fps (ffmpeg ddagrab, `framerate=60`, h264_amf `-b:v 30M`) and note the time it started. Press L3 before each take: the log's "miss mark N: L3 at" lines give the times.
3. One take per clip, 2 to 4 seconds of the action itself, framed so the hands and the thing they act on are in the middle; free-roam, in daylight if possible. Several controls can be one take (draw, then two hands, then sheathe): cut each from it.
4. Write each clip's line in `tools/control_clips.txt` (`clipname src.mp4 start dur`) from the L3 marks, then cut them all:

   ```
   python tools/cut_control_clip.py --batch tools/control_clips.txt
   ```

   One clip: `python tools/cut_control_clip.py SRC.mp4 START DUR build/clips_controls/draw-sword.gif`. The tool keeps the right eye only, by the tag (every other frame, no blending), at 15 fps and about 240 px wide, looping, under about 400 KB; `--selftest` checks it on a fake recording.
5. Look at them: start `build\bin\TsushimaVR.exe --page 7` (it finds `build\clips_controls` next to `build\bin`).

## Refreshing the clips after a test session

Every test bout is recorded (`boutN.mp4` with eye_tag.txt, `boutN_start.txt`, `boutN_log.txt`) and the controller overlay is drawn in its corners, so the session's own takes can fill the cards without a separate recording:

```
python tools/auto_control_clips.py build\housekeeping\build\launcher\build\clips 160-167 --dry-run
python tools/auto_control_clips.py build\housekeeping\build\launcher\build\clips 160-167
```

1. It reads each bout's log for the actions it knows (draw and sheathe from the `draw:` states, `Mushin: BEGINS` then `STRIKE`, `tanto: TAKEN` then `FREE`, `wipe: STARTED` then `FINISHED`, `block: an attack ... : block`, `real hit: swing` (cut, thrust, two hands), `finisher: START`, `climb: START` off the horse, `horse: ... thumb on the rest at the mouth`, the `reins: NOW ...` steering, `horse: WALKING`, on foot after riding, `bow: RG took an arrow`, `ReticleBow ... OPENED`, `gadgets: RG took the ...`, `vr menu: OPEN ... (prayer clap)`, `skip: A held ... skipping`, `standoff: START`), each with its clip name, a pre-roll and a length (`scan` in the tool).
2. A log time becomes a video offset: the log's local time minus `datetime.fromtimestamp(boutN_start.txt)`.
3. Per clip it takes the cleanest take (the strike followed, the tanto came free, ...), then the later bout, then the later time; a take with no eye tag is passed over.
4. It cuts `build\clips_controls\<clip>.gif` and `<clip>.mp4` with cut_control_clip.py's one-eye cut, and keeps a clip that is there unless `--force` (delete one clip's .gif to redo only that one).
5. `build\clips_controls\REPORT.md` lists what was cut (bout, log time, video offset) and every card still without a clip with what to record: the next session's list.

Then look at every new clip before it ships (a log event is not always a good picture: the right moment, but the hands may be out of view), and look at the page as a player would: `TsushimaVR.exe --page 7 --controls-tab N --no-update-check` in a fake game folder (an empty `GhostOfTsushima.exe`, the clips in `TsushimaVR\clips\`). `draw-tanto`, `motion-guide` and `skip-cutscene` have their cards now (Draw tanto, Motion guide, Skip cutscene). `--selftest` checks the log rules and the time conversion.

## Where they go

- **Development**: `build\clips_controls\<clip>.gif` (not committed: clips are game footage; the owner approves each one first).
- **Release**: `tools/dev_release.ps1` puts `build\clips_controls\*.gif`, when there are any, into the zip at `TsushimaVR\clips\`, beside `TsushimaVR.exe` in the game folder; the uninstall script removes that folder.
- **The launcher** looks in `TsushimaVR\clips\` beside itself, then in the game folder's `TsushimaVR\clips\`, then in `..\clips_controls\` (`ControlClips.h` `ClipFolders`). It decodes a clip only when its card is first shown, plays only the shown tab's clips on one timer, and frees them when the tab changes or the page is left.

## The list

### Basics

| Control | Gesture | Clip | What to record |
|---|---|---|---|
| Move | Left stick, where you look | `move.gif` | Push the left stick and walk Jin down a path while looking ahead; 3 s. |
| Walk | Step in your room | `walk.gif` | Take two or three real steps in the room; Jin steps with you. |
| Turn | Right stick | `turn.gif` | Smooth turn with the right stick, the view sweeping round; 2 s. |
| Look | Turn your head | `look.gif` | Turn your head left and right over a view; the body stays. |
| Run | Press left stick in | `run.gif` | Click the left stick while moving: Jin breaks into a run. |
| Jump, climb | A button | `jump-climb.gif` | Press A at a ledge or wall: Jin jumps and climbs. |
| Interact | Y button | `interact.gif` | Press Y at a door or item: Jin opens or picks it up. |
| Crouch | Crouch, or tap right stick in | `crouch.gif` | Crouch for real: Jin's body lowers with you (a tap of the right stick click toggles the game's crouch too). |
| D-pad | Hold right stick in, tilt left | - | No clip: the controller drawing shows the button. |

### Comfort

| Control | Gesture | Clip | What to record |
|---|---|---|---|
| Recenter | Hold right stick in | `recenter.gif` | Hold the right stick click: the view snaps back in front of Jin. |
| Calibrate | Arms out in a T at start | `calibrate.gif` | At the start prompt, hold the arms out in a T until it is done. |
| Skip calibration | B button | `skip-calibration.gif` | At the start prompt, press B: the prompt goes away. |
| Snap turn | Flick right stick | `snap-turn.gif` | With snap turn on, flick the right stick twice: the view jumps by steps. |
| Calibrate anytime | Hold a T for 3 s | `calibrate-anytime.gif` | Mid-game, hold a T for 3 s: the calibration mark fills. |

### Sword

| Control | Gesture | Clip | What to record |
|---|---|---|---|
| Draw sword | Grip the hilt, pull | `draw-sword.gif` | Right hand to the hilt, grip, pull the katana out and up. |
| Hold scabbard | Left grip on the scabbard | `hold-scabbard.gif` | Left grip on the scabbard at the left hip, lift it a little. |
| Thumb push | Left stick in, at scabbard | `thumb-push.gif` | Left hand on the scabbard, click the left stick: the guard pops out. |
| Mushin | Weapon held, fists at ribs | `mushin.gif` (to record again: the row has no clip since 2026-12-18) | Near enemies, the katana drawn in the right hand, the left a fist, both chambered at the ribs, thumbs on the rests, held a moment: the world slows; a cut dashes the samurai to the nearest enemy. |
| Sheathe | Slide the blade in, let go | `sheathe.gif` | Slide the blade back into the scabbard and let go. |
| Light attack | Swing | `light-attack.gif` | One clean swing into an enemy: the hit lands. |
| Stab | Thrust the point | `stab.gif` | Thrust the point into an enemy. |
| Heavy attack | Big two-hand swing | `heavy-attack.gif` | Both hands on the hilt, a big swing into an enemy. |
| Two hands | Left grip on the hilt too | `two-hands.gif` | Right hand on the hilt, then the left grips it too. |
| Finisher | Killing swing | `finisher.gif` | A killing swing on a staggered enemy: the finisher plays. |
| Drop sword | Let go | `drop-sword.gif` | Hold the katana out, open the hand: it falls. |
| Throw sword | Swing and let go | `throw-sword.gif` | Swing and let go: the katana flies. |
| Force pull | Grip, sword within 2 m | `force-pull.gif` | Sword on the ground within 2 m, grip toward it: it flies to the hand. |
| Plant sword | Drop it point first | `plant-sword.gif` | Drop the katana point first: it sticks in the ground. |
| Wipe blade | Left trigger on blade, slide | `wipe-blade.gif` | Left trigger on the blade near the guard, slide two thirds up, twice fast. |

### Defence

| Control | Gesture | Clip | What to record |
|---|---|---|---|
| Block | Blade across the attack | `block.gif` | Hold the blade across an enemy's swing: sparks. |
| Parry | Swing into the attack | `parry.gif` | Swing into an enemy's attack as it lands. |
| Perfect parry | One hand or both, last moment | `perfect-parry.gif` | One or two hands, meet the attack at the last moment: the flash. |
| Deflect arrows | Swat them with the blade | `deflect-arrows.gif` | Swat an incoming arrow away with the blade. |
| Dodge, roll | B button | `dodge-roll.gif` | Press B as an enemy attacks: Jin rolls aside. |

### Standoffs

| Control | Gesture | Clip | What to record |
|---|---|---|---|
| Start standoff | Grip scabbard, left thumb rest | `start-standoff.gif` | Near enemies: left grip on the scabbard, left thumb on the rest: the standoff starts. (Wait for the new start to be merged.) |
| Wait | Right hand still on the hilt | `wait.gif` | In the standoff, the right hand still on the hilt while he hesitates. |
| Strike | Draw-cut as he attacks | `strike.gif` | As he attacks, draw and cut in one move: he falls. |

### Horse

| Control | Gesture | Clip | What to record |
|---|---|---|---|
| Call horse | Thumb rest, hand at mouth | `call-horse.gif` | Hand at the mouth, touch the thumb rest: the whistle, the horse runs in. |
| Mount | Grab the lit reins | `mount.gif` | Walk to the horse, grab the lit reins: Jin gets on. |
| Ride on | Push the reins forward | `ride-on.gif` | Push the held reins forward: the horse trots on. |
| Steer | Rein hand to a side | `steer.gif` | Move the rein hand to a side: the horse turns. |
| Slow, stop | Pull the reins back | `slow-stop.gif` | Pull the reins back: the horse slows and stops. |
| Back up | Keep pulling back | `back-up.gif` | Keep pulling back: the horse steps backwards. |
| Gallop | Whip the reins, a few times | `gallop.gif` | Whip the reins up and down: each whip is one step faster, trot, canter, gallop. |
| Let go | Reins drop, horse stops | `let-go.gif` | Let go of the reins while riding: the horse stops. |
| Dismount | Y button | `dismount.gif` | Press Y on the horse: Jin gets off. |
| Stick steer | Left stick beats the reins | `stick-steer.gif` | Riding, steer with the left stick. |
| Stick back up | Left stick straight back | `stick-back-up.gif` | Riding, pull the left stick straight back: the horse backs up. |
| Saddle draw | Grip the hilt, pull | `saddle-draw.gif` | Riding, reach to the hilt and draw the katana. |
| Air draw | Draw while jumping off | `air-draw.gif` | Jump off the horse and draw in the air, onto an enemy. |

### Bow

| Control | Gesture | Clip | What to record |
|---|---|---|---|
| Take bow | Left grip behind left shoulder | `take-bow.gif` | Left hand behind the left shoulder, grip: the bow comes out. |
| Take arrow | Right grip at right hip | `take-arrow.gif` | Right hand to the right hip, grip: an arrow. (Wait for the quiver at the lower back.) |
| Draw bow | Arrow near the bow, pull | `draw.gif` | Arrow to the string, pull back to the face. |
| Aim | Point the bow | `aim.gif` | Point the drawn bow at a target. |
| Shoot | Let go of the arrow | `shoot.gif` | Let go of the arrow: it flies into an enemy. |
| Put bow away | Let go of the bow | `put-bow-away.gif` | Let go of the bow: it goes back on the shoulder. |

### Gadgets

| Control | Gesture | Clip | What to record |
|---|---|---|---|
| Kunai | Grip left forearm, throw | `kunai.gif` | Right hand to the left forearm, grip, throw: the kunai hits. |
| Sticky bomb | Grip right chest, throw | `sticky-bomb.gif` | Right hand to the right chest, grip, throw: it sticks and blows. |
| Smoke bomb | Grip right shoulder, throw | `smoke-bomb.gif` | Right hand over the right shoulder, grip, throw: smoke. |
| Take gourd | Grip low on right hip | `take-gourd.gif` | Right hand low on the right hip, grip: the gourd. (Wait for the gourd at the right thigh.) |
| Heal | Gourd at mouth, trigger | `heal.gif` | Gourd at the mouth, pull the trigger: Jin drinks. |
| Put back | Let go slowly | `put-back.gif` | Let go of a gadget slowly: it goes back on the body. |

### Menus

| Control | Gesture | Clip | What to record |
|---|---|---|---|
| Pause, map | Left menu button | - | No clip: the controller drawing shows the button. |
| Choose | A button | - | No clip: the controller drawing shows the button. |
| Back | B button | - | No clip: the controller drawing shows the button. |
| X, Y | X and Y buttons | - | No clip: the controller drawing shows the button. |
| Tabs | Grips | - | No clip: the controller drawing shows the button. |
| Triggers | Triggers | - | No clip: the controller drawing shows the button. |
| Cursor | Left stick | - | No clip: the controller drawing shows the button. |

### New rows (2026-12-18, the launcher's controls brought up to date)

| Control | Gesture | Clip | What to record |
|---|---|---|---|
| Ki sense | Focus at right ear: Ki marks | `ki-sense.gif` | With `ki_levels.txt` on, hold the grip at the right ear near a camp: the up, down and even marks over the enemies, the Ki over a close one. |
| Iai Flash | Fast draw, slow-motion chain | `iai-flash.gif` | A fast draw from the scabbard at an enemy ahead: the impact frame, the kill, then a second fast stroke in the slow motion. |
| Hit the fallen | Cut or strike a corpse | `corpse-hits.gif` | Slash a fallen enemy: the body jolts, blood, the flesh sound. |
| Shield | Brace a blow, or bash with it | `shield.gif` | With a taken shield, its face to a brute's kick (the shove back), then a run shield-first into an enemy (he flies). |
| Seal stance | Clap at chest, tip the hands | `seal-stance.gif` | Both hands clasped at the chest, held, then tipped into a sign: a jutsu cast. |
| One-hand seal | Fist at chest, thumb rest, tip | `one-hand-seal.gif` | A fist at the chest's middle, thumb on the rest, held, then tipped forward: a cast, the other hand holding the katana. |
| Fist seal | Fists knuckle to knuckle, tip | `fist-seal.gif` | Both fists knuckle to knuckle at the chest, then tipped together: the empowered cast. |
| Jutsu level | 1, 2 or 3 signs in a row | `jutsu-level.gif` | The same jutsu cast with one sign, then with its chain of three (rank III learned): the stronger effect. |
| Sign picker | Skills, an art, Signs: record | `sign-picker.gif` | The VR menu's Skills page, an art, Signs, Clap: the menu closes, three signs made, the chain shown. |
| Gesture guard | A stance keeps its hands | `gesture-guard.gif` | The clap tipped near the mouth: no horse call; fists chambered by the map scroll: no map. |

The challenge's `flash` and `chain-slash` rows are gone (the call mode has none); the Iai Flash row has them.
Body (the Samurai page's Man or Woman) is a menu row: the controller drawing, no clip.
