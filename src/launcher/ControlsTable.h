#pragma once

// Every control of the mod, for the launcher's Controls page (Launcher.cpp BuildControlsPage).
// Written by hand from docs/CONTROLS.md, which is the source of truth: a row here is a row
// there, with the same label. Pure data, no Windows code, so tests/controls_guide_selftest.cpp
// checks it: no label twice, every row in a context and with a gesture, every label a word or
// three, no line too long for its column, and every clip name a plain, unique .gif.
//
// Each control: what it does (`label`, 1 to 3 words), how on a Quest 3 / Touch controller
// (`how`, one short line), and the game's own control it replaces (`replaces`, the Xbox pad
// button the mod presses in the game's own pad object, no driver; "None" when the game has no
// button for it). `file` is the
// setting that turns it on or off (LauncherCore.h Settings()), or none for the plain buttons.

#include <cstdint>
#include <string>

namespace tsv::controls {

enum class Group : uint8_t { Basics, Sword, Defence, Bow, Gadgets, Horse, Standoffs, Comfort, Jutsu, Menus, Count };

inline const wchar_t* GroupName(Group g) {
    switch (g) {
        case Group::Basics: return L"Basics";
        case Group::Sword: return L"Sword";
        case Group::Defence: return L"Defence";
        case Group::Bow: return L"Bow";
        case Group::Gadgets: return L"Gadgets";
        case Group::Horse: return L"Horse";
        case Group::Standoffs: return L"Challenge";
        case Group::Comfort: return L"Comfort";
        case Group::Jutsu: return L"Jutsu";
        case Group::Menus: return L"Menus";
        default: return L"";
    }
}

// The launcher's Controls page shows the groups in five contexts, one tab each: where the
// player is, not what the code calls it. One word a tab (the in-headset guide has them too; the
// owner, 2026-12-16: one word per button, game/InGameMenu.h OneWord): Movement is on foot, Gear
// the bow and the gadgets, Menus the VR menu and the jutsu's hands (2026-12-18: the signs are set in the
// VR menu's Skills page, so they share its tab).
enum class Context : uint8_t { OnFoot, Sword, Riding, BowGadgets, Menus, Count };

inline Context ContextOf(Group g) {
    switch (g) {
        case Group::Basics:
        case Group::Comfort: return Context::OnFoot;
        case Group::Sword:
        case Group::Defence:
        case Group::Standoffs: return Context::Sword;
        case Group::Horse: return Context::Riding;
        case Group::Bow:
        case Group::Gadgets: return Context::BowGadgets;
        case Group::Jutsu:
        case Group::Menus: return Context::Menus;
        default: return Context::Count;
    }
}

inline const wchar_t* ContextName(Context c) {
    switch (c) {
        case Context::OnFoot: return L"Movement";  // on foot
        case Context::Sword: return L"Sword";
        case Context::Riding: return L"Riding";
        case Context::BowGadgets: return L"Gear";  // the bow and the gadgets
        case Context::Menus: return L"Menus";
        default: return L"";
    }
}

// Which controller: the icon draws the left, the right, or both.
enum class Hand : uint8_t { None, Left, Right, Both, Either };

// The part of the controller that the icon lights up.
// XY: both of the left's buttons; DPad: the game's D-pad, the right stick held in and the left
// stick pushed; GripTrigger: the grip and the trigger together (the prayer clap).
enum class Part : uint8_t { None, Grip, Trigger, Stick, StickClick, ThumbRest, A, B, X, Y, Menu, XY, DPad, GripTrigger };

// Where on Jin's body (or near it) the hand goes: the small body icon marks it. Seen from
// behind, so the player's left is on the left.
enum class Spot : uint8_t {
    None, Mouth, Hilt, LeftHip, RightHip, LeftShoulder, RightShoulder, LeftForearm, RightChest,
    Blade, Reins, Waist, RightForearm
};

// The motion, when there is no body spot to show.
enum class Motion : uint8_t {
    None, Pull, Push, Back, Side, Swing, Thrust, Throw, Still, Slide, TPose, Walk, Crouch, Look,
    Drop
};

// Tested: seen working in the headset. New: built and on, but not confirmed in the headset
// yet; the guide marks it, so it promises nothing. Changing: the owner has decided a new
// gesture or spot that is being built (the standoff's start, the gourd and the quiver); the
// row says the new one when it is decided, and the guide marks it.
enum class Status : uint8_t { Tested, New, Changing };

// On: works with the launcher's default settings. Option: off until the player turns it on.
enum class Default : uint8_t { On, Option };

struct Control {
    Group group;
    const wchar_t* label;
    const wchar_t* how;
    const wchar_t* replaces;
    Hand hand;
    Part part;
    Spot spot;
    Motion motion;
    const wchar_t* file;  // the setting behind it, or nullptr
    Status status;
    Default def;
    // The short clip of the action shown above the label (the owner, 2026-12-04: "Draw sword,
    // and above it the GIF of drawing the sword"): a file in TsushimaVR\clips\ beside the
    // launcher (ControlClips.h ClipFolders), or nullptr when a clip would show nothing more than
    // the controller drawing (menus, plain buttons). A named clip that is not there yet shows
    // the drawing too. docs/CONTROL-CLIPS.md lists every one and what to record.
    const wchar_t* clip;
};

// The order is the guide's: by context (ContextOf), then by group. Keep it in step with
// docs/CONTROLS.md.
inline constexpr Control kControls[] = {
    // --- Basics ------------------------------------------------------------------------------
    {Group::Basics, L"Move", L"Left stick, where you look", L"Left stick",
     Hand::Left, Part::Stick, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, L"move.gif"},
    {Group::Basics, L"Walk", L"Step in your room", L"Left stick",
     Hand::None, Part::None, Spot::None, Motion::Walk, L"room_scale.txt", Status::Tested, Default::On, L"walk.gif"},
    {Group::Basics, L"Turn", L"Right stick", L"Right stick",
     Hand::Right, Part::Stick, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, L"turn.gif"},
    // The focus grip (game/FocusGrip.h, 2026-12-16: the right ear only, for now) has the row that
    // "Look: turn your head" had: the VR guide's first page is full, and nobody needs that told.
    {Group::Basics, L"Focused hearing", L"Grip at right ear, hold", L"View",
     Hand::Right, Part::Grip, Spot::None, Motion::None, L"map_scroll.txt", Status::Tested, Default::On, nullptr},
    // Ki sense (game/KiSense.h, docs/KI-LEVELS.md 5, 2026-12-18): while the focused hearing is held, an up,
    // down or even mark over each enemy near (his Ki level against yours), the Ki written over the close
    // ones. ki_levels.txt ships off (the owner tunes it first): Off by default.
    {Group::Basics, L"Ki sense", L"Focus at right ear: Ki marks", L"None",
     Hand::Right, Part::Grip, Spot::None, Motion::None, nullptr, Status::New, Default::Option, L"ki-sense.gif"},
    // L3 is the run's alone since Mushin moved to its stance (2026-12-18, docs/MUSHIN.md).
    {Group::Basics, L"Run", L"Press left stick in", L"L3",
     Hand::Left, Part::StickClick, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, L"run.gif"},
    {Group::Basics, L"Jump, climb", L"A button", L"A",
     Hand::Right, Part::A, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, L"jump-climb.gif"},
    // The right trigger is the auto-interact's (xr/HeadTracking.cpp, docs/AUTO-INTERACT.md) and the left
    // Y is still the game's interact (Intents.h); the drawing shows the Y (controls_guide_selftest).
    {Group::Basics, L"Interact", L"Right trigger or Y button", L"RT",
     Hand::Left, Part::Y, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, L"interact.gif"},
    // Or a tap of the right stick click (the owner, 2026-12-06), through the crouch's one decision
    // (game/Crouch.h), which presses the game's toggle through its own pad object.
    {Group::Basics, L"Crouch", L"Crouch, or tap right stick in", L"B, crouches the samurai (sneak.txt)",
     Hand::None, Part::None, Spot::None, Motion::Crouch, L"no_leg_follow.txt", Status::New, Default::On, L"crouch.gif"},
    {Group::Basics, L"D-pad", L"Hold R stick in, push L stick", L"D-pad",
     Hand::Both, Part::DPad, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, nullptr},
    // Raiken (Raiken.h): Mushin for the fists.
    {Group::Basics, L"Raiken", L"Fists at ribs, thumbs on rests", L"None",
     Hand::Both, Part::GripTrigger, Spot::None, Motion::Still, L"raiken.txt", Status::New, Default::On, nullptr},
    // Ibuki (Ibuki.h): the breath that fills Ki.
    {Group::Basics, L"Ibuki", L"Fists at ribs, thumbs up", L"None",
     Hand::Both, Part::GripTrigger, Spot::None, Motion::Still, L"ibuki.txt", Status::New, Default::On, nullptr},
    // --- Comfort -----------------------------------------------------------------------------
    {Group::Comfort, L"Recenter", L"Hold right stick in", L"None",
     Hand::Right, Part::StickClick, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, L"recenter.gif"},
    {Group::Comfort, L"Calibrate", L"Arms out in a T at start", L"None",
     Hand::None, Part::None, Spot::None, Motion::TPose, L"no_calibration_prompt.txt", Status::New, Default::On, L"calibrate.gif"},
    {Group::Comfort, L"Skip calibration", L"B button", L"None",
     Hand::Right, Part::B, Spot::None, Motion::None, L"no_calibration_prompt.txt", Status::New, Default::On, L"skip-calibration.gif"},
    {Group::Comfort, L"Snap turn", L"Flick right stick", L"Right stick",
     Hand::Right, Part::Stick, Spot::None, Motion::Side, L"turn_mode.txt", Status::New, Default::Option, L"snap-turn.gif"},
    {Group::Comfort, L"Calibrate anytime", L"Hold a T for 3 s", L"None",
     Hand::None, Part::None, Spot::None, Motion::TPose, L"auto_calibrate.txt", Status::New, Default::Option, L"calibrate-anytime.gif"},
    // --- Sword -------------------------------------------------------------------------------
    {Group::Sword, L"Draw sword", L"Grip the hilt, pull", L"LB",
     Hand::Right, Part::Grip, Spot::Hilt, Motion::None, L"no_sword_draw.txt", Status::Tested, Default::On, L"draw-sword.gif"},
    {Group::Sword, L"Hold scabbard", L"Left grip on the scabbard", L"None",
     Hand::Left, Part::Grip, Spot::LeftHip, Motion::None, L"no_sword_draw.txt", Status::Tested, Default::On, L"hold-scabbard.gif"},
    // The koiguchi (docs/KOIGUCHI.md): the hilt pushed up; in combat Ki fills twice as fast while it is up
    // and 1 s after (ki.txt koiguchi_regen, 2026-12-18).
    {Group::Sword, L"Thumb push", L"Scabbard, left stick in: +Ki", L"None",
     Hand::Left, Part::StickClick, Spot::LeftHip, Motion::None, L"no_sword_draw.txt", Status::Tested, Default::On, L"thumb-push.gif"},
    // Mushin (game/MushinStance.h, 2026-12-18): Raiken's chamber with a weapon held; the old
    // scabbard + L3 kick is gone (L3 is the run's, and with the scabbard held the thumb push's).
    // Its clip showed the old kick: none until a new one is recorded.
    {Group::Sword, L"Mushin", L"Weapon held, fists at ribs", L"None",
     Hand::Both, Part::GripTrigger, Spot::None, Motion::Still, L"mushin.txt", Status::New, Default::On, nullptr},
    // The Iai Flash (game/Iai.h, docs/IAI-FLASH.md, 2026-12-18): a fast draw from the scabbard only (the
    // pull in hand is off); a kill by it pays 1 Ki and slows the world 2 s, where every fast stroke
    // flashes again (the chain). iai.txt is a development switch (on without the file).
    {Group::Sword, L"Iai Flash", L"Fast draw, slow-motion chain", L"None",
     Hand::Either, Part::Grip, Spot::Hilt, Motion::Pull, nullptr, Status::New, Default::On, L"iai-flash.gif"},
    {Group::Sword, L"Sheathe", L"Slide the blade in, let go", L"D-pad right",
     Hand::Right, Part::Grip, Spot::LeftHip, Motion::None, L"no_sword_draw.txt", Status::Tested, Default::On, L"sheathe.gif"},
    {Group::Sword, L"Light attack", L"Swing", L"X",
     Hand::Right, Part::Grip, Spot::None, Motion::Swing, L"real_hits.txt", Status::Tested, Default::On, L"light-attack.gif"},
    {Group::Sword, L"Stab", L"Thrust the point", L"X",
     Hand::Right, Part::Grip, Spot::None, Motion::Thrust, L"real_hits.txt", Status::Tested, Default::On, L"stab.gif"},
    {Group::Sword, L"Heavy attack", L"Big two-hand swing", L"Y",
     Hand::Both, Part::Grip, Spot::None, Motion::Swing, L"no_heavy_swing.txt", Status::New, Default::On, L"heavy-attack.gif"},
    {Group::Sword, L"Two hands", L"Left grip on the hilt too", L"None",
     Hand::Both, Part::Grip, Spot::None, Motion::None, L"anchors.txt", Status::Tested, Default::On, L"two-hands.gif"},
    {Group::Sword, L"Finisher", L"Killing swing", L"X",
     Hand::Right, Part::Grip, Spot::None, Motion::Swing, L"finishers.txt", Status::Tested, Default::On, L"finisher.gif"},
    {Group::Sword, L"Two-hand finisher", L"Both hands, hold RT, strike", L"None",
     Hand::Both, Part::Trigger, Spot::None, Motion::Swing, L"finishers.txt", Status::New, Default::On, L"two-hand-finisher.gif"},
    {Group::Sword, L"Drop sword", L"Let go", L"None",
     Hand::Right, Part::Grip, Spot::None, Motion::Drop, L"no_sword_draw.txt", Status::Tested, Default::On, L"drop-sword.gif"},
    {Group::Sword, L"Throw sword", L"Swing and let go", L"None",
     Hand::Right, Part::Grip, Spot::None, Motion::Throw, L"no_sword_draw.txt", Status::Tested, Default::On, L"throw-sword.gif"},
    {Group::Sword, L"Force pull", L"Grip, sword within 2 m", L"None",
     Hand::Right, Part::Grip, Spot::None, Motion::Pull, L"realistic_grab.txt", Status::Tested, Default::On, L"force-pull.gif"},
    {Group::Sword, L"Plant sword", L"Drop it point first", L"None",
     Hand::Right, Part::Grip, Spot::None, Motion::Drop, L"no_blade_stick.txt", Status::Tested, Default::On, L"plant-sword.gif"},
    {Group::Sword, L"Wipe blade", L"Left trigger on blade, slide", L"D-pad right + right stick",
     Hand::Left, Part::Trigger, Spot::Blade, Motion::Slide, L"blade_wipe.txt", Status::New, Default::On, L"wipe-blade.gif"},
    {Group::Sword, L"Draw tanto", L"Crouch, grip at waist, pull", L"None",
     Hand::Right, Part::Grip, Spot::Waist, Motion::Pull, L"tanto.txt", Status::New, Default::On, L"draw-tanto.gif"},
    // kage_kubi.txt is a development switch (on with no file), not one the launcher writes.
    {Group::Sword, L"Kage-Kubi", L"Unseen, tanto, tap stick in", L"None",
     Hand::Right, Part::StickClick, Spot::None, Motion::None, nullptr, Status::New, Default::On, nullptr},
    // Corpse hits (game/CorpseHit.h, corpse_hits.txt, 2026-12-18): a cut or a blow on the fallen is heard,
    // felt and moves them (a development switch, on without the file).
    {Group::Sword, L"Hit the fallen", L"Cut or strike a corpse", L"None",
     Hand::Either, Part::Grip, Spot::None, Motion::Swing, nullptr, Status::New, Default::On, L"corpse-hits.gif"},
    // --- Defence -----------------------------------------------------------------------------
    {Group::Defence, L"Block", L"Blade across the attack", L"LB",
     Hand::Right, Part::Grip, Spot::None, Motion::Still, L"game_parry.txt", Status::Tested, Default::On, L"block.gif"},
    {Group::Defence, L"Parry", L"Swing into the attack", L"LB, timed",
     Hand::Right, Part::Grip, Spot::None, Motion::Swing, L"game_parry.txt", Status::Tested, Default::On, L"parry.gif"},
    {Group::Defence, L"Perfect parry", L"One hand or both, last moment", L"LB, last moment",
     Hand::Both, Part::Grip, Spot::None, Motion::Swing, L"game_parry.txt", Status::Tested, Default::On, L"perfect-parry.gif"},
    {Group::Defence, L"Deflect arrows", L"Swat them with the blade", L"LB",
     Hand::Right, Part::Grip, Spot::None, Motion::Swing, L"arrow_deflect.txt", Status::Tested, Default::On, L"deflect-arrows.gif"},
    {Group::Defence, L"Dodge, roll", L"B button", L"B",
     Hand::Right, Part::B, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, L"dodge-roll.gif"},
    // --- The challenge (it replaced the scripted standoff, 2026-12-08: docs/CHALLENGE.md) ------
    {Group::Standoffs, L"Start challenge", L"Grip scabbard, left thumb rest", L"None",
     Hand::Left, Part::ThumbRest, Spot::LeftHip, Motion::None, L"challenge.txt", Status::Changing, Default::On, L"start-standoff.gif"},
    // The challenge's own Flash and Chain-slash rows are gone (2026-12-18, challenge.txt `mode call`, the
    // default: the start calls the enemies and gives one more Ki, filled; the Iai Flash, Sword above,
    // is the flash, with its chain).
    // --- Horse -------------------------------------------------------------------------------
    {Group::Horse, L"Call horse", L"Thumb rest or stick, at mouth", L"D-pad left",
     Hand::Either, Part::ThumbRest, Spot::Mouth, Motion::None, nullptr, Status::Tested, Default::On, L"call-horse.gif"},
    {Group::Horse, L"Mount", L"Grab the lit reins", L"Y",
     Hand::Either, Part::Grip, Spot::Reins, Motion::None, L"no_rein_mount.txt", Status::New, Default::On, L"mount.gif"},
    {Group::Horse, L"Ride on", L"Push the reins forward", L"Left stick",
     Hand::Either, Part::Grip, Spot::Reins, Motion::Push, L"reins.txt", Status::New, Default::On, L"ride-on.gif"},
    {Group::Horse, L"Steer", L"Rein hand to a side", L"Left stick",
     Hand::Either, Part::Grip, Spot::None, Motion::Side, L"reins.txt", Status::New, Default::On, L"steer.gif"},
    {Group::Horse, L"Slow, stop", L"Pull the reins back", L"Left stick",
     Hand::Either, Part::Grip, Spot::None, Motion::Back, L"reins.txt", Status::New, Default::On, L"slow-stop.gif"},
    {Group::Horse, L"Back up", L"Keep pulling back", L"Left stick",
     Hand::Either, Part::Grip, Spot::None, Motion::Back, L"reins.txt", Status::New, Default::On, L"back-up.gif"},
    {Group::Horse, L"Gallop", L"Whip the reins, a few times", L"L3",
     Hand::Either, Part::Grip, Spot::None, Motion::Swing, L"reins.txt", Status::New, Default::On, L"gallop.gif"},
    {Group::Horse, L"Let go", L"Reins drop, horse stops", L"None",
     Hand::Either, Part::Grip, Spot::None, Motion::Drop, L"reins.txt", Status::New, Default::On, L"let-go.gif"},
    {Group::Horse, L"Dismount", L"Y button", L"Y",
     Hand::Left, Part::Y, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, L"dismount.gif"},
    {Group::Horse, L"Stick steer", L"Left stick beats the reins", L"Left stick",
     Hand::Left, Part::Stick, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, L"stick-steer.gif"},
    {Group::Horse, L"Stick back up", L"Left stick straight back", L"None",
     Hand::Left, Part::Stick, Spot::None, Motion::Back, L"no_horse_back.txt", Status::Tested, Default::On, L"stick-back-up.gif"},
    {Group::Horse, L"Saddle draw", L"Grip the hilt, pull", L"X",
     Hand::Right, Part::Grip, Spot::Hilt, Motion::None, L"horse_sword.txt", Status::Tested, Default::On, L"saddle-draw.gif"},
    {Group::Horse, L"Air draw", L"Draw while jumping off", L"X, LB",
     Hand::Right, Part::Grip, Spot::Hilt, Motion::None, L"dismount_draw.txt", Status::Tested, Default::On, L"air-draw.gif"},
    {Group::Horse, L"Saddle tanto", L"Grip at waist, pull", L"None",
     Hand::Right, Part::Grip, Spot::Waist, Motion::Pull, L"tanto.txt", Status::New, Default::On, L"saddle-tanto.gif"},
    {Group::Horse, L"Air assassination", L"Tanto out, leap onto an enemy", L"None",
     Hand::Right, Part::Grip, Spot::None, Motion::None, L"tanto.txt", Status::New, Default::On, L"air-assassination.gif"},
    // --- Bow ---------------------------------------------------------------------------------
    {Group::Bow, L"Take bow", L"Left grip behind left shoulder", L"LT",
     Hand::Left, Part::Grip, Spot::LeftShoulder, Motion::None, L"vr_bow.txt", Status::New, Default::On, L"take-bow.gif"},
    {Group::Bow, L"Take arrow", L"Right grip at low back, right", L"None",
     Hand::Right, Part::Grip, Spot::RightHip, Motion::None, L"vr_bow.txt", Status::Tested, Default::On, L"take-arrow.gif"},
    {Group::Bow, L"Draw bow", L"Arrow near the bow, pull", L"RT",
     Hand::Right, Part::Grip, Spot::None, Motion::Back, L"vr_bow.txt", Status::New, Default::On, L"draw.gif"},
    {Group::Bow, L"Aim", L"Point the bow", L"Right stick",
     Hand::Left, Part::Grip, Spot::None, Motion::Push, L"vr_bow.txt", Status::New, Default::On, L"aim.gif"},
    {Group::Bow, L"Shoot", L"Let go of the arrow", L"RT release",
     Hand::Right, Part::Grip, Spot::None, Motion::Drop, L"vr_bow.txt", Status::New, Default::On, L"shoot.gif"},
    {Group::Bow, L"Put bow away", L"Let go of the bow", L"LT release",
     Hand::Left, Part::Grip, Spot::None, Motion::Drop, L"vr_bow.txt", Status::New, Default::On, L"put-bow-away.gif"},
    // --- Gadgets -----------------------------------------------------------------------------
    {Group::Gadgets, L"Kunai", L"Grip left forearm, throw", L"RB",
     Hand::Right, Part::Grip, Spot::LeftForearm, Motion::Throw, L"torso_gadgets.txt", Status::Tested, Default::On, L"kunai.gif"},
    // map_scroll.txt (game/MapScroll.h, 2026-12-09): the scroll on the right forearm opens the
    // game's map while the left grip holds it (`quiver`: the right thumb rest at the quiver). The
    // mod presses START, then LB to the game menu's Map tab (View is the focused hearing).
    {Group::Gadgets, L"Map scroll", L"Grip at the right side, hold", L"Start, LB",
     Hand::Right, Part::Grip, Spot::RightHip, Motion::None, L"map_scroll.txt", Status::New, Default::Option, nullptr},
    // 2026-12-14 (the owner): the bombs moved to the belt beside the gourd (TorsoGadgets.h kPlaces):
    // from the right hip going left, the gourd, the smoke bomb, the sticky bomb.
    {Group::Gadgets, L"Sticky bomb", L"Grip belt front, throw", L"RB",
     Hand::Right, Part::Grip, Spot::Waist, Motion::Throw, L"torso_gadgets.txt", Status::New, Default::On, L"sticky-bomb.gif"},
    {Group::Gadgets, L"Smoke bomb", L"Grip belt by gourd, throw", L"RB",
     Hand::Right, Part::Grip, Spot::Waist, Motion::Throw, L"torso_gadgets.txt", Status::New, Default::On, L"smoke-bomb.gif"},
    {Group::Gadgets, L"Take gourd", L"Grip low on right hip", L"None",
     Hand::Right, Part::Grip, Spot::RightHip, Motion::None, L"torso_gadgets.txt", Status::Changing, Default::On, L"take-gourd.gif"},
    {Group::Gadgets, L"Heal", L"Gourd at mouth, trigger", L"D-pad down",
     Hand::Right, Part::Trigger, Spot::Mouth, Motion::None, L"torso_gadgets.txt", Status::Tested, Default::On, L"heal.gif"},
    // back_slot.txt (game/BackSlot.h, 2026-12-14): a taken enemy weapon on the back (a shield
    // in its own place there, behind either shoulder), and back into the hand.
    {Group::Gadgets, L"Sling weapon", L"Let go behind right shoulder", L"None",
     Hand::Either, Part::Grip, Spot::RightShoulder, Motion::Drop, L"back_slot.txt", Status::New, Default::On, nullptr},
    {Group::Gadgets, L"Take from back", L"Grip behind right shoulder", L"None",
     Hand::Either, Part::Grip, Spot::RightShoulder, Motion::Pull, L"back_slot.txt", Status::New, Default::On, nullptr},
    {Group::Gadgets, L"Put back", L"Let go slowly", L"None",
     Hand::Right, Part::Grip, Spot::None, Motion::Drop, L"torso_gadgets.txt", Status::Tested, Default::On, L"put-back.gif"},
    // A taken shield (game/ShieldBash.h, ShieldBrace.h; enemy_weapons.txt), on the Gear page with the back slot
    // where it is slung (the Sword page of the VR guide is full): its face to a kick or a bash
    // braces (no damage, a shove back); swung or run shield-first into an enemy it bashes him, hard
    // enough and he flies.
    {Group::Gadgets, L"Shield", L"Brace a blow, or bash with it", L"None",
     Hand::Either, Part::Grip, Spot::None, Motion::Push, nullptr, Status::New, Default::On, L"shield.gif"},
    // No "Chosen tool" row: an empty right grip is no RB any more (2026-12-14, it threw a kunai
    // at every press; SwordButtons.h). Gadgets come only from the body.
    // --- Jutsu (docs/JUTSU.md 2.3, JUTSU-SIGNS.md, GESTURES.md) ---------------------------------
    {Group::Jutsu, L"Seal stance", L"Clap at chest, tip the hands", L"None",
     Hand::Both, Part::GripTrigger, Spot::None, Motion::Still, nullptr, Status::Tested, Default::On, L"seal-stance.gif"},
    {Group::Jutsu, L"One-hand seal", L"Fist at chest, thumb rest, tip", L"None",
     Hand::Either, Part::GripTrigger, Spot::None, Motion::Still, nullptr, Status::New, Default::On, L"one-hand-seal.gif"},
    {Group::Jutsu, L"Fist seal", L"Fists knuckle to knuckle, tip", L"None",
     Hand::Both, Part::GripTrigger, Spot::None, Motion::Still, nullptr, Status::New, Default::On, L"fist-seal.gif"},
    // A jutsu's level is the number of its signs made (1 to 3), up to the rank learned (JUTSU-SIGNS.md).
    {Group::Jutsu, L"Jutsu level", L"1, 2 or 3 signs in a row", L"None",
     Hand::Both, Part::GripTrigger, Spot::None, Motion::Still, nullptr, Status::New, Default::On, L"jutsu-level.gif"},
    // The signs are the player's: the VR menu's Skills page, an art, Signs, Clap or Seal, then make them.
    {Group::Jutsu, L"Sign picker", L"Skills, an art, Signs: record", L"None",
     Hand::Right, Part::Trigger, Spot::None, Motion::None, nullptr, Status::New, Default::On, L"sign-picker.gif"},
    // The gesture guard (game/GestureGuard.h, GESTURES.md 3): a stance held (the clap, a seal, both fists,
    // Mushin) keeps the horse call, the map, the focus grip and the belt off its hands.
    {Group::Jutsu, L"Gesture guard", L"A stance keeps its hands", L"None",
     Hand::Both, Part::None, Spot::None, Motion::Still, nullptr, Status::New, Default::On, L"gesture-guard.gif"},
    // --- Menus -------------------------------------------------------------------------------
    // Since the hand signs (2026-12-07) the prayer clap is the seal stance's (hand_signs.txt): the guide
    // opens by itself once, and with the guide seal (`guide`: out, out with one hand); B (or the clap)
    // closes it. The launcher's Controls page has it any time.
    {Group::Menus, L"Motion guide", L"Guide seal opens, B closes", L"None",
     Hand::Right, Part::B, Spot::None, Motion::None, L"no_vr_menu.txt", Status::Changing, Default::On, nullptr},
    {Group::Menus, L"Skip cutscene", L"Hold A button for 2 s", L"None",
     Hand::Right, Part::A, Spot::None, Motion::None, nullptr, Status::New, Default::Option, L"skip-cutscene.gif"},
    // The menu button opens the mod's VR menu in play, never the game's START (2026-12-09,
    // menu_button.txt, a file the launcher has no control for yet; its Game row opens the
    // game's own pause menu, Map its map).
    {Group::Menus, L"VR menu, pause", L"Left menu button", L"Start",
     Hand::Left, Part::Menu, Spot::None, Motion::None, nullptr, Status::New, Default::On, nullptr},
    // The training yard (2026-12-14, a beta gate; PracticeYard.h, TrainingYard.h): its page in the VR
    // menu starts it where you stand, with dummies and a lesson strip.
    {Group::Menus, L"Training yard", L"Menu button, Training", L"None",
     Hand::Left, Part::Menu, Spot::None, Motion::None, nullptr, Status::New, Default::On, nullptr},
    // The Samurai page's Body row (Head view, 2026-12-18; docs/FEMALE-SAMURAI.md): Man or Woman, worn from
    // the next load (a Woman pick sets the hunter's voice, which stays the player's to change).
    {Group::Menus, L"Body", L"Man or Woman, from next load", L"None",
     Hand::Right, Part::A, Spot::None, Motion::None, nullptr, Status::New, Default::On, nullptr},
    {Group::Menus, L"Choose", L"A button", L"A",
     Hand::Right, Part::A, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, nullptr},
    {Group::Menus, L"Back", L"B button", L"B",
     Hand::Right, Part::B, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, nullptr},
    {Group::Menus, L"X, Y", L"X and Y buttons", L"X, Y",
     Hand::Left, Part::XY, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, nullptr},
    {Group::Menus, L"Tabs", L"Grips", L"LB, RB",
     Hand::Both, Part::Grip, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, nullptr},
    {Group::Menus, L"Triggers", L"Triggers", L"LT, RT",
     Hand::Both, Part::Trigger, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, nullptr},
    {Group::Menus, L"Cursor", L"Left stick", L"Left stick",
     Hand::Left, Part::Stick, Spot::None, Motion::None, nullptr, Status::Tested, Default::On, nullptr},
};

inline constexpr int kControlCount = static_cast<int>(sizeof(kControls) / sizeof(kControls[0]));

// --- Controllers without a thumb rest (game/ThumbSense.h, thumb_rest.txt, 2026-12-12) ---------
//
// Every "thumb rest" above (the horse call, the one-hand seal, Raiken, Ibuki, Mushin, the challenge, the
// map at the quiver) is, on controllers without one (PSVR2 Sense, Valve Index, Pico 4, Quest 1 /
// Rift S...), the thumb resting on the stick: touched, not pressed, not pushed. The Controls page
// says so under its tabs, beside the Thumb rest pick (Yes or No), which writes
// thumb_rest.txt (LauncherCore.h ThumbRestChoices; a player's pick, PlayerPickFiles).
inline constexpr const wchar_t* kThumbRestLabel = L"\U0001F9EA Thumb rest";
inline constexpr const wchar_t* kThumbRestNote =
    L"No thumb rest on your controllers? Pick No and rest your thumb on the stick: touched, not pressed.";
inline constexpr const wchar_t* kThumbRestTip =
    L"Gestures that use the thumb rest (call horse, the one-hand seal, Raiken, Ibuki, Mushin, start challenge, "
    L"the map at the quiver) use the thumb resting on the stick on controllers without one.\n"
    L"Yes: your controllers have a thumb rest (Quest Touch).\n"
    L"No: they don't (PSVR2 Sense, Index, WMR, Vive wands); rest your thumb on the stick (touched, not pressed, "
    L"not pushed).\nThe mod never switches by itself; the launcher warns under Play when your controllers say "
    L"otherwise.";

// The line under the page's title (not on the first view, where the start line is).
inline constexpr const wchar_t* kIntroLine =
    L"L is the left controller, R the right; grip is the side button. In the headset the same guide opens "
    L"with the guide seal (one hand: out, out) or by itself once.";

// --- The first launch ------------------------------------------------------------------------
//
// The Controls page opens by itself at the start of a launcher whose State has no
// controls_seen=1 (tsushimavr_launcher.ini in the game folder), unless Skip launcher is
// counting down to start the game (then it opens the next time the launcher stays open). Only
// its "Don't show again" tick sets the flag (the owner, 2026-12-04): unticked, it opens first
// on every start. --page 7 opens it whatever the flag says.
inline constexpr const char* kSeenKey = "controls_seen";

inline bool ShowOnStart(bool seen, bool forced, bool skipping) {
    return forced || (!seen && !skipping);
}

// The first view: the page opened by itself (ShowOnStart, the flag not set) shows one more line
// in its header, an Understood button (Got it until 2026-12-18) that leads home, and a "Don't show again" tick
// (docs/FIRST-RUN-PLAN.md step 1). Opened from Settings or home, it is the plain page.
inline constexpr const wchar_t* kStartLine =
    L"Start here: how to play with your hands. You can open this again from Settings > Controls.";
inline constexpr const wchar_t* kGotIt = L"Understood";  // one word a button (the VR guide's too)
inline constexpr const wchar_t* kDontShow = L"Don't show again";

inline bool FirstView(bool seen, bool byItself) { return !seen && byItself; }

// The flag after the first view: the tick's state, saved (unticked: it opens first again).
inline bool SeenAfterFirstView(bool dontShowAgain) { return dontShowAgain; }

// The flag's line in the State file, as SaveState writes it.
inline std::string SeenLine(bool seen) {
    return std::string(kSeenKey) + (seen ? "=1\n" : "=0\n");
}

// The flag from one line of the State file ("key=value", a '\r' or '\n' at the end allowed);
// false for any other line.
inline bool SeenFromLine(const char* line) {
    const char* key = kSeenKey;
    while (*key && *line == *key) {
        ++key;
        ++line;
    }
    return *key == '\0' && line[0] == '=' && line[1] == '1' &&
           (line[2] == '\0' || line[2] == '\r' || line[2] == '\n');
}

// The flag from the whole State file: false when no line sets it.
inline bool SeenFromText(const std::string& text) {
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        if (SeenFromLine(text.substr(start, end - start).c_str())) return true;
        start = end + 1;
    }
    return false;
}

}  // namespace tsv::controls
