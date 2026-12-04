#pragma once

// Every control of the mod, for the launcher's Controls guide (ControlsGuide.cpp). Written by
// hand from docs/CONTROLS.md, which is the source of truth: a row here is a row there, with
// the same label. Pure data, no Windows code, so tests/controls_guide_selftest.cpp checks it:
// every gameplay switch that is on by default and has a control is here, every label is a
// word or three, and no line is too long for its card.
//
// Each control: what it does (`label`, 1 to 3 words), how on a Quest 3 / Touch controller
// (`how`, one short line), and the game's own control it replaces (`replaces`, the Xbox pad
// the mod drives through ViGEmBus; "None" when the game has no button for it). `file` is the
// setting that turns it on or off (LauncherCore.h Settings()), or none for the plain buttons.

#include <cstdint>

namespace tsv::controls {

enum class Group : uint8_t { Basics, Sword, Defence, Bow, Gadgets, Horse, Standoffs, Comfort, Menus, Count };

inline const wchar_t* GroupName(Group g) {
    switch (g) {
        case Group::Basics: return L"Basics";
        case Group::Sword: return L"Sword";
        case Group::Defence: return L"Defence";
        case Group::Bow: return L"Bow";
        case Group::Gadgets: return L"Gadgets";
        case Group::Horse: return L"Horse";
        case Group::Standoffs: return L"Standoffs";
        case Group::Comfort: return L"Comfort";
        case Group::Menus: return L"Menus";
        default: return L"";
    }
}

// Which controller: the icon draws the left, the right, or both.
enum class Hand : uint8_t { None, Left, Right, Both, Either };

// The part of the controller that the icon lights up.
enum class Part : uint8_t { None, Grip, Trigger, Stick, StickClick, ThumbRest, A, B, X, Y, Menu };

// Where on Jin's body (or near it) the hand goes: the small body icon marks it. Seen from
// behind, so the player's left is on the left.
enum class Spot : uint8_t {
    None, Mouth, Hilt, LeftHip, RightHip, LeftShoulder, RightShoulder, LeftForearm, RightChest,
    Blade, Reins
};

// The motion, when there is no body spot to show.
enum class Motion : uint8_t {
    None, Pull, Push, Back, Side, Swing, Thrust, Throw, Still, Slide, TPose, Walk, Crouch, Look,
    Drop
};

// Tested: seen working in the headset. New: built and on, but not confirmed in the headset
// yet; the guide marks it, so it promises nothing.
enum class Status : uint8_t { Tested, New };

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
};

// The order is the guide's. Keep it in step with docs/CONTROLS.md.
inline constexpr Control kControls[] = {
    // --- Basics ------------------------------------------------------------------------
    {Group::Basics, L"Move", L"Left stick, where you look", L"Left stick",
     Hand::Left, Part::Stick, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Basics, L"Walk", L"Step in your room", L"Left stick",
     Hand::None, Part::None, Spot::None, Motion::Walk, L"room_scale.txt", Status::Tested, Default::On},
    {Group::Basics, L"Turn", L"Right stick", L"Right stick",
     Hand::Right, Part::Stick, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Basics, L"Look", L"Turn your head", L"Camera",
     Hand::None, Part::None, Spot::None, Motion::Look, nullptr, Status::Tested, Default::On},
    {Group::Basics, L"Run", L"Click left stick", L"L3",
     Hand::Left, Part::StickClick, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Basics, L"Jump, climb", L"A button", L"A",
     Hand::Right, Part::A, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Basics, L"Interact", L"Y button", L"Y",
     Hand::Left, Part::Y, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Basics, L"Crouch", L"Crouch for real", L"None, looks only",
     Hand::None, Part::None, Spot::None, Motion::Crouch, L"no_leg_follow.txt", Status::Tested, Default::On},
    {Group::Basics, L"D-pad", L"Hold right click, push left stick", L"D-pad",
     Hand::Both, Part::StickClick, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Basics, L"R3", L"Tap right stick click", L"R3",
     Hand::Right, Part::StickClick, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},

    // --- Sword -------------------------------------------------------------------------
    {Group::Sword, L"Draw sword", L"Right grip on hilt, pull", L"LB",
     Hand::Right, Part::Grip, Spot::Hilt, Motion::None, L"no_sword_draw.txt", Status::Tested, Default::On},
    {Group::Sword, L"Hold scabbard", L"Left grip on scabbard", L"None",
     Hand::Left, Part::Grip, Spot::LeftHip, Motion::None, L"no_sword_draw.txt", Status::Tested, Default::On},
    {Group::Sword, L"Thumb push", L"Click left stick, scabbard held", L"None",
     Hand::Left, Part::StickClick, Spot::LeftHip, Motion::None, L"no_sword_draw.txt", Status::Tested, Default::On},
    {Group::Sword, L"Sheathe", L"Slide blade in, let go", L"D-pad right",
     Hand::Right, Part::Grip, Spot::LeftHip, Motion::None, L"no_sword_draw.txt", Status::Tested, Default::On},
    {Group::Sword, L"Light attack", L"Swing the blade", L"X",
     Hand::Right, Part::Grip, Spot::None, Motion::Swing, L"real_hits.txt", Status::Tested, Default::On},
    {Group::Sword, L"Stab", L"Thrust the point", L"X",
     Hand::Right, Part::Grip, Spot::None, Motion::Thrust, L"real_hits.txt", Status::Tested, Default::On},
    {Group::Sword, L"Heavy attack", L"Big, hard two-hand swing", L"Y",
     Hand::Both, Part::Grip, Spot::None, Motion::Swing, L"no_heavy_swing.txt", Status::New, Default::On},
    {Group::Sword, L"Two hands", L"Left grip on the hilt too", L"None",
     Hand::Both, Part::Grip, Spot::None, Motion::None, L"anchors.txt", Status::Tested, Default::On},
    {Group::Sword, L"Finisher", L"Killing swing, it plays itself", L"X",
     Hand::Right, Part::Grip, Spot::None, Motion::Swing, L"finishers.txt", Status::Tested, Default::On},
    {Group::Sword, L"Drop sword", L"Let go of right grip", L"None",
     Hand::Right, Part::Grip, Spot::None, Motion::Drop, L"no_sword_draw.txt", Status::Tested, Default::On},
    {Group::Sword, L"Throw sword", L"Swing and let go", L"None",
     Hand::Right, Part::Grip, Spot::None, Motion::Throw, L"no_sword_draw.txt", Status::Tested, Default::On},
    {Group::Sword, L"Force pull", L"Right grip, sword within 2 m", L"None",
     Hand::Right, Part::Grip, Spot::None, Motion::Pull, L"realistic_grab.txt", Status::Tested, Default::On},
    {Group::Sword, L"Plant sword", L"Drop it point first", L"None",
     Hand::Right, Part::Grip, Spot::None, Motion::Drop, L"no_blade_stick.txt", Status::Tested, Default::On},
    {Group::Sword, L"Wipe blade", L"Left grip on blade, slide to tip", L"D-pad right",
     Hand::Left, Part::Grip, Spot::Blade, Motion::Slide, L"blade_wipe.txt", Status::New, Default::On},

    // --- Defence -----------------------------------------------------------------------
    {Group::Defence, L"Block", L"Blade across the attack", L"LB",
     Hand::Right, Part::Grip, Spot::None, Motion::Still, L"game_parry.txt", Status::Tested, Default::On},
    {Group::Defence, L"Parry", L"Swing into the attack", L"LB, timed",
     Hand::Right, Part::Grip, Spot::None, Motion::Swing, L"game_parry.txt", Status::Tested, Default::On},
    {Group::Defence, L"Perfect parry", L"Two hands, fast, turn the wrist", L"LB, last moment",
     Hand::Both, Part::Grip, Spot::None, Motion::Swing, L"game_parry.txt", Status::Tested, Default::On},
    {Group::Defence, L"Deflect arrows", L"Swat them with the blade", L"LB",
     Hand::Right, Part::Grip, Spot::None, Motion::Swing, L"arrow_deflect.txt", Status::Tested, Default::On},
    {Group::Defence, L"Guard", L"Empty left grip, sword out", L"LB",
     Hand::Left, Part::Grip, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Defence, L"Dodge, roll", L"B button", L"B",
     Hand::Right, Part::B, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},

    // --- Bow ---------------------------------------------------------------------------
    {Group::Bow, L"Take bow", L"Left grip behind left shoulder", L"LT",
     Hand::Left, Part::Grip, Spot::LeftShoulder, Motion::None, L"vr_bow.txt", Status::New, Default::On},
    {Group::Bow, L"Take arrow", L"Right grip at right hip", L"None",
     Hand::Right, Part::Grip, Spot::RightHip, Motion::None, L"vr_bow.txt", Status::New, Default::On},
    {Group::Bow, L"Draw", L"Arrow to the bow, pull back", L"RT",
     Hand::Right, Part::Grip, Spot::None, Motion::Back, L"vr_bow.txt", Status::New, Default::On},
    {Group::Bow, L"Aim", L"Point the bow", L"Right stick",
     Hand::Left, Part::Grip, Spot::None, Motion::Push, L"vr_bow.txt", Status::New, Default::On},
    {Group::Bow, L"Shoot", L"Let go of right grip", L"RT release",
     Hand::Right, Part::Grip, Spot::None, Motion::Drop, L"vr_bow.txt", Status::New, Default::On},
    {Group::Bow, L"Put bow away", L"Let go of left grip", L"LT release",
     Hand::Left, Part::Grip, Spot::None, Motion::Drop, L"vr_bow.txt", Status::New, Default::On},

    // --- Gadgets -----------------------------------------------------------------------
    {Group::Gadgets, L"Kunai", L"Right grip on left forearm, throw", L"RB",
     Hand::Right, Part::Grip, Spot::LeftForearm, Motion::None, L"torso_gadgets.txt", Status::Tested, Default::On},
    {Group::Gadgets, L"Sticky bomb", L"Right grip on right chest, throw", L"RB",
     Hand::Right, Part::Grip, Spot::RightChest, Motion::None, L"torso_gadgets.txt", Status::Tested, Default::On},
    {Group::Gadgets, L"Smoke bomb", L"Right grip over right shoulder, throw", L"RB",
     Hand::Right, Part::Grip, Spot::RightShoulder, Motion::None, L"torso_gadgets.txt", Status::Tested, Default::On},
    {Group::Gadgets, L"Take gourd", L"Right grip low on right hip", L"None",
     Hand::Right, Part::Grip, Spot::RightHip, Motion::None, L"torso_gadgets.txt", Status::Tested, Default::On},
    {Group::Gadgets, L"Heal", L"Gourd at mouth, pull trigger", L"D-pad down",
     Hand::Right, Part::Trigger, Spot::Mouth, Motion::None, L"torso_gadgets.txt", Status::Tested, Default::On},
    {Group::Gadgets, L"Put back", L"Let go slowly", L"None",
     Hand::Right, Part::Grip, Spot::None, Motion::Drop, L"torso_gadgets.txt", Status::Tested, Default::On},
    {Group::Gadgets, L"Chosen tool", L"Empty right grip", L"RB",
     Hand::Right, Part::Grip, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},

    // --- Horse -------------------------------------------------------------------------
    {Group::Horse, L"Call horse", L"Thumb on thumb rest, at mouth", L"D-pad left",
     Hand::Either, Part::ThumbRest, Spot::Mouth, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Horse, L"Mount", L"Grab his reins", L"Y",
     Hand::Either, Part::Grip, Spot::Reins, Motion::None, L"no_rein_mount.txt", Status::New, Default::On},
    {Group::Horse, L"Dismount", L"Let go of the reins", L"Y",
     Hand::Either, Part::Grip, Spot::Reins, Motion::Drop, L"no_rein_mount.txt", Status::New, Default::On},
    {Group::Horse, L"Ride on", L"Hold the reins", L"Left stick",
     Hand::Either, Part::Grip, Spot::Reins, Motion::None, L"reins.txt", Status::New, Default::On},
    {Group::Horse, L"Steer", L"Move hands to a side", L"Left stick",
     Hand::Either, Part::Grip, Spot::None, Motion::Side, L"reins.txt", Status::New, Default::On},
    {Group::Horse, L"Slow, stop", L"Pull hands back", L"Left stick",
     Hand::Both, Part::Grip, Spot::None, Motion::Back, L"reins.txt", Status::New, Default::On},
    {Group::Horse, L"Gallop", L"Push both hands forward", L"L3",
     Hand::Both, Part::Grip, Spot::None, Motion::Push, L"reins.txt", Status::New, Default::On},
    {Group::Horse, L"Stick steer", L"Left stick, it always wins", L"Left stick",
     Hand::Left, Part::Stick, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Horse, L"Back up", L"Pull left stick straight back", L"None",
     Hand::Left, Part::Stick, Spot::None, Motion::Back, L"no_horse_back.txt", Status::Tested, Default::On},
    {Group::Horse, L"Saddle draw", L"Right grip on hilt, pull", L"X",
     Hand::Right, Part::Grip, Spot::Hilt, Motion::None, L"horse_sword.txt", Status::Tested, Default::On},
    {Group::Horse, L"Air draw", L"Draw while jumping off", L"X, LB",
     Hand::Right, Part::Grip, Spot::Hilt, Motion::None, L"dismount_draw.txt", Status::Tested, Default::On},

    // --- Standoffs ---------------------------------------------------------------------
    {Group::Standoffs, L"Start standoff", L"Hold scabbard, click left stick", L"D-pad up",
     Hand::Left, Part::StickClick, Spot::LeftHip, Motion::None, L"standoffs.txt", Status::New, Default::On},
    {Group::Standoffs, L"Wait", L"Right hand still on hilt", L"Hold Y",
     Hand::Right, Part::Grip, Spot::Hilt, Motion::Still, L"standoffs.txt", Status::New, Default::On},
    {Group::Standoffs, L"Strike", L"Fast draw-cut when he attacks", L"Release Y",
     Hand::Right, Part::Grip, Spot::Hilt, Motion::Pull, L"standoffs.txt", Status::New, Default::On},

    // --- Comfort -----------------------------------------------------------------------
    {Group::Comfort, L"Recenter", L"Hold right stick click", L"None",
     Hand::Right, Part::StickClick, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Comfort, L"Calibrate", L"Arms out in a T at start", L"None",
     Hand::None, Part::None, Spot::None, Motion::TPose, L"no_calibration_prompt.txt", Status::New, Default::On},
    {Group::Comfort, L"Skip calibration", L"B button", L"None",
     Hand::Right, Part::B, Spot::None, Motion::None, L"no_calibration_prompt.txt", Status::New, Default::On},
    {Group::Comfort, L"Snap turn", L"Flick right stick", L"Right stick",
     Hand::Right, Part::Stick, Spot::None, Motion::Side, L"turn_mode.txt", Status::New, Default::Option},
    {Group::Comfort, L"Calibrate anytime", L"Hold a T for 3 s", L"None",
     Hand::None, Part::None, Spot::None, Motion::TPose, L"auto_calibrate.txt", Status::New, Default::Option},

    // --- Menus -------------------------------------------------------------------------
    {Group::Menus, L"Pause, map", L"Left menu button", L"Start",
     Hand::Left, Part::Menu, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Menus, L"Choose", L"A button", L"A",
     Hand::Right, Part::A, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Menus, L"Back", L"B button", L"B",
     Hand::Right, Part::B, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Menus, L"X, Y", L"X and Y buttons", L"X, Y",
     Hand::Left, Part::X, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Menus, L"Tabs", L"Grips", L"LB, RB",
     Hand::Both, Part::Grip, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Menus, L"Triggers", L"Triggers", L"LT, RT",
     Hand::Both, Part::Trigger, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
    {Group::Menus, L"Cursor", L"Left stick", L"Left stick",
     Hand::Left, Part::Stick, Spot::None, Motion::None, nullptr, Status::Tested, Default::On},
};

inline constexpr int kControlCount = static_cast<int>(sizeof(kControls) / sizeof(kControls[0]));

// --- The first launch ------------------------------------------------------------------------
//
// The guide opens by itself once: at the first start of the launcher (no controls_seen=1 in
// tsushimavr_launcher.ini), unless Skip launcher is counting down to start the game (it opens
// the next time the launcher stays open). --controls opens it whatever the flag says.
inline constexpr const char* kSeenKey = "controls_seen";

inline bool ShowOnStart(bool seen, bool forced, bool skipping) {
    return forced || (!seen && !skipping);
}

// The flag from one line of the ini ("key=value"); false for any other line.
inline bool SeenFromLine(const char* line) {
    const char* key = kSeenKey;
    while (*key && *line == *key) {
        ++key;
        ++line;
    }
    return *key == '\0' && line[0] == '=' && line[1] == '1';
}

}  // namespace tsv::controls
