# Current status

> **Now: the pre-beta, v0.3.x the Shura update (2026-12-11), after v0.2.36 (the Onryō update) and v0.2.0 (the Samurai update,
> 2026-12-09); much of it is untested.** The pre-beta's [release notes](release-notes/pre-beta-draft.md) list its
> fixes (the spawner crash, perfect parries counted by the game, the "New Ghost Weapon" card) and its experimental
> additions (decapitation, hit reactions, weapon types, the slicing probe, the Legends spawn-in effect). The
> README's "Where it stands" and [CHANGELOG.md](../CHANGELOG.md) are the newest summary. From 0.2
> a **New game plays in VR**: the intro ride in the headset, then the spirit start puts Jin on the
> shore with his gear ([STORY-STAMP.md](STORY-STAMP.md)). 0.2 renders with alternate eye
> rendering (AER); native stereo is next ([NATIVE-STEREO.md](NATIVE-STEREO.md)). The mod writes
> its own defaults into the game folder once (`src/core/ShippedDefaults.h`); the table below
> says what each switch does. Report what breaks on GitHub issues. (The open alpha was v0.1.263,
> released 2026-12-05.)


Moved from the README on 2026-12-01, when the README became the clips and a timeline.
Last brought up to date: the night of 2026-12-01; the session of 2026-12-06 is below. The
README's feature list and Known jank are the newest summary.

## The session of 2026-12-06 (bouts 200 to 217)

Six working hours (99 in all). Everything is on the local test build `test/rolling-3`; PRs #48
and #49 are on main. **Verified** has been seen working in the headset; **tried** was in a bout
and changed after; **built** is made and self-tested, not seen in the headset yet. Details per
item are in [CHANGELOG.md](../CHANGELOG.md) under [Unreleased].

| What | State | Where |
|---|---|---|
| The VR bow done: quick notch, archer's hand, release on the grip (PR #48) | Verified | CHANGELOG |
| Straight to the title: the boot movie skipped (`skip_splash.txt`, PR #49) | Verified | [MAIN-MENU.md](MAIN-MENU.md) |
| Gadgets follow their counts: none left, hidden and not taken (PR #49) | Verified | [TORSO-GADGETS.md](TORSO-GADGETS.md) |
| The title menu, passes 3 to 5: rows taken out, the cursor skip, Options in the corner, silent presses (PR #49) | Verified (bout 195) | [MAIN-MENU.md](MAIN-MENU.md) |
| Bow aim help 43% more: cone 8.6 deg, turn up to 5.7 deg (PR #49) | Verified | CHANGELOG |
| The quiver mesh on the grab spot, its arrows the count (`quiver_mesh.txt`) | Built | [RE-NOTES.md](RE-NOTES.md) "The quiver on Jin" |
| The quiver at the right hip on foot, across the lower back in the saddle (clear of it); the bow taken over the left shoulder (back_slot.txt `quiver_*`), and sitting there: its grip behind the left shoulder, slung diagonally, raised in the saddle (back_slot.txt `bow_*`) | Built; the saddle way headset-seen, the take over the shoulder headset-verified (14:00), the bow sitting there not tested | [RE-NOTES.md](RE-NOTES.md) "The quiver across the lower back" |
| Downed is not dead (the game's life state); downed, no swings and the game has his body; on death the sword flies out | Built | CHANGELOG |
| The HUD: no red cards from the hit flash, the bow's banners whole, the low-health and revive prompt line in a fight | Built | [FLOATING-UI.md](FLOATING-UI.md) |
| Enemy defend: real hits count toward guarding (`enemy_defend.txt`) | First fix inert (bout 206); the second (the tag, the context-0 raise, the react-mode fallback) built | [ENEMY-DEFEND.md](ENEMY-DEFEND.md) |
| Mushin a toggle: L3 with the scabbard or the sword drawn, no new-game lock, sheathing ends it | Verified (bouts 209 to 213) | [MUSHIN.md](MUSHIN.md) |
| Mushin's wind: the gust along Jin's gaze (`mushin_wind.txt`) and the swirl | The gust ran (bout 206); the swirl built | MUSHIN.md "The wind" |
| Mushin's layers: the wind and cloth at real time (`mushin_layers.txt`) | The wind's layer verified (bout 209) | MUSHIN.md "Layers" |
| Jin's travel at real speed in the focus, with momentum | Tried: too fast (bout 211), too slow (bout 213); each step now judged dilated or slowed, momentum only straight (turns bleed it): built | MUSHIN.md "Two paths" |
| Mushin's dive strike, a smooth chain, the 1.3 s hand-back, the dash's ground lift | The game refused the dive; the strike falls back to X. The rest built | MUSHIN.md "The dive strike" |
| Infinite Resolve (`infinite_resolve.txt`, Jin `+0x43A4`) | Built (on in bout 213; Kage-Kubi's own spend went through, fixed since) | RE-NOTES.md "Jin's Resolve" |
| Kage-Kubi: the tanto blink, a stab kill, smoke, the chain (`kage_kubi.txt`, off by default: the file turns it on) | Tried (bout 213, janky); the rework built, seen in bout 217; work in progress | [KAGE-KUBI.md](KAGE-KUBI.md) |
| The sword's auto-sheathes and the scabbard falling with the bow (bout 208) | Built | [JANK-LIST.md](JANK-LIST.md) "Bout 208" |
| The title in the Legends red (`legends` in `title_background.txt`; off by default) | Built; the real Legends scene behind it in progress (`feat/title-legends-scene`) | MAIN-MENU.md "The Legends background" |
| The occupation dump (`occupation_dump.txt`) | Run: 638 map locations, 308 with occupation missions | [CRUNCH-OCCUPATION-RESEARCH.md](CRUNCH-OCCUPATION-RESEARCH.md) |
| `crunch_occupy.txt`: every place back under Mongol control | Built, not run | CRUNCH-OCCUPATION-RESEARCH.md "Built" |
| Research: dynamic events (the systemic manager, roads, Jin buffs), the head, mask and helmet, enemy defend | Docs (static RE) | `DYNAMIC-EVENTS-RESEARCH.md` (branch `research/dynamic-events`), `HEAD-MASK-HELMET-RESEARCH.md` (branch `research/head-mask-helmet`), ENEMY-DEFEND.md |
| Recordings: the sound of every audio device | In use (the session's recording setup) | [DEBUG-TOOLS.md](DEBUG-TOOLS.md) |
| Recordings: only the game's sound (`process_audio.exe`, process loopback) | Built and tested without the game; not yet in a bout | [DEBUG-TOOLS.md](DEBUG-TOOLS.md) |

The new switches, with their defaults: [DEBUG-TOOLS.md](DEBUG-TOOLS.md), "New switches
(2026-12-06)".

## Status

> *This section is the state of 2026-12-01, kept as a record; the note at the top of this file
> and the README are current (0.2: an open rolling alpha, VR menus, and the mod's own defaults
> on without the launcher).*
>
> **Status: pre-alpha.** Not ready for players. First-person VR, stereo 3D, Jin's
> real arms, and drawing and handling the katana work on the development setup.
> Room scale works, with stepping legs. Physical combat with the katana works through the
> game's own moves (the combat update, 2026-12-02), but enemies do not block real swings
> yet. Without the launcher's tested settings, most of it is off. VR menus do not work. It is **not yet comparable to the Cyberpunk 2077 VR mod**; the gaps are
> tracked in [docs/CYBERPUNK-PARITY-PLAN.md](CYBERPUNK-PARITY-PLAN.md).

**Working today** (checked in a headset from 2026-11-29 to 2026-12-01: the pinned game
build, Virtual Desktop's OpenXR runtime at 72 or about 90 Hz, and an RX 9070 XT; other headsets and
runtimes are untested):

- **Head tracking:** first-person 6DoF from Jin's head, life-size, with 1:1 leaning
  and a level horizon. It goes through the engine's own camera functions, and the
  game's camera state is never written.
- **Stereo 3D:** consecutive game frames render the left and right eye from one
  frozen head pose, with parallel cameras at the headset's own eye distance. Only
  complete pairs are shown. Off by default (`stereo_on.txt`).
- **Jin's real arms:** his own arms and hands follow the controllers. A hand out of
  reach can stretch the arm by up to 30%. The elbows follow a wrist-bend rule tuned
  in the headset.
- **Jin's body faces your view:** on foot, his whole body lines up with it, and he
  backpedals instead of turning around. His feet follow the game's steps. When he
  stands still, small looks are free. His chest turns past 35 degrees, and the rest
  of him follows when you look more than 40 degrees away for half a second.
- **Upright posture:** the game's running lean and sideways stance are removed on
  foot, and his body is kept centred under the camera. Your own lean bends his spine.
- **Drawing the katana by hand:** hold the handle with the right grip and pull. The
  curved blade follows your hands, and comes free after about 52 cm. Hold the
  scabbard's mouth with the left grip to start sooner. Clicking the left stick then
  pushes the hilt up, and the blade is free after about 43 cm. Slide it back in and let
  go with at least 60% inside to put it away. An orange highlight shows where it goes.
- **A katana with weight:** the blade trails your swings a little, but the handle stays
  in your hand.
- **Katana and scabbard as objects:** let go and they fall, or fly when thrown. The
  scabbard comes off the hip. They lie along the ground or on water. Pull them back to
  your hand from up to 2 m away. Jin lets go of the katana when he dies. Fast travel and
  a load, such as after a death, give them back.
- **Sticking it in the ground:** thrown or dropped point first, the katana stays in the
  ground. You can push it in by hand too. It lies down on water, rock and other hard
  surfaces instead. It finds the ground with the game's own ray function.
- **Riding:** the game's lean is removed in the saddle too. His spine keeps his
  shoulders under the camera, on slopes as well, while his hips and legs stay put.
- **Riding view and steering:** the view moves as it does on foot: your head and the
  right stick turn it, never the horse. The left stick alone steers the horse, so you
  can look around freely. A push near straight ahead holds the horse on its heading,
  and a push further to the side turns it, faster the further it goes. On slopes the
  view follows the horse's height at once and smooths the gait's bounce, with a level
  horizon, and armour that comes close to your eyes in the saddle is hidden.
- **Backing up on the horse:** pull straight back to stop it, then keep holding to
  back up at a slow walk. It keeps facing the same way, and backs up in a straight
  line. Push in any direction to ride off.
- **Climbing and rolls:** the game animates his whole body while he climbs, and his
  arms while he rolls.
- **Thatched roofs:** his body is hidden while you look away from the roof. When you
  start climbing down a low one, the mod presses a button so he drops or hops off.
- **Room scale:** when you step, Jin really moves until he is under you, and the game
  stops him at walls. His feet stay planted, and step after him. Off by default (`room_scale.txt`), and
  while you use a stick, ride, climb or roll.
- **Hands that touch things:** Jin's hands stop at walls, rocks, trees, posts, people and
  horses, slide along them, and reach round posts. Off by default (`hand_touch.txt`).
- **Hands that stop at Jin:** empty hands also stop at his body, each other, the hilt and
  the scabbard (`self_touch.txt`). With that or `hand_touch.txt` on, the controllers buzz
  more the closer a hand gets and the harder it pushes (`no_touch_haptics.txt` turns the
  buzz off). Off by default.
- **Grips:** Jin's hands glide into the game's own grips on the hilt, for one or both hands,
  and on the scabbard, and the fingers close. The left hand makes the blade lighter, but
  never steers it. Off by default (`anchors.txt`). His empty hands can be open too
  (`open_hand.txt`).
- **Real hits:** real swings of the katana damage enemies on foot, through the game's own
  damage system. Pokes, flicks and shaking do not. Off by default (`real_hits.txt`).
- **Physical blocks:** put the blade across an enemy's attack. Up to 13 degrees from a right
  angle to the attack is a perfect parry, up to 32.5 a soft parry, and up to 45 a block,
  with one hand or both (2026-12-06: parries 30% easier, spears' reach 15% bigger). An attack that is met does no damage,
  with sparks, a push on the blade and a clash in the controllers. Off by default
  (`physical_blocks.txt`).
- **The game's own blocks and parries** (`game_parry.txt`, approved in the headset on
  2026-12-02): the blade presses LB on the virtual pad, and the game makes its own block,
  soft parry or perfect parry. A blade across the attack blocks. A swing against it is a
  parry: soft from a tip speed of 12 m/s round the hilt, perfect from 24 m/s with a 45 degree
  turn of the wrist, both hands on the hilt, and at most 35 degrees from a right angle. One
  hand only blocks. Counters play in the game's slow motion, spears are met by their point,
  and pole attacks can be dodged.
- **Damage by hit** (`damage_by_hit.txt`): by how hard and where a swing or stab lands.
  Jin's own damage is halved, as real swings come more often.
  Its base is the game's MeleeDamage, so it grows with the sword upgrades
  (`damage_power.txt`, on without it: power and body part, the head and neck most).
- **Finishers and executions** (`finishers.txt`): a swing that would kill becomes the game's
  finisher (X is pressed for it), not on a guarding enemy; a stab into a broken guard is the
  execution; any swing with X held for 0.9 s ends a downed enemy's suffering. The view holds
  on Jin's head, and his arms near the eye are hidden.
- **Recoil and sparks** (`recoil.txt`, `sparks.txt`): blocks push the blade and hand back by
  the enemy's weapon. Small sparks, one per swing or thrust, where the blade meets a tree,
  wall or rock. The drawn katana stops at solid things (`physical_sword.txt`), and hands
  stop at metal.
- **Bigger fights** (`more_attackers.txt`, `more_enemies.txt`): in the tested settings
  a melee budget of 8 and up to 6 archers attack at once, and more groups spawn in the open world. Good
  on Hard in the headset. Jin keeps his own pace near enemies (`combat_pace.txt`).
- **Animals** (`animal_hits.txt`): real cuts and stabs hit deer, boars, bears, wolves, dogs,
  foxes and other horses, never Jin's own.
- **Arrows** (`arrow_deflect.txt`): swat an arrow with the blade (tip at 9 m/s, 15 for a
  perfect deflect) and the game deflects it.
- **Calling the horse:** D-pad left, or a thumb on a thumb rest with the hand at the mouth
  and no grip held.
- **Crouching:** when you crouch while Jin stands still on foot, his body goes down
  and his knees bend over planted feet. This is off while riding.
- **Clear view:** Jin's head, hair, helmet and mask are hidden in first person.
- **Movement:** you move where you look, and only your head and the right stick turn
  you. Hold the right stick click to recenter, which faces you the way Jin's body
  does. Closing a menu does the same.
- **Longer shadows and detailed grass:** the sun's shadows reach twice as far as the
  game's own distance, and the detailed grass blades reach four times as far (from
  about 12 m to about 50 m).
- **Menus and scripted cameras** appear on a virtual screen, chosen by which camera
  controls the game's main view.
- **Input:** the controllers act as a virtual Xbox pad.

**Known limits:**

- The two eyes are one game frame apart, so moving objects can differ slightly
  between them. Jin and his horse are each drawn in one place for both. A full
  72 pairs per second needs about 144 fps. At 2560x1440 with the `-Stereo` graphics
  settings, a 20-second test averaged 151 fps and 71.5 pairs per second.
- **Physical combat is unfinished.** Enemies guard and parry the game's own attacks, but
  not real swings: those always land, and go through shields. Making enemies block real
  swings is the work in progress (`fake_attack.txt`, an experiment: enemies react to a
  real swing as to X, but do not block it yet). The mod's own guard, where enemy weapons
  stop the blade with sparks and hard swings break the guard (`enemy_guards.txt`,
  `guard_break.txt`), is off. Blocks have no sound of their own. With `real_hits.txt` off,
  the katana does no damage by hand.
- The katana's buttons (X, Y and RB) are blocked while you handle it by hand: X and Y while it is put away or dropped, and RB while you
  hold it. Stealth kills and standoffs still need VR versions.
- The blade and dropped items go through walls, and so do hands with `hand_touch.txt` off.
  With it on, big rocks and carriages stop the hands too early, and railing ornaments do
  not stop them. A hand can go a little into some flat objects. Jin's fingers only close
  around the hilt and the scabbard with `anchors.txt` on. The highlight is drawn over the image, so it shows through Jin.
- Dropped items can lean too steeply, at up to 50 degrees, and do not move with what they
  land on. After dying, the scabbard can be held in the wrong place. Only some surface
  types have been seen in a test.
- It can be hard to start sliding the blade in. In a sideways pull with the scabbard
  held, Jin's right hand can be far from yours until the blade is free.
- **The VR bow is unfinished** (`vr_bow.txt`, `infinite_arrows.txt`): the left grip takes the
  bow from Jin's back, the right grip an arrow from the quiver, the arrow locks in at the
  nock between the left index and middle fingers and pivots a little, the string and the
  bow follow the pull, and letting go shoots along the arrow. Not yet right in the headset.
- **The gadgets are unfinished** (`torso_gadgets.txt`): the healing gourd on the belt
  (held at the mouth) and a kunai on the chest strap (thrown) press the game's own heal
  and throw. Bombs and the rest are not done.
- Fast travel is recognised by the buttons pressed before it, which is provisional.
- With room scale, a step and a lean can look the same, and your view can go through
  walls. With it off, Jin does not move when you walk around your room, and a small step
  bends him until you recenter. The
  neck pivot was fitted to one player (`neck_offset.txt` adjusts it).
- Jin's hands can still stop short of the controllers at times. In the last session
  measured, a hand was more than 1 cm short in 2 of 82 readings, once by 24 cm.
- Climbing is recognised by Jin reaching above his head while off the ground, which
  comes from a small number of climbs. Perching on a roof edge is not recognised, so
  his body can still turn there.
- The hop off thatch cannot see what is below. It happens only within 4 m (sideways)
  of the last ground he stood on and at most 3 m above it, and assumes the ground
  below is about as high. Other surfaces may count as thatch, though none did in the
  headset test. His shadow disappears while his body is hidden.
- When the horse backs up, the game's own horse really turns around and walks. The
  one you see, with Jin and the camera, is drawn up to 2 m away from it. Collisions
  and the ground's height still follow the game's horse, so near rocks and walls or
  on slopes, the two can differ. A short test of both looked fine. The gap closes as
  you ride on, and all at once if you get off. It comes from recordings of one horse,
  and it is off on tilted ground where the horse's root tilts, which was never seen.
- If the game's horse turns the long way round when you ride off to a side, the
  horse you see can slide more. This has only been seen in a simulation.
- On the horse the view does not turn with it: turn with the right stick, or recenter.
- Armour in the saddle is hidden by its distance from the eye (18 cm), as the joints of
  the collar and shoulder armour are not known yet. A part can disappear a little early
  or show a little late.
- In the saddle, his spine closes a gap of up to 15 cm. A bigger one was seen once
  at a gallop, with 28 cm left.
- Hiding Jin's head no longer hides it in his shadow: since 2026-12-09 the head is left out of
  the main view only (`head_view.txt`, radius 52 cm), and it turns with the headset (`follow`).
- Longer shadows made near shadows blurrier at the game's shadow quality 2. With
  quality 3, they looked sharp enough in the headset. On one computer, standing
  still at quality 3, longer shadows and grass had no frame rate cost that could be
  measured, but something else may have been the limit. Other computers are
  untested. `vr_graphics.ps1 -Stereo` still sets quality 2, because what quality 3
  costs is not known. To use 3, change shadow quality in the game's settings.
- Grass keeps its detailed blades further away, but they have no more points than
  before. Grass shadows are not any finer.
- Outside climbs and rolls, Jin's arms ignore the game's arm animations, so button
  attacks do not move them.
- A crash involving the Steam overlay has been fixed in code, but its suspected
  trigger (recreating the swapchain, for example by changing resolution) has not
  been retested in game.

**Not working yet:**

- True native stereo (both eyes rendered in the same game frame). `native_stereo.txt` `on` is an
  early same-frame test that makes leaf shadows flicker; 0.2 ships on AER, native stereo is next.
- Real foot tracking.
- Polished hands. Open fingers get ready for surfaces (`fingers.txt` with
  `open_hand.txt`, off by default), and their bends looked right in the last test. Polish,
  such as for the elbows, is planned for the beta. On the development setup, the left
  thumb's ready pose does not appear, as the touch of that stick is never reported.
- The game's walking animation when Jin follows you around the room (on hold).
- Finished physical combat (see the known limits above), sword physics, armor,
  dismemberment and disarming, and real bow hits.
- Touching Jin's armor, and gestures for sword styles.
- VR menus and HUD, comfort options, in-headset settings and a training area.
- Foveated rendering, frame generation, FSR 4, an installer and long play tests.

## Controls

| Controller | Action |
|---|---|
| Left stick | Move where you look |
| Right stick | Turn |
| Right stick click | Tap for R3, hold 0.8 s to recenter (it buzzes) |
| Hold right stick click, then push the left stick | D-pad (start the push within 0.8 s) |
| Left stick click | L3 (run, gallop). With the scabbard held or the sword drawn: Mushin on and off |
| Left menu button | START |
| A / B (right), X / Y (left) | A / B, X / Y |
| Triggers | LT, RT |
| Right grip | Hold it to draw and keep hold of the katana. Let go to drop, throw or put it away. Near a dropped katana, pulls it to your hand. Otherwise RB |
| Left grip | Hold the scabbard, or pull a dropped one to your hand. Otherwise LB |
| Left stick click, with the scabbard held | Push the hilt up with your thumb (it no longer starts a draw: only the right hand's pull does) |
| Right stick click, with the tanto in the right hand | With `kage_kubi.txt` (work in progress, off by default): Kage-Kubi, blink to the nearest enemy in front, kill him, smoke for a chain ([KAGE-KUBI.md](KAGE-KUBI.md)) |

### Live settings

Create these files next to `GhostOfTsushima.exe`. Changes apply within about a
second, with no restart. Delete a file to return to the default.

| File | Effect |
|---|---|
| `stereo_on.txt` | Stereo 3D |
| `room_scale.txt` | Jin follows your steps |
| `hand_touch.txt` | Jin's hands stop at solid things |
| `physical_blocks.txt` | Unfinished: the real blade blocks, but the enemies do not react yet |
| `window_sparks.txt` | Draw the sparks in the game's window too, for recordings |
| `no_block_effects.txt` | No sparks and no push when the blade blocks |
| `real_hits.txt` | Real swings of the katana hit enemies |
| `game_parry.txt` | The blade makes the game's own blocks and parries |
| `damage_by_hit.txt` | Damage by how hard and where a swing hits |
| `finishers.txt` | Killing swings become the game's finishers and executions |
| `combat_pace.txt` | Jin keeps his own pace in a fight |
| `recoil.txt` | Blocks push the blade and hand back |
| `sparks.txt` | Sparks where the blade meets the world |
| `physical_sword.txt` | The drawn katana stops at solid things |
| `animal_hits.txt` | Real swings hit animals |
| `arrow_deflect.txt` | Swat arrows away with the blade |
| `more_attackers.txt` | `<melee> <archers> <together> <free archers> <crowd> <attacks> <at once> <often> <archer gap>` (tested: `8 8 1 1 8 3`; to test: `8 8 0 1 8 3 3 1`, `together` 1 holds the melee back; `<archer gap>` seconds between archers, default 0.75, 0 the game's volleys, untested) |
| `more_enemies.txt` | `<how often> <how many> <groups>`, then words `size <x>` `garrison <x>` `animals <x>` `cap <n>` `fps <n>` (members of each group, of camps and garrisons, and of hostile animals multiplied). Shipped (war scale, 2026-12-09): `96 48 24 size 9 garrison 9 animals 3`; the same with an empty file |
| `vr_bow.txt` | Unfinished: the bow with the hands |
| `infinite_arrows.txt` | Arrows are not used up; `all`: no ammunition is |
| `infinite_resolve.txt` | Development: Jin's Resolve stays full (heal, revive, Ghost weapons, Mushin, Kage-Kubi); on in bout 213, not confirmed yet |
| `quiver_mesh.txt` | On without the file: Jin's quiver at the right hip on foot and across the lower back in the saddle (its places: back_slot.txt's `quiver_offset`, `quiver_turn`, `quiver_joint`, `quiver_saddle_offset`, `quiver_saddle_turn`, `quiver_lower_back 0` for the old hip spot), its arrows as many as he has; `off 1` turns it off ([LAUNCHER-SETTINGS.md](LAUNCHER-SETTINGS.md)) |
| `enemy_defend.txt` | On without the file: real hits count toward enemies guarding; `off`, `game`, or 1 to 9 ([ENEMY-DEFEND.md](ENEMY-DEFEND.md)) |
| `torso_gadgets.txt` | Unfinished: the gourd and kunai from Jin's body |
| `dismount_draw.txt` | A draw in the air or right after the horse works as on foot: the scabbard's place in the saddle is kept apart from its place on foot; in the air the draw starts as the hand takes the handle and presses `X`, then `LB` every 150 ms until the game draws it (it ignored `LB` in the air in bout 65); for 3 s after landing `LB` is pressed every 150 ms. The file may name the buttons for the air (`X LB` by default) |
| `horse_sword.txt` | The sword drawn in the saddle, and real swings from it: the draw starts as the hand takes the handle and presses `X` (the game's attack from the saddle; `LB` did nothing there in bout 65) every 150 ms until the game draws it. The file may name other buttons (`LB`, `X`, `Y`, `RB`) |
| `self_touch.txt` | Stop empty hands at Jin's body, each other, the hilt and the scabbard |
| `no_touch_haptics.txt` | No buzz when a hand is near or touches something |
| `open_hand.txt` | Open Jin's empty hands |
| `anchors.txt` | Hold the hilt with the game's own grip |
| `fingers.txt` | Unfinished: fingers that bend round things |
| `no_room_steps.txt` | Let his feet slide when he does |
| `no_saddle_lead.txt` | Room scale on the horse: no box over the saddle for the head |
| `no_mount_lead_zero.txt` | Room scale: keep the head's lead when he gets on or off the horse |
| `recenter.txt` | Recenter once (the file is deleted) |
| `eye_offset.txt` | `<forward> <up>` from Jin's head joint in cm (default `0 8`) |
| `hand_offset.txt` | `<length> <depth>` from the grip to the wrist in cm (default `2 3`) |
| `elbow_lift.txt` | `<start> <full>` wrist bend for the elbow lift in degrees (default `25 80`) |
| `no_jin_arms.txt` | Give Jin's arms back to the game |
| `no_body_follow.txt` | Give Jin's body back to the game, except his arms |
| `no_leg_follow.txt` | Turn crouching off |
| `no_body_turn.txt` | Keep Jin's body facing the way the game turns him |
| `no_walk_turn.txt` | Turn Jin the way he walks, as the game does |
| `no_upright.txt` | Keep the game's lean and sideways stance, and turn auto-centre off |
| `no_riding_upright.txt` | Keep the game's lean on the horse, without auto-centre |
| `no_square.txt` | Keep only the sideways stance |
| `no_reach_buffer.txt` | Do not stretch Jin's arms |
| `no_climb_release.txt` | Keep the player's pose while climbing |
| `no_thatch_hop.txt` | Climb down thatch as the game does, without the hop |
| `no_thatch_hide.txt` | Always show Jin's body on thatch |
| `no_roll_release.txt` | Keep the player's arms in rolls |
| `no_move_view.txt` | Smooth the view in the game's own moves (finishers, counters, dash strikes) as everywhere else, instead of holding it on Jin's head |
| `no_pair_hold.txt` | Let Jin and his horse move between the two eyes' images |
| `no_horse_hold.txt` | Let only the horse move between them |
| `no_horse_back.txt` | Send the stick to the game as it is on the horse, so pulling back turns it around |
| `no_horse_turn.txt` | Let the horse you see turn around and curve as the game's does when it backs up |
| `no_horse_straight.txt` | Let it curve, but keep facing the same way |
| `auto_center.txt` | `<foot start> <foot wait>`: how far (degrees) and how long (seconds) you look away, standing, before Jin's body turns to the view (default `40 0.5`) |
| `ride_camera.txt` | `<height time> <cull radius>`: how long the eye's height takes to settle on the horse (seconds, default `0.2`) and how close to the eye armour is hidden in the saddle (cm, default `18`); `0` turns either off |
| `horse_gaze_steer.txt` | Steer the horse by the view and the stick, as the game does, instead of the left stick alone |
| `ride_steer.txt` | `<straight band> <turn rate> <lead>` for the left stick on the horse: how close to straight ahead holds its heading (degrees, `0` to `45`, default `20`), how fast a push fully to the side turns it (degrees a second, `10` to `360`, default `90`; `0` steers from the horse's own heading, as before), and how far the held heading may run ahead of the horse (degrees, `5` to `90`, default `30`) |
| `shadow_distance.txt` | How many times further the sun's shadows reach, `0.5` to `4` (default `2`; `1` is the game's own) |
| `grass_detail.txt` | How many times further the detailed grass reaches, `1` to `4` (default `4`; `1` is the game's own); `foliage.txt`'s `grass` word wins over it |
| `foliage.txt` | The grass system's distances as layers ([FOLIAGE-LOD.md](FOLIAGE-LOD.md)): `grass <x>` (1 to 4), `flowers <x>` (1 to 8, default the grass's), `far <x>` (0.5 to 3, default 1), `bushes <x>` (0.5 to 3, default 1: every mesh's LOD), `blend <s>` (default 3, while the head turns), `still <s>` (default 20, the same change with the view still), `edge <x>` (0.4 to 1, default 1: the morph's end as a share of the ring), `battle <x>` (the cap in a big battle, default `steady_render.txt`'s 3), `align on/off`, `centre on/off`, `off` (the game's own). No file: layered and aligned |
| `cutscene_arms.txt` | The player's share of Jin's calm arms in a cutscene from his eyes, `0` to `1` (default `0.5`; `0` is off) ([CUTSCENE-POV.md](CUTSCENE-POV.md#arms)) |
| `hud.txt` | The game's HUD in VR: the edges of the image (where the HUD is) in front of you, clear in the middle, following the head lazily. Shown in play with the floating UI (`docs/FLOATING-UI.md`, on unless `no_floating_ui.txt`) whether or not the file is there; with it off, only with the file. `name = number` lines, all optional: `distance` (m, `1.4`), `size` (degrees wide, `46`; or `scale`, times that), `band` (part of each side kept, `0.24`), `opacity` (`0.95`), `key` (`0` off; up to `0.9` drops darker pixels), `reanchor` (seconds looking elsewhere before it comes back, `3`; `0` only by angle), `threshold` (degrees turned before it comes back at once, `30`), `smooth` (seconds, `0.35`), `tilt` (degrees below the eyes, `-6`), `follow_pitch` (`1`), `layout` (`1`: five parts, each on a quad of its own around the view; `0`: the band, one quad), `spread` (how far the parts are from the middle, `0.5` to `2`, `1`), `bottom` and `top` (degrees from the head to the rows of parts, `-27` and `2`), `mask` (how much the game's UI pass must change a pixel for it to be HUD, `0.03`; `docs/FLOATING-UI.md`, the HUD split). `notice_max` (seconds a notice may stay the same in the banner's region at the right before it is taken out of the headset, such as the game's "NEW GHOST WEAPON AVAILABLE" card; `8`, `0` keeps it; `docs/UI-AUDIT.md`). `key` is now `0.6` and only used for an image with no copy from before the UI pass. Read again when saved |
| `no_floating_ui.txt` | Turns the floating UI off (`docs/FLOATING-UI.md`): menus, the map and cutscenes on the old small screen fixed where the headset was centred, and the HUD only with `hud.txt` |
| `no_hud_split.txt` | Read at start. Leaves out the HUD split (`docs/FLOATING-UI.md`): no hooks on the game's command lists, no copy of the image from before its UI pass; the HUD's parts then use the key (bright pixels only) |
| `floating_screen.txt` | The floating UI's screen. `name = number` lines, all optional: `distance` (m, `2.2`), `width` (m, `2.4`), `curve` (`1`; `0` flat), `drop` (degrees below the eyes, `10`), `follow_angle` (degrees, `60`), `follow_after` (seconds, `2`; `0` only placed when it opens), `follow_move` (m, `0.75`), `reopen_gap` (seconds, `1`), `smooth` (seconds, `0.45`), `max_height` (degrees, `90`: a tall image is made narrower past it). Read again when saved |
| `neck_offset.txt` | `<back> <down>` from the eyes to the base of the neck in cm (default `10.5 14.7`) |
| `no_sword_draw.txt` | Give the sword and its buttons back to the game |
| `no_sword_hold.txt` | Leave what he holds where the game puts it |
| `no_sword_turn.txt` | Keep the katana and scabbard the way the game turns them |
| `sword_curve.txt` | `<radius> <level>`: the blade's curve in cm (default `600 16`; `0` is straight) |
| `sword_weight.txt` | The blade's weight, `0` (off) to `2` (default `1`) |
| `force_pull_speed.txt` | How fast dropped items come to your hand, `20` to `1000` cm/s (default `290`) |
| `realistic_grab.txt` | Pick things up only within 45 cm, with no force pull |
| `no_highlight.txt` | Never light up the scabbard |
| `no_sword_body.txt` | Let the drawn katana go through Jin's own body (docs/SWORD-BODY.md) |
| `no_ground_rays.txt` | Land dropped items level, at the height of Jin's feet |
| `no_blade_stick.txt` | Never stick the katana in the ground |
| `show_head.txt` | Show Jin's head |
| `no_view_fill.txt` | Use square pixels instead of filling the headset's view |
| `cutscene_hold.txt` | Use the game's own camera on the virtual screen |
| `no_cutscene_pov.txt` | Never show a cutscene from Jin's eyes ([CUTSCENE-POV.md](CUTSCENE-POV.md)) |
| `cutscene_skip.txt` | Hold A 2 s to skip a cutscene: on with no file or an empty one; `off`, or its numbers ([CUTSCENE-SKIP.md](CUTSCENE-SKIP.md)). **Shipped `off` in 0.2** (its path into the spirit start needs more testing) |
| `challenge.txt` | The challenge that replaces the standoffs: `radius` (m, default 40), `first` (how far the first flash reaches), `front`, `nokill` ([CHALLENGE.md](CHALLENGE.md)) |
| `mushin.txt` | Mushin: `drain <s>` (seconds per Resolve, default 3; 0 the old one-time cost), `swing <x>` (Resolve per draw-cut, 0.35), `speed <x>` (the run in the focus, times the sprint, default 2), `locomotion native` ([MUSHIN.md](MUSHIN.md)) |
| `damage.txt` | Hits to kill each kind of enemy (normal 5, brute 6, Oni 8, Oni brute 9, elite 8, boss 6, since 2026-12-09; before 4 5 6 7 6 5); easy: one fewer; `hits <class> <n>`, `hits off`. Experimental |
| `tanto.txt` | The tanto: `stab <x>` (its stabs' damage against the katana's, default 1), `backstab cone <deg>` (180, the default: from any side), `backstab reach <cm>` (35), the lethal tanto: a neck or head stab is lethal (normal enemies die, elites and bosses take `lethal_damage <x>` of their health, 0.5) with no animation; hold the tanto's hand's trigger (pinched beside the katana: the other hand's) to ask the game's assassination instead (`assassinate trigger\|always\|off`, `lethal head\|neck\|both`) |
| `hand_to_hand.txt` | Fists and forearms: `fist_gate`, `fist_form`, `head_knock <m>` (the head punch's knock-back), `head_launch on|off|<m> [<s>]`, `head_launch_speed <cm/s>`, `head_launch_quiet <ms>` (a hard head punch launches him like the parry kick; on, 700 cm/s, 4 m in 0.5 s), `head_joint on|off`, `head_reach <cm>`, `head_at <cm>` (a punch is on the head within 18 cm of his neck joint or above it, else from 140 cm) |
| `chi_homura.txt` | Chi-Homura: `test` lights the fire blade on every draw; the right trigger held 0.5 s with a sword in the right hand by default; `gesture pose` the scabbard and hilt pose, `gesture click` the right stick click; `hold <s>` ([CHI-HOMURA.md](CHI-HOMURA.md)) |
| `reins.txt` | The free reins: `auto_grab on` (the hands on the reins at mounting, the old way), `rope through on/off/<cm>` |
| `legends_enemies.txt` | Legends Oni in single player: Oni rules, and their masks at spawn ([LEGENDS-ENEMIES.md](LEGENDS-ENEMIES.md)). Shipped with no `chance`: the Mongols stay the game's, and the Oni looks go on the mod's Oni members only |
| `oni.txt` | Oni groups beside the Mongols, through the spawn system: claimed rosters whose fighters get the Oni archetype and its Legends class rules (2026-12-14, [LEGENDS-ENEMIES.md](LEGENDS-ENEMIES.md) phase 3). Words: `groups <n>`, `size <n>`, `every <s>`, `near <m>`, `far <m>`, `adopt <m>` (also claim a standing roster near Jin), `genuine` (the old Legends kinds), `kind`. Off with no file; shipped `groups 2 size 3 every 45 near 40 far 150` |
| `legends_world.txt` | `red`: the Legends red where live Oni are, `strength <x>`, `saturation <x>` (shipped `red strength 0.7 saturation 0.75`: the sun turns red, no overlay); held off in the prologue, cutscenes and loads; `probe` logs only |
| `native_stereo.txt` | Off with no file (0.2 renders with alternate eyes). `on`: an early test with both eyes rendered in the same game frame, **not true native stereo yet** (leaf shadows flicker); it never falls back to alternate eyes by itself: it says why and closes the game; `on fallback` allows it ([NATIVE-STEREO.md](NATIVE-STEREO.md)) |
| `stereo_profile.txt` | Native stereo's own profile, used only while native stereo's pairs run (alternate eyes keep `foliage.txt` and `shadow_distance.txt`): `grass` (2), `flowers` (2), `far` (1.5), `bushes` (1.5), `shadows` (1, the sun's distance), `near` (3: the sun's sharp shadows to about 27 m; `near game` the game's 4.3 m in the headset), `lod` (3, when `native_stereo.txt` has no `lod_scale=`), `off`. Live ([NATIVE-STEREO.md](NATIVE-STEREO.md) B13-profile) |
| `upscale.txt` | `sharpen <x>`: each eye sharpened on its own (the launcher's Picture page: Sharpness; shipped `sharpen 0.6`); `fsr per_eye` needs `native_stereo.txt` `on` ([UPSCALE.md](UPSCALE.md)) |
| `head_view.txt` | Jin's head left out of the main view only, his shadow keeping it: on with no file (shipped `on`); `off`, `probe`, `radius <cm>` (default 52), `follow on/off` (on: the head turns with the headset) ([HEAD-SHADOW-PLAN.md](HEAD-SHADOW-PLAN.md)) |
| `tutorials.txt` | The game's tutorial pop-ups: off with no file (shipped `off`); they are completed for the player once the prologue is complete; `on` the game's own, `probe` logs |
| `progression.txt` | The flat game's progression cards (new tool, new item, the level-up's techniques screen) stamped out: off with no file (shipped `off`); `on` the game's own, `probe` logs |
| `prompt_stop.txt` | A new item's card no longer pauses the game: answered with A, else the stop lifted; on with no file; `confirm`, `release`, `probe`, `off` ([ITEMS-AND-INVENTORY.md](ITEMS-AND-INVENTORY.md)) |
| `menu_button.txt` | The menu button in play: `vr` (the mod's VR menu, never the game's START; the default) or `game` (the old way); `pause on/off`, `screen on/off` (a game menu screen shown on the floating screen). Shipped `vr`, `pause on`, `screen on` ([VR-MAIN-MENU.md](VR-MAIN-MENU.md), [GAME-MENU.md](GAME-MENU.md)) |
| `main_menu.txt` | The title menu cut down; `vr on/off`: the VR main menu in the boot's realm (shipped `vr on`); `yard on`: the practice yard ([VR-MAIN-MENU.md](VR-MAIN-MENU.md)) |
| `equipment.txt` | Jin's weapons recorded beside each game save and applied when it loads: on with no file (shipped `on`); `off`, `probe` ([EQUIPMENT-PERSISTENCE.md](EQUIPMENT-PERSISTENCE.md)) |
| `map_scroll.txt` | The map on a scroll on Jin's right forearm: grip it with the left hand to open the map, let go to close it; `quiver`: the right thumb on its rest at the quiver instead; off with no file and **not shipped** (until it is seen in the headset) |
| `story.txt` | The story stamp and the spirit start: `stamp` (with `dry`, `nogifts`, `noshore`), `at_grant` (the spirit start, the default with `stamp`), `at_start`, `probe`, `voices`; gifts off unless `gifts`. Shipped as `stamp` (the spirit start on for players); off with no file ([STORY-STAMP.md](STORY-STAMP.md)) |
| `battlefield.txt` | The game's pool of roadside dead opened up: `dead_spacing <m>`, `dead_cap <n>` (shipped `dead_spacing 30 dead_cap 16`), `nodead`, `probe` ([BATTLEFIELD-DEAD.md](BATTLEFIELD-DEAD.md)) |
| `overrun.txt` | Everything overrun: `camps` (occupied, into the mod's save only), `towns` (garrisoned), `no_friendlies`; shipped with all three ([OVERRUN-MAP.md](OVERRUN-MAP.md)) |
| `gear.txt` | Legends gear: drops, body slots and the hip satchel (shipped `on`) ([LEGENDS-GEAR.md](LEGENDS-GEAR.md)) |
| `save.txt` | The game's saves in `<game>\TsushimaVR Save\`: `carry` (the default: the original saves carried over the first time), `fresh`, `original` ([MOD-SAVE.md](MOD-SAVE.md)) |
| `flat_ff.txt` | Flat mode only (`flat_mode.txt`): the cutscene fast-forward. `auto` (the default with an empty file: each cutscene fast-forwarded after `arm` seconds, B or Escape stops it), `hold` (hold A, Enter or Space), `off`; and `cutscene_skip.txt`'s numbers. Not shipped |
| `debug_panel.txt` | The see-through debug panel lower left in the headset (shipped `on`); both stick clicks (L3+R3) show or hide it |

Other trigger files in the source are diagnostics: the launcher's Debug page (with `launcher_dev.txt`) lists them, and
[docs/DEBUG-TOOLS.md](DEBUG-TOOLS.md) says how to run a debug bout and read its log, crash
dump and video with `tools/debug/`.
The launcher, `TsushimaVR.exe`, changes the settings in this table, and those in
[docs/LAUNCHER-SETTINGS.md](LAUNCHER-SETTINGS.md).

## Roadmap at a glance

| Gate | Meaning | Status |
|---|---|---|
| **G0** | Probe DLL loads, camera found and overridable in flat mode | ✅ |
| **G1** | **In-game VR**: stereo + 6DoF, HUD, cutscenes, playable | ✅ 0.2 (v0.2.13): stereo by alternate eye rendering (one eye per game frame) and 6DoF with recentering; the HUD on floating panels, menus, maps and loading on a floating screen; a VR main menu, the menu button opens the mod's VR menu, and seamless boot. 🔜 native stereo (both eyes in one frame) is planned for the next update |
| **G2** | Embodiment: body, hands, holsters, crouch, climb | ✅ Jin's arms, spine and body follow the player, fingers bend round what they hold, hands stop at solid things, crouching sneaks, room scale with stepping legs, and his head hidden in the view only. Holsters: the katana's scabbard, the tanto's sheath and gadgets on his body. 🟡 squeezing through gaps, running by swinging the arms, the head following the headset in his shadow. Climbs are left to the game; no foot tracking |
| **G3** | Sword combat: swing intent, block/parry/intercept, duels | ✅ real hits by power and place, the game's blocks, parries, perfect parries and counters from the real blade, enemies that block, sidestep and parry, sparks and clashes, finishers, the challenge (chain-slash) and Mushin. 🟡 hits to kill, backstabs, dismemberment, spear parries, arrow swats, hand-to-hand and the jutsu signs |
| **G4** | Bow + ghost tools physically controlled | ✅ the VR bow (pinch, nock, draw, loose) and gadgets on Jin's body with the game's models; 🟡 gadgets leaving along the hand's line, the quiver's arrow count, and loot (drops, equipping on the body, the hip satchel) |
| **G5** | VR-first redesign: styles, encounters, progression vertical slice | 🟡 0.2, the Samurai update: the spirit start (a New game plays the intro ride, then wakes Jin's spirit on the shore), the flat game's story and progression cards being stamped out, an overrun Tsushima, Legends Oni beside the Mongols, bigger groups, loot, and the skills and jutsu |

Milestone-level detail with acceptance evidence:
[docs/CYBERPUNK-PARITY-PLAN.md](CYBERPUNK-PARITY-PLAN.md).

## Requirements (target)

| | |
|---|---|
| Game | Ghost of Tsushima: Director's Cut (Steam/Epic), build pinned in [docs/BUILDS.md](BUILDS.md) |
| OS | Windows 10 21H2+ / Windows 11, x64 |
| Runtime | OpenXR (Virtual Desktop VDXR, SteamVR, Quest Link) |
| GPU | D3D12, 8 GB+ VRAM (dev box: RX 9070 XT 16 GB) |
| Headset | Any OpenXR HMD with 6DoF; Index/Touch/Vive controller profiles |

## Vision

- **Stereo + 6DoF first.** True per-eye rendering, head tracking, world scale, OpenXR
  (VDXR / SteamVR / Quest Link), depth submission, comfort options.
- **You are Jin.** First-person camera at the eyes, a visible full-body avatar driven
  by VRIK (head + hands + optional trackers), hand collision, physical holsters.
- **The blade is the interface.** Swings are tracked, not button-mashed. Blocks,
  parries, deflections and blade interceptions are resolved by real blade-vs-blade
  contact, then handed to the game's own combat reactions.
- **The bow is a bow.** Nock, draw length → power, anchor, release, ballistics.
- **VR-first game design.** Stances become styles with distinct physical mechanics and
  perks; encounters are re-tuned for roomscale duels; HUD becomes diegetic where possible.
- **Modern VR features.** Asymmetric per-eye projection, fixed foveated rendering,
  reprojection, OSR/AFW reconstruction, haptics, calibration, seated/standing modes.

## Want to help?

This is a good moment to join: the architecture is written down, the probe and
VR pipeline are proven, and the hard problems are well scoped.

- **Reverse engineering:** telling invisible walls from real ones with the game's rays,
  enemy hitboxes and the native damage
  path, and a way to render a second view in the same game frame.
- **D3D12 rendering:** a same-frame second eye, off-axis projection, depth capture
  and submission, per-eye upscalers.
- **Animation/IK:** hip and leg tracking, arm reach, blending with the game's animations, and
  fingers that close around things. Jin's arms already use the drawn skeleton.
- **QA:** scripted headset sessions, regression captures, patch-day validation.
- **Docs:** keeping RE notes and the parity plan current.

Open an issue with what you can test (headset, runtime, GPU, game build) before
sending a PR. See [CONTRIBUTING.md](../CONTRIBUTING.md).

## Documentation

> **Some of these documents are older than the current code.** The camera, XR
> pipeline, proxy body and IK documents still describe earlier approaches. For
> example, the "palette camera" turned out to be skeleton data. Start with
> "Current findings" in [docs/RE-NOTES.md](RE-NOTES.md) and the comments in
> `src/game/CameraProbe.cpp`, `src/game/CameraMath.h`, `src/game/NativeArms.h`,
> `src/game/NativeSpine.h` and `src/render/FrameCapture.h`.

Every document, by area, with its status: [docs/README.md](README.md). Old records are in
[docs/archive/](archive/).
