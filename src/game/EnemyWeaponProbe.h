#pragma once

// Enemy weapons, phase E0: the probes (captures/ENEMY-WEAPONS-RESEARCH-2026-12-07.md, P2). Pure:
// EnemyWeaponProbeGame.cpp reads the game. enemy_weapons.txt (off without it):
//
// - For each hostile person within `range` who dies, his things (the holder's list, +0x9C8 ->
//   +0x40/+0x48, and the drawn one +0x2B8) are snapshot at the death, with the joint each hangs
//   on and its local place (the game's grip). Each weapon among them is followed: when it is let
//   go (parent 0) and made Dynamic, one line gives its type and class, its box and length, its
//   world matrix, its handle (the origin: a sword's fist, a pole's middle), its drop group
//   (def+0x340: -1 despawns at the drop), its collision parts and its motion kind.
// - Then every `every` s while within `watch`: still there (and at rest or not), or gone (its
//   vtable changed or it cannot be read), with the time. A weapon still there when Jin comes back
//   from afar says so.
// - `pull`: the force pull SEES the nearest loose enemy weapon: each pull press logs whether it
//   would win over the mod's own items, and why not. It does not take it.
// - `take` (E3, ForeignWeapon.h): a grip near a dead enemy's sword, or a force pull at it, TAKES
//   it into the hand as a weapon of the weapon system (real hits, blocks, parries, the throw).
//   `take` implies `pull`; followed weapons stay pullable until they are gone (not only for
//   `watch` s, which then only bounds the once-a-second lines). Its numbers: "turn 0" (degrees
//   round its blade in the hand), "slide 0" (cm: the hand along its handle, + toward the tip),
//   "damage 0" (of the katana's hit; 0: its class's own, ForeignWeapon.h).
// - `probe` (docs/MORE-WEAPONS.md P0, log only, for P1 to P3): at the death, each followed
//   weapon's box on all three axes, its thin and long axes, where the enemy's two hands (joints
//   632 and 634) and the joint it hangs on are in its frame and along its length from the butt;
//   for a shield, which way its face (the thin axis) points against his facing. Then followed
//   until the game removes it (not only `watch` s): while Jin holds it, "still mine" every 5 s,
//   or "GONE while held"; once gone, how long it lived, lay and was held.
//
// Words: "off", "probe", "pull", "take", "range 15" (m), "watch 120" (s), "every 1" (s), "max 8" (weapons
// followed), "turn 0", "slide 0", "damage 0", "nopoles" (docs/MORE-WEAPONS.md P1: `take` takes the
// poles too, spears, halberds, pikes, glaives and bladed staffs; `nopoles` keeps it to swords),
// "pole_head high" (P1b: which end of a pole's box its head is at; `low` turns every pole round,
// should the headset show the haft's butt ahead of the hand), "noheavy" (2026-12-12: `take` takes the
// brutes' maces and heavy axes too; this keeps them out), "noshields" (likewise the shields),
// "shield_roll 0" and "shield_pitch 0" (2026-12-16, degrees, -180 to 180: live trims round a
// taken shield's solved hold, ForeignWeapon.h HoldShield, where its long axis runs along the
// controller's handle and its outer face looks ahead: `shield_roll` turns it round the fingers'
// way, clockwise as the player looks along it; `shield_pitch` then tips it forward round the
// hand's left-right axis; `shield_pitch 90` is the strapped hold for a forearm raised upright),
// "shield_roll_left" and "shield_pitch_left" (the left hand's alone; else as the right's),
// "shield_spin 90" (2026-12-16, degrees, -180 to 180: the ROUND shield turned round its own centre,
// round its face, clockwise as the player sees it from behind; the owner: "R hand round needs to
// keep its position and rotate around the model's center 90 degrees either way so the sword cutout
// works correctly"; the tall shield and the buckler are not turned), "shield_spin_left" (the left
// hand's; by default the mirror of the right's, 180 less shield_spin: "L hand round needs a
// symmetrical flip").
// The shield bash (2026-12-16, ShieldBash.h): "shield_bash_hit 150" (cm/s: a held shield's face
// driven into an enemy this fast bumps him), "shield_bash_launch 200" (cm/s: this fast it sends him
// flying), "shield_bash_force 1" (how hard), "shield_bash_damage 0.1" (of the katana's hit),
// "shield_bash_run 1" (2026-12-18: how much of the body's own run counts in the push), and
// "noshield_bash" (the shield guards only: no recoil after its parry, no bash). The brace
// (2026-12-18, ShieldBrace.h): "shield_brace_push 40" (cm: an enemy's bash met by the held shield's
// face shoves the player back this far) and "noshield_brace" (no brace: his bash lands as before).
//
// Bout 308 (2026-12-12): an enemy killed by the game's own finisher or backstab has his drawn
// weapon and his shield gone from his list by the time he dies (the two Heavy Shieldmen: "died
// with 2 thing(s), drawn 0", where one killed by a plain cut had his shield and elite sword). So
// each watched enemy's weapon objects are remembered while he lives (Carried), and at his death
// those that left his list are followed too, if they are still the same weapon objects.
//
// "keep 120" (2026-12-12, s; 0: the game's own time): how long a dropped weapon or shield stays.
// The game's cleanup (below, kCleanup) gives each dropped thing a deadline, then removes it once
// the deadline has passed and it is out of sight or 70 m away: bout 308's tall shield and elite
// sword went 9.5 s after the death. Each followed one's deadline is moved to `keep` s after the
// death (and kept 30 s ahead while it is in a hand); after that the game's own rule clears it.
// Only the deadline is written: the game's reset of the list at an unload or a load is untouched.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "game/DeathProbe.h"  // NextWord, NumberWord
#include "game/EnemyGuard.h"  // IsWeapon, IsShield
#include "game/ForcePull.h"
#include "game/Recoil.h"      // ClassOf
#include "game/ShieldBash.h"  // Config
#include "game/WeaponTypes.h"

namespace tsv::enemyweapons {

inline constexpr char kName[] = "eweapon";

// The weapon object (RE: BlockHit.cpp, RealHit.cpp, QuiverMesh.h; research section 1.1).
inline constexpr uintptr_t kWeaponVtable = 0x1208CB0;  // from the image's base
inline constexpr uintptr_t kDef = 0x28;
inline constexpr uintptr_t kDefType = 0x330;     // int
inline constexpr uintptr_t kDefBox = 0x290;      // x y z 1, twice: low then high
inline constexpr uintptr_t kDefGroup = 0x340;    // int: the drop's group; -1 despawns it
inline constexpr uintptr_t kParent = 0x38;
inline constexpr uintptr_t kJoint = 0xF0;        // int: the parent's joint it hangs on
inline constexpr uintptr_t kAttached = 0xF4;     // byte
inline constexpr uintptr_t kLocalScale = 0x100;  // float x3 (+pad)
inline constexpr uintptr_t kLocalTurn = 0x110;   // quaternion x y z w
inline constexpr uintptr_t kLocalPlace = 0x120;  // float x3
inline constexpr uintptr_t kMatrix = 0x150;      // rows X, Y, Z (the blade), place
inline constexpr uintptr_t kLinear = 0x1E0;
inline constexpr uintptr_t kAngular = 0x1F0;
inline constexpr uintptr_t kParts = 0x318;
inline constexpr uintptr_t kPartCount = 0x320;
inline constexpr uintptr_t kMotionKind = 0x33C;  // 0 Fixed, 1 Keyframed, 2 Dynamic
inline constexpr uintptr_t kHitWindow = 0x778;
inline constexpr uintptr_t kHolderOf = 0x5A8;    // [w+0x5A8]+0x28 is the owner
inline constexpr int kMostThings = 64;

// --- enemy_weapons.txt ---------------------------------------------------------------------------

// `grip forward|reverse|auto` (2026-12-15): the grip a taken weapon comes into the hand with
// when the hand's lie does not snap it (a force pull, a hand across the handle). forward (the
// default): the forward grip, the blade up from the thumb's side along its own axis; reverse: the
// reverse grip; auto: as before, the grip this hand last held any blade with (the tanto's reverse
// made pulled swords come upside down, bout of 2026-12-15 07:53). A hand that meets the handle
// clearly one way still snaps to that grip (Weapon.h DecideGrip), in every mode.
enum class GripDefault : uint8_t { Forward, Reverse, Auto };
inline const char* GripDefaultName(GripDefault g) {
    return g == GripDefault::Reverse ? "reverse" : g == GripDefault::Auto ? "auto" : "forward";
}

// 2026-12-16: trims round the solved hold (ForeignWeapon.h HoldShield); it needs none.
inline constexpr float kShieldRollDefault = 0.0f;   // shield_roll, degrees
inline constexpr float kShieldPitchDefault = 0.0f;  // shield_pitch, degrees
inline constexpr float kShieldSpinDefault = 90.0f;  // shield_spin, degrees (the round shield only)
// The left hand's spin that mirrors the right hand's `right` (ForeignWeapon.h HoldShield): 180
// less it, in -180..180.
inline float MirroredSpin(float right) {
    float v = 180.0f - right;
    while (v > 180.0f) v -= 360.0f;
    while (v <= -180.0f) v += 360.0f;
    return v;
}

struct Switch {
    bool on = false;
    bool pull = false;
    bool take = false;      // E3: take them (implies pull)
    bool poles = false;     // P1: take poles too (on with `take`; `nopoles`: swords only)
    bool poleHeadLow = false;  // P1b: `pole_head low`: a pole's head is at its box's low end
    bool heavy = false;     // 2026-12-12: take the brutes' heavy weapons (on with `take`; `noheavy`)
    bool shields = false;   // 2026-12-12: take shields into a hand (on with `take`; `noshields`)
    float keep = 120.0f;    // 2026-12-12: s a dropped one stays (0: the game's own time)
    bool probe = false;     // P0: the lines for P1 to P3 (log only)
    float range = 1500.0f;  // cm
    float watch = 120.0f;   // s
    float every = 1.0f;     // s
    int most = 8;
    float turn = 0.0f;      // degrees round its Z in the hand
    float slide = 0.0f;     // cm along its Z: the hand's place on its handle
    float damage = 0.0f;    // of the katana's hit; 0: the class's own
    GripDefault grip = GripDefault::Forward;
    float shieldRoll = kShieldRollDefault;      // 2026-12-16: a trim round the right hand's fingers' way
    float shieldRollLeft = kShieldRollDefault;  // and the left (shield_roll_left; else shield_roll)
    float shieldPitch = kShieldPitchDefault;      // then tipped forward in the right hand
    float shieldPitchLeft = kShieldPitchDefault;  // and the left (shield_pitch_left; else shield_pitch)
    float shieldSpin = kShieldSpinDefault;        // 2026-12-16: the round shield round its face, right hand
    float shieldSpinLeft = MirroredSpin(kShieldSpinDefault);  // the left (shield_spin_left; else the mirror)
    // 2026-12-16 ~15:00, the owner's live tuning (any shield): turns applied LAST, in the shield's
    // own frame: round its face's normal (shield_face: 180 turns it upside down) and round its long
    // axis (shield_long: 180 puts it on the other side of the arm; a few degrees angle it in).
    float shieldFace = 0.0f, shieldFaceLeft = 0.0f;
    float shieldLong = 0.0f, shieldLongLeft = 0.0f;
    // The tall shield alone (type 18), added to shield_face (2026-12-17, the owner: "Tower shield in R
    // hand need 90 deg rotation to match L hand, L hand good"): `tall_face`, `tall_face_left`.
    // Half a turn: untouched, the right hand was the left's mirror but with the rings at the bottom (the
    // frames and the recording of bout 369, 08:33:30; a quarter turn laid its long side along the arm).
    float tallFace = 180.0f, tallFaceLeft = 0.0f;
    // shield_long for a shield whose face was turned by `face` more: the lean is made after that turn,
    // round the shield's own axis, so past a quarter turn it would lean the other way.
    static float LongFor(float along, float face) { return std::fabs(face) > 90.0f ? -along : along; }
    shieldbash::Config bash;  // 2026-12-16: the shield bash's words (ShieldBash.h)
    bool operator==(const Switch&) const = default;
};
inline constexpr int kMostFollowed = 16;

inline Switch ParseSwitch(bool exists, const std::string& text) {
    Switch s;
    s.on = exists;
    bool noPoles = false, noHeavy = false, noShields = false, leftRoll = false, leftPitch = false, leftSpin = false;
    bool leftFace = false, leftLong = false;
    size_t at = 0;
    std::string word, value;
    while (deathprobe::NextWord(text, &at, &word)) {
        float v = 0.0f;
        const auto number = [&](float lo, float hi) {
            const size_t back = at;
            if (deathprobe::NextWord(text, &at, &value) && deathprobe::NumberWord(value, lo, hi, &v)) return true;
            at = back;
            return false;
        };
        if (word == "off") s.on = false;
        else if (word == "on") s.on = true;
        else if (word == "probe") s.on = s.probe = true;
        else if (word == "pull") s.pull = true;
        else if (word == "take") s.take = s.pull = true;
        else if (word == "poles") s.take = s.pull = true;
        else if (word == "nopoles") noPoles = true;
        else if (word == "heavy" || word == "shields") s.take = s.pull = true;
        else if (word == "noheavy") noHeavy = true;
        else if (word == "noshields") noShields = true;
        else if (word == "pole_head") {
            const size_t back = at;
            if (deathprobe::NextWord(text, &at, &value) && (value == "low" || value == "high")) {
                s.poleHeadLow = value == "low";
            } else {
                at = back;
            }
        }
        else if (word == "grip") {
            const size_t back = at;
            if (deathprobe::NextWord(text, &at, &value) &&
                (value == "forward" || value == "reverse" || value == "auto")) {
                s.grip = value == "reverse" ? GripDefault::Reverse
                         : value == "auto"  ? GripDefault::Auto
                                            : GripDefault::Forward;
            } else {
                at = back;
            }
        }
        else if (word == "turn" && number(-180.0f, 180.0f)) s.turn = v;
        else if (word == "slide" && number(-20.0f, 20.0f)) s.slide = v;
        else if (word == "damage" && number(0.0f, 3.0f)) s.damage = v;
        else if (word == "range" && number(1.0f, 100.0f)) s.range = v * 100.0f;
        else if (word == "watch" && number(1.0f, 1800.0f)) s.watch = v;
        else if (word == "every" && number(0.1f, 60.0f)) s.every = v;
        else if (word == "max" && number(1.0f, static_cast<float>(kMostFollowed))) s.most = static_cast<int>(v);
        else if (word == "keep" && number(0.0f, 1800.0f)) s.keep = v;
        else if (word == "shield_roll" && number(-180.0f, 180.0f)) s.shieldRoll = v;
        else if (word == "shield_roll_left" && number(-180.0f, 180.0f)) {
            s.shieldRollLeft = v;
            leftRoll = true;
        }
        else if (word == "shield_pitch" && number(-180.0f, 180.0f)) s.shieldPitch = v;
        else if (word == "shield_pitch_left" && number(-180.0f, 180.0f)) {
            s.shieldPitchLeft = v;
            leftPitch = true;
        }
        else if (word == "shield_spin" && number(-180.0f, 180.0f)) s.shieldSpin = v;
        else if (word == "shield_spin_left" && number(-180.0f, 180.0f)) {
            s.shieldSpinLeft = v;
            leftSpin = true;
        }
        else if (word == "shield_face" && number(-180.0f, 180.0f)) s.shieldFace = v;
        else if (word == "shield_face_left" && number(-180.0f, 180.0f)) {
            s.shieldFaceLeft = v;
            leftFace = true;
        }
        else if (word == "shield_long" && number(-180.0f, 180.0f)) s.shieldLong = v;
        else if (word == "shield_long_left" && number(-180.0f, 180.0f)) {
            s.shieldLongLeft = v;
            leftLong = true;
        }
        else if (word == "tall_face" && number(-180.0f, 180.0f)) s.tallFace = v;
        else if (word == "tall_face_left" && number(-180.0f, 180.0f)) s.tallFaceLeft = v;
        else if (word == "noshield_bash") s.bash.on = false;
        else if (word == "shield_bash_hit" && number(shieldbash::kSlowest, shieldbash::kMostHit)) s.bash.hit = v;
        else if (word == "shield_bash_launch" && number(shieldbash::kSlowest, shieldbash::kMostLaunch)) s.bash.launch = v;
        else if (word == "shield_bash_force" && number(0.0f, shieldbash::kMostForce)) s.bash.force = v;
        else if (word == "shield_bash_damage" && number(0.0f, shieldbash::kMostDamage)) s.bash.damage = v;
        else if (word == "shield_bash_run" && number(0.0f, shieldbash::kMostRun)) s.bash.run = v;
        else if (word == "noshield_brace") s.bash.brace = false;
        else if (word == "shield_brace_push" && number(0.0f, 150.0f)) s.bash.bracePush = v;
    }
    if (!leftRoll) s.shieldRollLeft = s.shieldRoll;
    if (!leftPitch) s.shieldPitchLeft = s.shieldPitch;
    if (!leftSpin) s.shieldSpinLeft = MirroredSpin(s.shieldSpin);
    if (!leftFace) s.shieldFaceLeft = s.shieldFace;
    if (!leftLong) s.shieldLongLeft = -s.shieldLong;  // mirrored: "toward the centre" in both hands
    s.poles = s.take && !noPoles;
    s.heavy = s.take && !noHeavy;
    s.shields = s.take && !noShields;
    if (!s.on) s.pull = s.take = s.probe = s.poles = s.heavy = s.shields = false;
    return s;
}

inline int DescribeSwitch(const Switch& s, char* out, size_t size) {
    if (!s.on) return std::snprintf(out, size, "off");
    int n = 0;
    if (s.probe) {
        n = std::snprintf(out, size,
                          "PROBE (log only: each type's box, hands and face, followed until the game "
                          "removes it, held or not); ");
        if (n < 0 || static_cast<size_t>(n) >= size) return n;
        out += n;
        size -= static_cast<size_t>(n);
    }
    if (s.take) {
        const int m = std::snprintf(out, size,
                             "ON, TAKE: the weapons of enemies dying within %.0f m, followed (lines for "
                             "%.0f s, every %.1f s), at most %d; a grip at a dead swordsman's sword%s or a "
                             "force pull at it TAKES it into the hand (turn %.0f deg, slide %.1f cm, "
                             "damage %s%.2f)%s%s; a dropped one kept %.0f s after the death (keep; 0: the "
                             "game's own time); grip %s (unless the hand meets the handle clearly the other way); "
                             "a shield in the solved hold (its long axis along the controller's handle, its face ahead), "
                             "trimmed %.0f deg (right) and %.0f deg (left) round the fingers' way, then "
                             "%.0f deg (right) and %.0f deg (left) forward; the round shield spun %.0f deg (right) and %.0f "
                             "deg (left) round its face",
                             s.range / 100.0f, s.watch, s.every, s.most,
                             !s.poles ? " (nopoles: no poles)"
                             : s.poleHeadLow ? " or spearman's pole (both hands steer it; pole_head low: its head at its box's low end)"
                                             : " or spearman's pole (both hands steer it)",
                             s.turn, s.slide, s.damage > 0.0f ? "" : "its class's, not ", s.damage,
                             s.heavy ? "; a brute's mace or heavy axe too (two hands steer it)"
                                     : "; noheavy: no maces or heavy axes",
                             s.shields ? "; a shield too, held in a hand to guard that side"
                                       : "; noshields: no shields",
                             s.keep, GripDefaultName(s.grip), s.shieldRoll, s.shieldRollLeft, s.shieldPitch,
                             s.shieldPitchLeft, s.shieldSpin, s.shieldSpinLeft);
        if (m < 0 || static_cast<size_t>(m) >= size || !s.shields) return n + m;
        // The shield bash (ShieldBash.h), after the shield's words.
        out += m;
        size -= static_cast<size_t>(m);
        const int b = std::snprintf(out, size, "; ");
        if (b < 0 || static_cast<size_t>(b) >= size) return n + m + b;
        return n + m + b + shieldbash::Describe(s.bash, out + b, size - static_cast<size_t>(b));
    }
    return n + std::snprintf(out, size,
                         "ON (read only): the weapons of enemies dying within %.0f m, followed for "
                         "%.0f s (a line every %.1f s), at most %d; the force pull %s",
                         s.range / 100.0f, s.watch, s.every, s.most,
                         s.pull ? "SEES them (logs what it would take; takes nothing)" : "does not see them");
}

// --- Types ------------------------------------------------------------------------------------------

enum class Class : uint8_t { Sword, Pole, Heavy, Shield, Other };
inline const char* ClassName(Class c) {
    return c == Class::Sword ? "sword" : c == Class::Pole ? "pole" : c == Class::Heavy ? "heavy"
           : c == Class::Shield ? "shield" : "other";
}
inline Class ClassOfType(int32_t type, float length) {
    if (enemyguard::IsShield(type)) return Class::Shield;
    if (!enemyguard::IsWeapon(type)) return Class::Other;
    switch (recoil::ClassOf(type, length)) {
        case recoil::Weapon::Pole: return Class::Pole;
        case recoil::Weapon::Heavy: return Class::Heavy;
        case recoil::Weapon::Shield: return Class::Shield;
        default: return Class::Sword;
    }
}
// As the logs name it (WeaponTypes.h: the game's own list of 80).
inline const char* TypeName(int32_t type) { return weapontypes::NameOf(type); }
// The force pull may see it (E3 takes swords first; poles, heavy ones and, 2026-12-12, shields
// are seen too).
inline bool Pullable(Class c) {
    return c == Class::Sword || c == Class::Pole || c == Class::Heavy || c == Class::Shield;
}

// A box's length along Z, or NAN when it cannot be a weapon's (20 to 400 cm).
inline float BoxLength(const float low[4], const float high[4]) {
    const float l = high[2] - low[2];
    return std::isfinite(l) && l >= 20.0f && l <= 400.0f ? l : NAN;
}

// --- The game's cleanup of dropped things (static, build v1053.9.1110.1020) -----------------------
// The object at +0x14AFE10 holds two lists of 16-byte entries {thing +0x0, deadline int32 +0x8,
// distance float +0xC}: at +0x00 (count int32 +0x08) and at +0x18 (count +0x20). DROP_GADGET
// (+0xB0C490) puts a dropped weapon in the first through +0x70F380(list, thing, distance 7000 cm,
// lifetime s): deadline = clock + lifetime x 1440 + 0.5 (+0x70F456..+0x70F4AD). Its tick
// +0x710F60 (called at +0x59C9EE) reads the clock (int32 +0x149EDF4, 1440 a second, at +0x710FA2)
// and, for each entry whose deadline has come (`cmp edi, [entry+8]`, +0x71116E and +0x711222),
// asks +0x70F950 whether it may go (out of sight, or past the distance from the player), then
// removes it (+0x849E30 for the first list). +0x710550 empties the lists (an unload).
inline constexpr uint32_t kCleanup = 0x14AFE10;
inline constexpr uint32_t kCleanupClock = 0x149EDF4;
inline constexpr uintptr_t kCleanupListOffsets[2] = {0x00, 0x18};  // each: entries, then count +8
inline constexpr uint32_t kCleanupEntry = 0x10;
inline constexpr uint32_t kEntryDeadline = 0x8;
inline constexpr double kClockPerSecond = 1440.0;
inline constexpr int kMostCleanupEntries = 4096;  // a sane count, else the list is not read
// Bytes that say the code is as read: the clock read in the tick, and its deadline compares.
inline constexpr uint32_t kTickClockRead = 0x710FA2;
inline constexpr uint8_t kTickClockBytes[6] = {0x8B, 0x3D, 0x4C, 0xDE, 0xD8, 0x00};
inline constexpr uint32_t kTickCompare = 0x711222;
inline constexpr uint8_t kTickCompareBytes[4] = {0x3B, 0x7C, 0x2B, 0x08};
inline constexpr float kHeldKeep = 30.0f;  // s ahead, while it is in a hand

// The clock `seconds` from `clock`, as the game makes a deadline (saturated).
inline int32_t ClockAfter(int32_t clock, float seconds) {
    const double v = static_cast<double>(clock) + static_cast<double>(seconds) * kClockPerSecond + 0.5;
    if (!(v < 2147483647.0)) return 2147483647;
    if (!(v > -2147483648.0)) return -2147483647 - 1;
    return static_cast<int32_t>(v);
}
// What a followed one's deadline should be now: `since` s after the death, `keep` s wanted (0:
// the game's own), `held` in a hand. `extend` when its deadline is earlier than wanted.
struct KeepPlan {
    bool within = false;   // still within `keep` (or held)
    bool extend = false;
    int32_t deadline = 0;  // the one to write when `extend`
};
inline KeepPlan PlanKeep(int32_t clock, int32_t deadline, float since, float keep, bool held) {
    KeepPlan p;
    p.deadline = deadline;
    if (!(keep > 0.0f) || !std::isfinite(since)) return p;
    const float left = held ? kHeldKeep : keep - since;
    if (!(left > 0.0f)) return p;
    p.within = true;
    const int32_t want = ClockAfter(clock, left);
    p.extend = deadline < want;
    if (p.extend) p.deadline = want;
    return p;
}
// Seconds from the clock to a deadline (for the log).
inline float SecondsTo(int32_t clock, int32_t deadline) {
    return static_cast<float>((static_cast<double>(deadline) - static_cast<double>(clock)) / kClockPerSecond);
}

// --- What he carried (bout 308) -------------------------------------------------------------------
// A watched enemy's weapon objects, seen in his list while he lives: kept until he is no longer
// watched, so the ones the game's finisher took out of his list before his death are known at it.
inline constexpr int kMostCarried = 8;
struct Carried {
    uintptr_t weapon[kMostCarried] = {};
    int32_t type[kMostCarried] = {};
    int count = 0;
    void Clear() { *this = Carried{}; }
    bool Has(uintptr_t w) const {
        for (int i = 0; i < count; ++i) {
            if (weapon[i] == w) return true;
        }
        return false;
    }
    // One seen in his list: kept once (its type the newest); with no room, the oldest goes.
    void Note(uintptr_t w, int32_t t) {
        if (w < 0x10000) return;
        for (int i = 0; i < count; ++i) {
            if (weapon[i] == w) {
                type[i] = t;
                return;
            }
        }
        if (count == kMostCarried) {
            for (int i = 1; i < kMostCarried; ++i) {
                weapon[i - 1] = weapon[i];
                type[i - 1] = type[i];
            }
            --count;
        }
        weapon[count] = w;
        type[count] = t;
        ++count;
    }
};
// Those `c` remembers that are not in `now` (his list at the death, `n` of them): the ones that
// left it before. Into `out` and `types`, at most `most`; how many.
inline int LeftBefore(const Carried& c, const uintptr_t* now, int n, uintptr_t* out, int32_t* types, int most) {
    int k = 0;
    for (int i = 0; i < c.count && k < most; ++i) {
        bool there = false;
        for (int j = 0; j < n && !there; ++j) there = now[j] == c.weapon[i];
        if (!there) {
            out[k] = c.weapon[i];
            types[k] = c.type[i];
            ++k;
        }
    }
    return k;
}

// --- The game's grip -------------------------------------------------------------------------------

// Row-major 4x4 (row vectors) helpers.
inline void Mul(const float a[16], const float b[16], float out[16]) {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            out[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c] +
                             a[r * 4 + 3] * b[12 + c];
        }
    }
}
// The inverse of a rigid (or uniformly scaled) row-major 4x4. False when flat or not finite.
inline bool InverseRigid(const float m[16], float out[16]) {
    float s2[3];
    for (int r = 0; r < 3; ++r) {
        s2[r] = m[r * 4] * m[r * 4] + m[r * 4 + 1] * m[r * 4 + 1] + m[r * 4 + 2] * m[r * 4 + 2];
        if (!(s2[r] > 1e-8f) || !std::isfinite(s2[r])) return false;
    }
    float r[16] = {};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) r[i * 4 + j] = m[j * 4 + i] / s2[j];
    }
    r[15] = 1.0f;
    for (int j = 0; j < 3; ++j) r[12 + j] = -(m[12] * r[j] + m[13] * r[4 + j] + m[14] * r[8 + j]);
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(r[i])) return false;
        out[i] = r[i];
    }
    return true;
}
// The hand's frame in the weapon's: hand x weapon^-1 (both world). The game's own grip.
inline bool HandInWeapon(const float hand[16], const float weapon[16], float out[16]) {
    float inv[16];
    if (!InverseRigid(weapon, inv)) return false;
    Mul(hand, inv, out);
    return true;
}

// --- A followed weapon's life -------------------------------------------------------------------

struct Look {
    bool readable = false;  // its vtable is still the weapon's
    uintptr_t parent = 0;
    int kind = -1;          // motion kind
    float place[3] = {NAN, NAN, NAN};
    float speed = NAN;      // cm/s
};
enum class Event : uint8_t { None, LetGo, Dynamic, Rest, Moved, Gone };
inline const char* EventName(Event e) {
    switch (e) {
        case Event::LetGo: return "let go";
        case Event::Dynamic: return "Dynamic";
        case Event::Rest: return "at rest";
        case Event::Moved: return "moved again";
        case Event::Gone: return "GONE";
        default: return "";
    }
}
inline constexpr float kRestSpeed = 3.0f;   // cm/s
inline constexpr float kRestFor = 0.3f;     // s
inline constexpr float kMovedCm = 10.0f;    // from where it rested

class Life {
public:
    // One look `t` s after the death. Returns the first new event (in order: gone, let go,
    // Dynamic, rest, moved again).
    Event Update(float t, const Look& l) {
        if (gone_ >= 0.0f) return Event::None;
        if (!l.readable) {
            gone_ = t;
            return Event::Gone;
        }
        lastSeen_ = t;
        if (letGo_ < 0.0f && l.parent == 0) {
            letGo_ = t;
            return Event::LetGo;
        }
        if (dynamic_ < 0.0f && l.kind == 2) {
            dynamic_ = t;
            return Event::Dynamic;
        }
        const bool loose = letGo_ >= 0.0f || dynamic_ >= 0.0f;
        if (!loose || !std::isfinite(l.speed)) return Event::None;
        if (rest_ < 0.0f) {
            if (l.speed <= kRestSpeed) {
                if (stillFrom_ < 0.0f) stillFrom_ = t;
                if (t - stillFrom_ >= kRestFor) {
                    rest_ = stillFrom_;
                    for (int i = 0; i < 3; ++i) restAt_[i] = l.place[i];
                    return Event::Rest;
                }
            } else {
                stillFrom_ = -1.0f;
            }
        } else if (!moved_ && std::isfinite(l.place[0] + l.place[1] + l.place[2])) {
            const float d = std::sqrt((l.place[0] - restAt_[0]) * (l.place[0] - restAt_[0]) +
                                      (l.place[1] - restAt_[1]) * (l.place[1] - restAt_[1]) +
                                      (l.place[2] - restAt_[2]) * (l.place[2] - restAt_[2]));
            if (d > kMovedCm) {
                moved_ = true;
                return Event::Moved;
            }
        }
        return Event::None;
    }
    bool Loose() const { return gone_ < 0.0f && (letGo_ >= 0.0f || dynamic_ >= 0.0f); }
    bool Gone() const { return gone_ >= 0.0f; }
    bool AtRest() const { return rest_ >= 0.0f && !moved_; }
    float letGo() const { return letGo_; }
    float dynamic() const { return dynamic_; }
    float rest() const { return rest_; }
    float gone() const { return gone_; }
    float lastSeen() const { return lastSeen_; }

private:
    float letGo_ = -1.0f, dynamic_ = -1.0f, rest_ = -1.0f, gone_ = -1.0f, lastSeen_ = -1.0f;
    float stillFrom_ = -1.0f;
    float restAt_[3] = {};
    bool moved_ = false;
};

// --- The P0 probe (docs/MORE-WEAPONS.md section 6) ------------------------------------------------

// Its box on all three axes: the sizes (cm), the thinnest (a shield's face is across it) and the
// longest. An axis whose size is not a number counts as neither.
struct Axes {
    float size[3] = {NAN, NAN, NAN};
    int thin = -1;
    int longest = -1;
};
inline Axes AxesOf(const float low[4], const float high[4]) {
    Axes a;
    for (int k = 0; k < 3; ++k) {
        const float d = high[k] - low[k];
        if (!std::isfinite(d) || !(d >= 0.0f)) continue;
        a.size[k] = d;
        if (a.thin < 0 || d < a.size[a.thin]) a.thin = k;
        if (a.longest < 0 || d > a.size[a.longest]) a.longest = k;
    }
    return a;
}
inline char AxisName(int k) { return k == 0 ? 'X' : k == 1 ? 'Y' : k == 2 ? 'Z' : '?'; }

// A point's place along its Z from the butt (cm), and that as a share of its length (0 the butt,
// 1 the tip). NAN when the box cannot be read.
inline float FromButt(float z, float low, float high) {
    return std::isfinite(z + low + high) && high > low ? z - low : NAN;
}
inline float AlongShare(float z, float low, float high) {
    const float b = FromButt(z, low, high);
    return std::isfinite(b) ? b / (high - low) : NAN;
}

// Which way the axis `k` of `matrix` (a row-major world matrix, rows X Y Z place) points against
// `facing` (his +0x150 row), seen from above: the cosine, + where he faces. NAN when either is
// flat or unread. A shield's face is its thin axis.
inline float FaceCosine(const float matrix[16], int k, const float facing[3]) {
    if (k < 0 || k > 2) return NAN;
    const float ax = matrix[k * 4], ay = matrix[k * 4 + 1];
    const float a = std::sqrt(ax * ax + ay * ay), f = std::sqrt(facing[0] * facing[0] + facing[1] * facing[1]);
    if (!std::isfinite(a + f) || !(a > 0.05f) || !(f > 0.05f)) return NAN;
    return (ax * facing[0] + ay * facing[1]) / (a * f);
}

// Jin's hold on a followed weapon over its life: when it is taken and let go, a "still mine" line
// every kHeldEvery s, and whether it was held when the game removed it.
inline constexpr float kHeldEvery = 5.0f;  // s
enum class HoldEvent : uint8_t { None, Taken, StillMine, LetGo, GoneWhileHeld };
class Hold {
public:
    // One look `t` s after the death: `taken` (in Jin's hand), `readable` (still the game's).
    HoldEvent Update(float t, bool taken, bool readable) {
        if (done_) return HoldEvent::None;
        if (!readable) {
            done_ = true;
            if (from_ >= 0.0f) {
                total_ += t - from_;
                goneHeld_ = true;
                return HoldEvent::GoneWhileHeld;
            }
            return HoldEvent::None;
        }
        if (taken && from_ < 0.0f) {
            from_ = t;
            line_ = t;
            ++times_;
            return HoldEvent::Taken;
        }
        if (!taken && from_ >= 0.0f) {
            total_ += t - from_;
            last_ = t - from_;
            from_ = -1.0f;
            return HoldEvent::LetGo;
        }
        if (taken && t - line_ >= kHeldEvery) {
            line_ = t;
            return HoldEvent::StillMine;
        }
        return HoldEvent::None;
    }
    bool held() const { return from_ >= 0.0f; }
    float since() const { return from_; }
    float last() const { return last_; }      // s: the hold that just ended
    float total() const { return total_; }    // s held, every hold
    int times() const { return times_; }
    bool goneHeld() const { return goneHeld_; }

private:
    float from_ = -1.0f, line_ = -1.0f, total_ = 0.0f, last_ = 0.0f;
    int times_ = 0;
    bool done_ = false, goneHeld_ = false;
};

// --- The force pull sees it ----------------------------------------------------------------------

// A loose enemy weapon as one hand's PullItem: its handle (cm from the wrist), the cosine from the
// fingers' way to it (below -1: not known). Never stuck (a dropped weapon lies), never held.
// Its class's pull (ForcePull.h ForeignWeaponPull): the same rule as the mod's own weapons.
inline weapon::PullItem AsPullItem(const char* name, float distance, float aim, bool recent = false) {
    weapon::PullSpec spec = weapon::ForeignWeaponPull();
    spec.name = name;
    weapon::PullSeen seen;
    seen.loose = true;
    seen.distance = distance;
    seen.aim = aim;
    seen.recent = recent;
    return weapon::MakeItem(spec, seen);
}

}  // namespace tsv::enemyweapons
