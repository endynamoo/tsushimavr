# Settings for the launcher

> **Superseded 2026-12-10.** The launcher no longer edits any mod setting (the owner: "the launcher
> doesn't need to have any access to the mod settings"). Save, Play, installs and updates never write,
> remove or rename a switch file; the Developer box on Help lists them read only. What each file does
> and how to change it: [MOD-SETTINGS.md](MOD-SETTINGS.md), generated from `Settings()`. The history
> below (run-only switches, the launcher's tested defaults, the Comfort page) is kept for reference.

The launcher, `TsushimaVR.exe` (`src/launcher`), offers the settings in the tables with
a file. **Add every new setting or adjusted value here, in the same commit, and a setting
with a file to `Settings()` in `src/launcher/LauncherCore.h` and to the names in
`tools/uninstall.ps1`.** `launcher_selftest` fails if the mod does not read a file in the
launcher's list, or if the uninstall script does not remove it. The defaults and ranges
come from the code. The **Default** column is the mod's own, without a file; the launcher's
Default button also turns on the switches marked `tested` (see "The launcher's own").

**Since 2026-12-09 the mod ships its own defaults** (`src/core/ShippedDefaults.h`): at its
start it writes each shipped switch into the game folder once, if the file is missing; a file
that is there is never touched, and one the player removed stays removed (the names offered are
kept in `tsushimavr_shipped.txt`). The launcher no longer overwrites the mod: in developer mode
it changes a setting for one run only (`launcher_run.txt`, `src/core/RunOverride.h`), and
`more_enemies.txt` is run-only (the launcher never writes its file). Switches with no row here
(the 0.2 switches such as `tutorials.txt`, `progression.txt`, `menu_button.txt`,
`equipment.txt`, `head_view.txt`, `story.txt`, `battlefield.txt`, `cutscene_skip.txt`) are in
[STATUS.md](STATUS.md), "Live settings", with what ships.

A setting is a file in the game folder, next to `tsushimavr.asi`. Most are read again
while playing. An "off" file only has to exist, and can be empty. Files that are only for
tests and development are not listed.

## The launcher's own

| Setting | File | Default |
|---|---|---|
| Play flat: the mod does nothing at all | `flat_mode.txt` (read when the game starts) | VR |
| The headset's OpenXR runtime, if not Windows' active one | `xr_runtime.txt`: the path of its `.json` (read when the game starts) | Windows' active runtime |
| Safe mode for one start (offered by Play after a start that never showed the headset a frame): the extras are set aside as `.off`, the mod draws no overlays | `safe_mode.txt`: the switches set aside, one a line; the launcher puts them back when it opens | off |
| D3D12 breadcrumbs (DRED) for a GPU fault | `dred.txt` (the mod also turns them on by itself after a failed start, and in safe mode) | off |
| How far the last start got (written by the mod, read by the launcher) | `tsushimavr_progress.txt`; a crash also writes `tsushimavr_crash.dmp` | - |
| The game's graphics settings for VR and for flat | the game's own, in the registry. The player's own are kept first in `tsushimavr_launcher.ini` | VR: as `tools/vr_graphics.ps1`. Flat: the player's own |
| The launcher's **Default** | the settings marked `tested` in `LauncherCore.h` (the owner's own, tested for the release) are on, the rest at the mod's default. A fresh install and the release zip have exactly these. Default does not change graphics | the nine tested files |
| The cards on the Play page (Recommended, Performance, Quality, Custom, Flat) | no file of their own: a card is VR or flat and a VR graphics profile (`PresetProfile` in `LauncherCore.h`; see [LAUNCHER-DESIGN.md](LAUNCHER-DESIGN.md)) | Recommended |

Not in the launcher yet: the numbers that are still fixed in the code (below), and a
render scale for the headset.

## Sword and scabbard

| Setting | File | Default | Range |
|---|---|---|---|
| Draw, put away and drop by hand | `no_sword_draw.txt` turns it off | on | on or off |
| Force pull, or a realistic grab (within 45 cm) | `realistic_grab.txt` | force pull | either |
| Force pull speed (cm/s) | `force_pull_speed.txt` | 290 | 20 to 1000 |
| Dropped items lie along the ground | `no_ground_rays.txt` turns it off | on | on or off |
| The katana can stick in the ground | `no_blade_stick.txt` turns it off | on | on or off |
| Weapon physics (2026-12-06, WeaponPhysics.h): a thrown or dropped katana, tanto or scabbard is a rigid body: it leaves the hand with its spin, tumbles, bounces off walls and the ground by surface (stone clatters, dirt thuds, water takes it), slides, settles on the flat of its blade, and sticks point first in earth, grass and wooden walls | `weapon_physics.txt` with the words `off`, `bounce <0..3>`, `friction <0..3>`, `drag <0..5>`, `spin 0/1`, `walls 0/1`, `stick_walls 0/1`; the launcher's choices: On (no file), Lively, Without walls, Off | on, all 1 | not tested in the headset yet |
| Blade weight (1 is the lighter one that the player chose) | `sword_weight.txt` | 1 | 0 (off) to 2 |
| Blade weight with both hands, as a share of that | `kBothHands` in `NativeWeight.h` | 0.6 | confirmed |
| The tanto by hand (TANTO.md): the right grip at its handle takes it (the katana first unless crouched), pulled along its sheath it comes free into the hand, slid back in at the mouth it is put away; its real hits do part of the katana's damage and never start a finisher; crouched, its tip at an unaware enemy's neck presses the game's assassination once | `tanto.txt`, words on any line: "reach <cm>" (4 to 40, 12), "neck <cm>" (5 to 60, 20), "damage <x>" (0 to 2, 0.5; 0 no hits), "crouch <cm>" (5 to 80, 20), "grip <cm>" (the hand toward its guard, -20 to 20, 2.5), "weight <x>" (of the katana's, 0 to 2, 0.35), "nodrop" (let go, it goes back to its sheath instead of falling), "button y/x/rt" (y), "attach <joint>" (the joint it is on while out, 637; 0 moves its own), "spare <joint>" (the one while the katana is out, 639), "noassassinate". It stops at walls, trees, props, the ground and Jin's body, trails, is pushed and blocks as the katana does (HeldBlade.h) | off (on in the launcher's defaults) | draw and grip seen (bout 156); physics and drop not yet |
| The drawn katana stops at Jin's own body (SWORD-BODY.md) | `no_sword_body.txt` turns it off | on | on or off |
| Wipe the blade (BLADE-WIPE.md): the left grip on the drawn blade, past the guard, pinches it; sliding toward the tip starts the game's own put-away (its flick) and Jin's arms, not his legs, follow it as far as the hand has pushed | `blade_wipe.txt`, words on any line: "none" (no game move, the anchor only) or "stow", "follow <ms>", "right <0-1>", "left <0-1>", "probe" | off (on in the launcher's defaults: stow, 1200, 0.85, 0) | 200 to 5000 ms, 0 to 1; not tested in the game yet |
| Scabbard highlight | `no_highlight.txt` turns it off | on | on or off |
| Keep the sword in the moved hand | `no_sword_hold.txt` turns it off | on | on or off |
| Turn the sword and scabbard half way | `no_sword_turn.txt` turns it off | on | on or off |
| Blade curve: radius (cm), then where it is level (cm from the guard) | `sword_curve.txt` | 600 16 | 0 (straight), or 150 to 10000 either way; -50 to 100 |

The last three are mostly for fixing how it looks, so they could be under "Advanced".

### Adjusted with the player, but still fixed in the code

These need a setting before the launcher can change them. Most are in
`src/game/NativeDraw.h` and `src/game/NativeDrop.h`.

| Value | Now | Earlier, from the headset tests |
|---|---|---|
| Pull that frees the blade, as part of its length | 60% (52 cm) | 100%, 80% and 70% were too far |
| The same after the thumb push | 50% (43 cm) | 70%, then 60% |
| Pull before it starts to move: one hand / scabbard held | 9 / 2.7 cm | 10 / 3 cm |
| Grab range: handle / scabbard | 19.8 / 24.2 cm | 18 / 22 cm |
| Thumb push (left stick click) | 8 cm | 3 and 5 cm were too small |
| From free to in the hand | 0.36 s | 0.2 s, then 0.4 s |
| How much of the blade must be inside to put it away | 60% | confirmed |
| Scabbard let go: further than this from the hip, it falls | 25 cm | not changed |
| Scabbard swivel on the hip: how far, and how quickly | 35 degrees, 0.06 s | 0.12 s was too slow |
| Force pull range | 2 m | the scabbard's was 60 cm with the katana in hand |
| Steepest that a dropped item lies | 50 degrees | not changed |
| Sticking in: the least speed / how far from straight in | 150 cm/s / 45 degrees | confirmed |
| Sticking in: how deep (slow to fast) | 6 to 12 cm | confirmed (6.6 to 8.3 in the log) |
| Where it lies down instead of sticking in (`CanStick`) | water, puddle, stone, river rock, metal, ice, tile, body | confirmed as a list |
| Pushing it in by hand: how deep / the most speed | 3 to 30 cm / 150 cm/s | confirmed |
| Blade weight: the most it trails, with one hand / with both | 10.5 / 6.3 degrees | confirmed, after 15 was too heavy |
| Highlight: size, brightness and color | 2.1 cm, orange | 3.2 cm was too big and strong |
| Vibration for grabbing, drawing and putting away (`HeadTracking.cpp`) | 0.6 to 1.0 | 0.3 to 0.7 was too weak |

## Room scale

| Setting | File | Default | Range |
|---|---|---|---|
| Jin follows the player's steps | `room_scale.txt` turns it on | off | on or off |
| His legs step as he follows | `no_room_steps.txt` turns it off | on | on or off |
| Room scale on the horse: the head stays in a box over the saddle (15 cm ahead, 10 back, 12 to the side; `saddle` in `room_scale.txt`) | `no_saddle_lead.txt` turns it off | on | on or off |
| Room scale: the head's lead zeroed when he gets on or off the horse (no slide after) | `no_mount_lead_zero.txt` turns it off | on | on or off |

These are in `src/game/RoomFollow.h` and `src/game/NativeStep.h`, and still need a
setting:

| Value | Now | Earlier, from the headset tests |
|---|---|---|
| Step that makes him follow | 8 cm | confirmed (18 cm was not aggressive enough) |
| The same when it looks like a lean (neck at least 3 cm lower) | 35 cm | feels fine (was 45 cm) |
| How fast he catches up: of the distance left each second / at most | 14 times / 400 cm/s | confirmed (8 times / 250 cm/s was not aggressive enough) |
| How near he stops | 0.5 cm | confirmed (was 1.5 cm) |
| How far off a foot is before it steps: moving / stopped | 14 / 4 cm | looks natural |
| How long a step takes: slow / fast | 0.30 / 0.15 s | looks natural |
| How high a foot lifts, at most | 8 cm | looks natural |

## Hands

| Setting | File | Default | Range |
|---|---|---|---|
| Hands stop at solid things | `hand_touch.txt` turns it on | off | on or off |
| Hands use the game's grips on the hilt and the scabbard | `anchors.txt` turns it on | off | on or off |
| How near the left hand has to be to take the hilt | `LeftHold::kReach` in `HiltAnchor.h` | 20 cm | not set yet |
| How far away the left hand lets go of it | `LeftHold::kLetGo` in `HiltAnchor.h` | 40 cm | not set yet |
| How long the left hand takes to glide there, and back | `kTake` and `kLeave` of `LeftHold` | 0.15 s and 0.25 s | not set yet |
| A hand whose grip holds the reins (`reins.txt`) goes onto them, where the game holds them | `no_rein_anchors.txt` turns it off | on | on or off |
| How long a hand takes to glide onto the reins, and back | `kTake` and `kLeave` of `Hold` in `ReinAnchor.h` | 0.15 s and 0.25 s | not set yet |
| How far past what the steering uses a controller goes before its hand lets go of the reins, and comes back to take them again | `kLetGo` and `kRetake` of `Hold` in `ReinAnchor.h` | 25 cm and 15 cm | not set yet |
| How near the game's own fist has to be to the rein's end to be the grip (else the made one) | `kGameNear` in `ReinAnchor.h` | 12 cm | not set yet |
| Grab the reins to get on the horse (presses Y once); Y gets off, as in the game (the word `letgo` in `rein_mount.txt` brings back getting off by letting go, off since bout 134; ReinMount.h, docs/REINS-STATUS.md) | `no_rein_mount.txt` turns it off; `rein_mount.txt` with "<mount button> <dismount button> <let go s> <reach on foot cm> <after a weapon s>" | on (Y, Y, 1, 25, 3) | buttons Y, B, A or X; 0.2 to 10, 5 to 60, 0 to 20; not tested in the game |
| In the saddle, how far past the reins' reach a press still takes them when nothing else is nearer | the 12th number of `reins.txt` | 26 cm | 5 to 60, not under the reach |
| The reins follow the hands: Jin's hand stays with yours (kept within reach of the saddle) and the horse's rein ends go to his fist (ReinFollow.h, bout 131) | `no_reins_follow_hands.txt` puts his hands back on the saddle's rein ends | on | on or off |
| How far Jin's hand on the reins may go from its rest place: free, then slowing to a stop | `Reach` in `ReinFollow.h` | 28 cm, at most 42 | not set yet |
| Steering by the reins: the hands to a side, a full turn at | the 6th number of `reins.txt` | 15 cm (was 30) | 3 to 60, at least the dead zone + 2 |
| Sideways drift that steers nothing | the 10th number of `reins.txt` | 4 cm (was 3) | 0 to 15 |
| How slowly the steer follows the hands | the 11th number of `reins.txt` | 0.35 s (was 0.2) | 0 to 1 |
| How slowly the neutral follows a hand that is in the dead zone (drift never turns) | the 13th number of `reins.txt` | 6 s | 0 (never) to 60 |
| Both hands pushed forward this far: one click of L3, the gallop | the 14th number of `reins.txt` | 12 cm | 0 (no gallop) to 40 |
| How much deeper in the palm the scabbard is than in the game | `kHoldDeeper` in `NativeDraw.h` | 2.4 cm | confirmed |
| Weight of a held scabbard, empty / with the sword in it | `kEmptyScabbard` and `kFullScabbard` in `NativeWeight.h` | 0.35 / 0.5 | confirmed |
| What gives dropped things back | not a setting yet | a fast travel, a death or a load | for now |
| Find the dropped sword and scabbard yourself, with markers for them | not built | for harder difficulties | the player's idea, after the markers exist |
| How long the left hand takes to glide to the scabbard, and both to the player's hand | `kHoldTake` and `kHoldMove` in `NativeDraw.h` | 0.15 s and 0.25 s | not set yet |
| A left hand on the hilt keeps LG from the game | on with `physical_blocks.txt` | off | after physical blocks work |
| How fast the left grip turns around the hilt with the player | `kTurn` of `LeftHold` | 0.06 s | not set yet |
| How far a held scabbard turns toward the right hand in a draw | `kSwivel` in `NativeDraw.h`, also used on the hip | 35 degrees | not set yet |
| How far to pull a partly put back sword before it can come out | `kPullBack` in `NativeDraw.h` | 15 cm | not set yet |
| How close to the blade's line a thrust is, how far forward it has to go, and how deep | `kAlong`, `kThrust` and `kDeep` in `Swing.h` | 45 degrees, 90 and 45 cm | confirmed in the headset |
| The sparks in the game's window too, for recordings | `window_sparks.txt` turns it on | off | on or off |
| How strong, how long and how fast the clash of a block is in the controllers | `RingFor`, `kHit`, `kBeat`, `kDepth` and `kLeft` in `Clash.h` | 0.6, 0.42 or 0.26 s, 18 Hz, and 0.7 for the left hand | confirmed in the headset |
| Sparks and a push when the blade blocks | `no_block_effects.txt` turns them off | on | on or off |
| Real hits cut through enemies' guards: a hit that an enemy's weapon, shield or guard window would stop is made as damage instead (the owner's buff for Jin, 2026-12-04; docs/MUSHIN.md); in Mushin always | `no_guard_cut.txt` turns it off | on | on or off; not tested in the game yet |
| How far a block, a soft parry and a perfect parry push the blade, and with both hands | `AngleFor` and `kBothHands` in `Recoil.h` | 18, 12 and 5 degrees, and 0.6 of that | confirmed in the headset |
| Recoil: blocks and parries push the blade and the right hand back by the enemy's weapon, its speed and the guard | `recoil.txt` turns it on: `<strength> <return seconds>` | off; 1 and 0.3 s | 0 to 3, and 0.15 to 0.6 s |
| How hard each weapon pushes: sword, pole, shield, heavy (mace, axe) | `Mass` in `Recoil.h` | 1, 1.25, 1.35 and 1.7 | not set yet |
| How far a sword's block with one hand turns the blade and moves the hand, and the most | `kAngle`, `kShift`, `kMost` and `kMostShift` in `Recoil.h` | 18 degrees and 6 cm; 25 degrees and 12 cm | not set yet |
| How the enemy's speed where they meet counts | `kSpeed` and `SpeedShare` in `Recoil.h` | 800 cm/s is 1; 0.75 to 1.5 times | not set yet |
| How much sooner a soft and a perfect parry come back | `SettleShare` in `Recoil.h` | 0.85 and 0.6 of the time | not set yet |
| How many sparks there are, how fast and how long, and how big the flash is | `kSparks`, `kSlowest`, `kFastest`, `kLongest` and `kFlash` in `SparkMath.h` | 48, 2.5 to 9 m/s, 0.6 s and 26 cm | confirmed in the headset |
| Physical blocks (the enemies do not react yet) | `physical_blocks.txt` turns it on | off | on or off |
| How far the tip and the hand move before a cut counts | `kCut` and `kHand` in `Swing.h` | 120 and 30 cm | confirmed in the headset |
| How long before the same enemy can be hit again | `kAgain` in `Swing.h` | 0.4 s | not confirmed |
| How slow the enemy's blade is when only the angle between the blades counts | `kMoving` in `BladeBlock.h` | 100 cm/s | not confirmed |
| How long a met attack stays blocked, and its attacker is not hit | `kCover` and `kClash` in `BladeBlock.h` | 0.2 and 0.4 s | not confirmed |
| Degrees from a right angle for a perfect parry, a soft one and a block | `kPerfect`, `kSoft` and `kBlock` in `BladeBlock.h` | 10, 25 and 45 | the player's own |
| How near the blades have to be for a block, and how recently | `kNear` and `kRecent` in `BladeBlock.h` | 60 cm and 0.25 s | blocks trigger now |
| Real swings of the katana hit enemies | `real_hits.txt` turns it on | off | on or off |
| Standoffs in VR, played as a quick-time event in Jin's eyes: the left grip on the scabbard with the left thumb resting on the thumb rest (touch, not a click; the left stick's touch on controllers without one) for 0.4 s, facing enemies who allow it, starts the game's standoff (D-pad up); the left stick click never does; its cameras stay in the headset; while it waits, the right hand held still on the sheathed hilt (or a still drawn blade) holds Y, the controllers buzz on its steps and on the enemy's attack, and a real fast draw-cut (or a fast swing of the drawn blade) lets Y go: the game's own strike, judged by the game; then, after a perfect kick's kill, each hard swing of the right hand (a cut, not a thrust) is a dash strike to the next nearest enemy within 8 m in front, always killing, in the slowed time (the dash chain, docs/STANDOFF-STATUS.md) | `standoffs.txt`, words on any line: "phases <n> ..." (0 to 5) for only those phases as the wait, "screen" to keep the standoff's camera on the virtual screen, "any" to start on any thumb beat with the sword in the scabbard, "stick" to start with the stick's touch even with a thumb rest, "chain <n>" (0 to 5, default 5) dash strikes, "gamechain" for the game's own chain by Y taps ("hold" for its hold-and-release), "dismember <p>" (0 to 1, default 0.35) the chance a chain kill dismembers (a logged hook for now), "slowonly" to count chained swings only in the game's slow motion | off (on in the launcher's defaults) | on or off, phases 0 to 5; not tested in the game yet |
| Mushin (無心, Jin's first ability): with the left grip on the scabbard and the sword in it, L3 or a firm push up of the left stick pushes the hilt up and slows the world for a few real seconds (the player's hands and view stay real time); the first draw-cut in it is the Mushin strike, the game's dash strike on the nearest enemy in front, always landing, through his guard, `damage` times the weapon's; every real hit in it cuts through guards and does `damage` times too; time comes back at its end, on sheathing, a cutscene, a menu or death; a deep pulse at the start, a light tick at the end; outside standoffs it spends Resolve once Resolve can be read (docs/MUSHIN.md) | `mushin.txt`, words on any line: "slow <x>" (0.05 to 1, default 0.3), "time <s>" (0.5 to 10, default 3), "cooldown <s>" (0 to 120, default 0), "damage <x>" (1 to 100, default 6), "resolve <n>" (0 to 10, default 1), "resolve at <hex>" (Jin's offset of Resolve, not known yet: free until set), "resolve int", "resolve probe" (logs what a heal changes, to find Resolve), "reach <m>" (1 to 20, default 8), "nodash" (the strike is the player's own hit), "tag <hex>" (one more tag on the strike's hit: the dismemberment experiment) | off (on in the launcher's defaults) | on or off; not tested in the game yet |
| More enemies attack at once: melee budget, archers, archers with melee | `more_attackers.txt` with "<melee> <archers> <together>" | off (3, 2, 1 when on) | 0 to 20, 0 to 6, 0 or 1; not tested in the game |
| More enemies in the open world, war scale (this run only: the launcher never writes the file) | `more_enemies.txt` with "<how often> <how many> <groups>" and `size`, `garrison`, `animals` | shipped `96 48 24 size 9 garrison 9 animals 3` (groups x9, animals x3, 2026-12-09); the same with an empty file | see [STATUS.md](STATUS.md) |
| VR archery: the right hand nocks and draws the game's bow, and the arrows aim along the hands | `vr_bow.txt` with "<mode> <aim distance m> <full stick degrees> <invert pitch 0/1> <bow in hand 0/1> <grips 1 / triggers 0> <line 0-3> <reticle 0-2>"; mode 0 only the draw, 1 the arrows launched along the hands, 2 that and the stick on the game camera (Jin's upper body follows; the view may shake), 3 the stick only. The distance and stick numbers are for the stick. With the grips (the default) LG takes the bow from Jin's back and RG an arrow from his quiver; with the triggers LT raises it and RT draws, as before. The line: 0 between the controllers, 1 along Jin's index knuckles, 2 that and the arrow starts at the left knuckle, 3 (the default) the arrow locks in at the nock: from the right index knuckle through the rest between the left index and middle fingers, pivoting at most `bow_grips.txt`'s 9th number off the bow's line, laid on that line, the bow bent as far as the string is pulled, and launched from the rest along it. The reticle: 0 shown, 1 the bow's hidden, 2 also the general one | off (1, 20, 12, 0, 1, 1, 3, 2 when on) | 0 to 3, 2 to 200, 2 to 90, 0 or 1, 0 or 1, 0 or 1, 0 to 3, 0 to 2; line 3 not yet tested; the line and the reticle not yet tested; the draw and the stick tested in bouts 17 and 19, the launch and the bow in the hand in bout 20; the grips not yet |
| The bow with the grips: where the quiver is, how near the hands must be, the string | `bow_grips.txt` with "<quiver 0 hip / 1 shoulder / 2 none> <bow reach cm> <quiver reach cm> <string joint -1 off / 0 found / N> <max draw cm> <arrow in the quiver 0/1> <player's LT 0 kept / 1 passes> <with the sword 1 takes / 0 not> <pivot degrees>"; with no quiver, RG at the string nocks at once. The string joint is in the bow's own skeleton; 0 takes the one that the game's own draw moves the most. The player's LT is kept from the game while Jin's arms are posed, so only LG brings the bow out; with the sword out the grips still take the bow and an arrow, and the game puts the sword away. The pivot is how far the nocked arrow may turn about its rest, off the bow's line, with `vr_bow.txt`'s line 3: 12 degrees lets the draw hand move about 13 cm to the side at a 60 cm draw; 0 keeps the arrow on the bow's line, 90 lets it go anywhere | 0, 30, 25, 0, 70, 1, 0, 1, 12 | 0 to 2, 5 to 80, 5 to 80, -1 to 255, 10 to 120, 0 or 1, 0 or 1, 0 or 1, 0 to 90; nothing taken in bout 22 (the sword was out); not tested since; the pivot not yet tested |
| Where the bow and the quiver are on the body, for the grips | `kBowSpot`, `kHipQuiver` and `kShoulderQuiver` in `BowGrips.h`, cm forward, left, up from the chest (joint 10, its axes) or the hips (joint 3, the chest's heading made level), as the gadgets; and the game's own bow (on joint 5) and quiver (type 13) | the bow -3 16 18 and the shoulder quiver -3 -16 18 from the chest, the hip quiver -2 -22 3 from the hips (where -12 16 -22, -12 -16 -22 and -10 -22 -68 from the eye put them at rest) | estimates |
| Jin's quiver where the right grip takes arrows, its arrows as many as he has (src/game/QuiverMesh.h) | `quiver_mesh.txt`, one "name value" a line: `off 1`; `move 0` leaves the game's quiver where the game hangs it; `mouth <cm>` from the game's quiver's origin up its Z to where the hand takes arrows; `arrows <n>` the most arrows drawn (0 none); `lift <cm>` raises the drawn arrows along the quiver. The game's quiver is moved so its mouth is on the grab spot; the arrows drawn are as many as Jin has of the kind the half bow is set to; with none left a grip at the quiver takes nothing (a short empty buzz) | on (move 1, mouth 17, arrows 6, lift 0) | mouth -40 to 60, arrows 0 to 12, lift -20 to 20; not tested in the game |
| Gadgets taken from Jin's body with the grips: the gourd drunk at the mouth heals, a kunai thrown presses RB (docs/TORSO-GADGETS.md) | `torso_gadgets.txt` with "<reach cm> <throw m/s> <drink s> <heal 0 D-pad up / 1 down / 2 left / 3 right> <mouth cm>" | off (12, 1.8, 0.5, 0, 14 when on) | 4 to 40, 0.5 to 8, 0 to 3, 0 to 3, 5 to 40; not tested in the game |
| Where the gadgets are on the body | `kPlaces` in `TorsoGadgets.h`, cm forward, left, up from the chest (joint 10, its axes) or the hips (joint 3, the chest's heading made level) | the gourd 16 -9 2 from the hips, a kunai 14 9 -6 from the chest | estimates |
| How near the hands nock, where the draw starts and where it is full, and the least hold of RT | `nockRadius`, `drawStart`, `fullDraw` and `minHoldMs` in `VrBow.h` | 20, 28 and 60 cm, 0.18 s | not set yet |
| How fast the aim follows the hands, and the least and the dead band of the stick | `AimSmooth` speed, `kLeast`, `kNear` and `kFar` in `VrBow.h` | 15 a second, 0.22, 0.4 to 1 degree | not set yet |
| How much further (past the tip) and wider (to each side) the blade is for hits | `kLonger` and `kWider` in `BladeReach.h` | 90 and 20 cm | confirmed in the headset |
| How fast the tip is when a swing starts and ends, and the blade where it hits | `kStart`, `kEnd` and `kTouch` in `Swing.h` | 300, 120 and 250 cm/s | confirmed in the headset, with the limits for cuts and thrusts |
| Empty hands stop at Jin's body, each other, the hilt and the scabbard | `self_touch.txt` turns it on | off | on or off |
| How thick his torso, head, thighs and shins are for that (radius) | `AddBody` in `CameraProbe.cpp` | 10, 8, 8 and 5.5 cm | estimates |
| How thick his other arm and palm, the hilt and the scabbard are (radius) | `KeepOthers` in `CameraProbe.cpp` | 5, 4, 1.3, 1.2 and 2.3 cm | estimates |
| How far from the player's hand such a hand is let go | `selftouch::kMost` in `SelfTouch.h` | 35 cm | not set yet |
| How far the palm's edges are from its middle, and their thickness | `kAcross` and `kRadius` in `HandTouch.h` | 3.6 and 1.8 cm | not confirmed |
| A buzz that ramps up when a hand is near or touches something | `no_touch_haptics.txt` turns them off | on | on or off |
| Combat haptics: feel contact and impacts, never a telegraph ([HAPTICS.md](HAPTICS.md)): the drawn blade's edge turning and its swing, blocks by how bad the guard was and how heavy the attack, hits landed, damage taken | `haptics.txt` with the words `contact <0..2>`, `impact <0..2>`, `damage <0..2>`, `off`; the launcher's choices: On (no file), Gentle, Strong, Off | on, all 1 | 0 to 2 each; not tested in the headset yet |
| Motion controls guide in game: a prayer clap (both grips and both triggers, the controllers together in front of the chest, nothing in the hands, held 0.3 s) opens the VR menu with the guide; the same clap or B closes it ([VR-MENU.md](VR-MENU.md)) | `no_vr_menu.txt` turns it off | on | on or off; not tested in the headset yet |
| The VR menu's pipeline (made the first time the menu opens) | `no_vr_menu_pipeline.txt` keeps it from being made (the mod writes it after a crash in the driver's shader compiler while making it); the clap still opens and closes the menu, nothing is shown | made | |
| How near it starts, its strength at the touch, the push for the strongest, and its most | `kFrom`, `kTouch`, `kPress` and `kMost` in `TouchBuzz.h` | 2 cm, 0.1, 40 cm and 0.8 | confirmed in the headset |
| Empty hands are open | `open_hand.txt` turns it on | off | on or off |
| How far each joint of an open hand is bent | `kOpen` in `FingerPose.h` | 5 to 26 degrees | confirmed |
| How far from stopping the hand is when its fingers / their last joints get ready for a surface | `kReady` / `kReadyTip` in `FingerPose.h` | 20 / 20 cm | confirmed in the headset |
| How far fingers bend back past straight, at the knuckle / at the tip | `kMostBack` in `FingerPose.h` | 60 / 12 degrees | confirmed in the headset |
| How far away they react to the other hand, the hilt and the scabbard | `kSoon` in `FingerPose.h` | 2 cm | the hands need to stop as well |
| How much of a surface counts round each place that is hit | `kPatch` in `FingerPose.h` | 3 cm | not confirmed |
| How long a hand takes to open, to close on a grip, and to go back | `OpenEase::kTime` in `FingerPose.h` | 0.15 s | confirmed |
| How far each joint is bent in each grip | `kGripPoses` in `FingerPose.h` | the game's own | confirmed |
| The thumb on the scabbard: wrapped, ready and flat | `kThumbPoses` in `FingerPose.h` | searched for | wrapped and flat confirmed |
| How fast that thumb moves | `ThumbEase::kTime` in `FingerPose.h` | 0.04 s | confirmed, without ready |
| How far the right hand pushes a raised hilt before it goes down | `kPushFree` in `NativeDraw.h` | 2 cm | not confirmed |
| Fingers bend round things (unfinished) | `fingers.txt` turns it on | off | on or off |

These are in `src/game/HandTouch.h`, and still need a setting:

| Value | Now |
|---|---|
| Thickness at the wrist / knuckles / fingertips | 4 / 3 / 1.5 cm |
| How far from the player's hand it lets go | 60 cm |

For a tutorial or tips: players may not know that holding the hilt near the guard
makes swings easier.

## Body

| Setting | File | Default | Range |
|---|---|---|---|
| Jin's arms follow the player | `no_jin_arms.txt` turns it off | on | on or off |
| Chest and spine follow | `no_body_follow.txt` turns it off | on | on or off |
| Legs follow | `no_leg_follow.txt` turns it off | on | on or off |
| His body turns with the player | `no_body_turn.txt` turns it off | on | on or off |
| He turns toward where the player walks | `no_walk_turn.txt` turns it off | on | on or off |
| His arms can stretch a little | `no_reach_buffer.txt` turns it off | on | on or off |
| Hide his head (mask and helmet: see below) | `show_head.txt` shows it | hidden | hidden or shown |
| With his head shown: hide his hair from the player's view only, his shadow keeping it ([HEADWEAR.md](HEADWEAR.md)) | `hide_hair.txt` turns it on | shown | on or off (advanced); not tested in the headset |
| With his head shown: hide his mask from the view only | `hide_mask.txt` turns it on | shown | on or off (advanced); not tested in the headset |
| With his head shown: hide his helmet or hat from the view only | `hide_helmet.txt` turns it on | shown | on or off (advanced); not tested in the headset |
| Eyes from the head joint: forward and up (cm) | `eye_offset.txt` | 0 8 | -50 to 50 each |
| Controller to wrist: length and depth (cm) | `hand_offset.txt` | 2 3 | -30 to 30 each |
| Calibrate on start: when Play is pressed, the launcher shows a panel in the headset that asks for a T-pose before the game starts (in the game instead if the game was started another way); B or 20 s without one skips it (`docs/AUTO-CALIBRATION.md`) | `no_calibration_prompt.txt` turns it off | on | on or off |
| Auto calibration: a T-pose held 3 s measures the player (`docs/AUTO-CALIBRATION.md`); the Help page's "Calibrate" asks for one once (`calibrate_now.txt`) | `auto_calibrate.txt` turns it on | off | on or off; not tested in the headset |
| Reach scale: each controller moved toward or away from the head (written by calibration) | `reach.txt` | 1 | 0.75 to 1.3 (advanced) |
| Wrist bend that starts to raise the elbow, and fully raises it (degrees) | `elbow_lift.txt` | 25 80 | 0 to 180, at least 5 apart |

With his head shown (`show_head.txt`), the three settings above leave his hair, mask or helmet
out of the player's view only: his shadow keeps them ([HEADWEAR.md](HEADWEAR.md)). Still to be
built: taking the mask off by hand (HEADWEAR.md part 3).

## Comfort, riding and climbing

| Setting | File | Default | Range |
|---|---|---|---|
| Keep him upright, with auto-centre | `no_upright.txt` turns it off | on | on or off |
| Keep him upright on the horse | `no_riding_upright.txt` turns it off | on | on or off |
| Pull back on the horse to walk it backward | `no_horse_back.txt` turns it off | on | on or off |
| The game has his arms while climbing | `no_climb_release.txt` turns it off | on | on or off |
| The game has his arms in a roll | `no_roll_release.txt` turns it off | on | on or off |
| Hop off low thatched roofs | `no_thatch_hop.txt` turns it off | on | on or off |
| Hold of the right stick click to recenter (`StickShift.h`, fixed) | none yet | 0.8 s | |
| Turning: smooth, or snap by a step at each flick ([COMFORT.md](COMFORT.md); also on the Comfort page, which players see) | `turn_mode.txt`: `smooth`, or `snap <degrees>` (optionally `fade`) | smooth | snap 10 to 180 degrees; the launcher offers 30, 45, 60, 90 |
| Snap fade: a quick fade to black at each snap turn | `snap_fade.txt` turns it on | off | on or off |
| Vignette: the view's edges darken while the sticks move or turn Jin (also on the Comfort page) | `comfort_vignette.txt`: `off`, `low`, `medium` or `high` (or 0 to 3) | off | off to high |
| A fight's start: a quick dark-red pulse at the view's edges, the middle clear ([COMBAT-ENTRY-FX.md](COMBAT-ENTRY-FX.md)) | `no_combat_fx.txt` turns it off (the game's own effect is left as it is either way, for now); its numbers in `combat_fx.txt` (development: `ms`, `strength`, `tint`, `rearm`, `inner`, `outer`, `off`) | on, 300 ms, 0.55 | 150 to 1000 ms |
| The vignette's pipeline (made only when the vignette or the fade is on) | `no_vignette_pipeline.txt` keeps it from being made (the mod writes it after a crash in the driver's shader compiler while making it) | made | |

## Picture

| Setting | File | Default | Range |
|---|---|---|---|
| Stereo in matched pairs (alternate eye rendering, how 0.2 renders) | `stereo_on.txt` turns it on | off (shipped on) | on or off |
| Both eyes in each frame: an early test, **not true native stereo yet** (leaf shadows flicker; [NATIVE-STEREO.md](NATIVE-STEREO.md)) | `native_stereo.txt` | Off (no file) | Off; On (`on`: if it fails, the game says why and closes); On, alternating eyes if it fails (`on fallback`) |
| EXPERIMENTAL: the game drawn in the headset eye's shape, not 16:9 ([HEADSET-RESOLUTION.md](HEADSET-RESOLUTION.md)) | `resolution.txt` | no file (16:9) | the launcher's picker per headset |
| The world in your eyes without the game's HUD, subtitles and cutscene bars (they float on the HUD) | `no_clean_world.txt` turns it off | on | on or off |
| Sun shadow distance (times the game's own) | `shadow_distance.txt` | 2 | 0.5 to 4 |
| Detailed grass distance (times the game's own) | `grass_detail.txt` | 4 | 1 to 4 |
| Grass and flower distances in the headset ([FOLIAGE-LOD.md](FOLIAGE-LOD.md)) | `foliage.txt` | layered and aligned (no file) | layered and aligned; detailed grass only, as before 2026-12-07; the game's own (`off`); other words are kept |
| Sharpness: each eye's image sharpened (RCAS), or the game's FSR / FSR 4 ([UPSCALE.md](UPSCALE.md)) | `upscale.txt` | off (no file) | off; sharpen light (`sharpen 0.3`), medium (`sharpen 0.6`), strong (`sharpen 1`); the game's FSR checked in the log, sharpened lightly (`fsr sharpen 0.3`); other words are kept |
| VR anti-aliasing and upscaler over the automatic choice (developers; [UPSCALE.md](UPSCALE.md)) | `vr_aa.txt` | automatic (no file): SMAA in stereo (0.2's alternate eyes, and native stereo's test mode), as the game keeps one history for both eyes; the game's FSR only with native stereo `on` and Sharpness's FSR per eye; the profile's own in mono | `smaa`, `fsr`, `dlss`, `dlaa`, `xess` |
| Steady performance: gameplay graphics in Jin's eyes during cutscenes ([STEADY-RENDER.md](STEADY-RENDER.md)) | `steady_render.txt` turns it on (on in the tested settings); `no_steady_render.txt` turns it off | on (tested settings) | its text: the shadow and grass caps in big story battles, `1 3` (each 1 to 4) |
| Menus, map and cutscenes on a big floating screen; the HUD floats in front of you (`docs/FLOATING-UI.md`) | `no_floating_ui.txt` turns it off | on | on or off; the screen's numbers in `floating_screen.txt` |
| The HUD shows only its own pixels, copied before the game's UI pass (advanced; read at start) | `no_hud_split.txt` turns it off | on | on or off |
| The HUD in front of you even with the floating UI off (advanced) | `hud.txt` turns it on | off | on or off; its numbers in the file, with or without the floating UI (`docs/STATUS.md`) |
| Fill the headset's view | `no_view_fill.txt` turns it off | on | on or off |
| Cutscenes from Jin's eyes when he is in them (else on the screen) | `no_cutscene_pov.txt` turns it off | on | on or off; limits in `cutscene_pov.txt` ([CUTSCENE-POV.md](CUTSCENE-POV.md)) |
| Your arms in cutscenes from Jin's eyes (share of his calm arms, 0 is off) | `cutscene_arms.txt` | 0.5 | 0 to 1; optional calm and busy wrist speeds after it ([CUTSCENE-POV.md](CUTSCENE-POV.md#arms)) |
| Head anchor fallback: forward, left and up from the game's chase camera to Jin's head, used only while Jin cannot be read (`docs/AUTO-CALIBRATION.md`); calibration measures them, and saving keeps the numbers in the files | `camera_boom.txt`, `camera_eye.txt`, `camera_up.txt` | on: 300, 70, 60 | the numbers in the files |
| Stereo half spacing and toe-in of the old alternate-frame stereo: inert today (the stereo takes the headset's own eye distance) | `stereo_ipd.txt`, `stereo_toe.txt` | on: 0.01, 0.05 | the numbers in the files |

The launcher's Graphics page changes the game's own graphics settings, as
`tools/vr_graphics.ps1` does, and can put the player's own back. **The values of the
game's upscaling quality (`UpscaleQuality`) are the order of its name table in
`GhostOfTsushima.exe` (Quality is 3; checked 2026-12-09, docs/HEADSET-RESOLUTION.md), not
yet seen in the game's menu.**

## On the launcher's other pages (2026-12-09)

The rows of the Sword, Combat, Hands and Movement pages that the tables above do not have yet.
"Shipped" is in the mod's own defaults (`ShippedDefaults.h`); "on with no file" needs no file.

| Setting (the launcher's words) | File | Default |
|---|---|---|
| The drawn katana stops at solid things | `physical_sword.txt` | shipped |
| A big, hard swing is Jin's heavy attack (Y) | `no_heavy_swing.txt` turns it off | on |
| The blade makes the game's own blocks and parries (it presses LB) | `game_parry.txt` | shipped |
| Damage by how hard and where a swing hits | `damage_by_hit.txt` | shipped |
| About one enemy in three gets a finisher, the others your own cut | `finishers.txt` | shipped |
| Keep Jin's own pace in a fight | `combat_pace.txt` | shipped |
| Real cuts and stabs hit animals | `animal_hits.txt` | shipped |
| Real cuts break crates, pots and lanterns | `prop_hits.txt` | shipped |
| Swat arrows away with the blade | `arrow_deflect.txt` | shipped |
| An arrow near an enemy is helped onto him a little | `no_arrow_assist.txt` turns it off | on |
| Story battles: more enemies, the allies fall ([INTRO-HORDE.md](INTRO-HORDE.md)) | `intro_horde.txt` | shipped `10 14 1 72 3 2 8 20 100 1` |
| The challenge: the thumb on the thumb rest with the scabbard held sends the enemies in front at Jin; then a draw or pull is an Iai Flash, and a slash after each kill dashes to the next enemy, in real time ([CHALLENGE.md](CHALLENGE.md); the chain's window is 2.0 s since 2026-12-09, the launcher's text still says 1.2 s) | `challenge.txt` | on with no file; `off` |
| Arrows and other ammunition are never used up (only with `ki.txt` `gadgets ammo`; else gadgets cost Ki) | `infinite_arrows.txt` (`all`) | off |
| Enemies react to VR swings as to Jin's own attacks; take them in their paired reactions; answer the end of each swing | `fake_attack.txt`, `fake_guard.txt`, `fake_events.txt` | shipped |
| Enemies sidestep VR swings with their own dodge: chance, cooldown (ms), rule type, sidestep | `enemy_dodge.txt` | shipped `1 1200 0` |
| Map scroll: grip the scroll on Jin's right forearm with the left hand to open the game's map, let go to close it; or the right thumb alone on its rest at the quiver | `map_scroll.txt`: `forearm` or `quiver` | off, **not shipped** (until seen in the headset) |
| Show the gourd, kunai and bombs on Jin and in his hand | `no_gadget_meshes.txt` turns it off | on |
| While the motion controls guide is open, Jin's hands are held together in prayer | `no_prayer_pose.txt` turns it off | on |
| Get on the horse by walking or jumping to it ([AUTO-INTERACT.md](AUTO-INTERACT.md)) | `auto_mount.txt` | on with no file; `probe`, `off` |
| Arm-swing sprint: past his sprint, the faster your arms the faster he runs, up to 2x ([ARM-SWING-SPRINT.md](ARM-SWING-SPRINT.md)) | `arm_sprint.txt` | on with no file; `direction stick`, `probe`, `off` |
| Draw the katana by hand in the saddle; in the air, jumping off the horse | `horse_sword.txt`, `dismount_draw.txt` | shipped |

## Debug

The Debug page (shown with `launcher_dev.txt`) lists the diagnostics (`DebugSwitches()` in `LauncherCore.h`): each only
logs, all are off by default, none is tested. Its presets (Combat bout, AI bout, Body bout,
All debug off) set the whole list. What each logs, and how to read it:
[docs/DEBUG-TOOLS.md](DEBUG-TOOLS.md). A new diagnostic goes in `DebugSwitches()` and
`tools/uninstall.ps1`; a new development switch in `DevSwitches()`.
