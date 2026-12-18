# Controls (Quest 3 / Touch)

The source of truth for the launcher's Controls page (`src/launcher/ControlsTable.h` holds the same rows, same labels, same order; `controls_guide_selftest` checks the table). Read from the code on 2026-12-04 (HeadTracking.cpp input mapping, SwordButtons.h, StickShift.h, HorseCall.h, TorsoGadgets.h, BowGrips.h, Reins.h, ReinSteer.h, ReinMount.h, StandoffInput.h, BladeWipe.h, HeavySwing.h, CalibrationPrompt.h, Comfort.h, LauncherCore.h defaults), and brought up to date with `feat/alpha-next` at ddf670e (the guard by the sword's pose only, the reins of bouts 134 to 139, `intro_horde.txt`).

- **Replaces**: the Xbox pad button the mod presses in the game's own pad object (no driver; since 2026-12-15 ViGEmBus is legacy, only with `vr_input.txt vigem`). None: the game has no button for it.
- **Default**: On = works with the launcher's default (tested) settings; Option = off until turned on.
- **Status**: Tested = seen working in the headset; New = built and on, not confirmed in the headset yet (the page marks it "Not tested yet", so it promises nothing); Changing = the owner has decided a new gesture or spot that is being built (the page marks it "Changing soon").
- **Tabs** of the launcher's page (`controls::Context`, one word each): Movement = Basics and Comfort; Sword = Sword, Defence and Challenge; Riding = Horse; Gear = Bow and Gadgets; Menus = Jutsu and Menus (2026-12-18: the signs are set in the VR menu's Skills page).
- **Brought up to date 2026-12-18** (`feat/launcher-art`, the owner: "update the controls and any other stale information"): Interact says the right trigger or Y; Ki sense, the Iai Flash, Hit the fallen, Shield, the Jutsu group and Body are rows of the launcher's table and the VR guide; the challenge's own Flash and Chain-slash rows are gone (the call mode has none); the thumb push fills Ki in combat; the guide opens with the guide seal.
- **🧪 PSVR2 Sense** (2026-12-14, `game/SenseControls.h`, [PSVR2.md](PSVR2.md), needs a PSVR2 tester): `controller.txt` (Auto or `sense`) and `handedness.txt` (Auto, `right`, `left`). With Sense controllers a held katana's grip lets go only after 120 ms under 0.2, touch buzzes need a squeeze, and Auto handedness is Right. The D-pad below works on Sense as on Touch.
- **No thumb rest** (2026-12-12, `game/ThumbSense.h`, `thumb_rest.txt`): every "thumb rest" below means the thumb rest (or, on controllers without one, the thumb resting on the stick: touched, not pressed, inside the dead zone, for 80 ms). Face buttons never count. Which one is read is the player's pick only (2026-12-14: no Auto, the mod never switches by itself): the launcher's Controls page has a **Thumb rest** pick under the title, Yes (no file, `yes`, or an old `auto`: the thumb rest) or No (`no`: the thumb on the stick; pick it on PSVR2 Sense, Index, WMR and Vive wands). What the controller reports (a bound thumb-rest source per hand, the interaction profile, the PSVR2 detection, the names) is logged once (`thumb sense: check: ...`) and kept in `tsushimavr_state.txt` (`thumb_rest_controller=`, `thumb_rest_check=`); when it disagrees with the pick, the launcher shows **⚠ Check Thumb Rest Settings** under Play, which opens Controls. The one-hand seal without a real thumb rest is held 0.5 s, not 0.3.

## Basics

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Move | Left stick, where you look | Left stick | Left, Stick | - | On | Tested |
| Walk | Step in your room | Left stick | None, None | `room_scale.txt` | On | Tested |
| Turn | Right stick | Right stick | Right, Stick | - | On | Tested |
| Look | Turn your head | Camera | None, None | - | On | Tested |
| Run | Press left stick in (always the run since 2026-12-18: Mushin no longer takes L3; with the left grip on the scabbard it also pushes the hilt up, the thumb push) | L3 | Left, StickClick | - | On | Tested |
| Jump, climb | A button | A | Right, A | - | On | Tested |
| Interact | Right trigger or Y button (the right trigger is the auto-interact, [AUTO-INTERACT.md](AUTO-INTERACT.md); the left Y is the game's interact) | RT | Left, Y | - | On | Tested |
| Crouch | Crouch for real, or tap right stick in (one decision: crouched when you crouch or after a tap, standing when you stand up or tap again; a tap while you are down stands the samurai up until you stand. Not with the katana drawn, in a fight, riding or in a scene: there the game's crouch button is the dodge, so the tap is refused and logged. With the tanto in hand the tap is Kage-Kubi; with `chi_homura.txt` `gesture click` and the scabbard and the hilt gripped it is Chi-Homura) | B, crouches the samurai (sneak.txt) | None, None | `no_leg_follow.txt` | On | New (the tap) |
| D-pad | Hold R stick in, push L stick (the right stick held in, the left stick pushed up, down, left or right; on every controller, PSVR2 Sense too) | D-pad | Both, DPad | - | On | Tested |
| Raiken | Fists at ribs, thumbs on rests (or, on controllers without one, resting on the sticks) | None | Both, GripTrigger | `raiken.txt` | On | New |
| Ibuki | Fists at ribs, thumbs up (off the thumb rests, or, on controllers without one, off the sticks) | None | Both, GripTrigger | `ibuki.txt` | On | New |
| Ki sense | Focus at right ear: Ki marks. While the focused hearing is held, an up, down or even mark over each enemy within 30 m (his Ki level against yours), the Ki written over the close ones ([KI-LEVELS.md](KI-LEVELS.md) 5) | None | Right, Grip | `ki_levels.txt` (shipped off: a development switch the owner tunes first) | Option | New |
| Focused hearing | A free hand's grip cupped at the right ear (FocusGrip.h, since 2026-12-16 the right ear only): the game's focus while held, let go to end it (`focus_grip off` in `map_scroll.txt` turns it off; the bow takes a left grip at its spot by the left side of the head first) | View (touch pad press) | Either, Grip | `map_scroll.txt` | On | New |

## Comfort

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Recenter | Hold right stick in | None | Right, StickClick | - | On | Tested |
| Calibrate | Arms out in a T at start | None | None, None | `no_calibration_prompt.txt` | On | New |
| Skip calibration | B button | None | Right, B | `no_calibration_prompt.txt` | On | New |
| Snap turn | Flick right stick | Right stick | Right, Stick | `turn_mode.txt` | Option | New |
| Calibrate anytime | Hold a T for 3 s | None | None, None | `auto_calibrate.txt` | Option | New |

## Sword

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Draw sword | Grip the hilt, pull | LB | Right, Grip | `no_sword_draw.txt` | On | Tested |
| Hold scabbard | Left grip on the scabbard | None | Left, Grip | `no_sword_draw.txt` | On | Tested |
| Thumb push | Scabbard, left stick in: +Ki (the koiguchi, [KOIGUCHI.md](KOIGUCHI.md); in combat Ki fills while the hilt is up and 1 s after: ki.txt `koiguchi_regen`, x2 the regen) | None | Left, StickClick | `no_sword_draw.txt` | On | Tested (the Ki boost: New) |
| Mushin | Weapon held, fists at ribs: a weapon in one hand (or two hands on its handle, or a weapon in each), the other hand a closed fist (grip and trigger), both chambered at the sides of the ribs as Raiken's, thumbs on the rests (or on the sticks); held 0.3 s to begin (1 Ki), held 1 s again to end, or sheathe ([MUSHIN.md](MUSHIN.md#the-stance)). The left grip on the scabbard and L3 no longer begin it (`kick l3` in `mushin.txt` brings that back for a test) | None | Both, GripTrigger | `mushin.txt` | On | New |
| Iai Flash | Fast draw, slow-motion chain: a fast draw from the scabbard only (the pull in hand is off since 2026-12-18) is the flash on the enemy ahead; a kill by it pays 1 Ki and slows the world for 2 s, where every fast stroke flashes again (the chain) ([IAI-FLASH.md](IAI-FLASH.md)). A row of the launcher's table and the VR guide since 2026-12-18 (the challenge's Flash and Chain-slash rows went) | None | Either, Grip | `iai.txt` (a development switch, on without the file; `off` in it turns it off) | On | New |
| Sheathe | Slide the blade in, let go | D-pad right | Right, Grip | `no_sword_draw.txt` | On | Tested |
| Light attack | Swing | X | Right, Grip | `real_hits.txt` | On | Tested |
| Stab | Thrust the point | X | Right, Grip | `real_hits.txt` | On | Tested |
| Heavy attack | Big two-hand swing | Y | Both, Grip | `no_heavy_swing.txt` | On | New |
| Two hands | Left grip on the hilt too | None | Both, Grip | `anchors.txt` | On | Tested |
| Finisher | Killing swing | X | Right, Grip | `finishers.txt` | On | Tested |
| Two-hand finisher | Both hands on the katana (or a sword taken from an enemy), hold the right trigger, strike: on the head or neck the beheading, anywhere else one of the game's finishers, never the same twice in a row; not on bosses and duelists, nor through a raised guard, and on a brute or an elite only when the strike kills by itself. Without the trigger, a plain cut ([KATANA-FINISHERS.md](KATANA-FINISHERS.md)) | None | Both, Trigger | `finishers.txt` (`two_hand`) | On | New |
| Drop sword | Let go | None | Right, Grip | `no_sword_draw.txt` | On | Tested |
| Throw sword | Swing and let go | None | Right, Grip | `no_sword_draw.txt` | On | Tested |
| Force pull | Grip, sword within 2 m | None | Right, Grip | `realistic_grab.txt` | On | Tested |
| Plant sword | Drop it point first | None | Right, Grip | `no_blade_stick.txt` | On | Tested |
| Wipe blade | Left trigger on blade, slide | D-pad right + right stick | Left, Trigger | `blade_wipe.txt` | On | New |
| Draw tanto | Crouch, grip at waist, pull: the nearest thing under the palm is taken, crouched or not ([TANTO.md](TANTO.md), [GRAB-SYSTEM.md](GRAB-SYSTEM.md)) | None | Right, Grip | `tanto.txt` | On | New |
| Hit the fallen | Cut or strike a corpse: the flesh sound, a jolt, blood and a pulse in the hand ([game/CorpseHit.h](../src/game/CorpseHit.h), 2026-12-18) | None | Either, Grip | `corpse_hits.txt` (a development switch, on without the file) | On | New |
| Kage-Kubi | Unseen, tanto, tap stick in: the right stick click, kept from the game; only at an enemy unaware of you, or in Kage-Kubi's own smoke ([KAGE-KUBI.md](KAGE-KUBI.md)) | None | Right, Stick click | `kage_kubi.txt` (a development switch, off without the file; the file turns it on) | On | New |

## Defence

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Block | Blade across the attack | LB | Right, Grip | `game_parry.txt` | On | Tested |
| Parry | Swing into the attack | LB, timed | Right, Grip | `game_parry.txt` | On | Tested |
| Perfect parry | One hand or both, last moment | LB, last moment | Both, Grip | `game_parry.txt` | On | Tested |
| Deflect arrows | Swat them with the blade | LB | Right, Grip | `arrow_deflect.txt` | On | Tested |
| Dodge, roll | B button | B | Right, B | - | On | Tested |

## Challenge (the standoffs' rows before 2026-12-08)

Since 2026-12-18 (`challenge.txt` `mode call`, the default) the start calls the enemies ahead and gives one more Ki slot, filled, for the Iai Flash; the challenge has no flash or chain-slash of its own, so the launcher's table keeps only Start challenge (Grip scabbard, left thumb rest; Changing). The war horn is shelved. The rows below are the old standoff's, kept for the record.

## Standoffs

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Start standoff | Grip scabbard, left thumb rest (or, on controllers without one, left thumb resting on the stick) | D-pad up | Left, ThumbRest | `standoffs.txt` | On | Changing |
| Wait | Right hand still on the hilt | Hold Y | Right, Grip | `standoffs.txt` | On | Changing |
| Strike | Draw-cut as he attacks | Release Y | Right, Grip | `standoffs.txt` | On | Changing |

## Horse

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Call horse | Thumb rest or stick, at mouth: the thumb rest (or, on controllers without one, the thumb resting on the stick) with that hand at the mouth | D-pad left | Either, ThumbRest | - | On | Tested |
| Mount | Grab the lit reins | Y | Either, Grip | `no_rein_mount.txt` | On | New |
| Ride on | Push the reins forward | Left stick | Either, Grip | `reins.txt` | On | New |
| Steer | Rein hand to a side | Left stick | Either, Grip | `reins.txt` | On | New |
| Slow, stop | Pull the reins back | Left stick | Either, Grip | `reins.txt` | On | New |
| Back up | Keep pulling back | Left stick | Either, Grip | `reins.txt` | On | New |
| Gallop | Whip the reins, a few times | L3 | Either, Grip | `reins.txt` | On | New |
| Let go | Reins drop, horse stops | None | Either, Grip | `reins.txt` | On | New |
| Dismount | Y button | Y | Left, Y | - | On | Tested |
| Stick steer | Left stick beats the reins | Left stick | Left, Stick | - | On | Tested |
| Stick back up | Left stick straight back | None | Left, Stick | `no_horse_back.txt` | On | Tested |
| Saddle draw | Grip the hilt, pull | X | Right, Grip | `horse_sword.txt` | On | Tested |
| Air draw | Draw while jumping off | X, LB | Right, Grip | `dismount_draw.txt` | On | Tested |
| Saddle tanto | Grip at waist, pull: as on foot; its tip at the sheath's mouth puts it back, letting go anywhere else sends it back by itself ([TANTO.md](TANTO.md)) | None | Right, Grip | `tanto.txt` (`saddle`) | On | New |
| Air assassination | Tanto out, leap onto an enemy (A to leap; a jump or a roof does too): land on them or stab in the air ([TANTO.md](TANTO.md)) | None | Right, Grip | `tanto.txt` (`air`) | On | New |
| Air dash | The tanto or the katana in the hand (the same assassination with either), the right trigger held as you leap off the horse or while in the air: a dash in slow motion to the enemy you look at (or the nearest ahead); your stab or cut is the kill, and with none it strikes by itself ([TANTO.md](TANTO.md)) | None | Right, Trigger | `tanto.txt` (`air dash`) | On | New |

## Bow

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Take bow | Left grip behind left shoulder | LT | Left, Grip | `vr_bow.txt` | On | New |
| Take arrow | Right grip at right hip | None | Right, Grip | `vr_bow.txt` | On | Changing |
| Draw bow | Arrow at the string, pull | RT | Right, Grip | `vr_bow.txt` | On | New |
| Aim | Point the bow | Right stick | Left, Grip | `vr_bow.txt` | On | New |
| Shoot | Let go of the arrow | RT release | Right, Grip | `vr_bow.txt` | On | New |
| Put bow away | Let go of the bow | LT release | Left, Grip | `vr_bow.txt` | On | New |

The nock (`bow_nock.txt`, BowNock.h): bring the arrow hand to the bowstring. Within 25 cm of the string (20 cm behind the arrow rest, up to 35 cm above or below the nocking point), behind the bow and at any reasonable angle across it (up to 65 degrees off square), the arrow snaps onto the string with a tick in both hands. A hand in front of the bow does not nock. The draw is measured from the rest back to the hand, behind the bow only: RT past 20 cm, full at 36 (30% shorter than the 28 and 52 before bout 197); a hand in front of the bow draws nothing. With an arrow on the string, the game's own aim and draw animation has half of Jin's arms (75% in bout 197), turned onto your line (BowAnim.h): the aim, the draw and the release are your hands'. The arrow is solved from the posed hands whatever the share: its nock at your right hand, its front on the arrow rest of the bow hand (ArrowNock.h). `string <cm>` (up to 35), `brace <cm>`, `span <cm>`, `angle <deg>`, `snap 0` (the old 20 cm nock), `start <cm>`, `full <cm>`, `margin <cm>` and `anim <0 to 1>` (0: the arms all yours, as before) in the file change it, read live while playing. Not tested in the headset yet.

## Gadgets

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Kunai | Grip left forearm, throw | RB | Right, Grip | `torso_gadgets.txt` | On | Tested |
| Map scroll | Grip the small scroll on your right side, above the smoke bomb, with the right hand (`map_scroll.txt` `forearm`: on the right forearm, with the left hand): the game's map opens (the mod presses START, then LB to the Map tab); let go to close it (`map_scroll.txt` `quiver` instead: right hand at the quiver, ONLY the right thumb on its thumb rest (or, on controllers without one, resting on the stick) for 0.3 s; any trigger, grip or button cancels) | START, LB | Left, Grip | `map_scroll.txt` | Option | New |
| Sticky bomb | Grip belt front, throw: on the belt at the gourd's height, two places left of the gourd, just right of the middle (moved from the right chest, 2026-12-14) | RB | Right, Grip | `torso_gadgets.txt` | On | New |
| Smoke bomb | Grip belt by gourd, throw: on the belt just left of the gourd (moved from over the right shoulder, 2026-12-14) | RB | Right, Grip | `torso_gadgets.txt` | On | New |
| Take gourd | Grip low on right hip | None | Right, Grip | `torso_gadgets.txt` | On | Changing |
| Heal | Gourd at mouth, trigger | D-pad down | Right, Trigger | `torso_gadgets.txt` | On | Tested |
| Sling weapon | Let go behind right shoulder: a taken enemy weapon goes onto your back (a spear across it, a sword hilt up, a mace or an axe head up); a shield goes flat across your back, its face out (it does not guard there; let go behind the left shoulder stows it too). The weapon and the shield have two places, each on its own, the weapon over the shield. Slinging another into a full one puts the new one there and drops the old one. Kept with the save's equipment record ([game/BackSlot.h](../src/game/BackSlot.h)) | None | Either, Grip | `back_slot.txt` | On | New |
| Take from back | Grip behind right shoulder with a free hand, whatever the other hand holds: the slung weapon (or the shield) comes into that hand. With both there, the right hand takes the weapon and the left hand the shield | None | Either, Grip | `back_slot.txt` | On | New |
| Put back | Let go slowly | None | Right, Grip | `torso_gadgets.txt` | On | Tested |
| Shield | (on the Gear tab, with the back slot) Brace a blow, or bash with it: a taken shield's face toward a kick, a bash or a brute's smash braces (no damage, a shove back); swung or run shield-first into an enemy it bashes (hard enough: he flies) ([game/ShieldBash.h](../src/game/ShieldBash.h), [ShieldBrace.h](../src/game/ShieldBrace.h)) | None | Either, Grip | `enemy_weapons.txt` (`noshield_bash`, `noshield_brace`) | On | New |

## Jutsu

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Seal stance (clap) | Both grips and triggers, controllers together at the chest, empty hands, 0.3 s; then tip a hand about 90° and hold ([JUTSU.md](JUTSU.md) 2.3) | None | Both, Grip + Trigger | `hand_signs.txt` | On | Changing |
| One-hand seal | Any free hand a fist with the thumb on the rest (grip, trigger and thumb rest) held still at the middle of the chest, 0.3 s (on controllers without a thumb rest: grip, trigger and the thumb resting on the stick, 0.5 s; no thumb sensor at all: grip and trigger, 0.5 s); then tip it forward, back, in or out and hold; the other hand may hold a weapon ([JUTSU.md](JUTSU.md) 2.3b) | None | Either, Grip + Trigger + Thumb rest | `hand_signs.txt` | On | New |
| Fist seal | Both free fists knuckle to knuckle at the chest, 0.3 s; then tip them together (right is out, left is in); the same spells, empowered ([JUTSU.md](JUTSU.md) 2.3c) | None | Both, Grip + Trigger | `hand_signs.txt` | On | New |
| One-hand spells | Forward Bunshin (the shadow double; Ghost Host until 2026-12-18); out then forward Genjutsu; out then out the guide; the arts by school (next row) | None | Either, Grip | `hand_signs.txt` | On | Changing |
| Arts (school, then art) | Gofu, Hitodama, Tsukumo, Onibi, Ikazuchi, Urami, Sumigakure ([JUTSU.md](JUTSU.md) 2.0): the school's sign, a moment at the clasp (or hold the next sign 0.1 s longer), then the art's. Two hands: Elements left forward, Spirit right back, Combat both back, Stealth left back with right forward; then right forward strikes or sends out, left forward raises, left back draws in, right back veils. One hand: Elements in, Spirit back, Combat out, back, Stealth out, in; then forward, in, out or back | None | Both or either | `hand_signs.txt` (`settle`) | On | Changing |
| Jutsu level (table) | 1, 2 or 3 signs in a row: a jutsu's level is the signs of its chain made, up to the rank learned ([JUTSU-SIGNS.md](JUTSU-SIGNS.md)) | None | Both, Grip + Trigger | `hand_signs.txt` | On | New |
| Sign picker (table) | Skills, an art, Signs: record. The VR menu's Skills page, an art, **Signs**, then **Clap** or **Seal** and make up to three signs ([JUTSU-SIGNS.md](JUTSU-SIGNS.md#editing-in-vr-recording-by-doing)) | None | Right, Trigger | - | On | New |
| Gesture guard (table) | A stance keeps its hands: the clap, a seal, both fists or Mushin held keep the horse call, the map scroll, the focus grip and the belt gadgets off their hands ([GESTURES.md](GESTURES.md)) | None | Both, - | `vr_input.txt` (`gesture_guard off`) | On | New |
| ⛩ Shuradō: Kanashibari | A secret jutsu, two hands only (the clap's seal stance): its sign is not shown to players. The onryō can take its enemies to the realm they sent it to ([JUTSU.md](JUTSU.md) 2.8) | None | Both, Grip + Trigger | `kanashibari.txt` | On | New |

## Menus

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Motion guide | Guide seal opens, B closes (the guide seal: one hand out, out; it also opens by itself once; since the hand signs, 2026-12-07, the full prayer clap is the seal stance; a quick clap let go within 1 s, `hand_signs.txt` `menutap 1`, opens it; `docs/VR-MENU.md`) | None | Right, B | `no_vr_menu.txt` | On | Changing |
| Skip cutscene | Hold A button for 2 s ([CUTSCENE-SKIP.md](CUTSCENE-SKIP.md)) | None | Right, A | - | On | New |
| VR menu, pause | Left menu button: the mod's VR menu (Resume, Game, Map, Inventory, War, Equipment, Samurai, Settings, Skills, Training, Quit; one word a button; [VR-MAIN-MENU.md](VR-MAIN-MENU.md) 4.6, 4.7) | Start | Left, Menu | `menu_button.txt` (`game`: the game's START as before) | On | New |
| Body | Man or Woman, from next load: the Samurai page's Body row in its Head view; the pick is worn from the next load, and a Woman pick sets the hunter's voice (the player can change it) ([FEMALE-SAMURAI.md](FEMALE-SAMURAI.md)) | None | Right, A | - | On | New |
| Training yard | Left menu button, Training, Start: three dummies 5 m ahead (and one 15 m off for the bow), a lesson strip low in your view for 12 lessons, you cannot die, ammo is not used up; Leave, Reset (the dummies), Sparring, Next (the next lesson) on the same page ([TRAINING-YARD-RESEARCH.md](TRAINING-YARD-RESEARCH.md)) | None | Left, Menu | `main_menu.txt` (`yard off` hides it) | On | New |
| Choose | A button | A | Right, A | - | On | Tested |
| Back | B button | B | Right, B | - | On | Tested |
| X, Y | X and Y buttons | X, Y | Left, XY | - | On | Tested |
| Tabs | Grips | LB, RB | Both, Grip | - | On | Tested |

**0.2 (2026-12-09):** the held-A cutscene skip ships **off** (`cutscene_skip.txt` with `off`,
written by the mod; `on` brings it back; [CUTSCENE-SKIP.md](CUTSCENE-SKIP.md)), though the
launcher's table still lists it as On. `map_scroll.txt` is not shipped (the scroll is the mod's
own shape until it is seen in the headset), so the map scroll above stays an option; the VR
menu's Map row opens the map meanwhile.
| Triggers | Triggers | LT, RT | Both, Trigger | - | On | Tested |
| Cursor | Left stick | Left stick | Left, Stick | - | On | Tested |

## The launcher's page (built 2026-12-04, `feat/controls-guide-2`)

**Controls** is a section of Settings (`Page::Controls`, `--page 7`, first in the side bar, players see it) and a button next to Settings on the home screen. Five tabs (Movement, Sword, Riding, Gear, Menus; each with its icon, the chosen one a lit ink stroke) over a grid of cards that scrolls (since 2026-12-04, the owner: like the README's clips, "Draw sword, and above it the GIF of drawing the sword"): a short looping clip of the action on top, the name in bold and how in one short dim line under it, a thin heading where a tab has more than one group. A control without its clip yet shows a drawing of the Touch controller with the part it uses in vermilion (both controllers for two hands or either), or a figure for a motion of the body. The clips, where they live and how to record and cut them: [CONTROL-CLIPS.md](CONTROL-CLIPS.md). A filled amber dot marks "Not tested yet", an amber ring "Changing soon", and "Off" at the end of a row an option that is off by default; the marks a tab uses are named once at its bottom. Nothing else: what a row replaces and its setting are only here.

It opens by itself at the start: a launcher start whose State (`tsushimavr_launcher.ini`) has no `controls_seen=1` opens on it, unless Skip launcher is counting down or `--page` was given. That view has a "Start here" line, Understood (home; Got it until 2026-12-18) and a "Don't show again" tick; only the tick sets `controls_seen=1` and saves the State (only with a game folder) ([FIRST-RUN-PLAN.md](FIRST-RUN-PLAN.md) step 1). `--controls-tab N` picks the tab, for pictures. Code: `BuildControlsPage`, `PaintControls` in Launcher.cpp; `ShowOnStart`, `SeenLine`, `SeenFromLine`, `SeenFromText` in ControlsTable.h, checked by `controls_guide_selftest` (with the table: each label once, a context, a gesture, short lines, the setting one of the launcher's).

Not done: the clips themselves (none recorded yet; CONTROL-CLIPS.md lists them), and the body spots (`Spot`) on the drawings.

## Changed in the code since this list was first written

- **Gadgets cost Ki** (2026-12-17, TORSO-GADGETS.md 11a): an arrow, a bomb or a drink 1, a kunai 0.2 (the full fan of five is 1), no ammunition; the gestures are the same.
- **Guard** (7c7a592, COMBAT-DESIGN.md 2.8): the left grip is never the game's LB while the mod knows the sword. The guard is only the blade held across the attack (Block, Parry, Perfect parry, Deflect arrows press LB for it). The row "Guard: empty left grip, sword out" is gone.
- **Reins** (bouts 134 to 139, Reins.h, ReinSteer.h, ReinMount.h): either hand alone holds the reins and steers; whichever hand holds them steers. The steer is the held hands' move to a side, measured in the room about the way the head faced at the take (a stick's feel, 2 to 13 cm). Mount: a grip at the lit bar of his horse's reins (MountGlow, 35 cm, retried while held). Letting go no longer dismounts (`letgo` is off since bout 134): the reins drop, the horse stops, and Y gets off as in the game. Pulling back slows and stops, and kept pulled back (0.5 s, or 8 cm further) backs up. The gallop is a flick of the reins (both hands, 12 cm in 0.15 s) or both pushed forward; a second spur never stops it. The launcher's label for `no_rein_mount.txt` now says "Grab the reins to get on the horse; Y gets off".
- **Intro fight** (7628ee8, `intro_horde.txt`, INTRO-HORDE.md): merged, on by default, shipped text "10 14 1 72 3 2 8 20 100 1" (`<enemies> <cap> <ratio> <min fps> <min allies> <wave> <gap> <most> <ally harm> <keep>`; it was "16 24 2 60 3 4 6 60 3 1" when this was written). It adds Mongols to the story's rosters while samurai allies fight near Jin (at least 10 near him, at most 14, 20 added per fight, only at 72 fps or more), adds no allies, and the Mongols' hits on the allies do 100 times the damage (a touch kills) until one is left. No control: nothing on the page.

## Unclear, for the owner

1. **View/Back** (the pad's touch pad press) is the game's **Focus**, the focused hearing, not the map (2026-12-16: the game's btnk table, MapScroll.h "The game's map"). The mod sends it only for the focus grip at the ears. The map is the game menu's Map tab: the VR menu's Map row and the map scroll press START, then LB to it.
2. **Left trigger is kept from the game in play** (bow_grips.txt 7th number 0): LT only reaches the game in menus. Bow only from the back.
3. **Right trigger passes through**: what it does in the game is not in the code; the guide just says RT. Since 2026-12-16 (`hud_hide.txt`, docs/HUD-PERIPHERAL-CUES.md 12) the game sees it, and the mod's own RT and RB, held 150 ms at most (not while LT aims): a held RT opened the game's stance wheel (a sword's trigger hold, Chi-Homura's), a held RB its tool wheel. R3 no longer reaches the game (2026-12-06): the right stick click's tap is the crouch. In the pad presets R3 was the bow's concentration (btnk 0x0D), a second stealth binding (btnks 7 and 8) and the menus' R3; the mod logs the live list once at start ("crouch: ... is:").
4. ~~An empty right grip is still RB~~ Decided 2026-12-14 (the owner: "hitting the RG is sending kunai"): the right grip never reaches the game as RB; the "Chosen tool" row is gone. Gadgets come only from the body (the mod presses RB for their throws).
5. **Gourd and quiver are both at the right hip** in the code (GourdFirst decides by distance). Decided: gourd at the right thigh, quiver at the lower back; not built, so the page marks Take gourd and Take arrow "Changing soon".
6. **Heavy swing (Y), blade wipe, bow, reins mount/steer/gallop/let go, calibration prompt** are on by default but not confirmed in the headset: marked New.
7. **Y still mounts** as in the game, besides the reins.
8. ~~Crouching only lowers the body~~ Crouching for real crouches the samurai in the game too (docs/SNEAK.md "The crouch, one decision"). Open: with the katana drawn the crouch is refused (the game's button is the dodge); should a crouch put the katana away first?
9. Sheathe 'replaces D-pad right' only in effect: the mod never asks the game to put the sword away.
10. Physical dodge (COMBAT-DESIGN 2.5) is not built: dodge is still B.
11. **Menu tabs with the sword known**: the left grip is kept from the game while the mod knows the sword (drawn or put away), so L1 may not change tabs in the pause menu then (COMBAT-DESIGN.md 2.8 test 6). The page still says "Tabs: Grips".

## Owner decisions (2026-12-04, after reading the open points)

- **Motion only is fine.** In VR some game buttons are replaced by a motion and have no button at all.
- **Map:** right hand up to the right ear, plus a touch on the right thumb rest (sends the pad's View/Back). New, to build; not on the page until it is.
- **Wind call (guiding wind):** both hands idle and both thumb rests touched (believed to be D-pad up on the pad; check). New, to build; not on the page until it is.
- **Guard:** only the physical guard (the blade meeting the attack) guards. Empty grips must not press LB/RB or any guard; no buttons guard. **Merged** for the left grip (7c7a592); see open point 4 for the right.
- **Gourd:** at the right thigh. **Quiver:** at the lower back (motion-wise, for now). The code's anchors still say the right hip; the page marks both "Changing soon" and shows today's spot.
- **Reins:** whichever hand holds the reins steers. **Built** (Reins.h, either hand alone).
- **Standoffs:** being reworked on another branch: the start becomes the left grip on the scabbard plus the left thumb on the thumb rest (no L3; today's code still starts one with the left stick click while the scabbard is held). The page shows the new start, and all three standoff rows "Changing soon".
- **Intro fight (INTRO-HORDE):** no extra allies; allies should die; Jin's side outnumbered, barely making it out of the opening fights (the boss fight is still lost, as in the game). **Merged** as `intro_horde.txt` (above).
