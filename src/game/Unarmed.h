#pragma once

// The bare hands as a weapon (hand-to-hand H1 and H2, docs/WEAPON-SYSTEM.md): the knuckles hit,
// the forearms guard. No game or Windows code here, so it can be tested on its own
// (unarmed_selftest).
//
// The owner, 2026-12-07: "start building in the hand-to-hand combat and whether we should couple
// it to the weapon system, because I want to be able to block and parry with the arm guards".
// Decided (captures/HAND-TO-HAND-RESEARCH-2026-12-07.md): the hands are part of the weapon
// system, a WeaponDef with no blade (HandsDef). One rule for both hands, no animation locks.
//
// H1, the punch: a hand that is EMPTY (no katana, tanto, scabbard, sheath, gadget, rein or bow)
// closes into a fist with its grip and its trigger, each hand on its own (FistFor). The fist's
// knuckles are a short capsule along the fingers from the wrist (Knuckles). A fist that moves
// at `light` cm/s or more, against Jin's own motion, casts rays as a held scabbard does, and a
// person it meets takes the katana's hit (the game's weapon object, so it works sheathed) times
// `damage`, by the fist's own speed scale (fists move 3 to 10 m/s, blades 16 to 53), a jab along
// the fist's way a little more, and the body part (Damage.h). Each person once per punch.
//
// H2, the arm guards: each forearm (Jin's posed arm, the elbow to over the hand, 5 cm round:
// GuardForearm) meets an enemy's attack within `reach` cm, as the blade does within 60. It guards
// in front of his torso, and below his hips reaching forward or out to the side (ArmPlaceOf;
// `always`: anywhere). A pole's attack is at least a soft parry (PoleArmGrade). How fast it swings
// into the attack where they meet makes a soft or a perfect parry (`soft`, `perfect`; the
// blade's Against: into the attack, not along it); a forearm whose hand holds something only
// blocks. Which of his guards meets an attack is the collision layer's rule (WeaponCollide.h
// PickGuard): the nearest. With the katana stored no LB goes to the game for an arm: LB would
// draw the katana (xr/SwordButtons.h). The mod meets it itself (ArmMayPressLB).

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "game/BladeBlock.h"
#include "game/PoleParry.h"
#include "game/Charge.h"
#include "game/Damage.h"
#include "game/FistGate.h"
#include "game/HeadKnock.h"
#include "game/HeadLaunch.h"
#include "game/PunchAssist.h"
#include "game/PunchDash.h"
#include "game/PunchHead.h"
#include "game/HandWeapon.h"
#include "game/Weapon.h"

namespace tsv::unarmed {

inline const char* HandName(int side) { return side == 0 ? "left" : "right"; }

// --- hand_to_hand.txt --------------------------------------------------------------------------
// On while the file is there: OFF by default until the owner's headset test. Words on any line,
// a number after some of them; a number out of its range keeps the default.
//   off            as if the file were not there
//   nopunch        the fists do not hit
//   noguard        the forearms do not guard
//   always         a forearm guards wherever it is, not only in front of him
//   damage <x>     a punch's share of the katana's hit (0 to 2; 0.5: ~10 firm punches, 120 health)
//   jab <x>        a jab along the fist's way does this much more (1 to 3; 1.25)
//   light <cm/s>   the slowest fist that hits, and it does 0.6 of it (10 to 1000; 35; was 300
//                  until the owner, 2026-12-08: "way lower, like 35": the fist gate keeps
//                  stray swings from hitting, so a fist lands easily)
//   firm <cm/s>    all of it (above light, to 2000; 700)
//   hard <cm/s>    1.5 of it, the most (above firm, to 3000; 1100)
//   reach <cm>     how far from a forearm an attack is met (5 to 60; 30, half the blade's)
//   soft <cm/s>    a forearm swung into an attack this fast is a soft parry (50 to 3000; 300)
//   perfect <cm/s> a perfect parry (at least soft, to 5000; 600)
//   nostagger      a punch only chips health: no stagger hit
//   stagger <cm/s> the slowest landed punch that also staggers him (10 to 3000; 300)
//   wear <x>       the share of his guard's block points a firm punch takes, so punches wear
//                  it down to the game's own guard break, a stun (0 to 1; 0.15)
// The charged launch punch (hand-to-hand H3 and H4, Charge.h, Launch.h):
//   nocharge             no charged punch
//   charge_time <s>      from nothing to MAX in the zone round the gourd (0.2 to 10; 1.5)
//   zone <cm>            how far round the gourd the hands may be (5 to 80; 25)
//   window <s> [<s>]     how long MAX waits for the punch (0.3 to 30; 4), then how long it takes
//                        to fall to nothing (0.1 to 10; 1.5)
//   launch <m> [<s>]     how far the launch pushes him (0 to 30; 6) and in how long (0.1 to 3;
//                        0.6)
// The fist gate (FistGate.h, the owner 2026-12-08):
//   fist_gate on|off     only a FREE FIST punches: an empty hand squeezed into a fist (grip and
//                        trigger); the other hand may hold a weapon. A free fist's grip takes no
//                        weapon, bow, gadget or rein, and its trigger stays off the game (on)
//   fist_form on|off     an empty hand whose trigger is squeezed takes nothing with its grip
//                        either, so closing a fist at the hip never draws (on)
// The head punch (HeadKnock.h, the owner 2026-12-08):
//   head_ragdoll on|off  a punch to the head at head_speed or faster knocks him down
//                        (a boss: a heavy stagger) (on)
//   head_speed <cm/s>    the slowest fist that does it (10 to 2000; 35)
//   head_knock down|stun down: the game's own knock-down (a normal enemy falls and gets up,
//                        an elite stumbles); stun: his Stun and a knock-back only (down)
//   head_knock <m>       how far the Stun knocks a normal enemy back (0 to 10; 1.5; an elite
//                        half), when the game's knock-down cannot be asked
// The head punch launch (HeadLaunch.h, the owner 2026-12-10: "punch them in the head, they go
// flying"): a HARD head punch launches him as the parry kick does (an elite half, a boss only
// the heavy stagger); a softer one keeps the knock-down above.
//   head_launch on|off   (on)
//   head_launch <m> [<s>] how far a normal enemy flies (0 to 30; 4) and in how long (0.1 to 3;
//                        0.5); a number also turns it on
//   head_launch_speed <cm/s> the slowest head punch that launches (100 to 3000; 700)
//   head_launch_quiet <ms>   one launch a person this often at most (0 to 10000; 2000)
// The punch assist and the open hand (PunchAssist.h, the owner 2026-12-11):
//   assist <x>           the magnet: 0 none (the knuckles' rays alone) to 4; 3 since the punch
//                        dash (the owner: "strengthen it by like 300%"), 1 its old volume (3)
//   assist_reach <m>     an enemy this near Jin may draw a punch (0.5 to 3; 1.3)
//   assist_speed <cm/s>  the slowest punch peak the magnet takes (50 to 3000; 300)
//   open_hand <none> [<one>]  a punch's share with neither grip nor trigger, and with one of
//                        them (0 to 1; 0.33 0.67); both is the whole punch, the critical
// The punch dash (PunchDash.h, the owner 2026-12-11: "punch and dash towards people ... similar
// to Mushin, but it's punches ... in real time"):
//   dash on|off          a fast punch aimed at an enemy out of reach dashes Jin to him (on)
//   dash_reach <m>       the farthest enemy it dashes to (1.5 to 10; 5)
//   dash_speed <cm/s>    the slowest punch peak that dashes (100 to 3000; 300)
//   dash_cone <deg>      how far off the gaze or the fist's way he may be (10 to 90; 40)
//   dash_chain <s>       after a landed dash punch, the next one goes to another enemy (0 to 5;
//                        1.5)
// Where a punch met him (PunchHead.h, the live test of 2026-12-10: head punches read as the body):
//   head_joint on|off    his neck joint decides the head first (on)
//   head_reach <cm>      a fist this close to his neck joint, or above it, is on his head (5 to
//                        40; 18)
//   head_at <cm>         without his joint: the head from this height over his feet (100 to 200;
//                        140)
// 0.5 since bout 229 (was 0.15, the scabbard's: 2.5 to 7 of a bandit's 120 read as nothing).
// With the katana's plain 25: a firm punch to the body 12.5, so about 10 solid punches fell a
// 120-health enemy (the owner: 8 to 12), a light one 7.5, a hard one 18.75.
inline constexpr float kDamageDefault = 0.5f;
inline constexpr float kJabDefault = 1.25f;
inline constexpr float kLightDefault = 35.0f;    // was 300 (the owner, 2026-12-08)
inline constexpr float kStaggerDefault = 300.0f;  // was `light`'s old 300: kept
inline constexpr float kFirmDefault = 700.0f;
inline constexpr float kHardDefault = 1100.0f;
inline constexpr float kReachDefault = 0.5f * blade::kNear;  // 30
inline constexpr float kSoftDefault = 300.0f;
inline constexpr float kPerfectDefault = 600.0f;
inline constexpr float kWeakest = 0.6f;    // of the punch at `light`, as Damage.h's soft cut
inline constexpr float kStrongest = 1.5f;  // at `hard`
inline constexpr float kWearDefault = 0.15f;   // of his guard's most, by a firm punch
inline constexpr uint64_t kStaggerQuietMs = 800;  // one stagger a person this often at most

struct Config {
    bool on = false;
    bool punch = true;
    bool guard = true;
    bool always = false;
    float damage = kDamageDefault;
    float jab = kJabDefault;
    float light = kLightDefault;
    float firm = kFirmDefault;
    float hard = kHardDefault;
    float reach = kReachDefault;
    float soft = kSoftDefault;
    float perfect = kPerfectDefault;
    bool stagger = true;              // "nostagger": a landed punch only chips health
    float staggerFrom = kStaggerDefault;  // "stagger <cm/s>": the slowest punch that staggers
    float wear = kWearDefault;          // "wear <x>": guard wear of a firm punch
    charge::Settings charge;
    handtohand::Settings gate;  // fist_gate, fist_form (FistGate.h)
    headknock::Settings head;   // head_ragdoll, head_knock (HeadKnock.h)
    headlaunch::Settings headLaunch;  // head_launch (HeadLaunch.h)
    punchhead::Settings headPart;     // head_joint, head_reach, head_at (PunchHead.h)
    punchassist::Settings assist;     // assist, assist_reach, assist_speed, open_hand (PunchAssist.h)
    punchdash::Settings dash;         // dash, dash_reach, dash_speed, dash_cone, dash_chain (PunchDash.h)
};

// `exists`: the file is in the game folder; `text`, what is in it.
inline Config Parse(bool exists, const std::string& text) {
    Config c;
    c.on = exists;
    std::string words[64];
    int count = 0;
    std::string word;
    // A '#' starts a comment to the end of its line (2026-12-11: a comment with "off" in it
    // switched hand-to-hand off for 20 minutes of a headset test).
    bool comment = false;
    for (size_t i = 0; i <= text.size() && count < 64; ++i) {
        char ch = i < text.size() ? text[i] : ' ';
        if (ch == '#') comment = true;
        if (ch == '\n' || ch == '\r') comment = false;
        if (comment) ch = ' ';
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',') {
            if (!word.empty()) {
                words[count++] = word;
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    const auto number = [&](int at, float low, float high, float* out) {
        if (at >= count) {
            return;
        }
        char* end = nullptr;
        const float v = std::strtof(words[at].c_str(), &end);
        if (end && *end == '\0' && std::isfinite(v) && v >= low && v <= high) {
            *out = v;
        }
    };
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        if (w == "off") {
            c.on = false;
        } else if (w == "nopunch") {
            c.punch = false;
        } else if (w == "noguard") {
            c.guard = false;
        } else if (w == "always") {
            c.always = true;
        } else if (w == "damage") {
            number(i + 1, 0.0f, 2.0f, &c.damage);
        } else if (w == "jab") {
            number(i + 1, 1.0f, 3.0f, &c.jab);
        } else if (w == "light") {
            number(i + 1, 10.0f, 1000.0f, &c.light);
        } else if (w == "firm") {
            number(i + 1, 10.0f, 2000.0f, &c.firm);
        } else if (w == "hard") {
            number(i + 1, 10.0f, 3000.0f, &c.hard);
        } else if (w == "reach") {
            number(i + 1, 5.0f, 60.0f, &c.reach);
        } else if (w == "soft") {
            number(i + 1, 50.0f, 3000.0f, &c.soft);
        } else if (w == "perfect") {
            number(i + 1, 50.0f, 5000.0f, &c.perfect);
        } else if (w == "nostagger") {
            c.stagger = false;
        } else if (w == "stagger") {
            number(i + 1, 10.0f, 3000.0f, &c.staggerFrom);
        } else if (w == "wear") {
            number(i + 1, 0.0f, 1.0f, &c.wear);
        } else if (w == "nocharge") {
            c.charge.on = false;
        } else if (w == "charge_time") {
            number(i + 1, 0.2f, 10.0f, &c.charge.time);
        } else if (w == "zone") {
            number(i + 1, 5.0f, 80.0f, &c.charge.zone);
        } else if (w == "window") {
            number(i + 1, 0.3f, 30.0f, &c.charge.window);
            number(i + 2, 0.1f, 10.0f, &c.charge.decay);
        } else if (w == "head_speed") {
            number(i + 1, 10.0f, 2000.0f, &c.head.speed);
        } else if (w == "head_knock") {
            if (i + 1 < count && (words[i + 1] == "down" || words[i + 1] == "stun")) {
                c.head.mode = words[i + 1] == "down" ? headknock::Mode::Down : headknock::Mode::Stun;
                ++i;
            } else {
                number(i + 1, 0.0f, 10.0f, &c.head.knock);
            }
        } else if (w == "head_launch") {
            if (i + 1 < count && (words[i + 1] == "on" || words[i + 1] == "off")) {
                c.headLaunch.on = words[i + 1] == "on";
                ++i;  // "off" here is the switch's, not the file's
            } else {
                float m = NAN;
                number(i + 1, 0.0f, 30.0f, &m);
                if (std::isfinite(m)) {
                    c.headLaunch.on = true;
                    c.headLaunch.distance = m * 100.0f;
                    number(i + 2, 0.1f, 3.0f, &c.headLaunch.seconds);
                }
            }
        } else if (w == "head_at") {
            number(i + 1, 100.0f, 200.0f, &c.headPart.at);
        } else if (w == "head_reach") {
            number(i + 1, 5.0f, 40.0f, &c.headPart.reach);
        } else if (w == "head_joint") {
            if (i + 1 < count && (words[i + 1] == "on" || words[i + 1] == "off")) {
                c.headPart.joint = words[i + 1] == "on";
                ++i;  // "off" here is the switch's, not the file's
            }
        } else if (w == "head_launch_speed") {
            number(i + 1, 100.0f, 3000.0f, &c.headLaunch.speed);
        } else if (w == "head_launch_quiet") {
            float ms = NAN;
            number(i + 1, 0.0f, 10000.0f, &ms);
            if (std::isfinite(ms)) c.headLaunch.quietMs = static_cast<uint32_t>(ms);
        } else if (w == "fist_gate" || w == "fist_form" || w == "head_ragdoll") {
            bool* flag = w == "fist_gate" ? &c.gate.on : w == "fist_form" ? &c.gate.form : &c.head.on;
            if (i + 1 < count && (words[i + 1] == "on" || words[i + 1] == "off")) {
                *flag = words[i + 1] == "on";
                ++i;  // "off" here is the switch's, not the file's
            }
        } else if (w == "launch") {
            number(i + 1, 0.0f, 30.0f, &c.charge.launch);
            number(i + 2, 0.1f, 3.0f, &c.charge.launchTime);
        } else if (w == "assist") {
            number(i + 1, 0.0f, punchassist::kMostAssist, &c.assist.assist);
        } else if (w == "dash") {
            if (i + 1 < count && (words[i + 1] == "on" || words[i + 1] == "off")) {
                c.dash.on = words[i + 1] == "on";
                ++i;  // the switch's word, not the file's
            }
        } else if (w == "dash_reach") {
            float m = NAN;
            number(i + 1, 1.5f, 10.0f, &m);
            if (std::isfinite(m)) c.dash.reach = m * 100.0f;
        } else if (w == "dash_speed") {
            number(i + 1, 100.0f, 3000.0f, &c.dash.speed);
        } else if (w == "dash_cone") {
            number(i + 1, 10.0f, 90.0f, &c.dash.cone);
        } else if (w == "dash_chain") {
            number(i + 1, 0.0f, 5.0f, &c.dash.chain);
        } else if (w == "assist_reach") {
            float m = NAN;
            number(i + 1, 0.5f, 3.0f, &m);
            if (std::isfinite(m)) c.assist.reach = m * 100.0f;
        } else if (w == "assist_speed") {
            number(i + 1, 50.0f, 3000.0f, &c.assist.speed);
        } else if (w == "open_hand") {
            number(i + 1, 0.0f, 1.0f, &c.assist.none);
            number(i + 2, 0.0f, 1.0f, &c.assist.one);
        }
    }
    // The scale must rise: light, then firm, then hard; else all three are the defaults.
    if (!(c.light < c.firm && c.firm < c.hard)) {
        c.light = kLightDefault;
        c.firm = kFirmDefault;
        c.hard = kHardDefault;
    }
    if (!(c.perfect >= c.soft)) {
        c.perfect = c.soft;
    }
    return c;
}

inline bool Punches(const Config& c) { return c.on && c.punch; }
inline bool Guards(const Config& c) { return c.on && c.guard; }
// The charged punch: the punches on, and not "nocharge".
inline bool Charges(const Config& c) { return Punches(c) && c.charge.on; }

// --- The bare hands as a hand weapon (HandWeapon.h) ----------------------------------------
// The geometry is the weapon system's (HandWeapon.h); hand_to_hand.txt's numbers fill the rest.
using weapon::kForearmRadius;
using weapon::kKnucklesFrom;
using weapon::kKnucklesRadius;
using weapon::kKnucklesTo;
using weapon::kPastWrist;

inline weapon::WeaponDef HandsDef() {
    return weapon::WornDef("the hands", weapon::ArmSegment{kKnucklesFrom, kKnucklesTo, kKnucklesRadius},
                           weapon::ArmSegment{0.0f, kPastWrist, kForearmRadius});
}

// hand_to_hand.txt's speed band, the knuckles' strike and the forearms' guard.
inline weapon::SpeedBand BandOf(const Config& c) {
    weapon::SpeedBand b;
    b.light = c.light;
    b.firm = c.firm;
    b.hard = c.hard;
    b.weakest = kWeakest;
    b.strongest = kStrongest;
    return b;
}
inline weapon::StrikeSurface KnucklesOf(const Config& c) {
    return weapon::StrikeSurface{"the knuckles", HandsDef().strike, weapon::Along::Fingers, c.damage,
                                 c.jab, false, -1};
}
inline weapon::BlockSurface ForearmsOf(float reach, float soft, float perfect) {
    return weapon::BlockSurface{"the forearm", HandsDef().guard, weapon::Along::Forearm, reach, soft,
                                perfect};
}
inline weapon::BlockSurface ForearmsOf(const Config& c) { return ForearmsOf(c.reach, c.soft, c.perfect); }

// The bare hands' HandWeaponDef: one strike (the knuckles), one guard (the forearms), no blade.
inline weapon::HandWeaponDef BareHands(const Config& c) {
    weapon::HandWeaponDef d;
    d.base = HandsDef();
    d.strikes[0] = KnucklesOf(c);
    d.strikeCount = 1;
    d.blocks[0] = ForearmsOf(c);
    d.blockCount = 1;
    d.bladeCount = 0;
    d.speed = BandOf(c);
    d.stagger = weapon::StaggerRule{c.stagger, c.staggerFrom, kStaggerQuietMs};
    d.wear = c.wear;
    d.feel = weapon::StrikeHaptics{0.35f, 0.45f};
    d.equippable = true;
    return d;
}

// --- The fist (one rule for both hands) ---------------------------------------------------------
// What a hand holds, from the caller's state: anything at all makes it no fist's.
struct HandHolds {
    bool weapon = false;    // the katana or the tanto (either grip, or its second hand)
    bool scabbard = false;  // the katana's scabbard or the tanto's sheath
    bool pulled = false;    // something on its way to it (a force pull)
    bool gadget = false;    // a gadget in it, or its grip goes to one
    bool reins = false;
    bool bow = false;       // the bow is out
};

inline bool Empty(const HandHolds& h) {
    return !h.weapon && !h.scabbard && !h.pulled && !h.gadget && !h.reins && !h.bow;
}

// A fist: the hand empty, its grip and its trigger held (the owner's rule of 2026-12-06), each
// hand on its own: the other hand may hold the katana.
inline bool FistFor(const HandHolds& h, bool grip, bool trigger) { return Empty(h) && grip && trigger; }

// --- Geometry (any one space, cm) ---------------------------------------------------------------
inline float Length(const float v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

// The knuckles' capsule from the wrist along the fingers' way. False if the way is unreadable.
inline bool Knuckles(const weapon::WeaponDef& d, const float wrist[3], const float fingers[3],
                     float from[3], float to[3]) {
    const float size = Length(fingers);
    if (!(size > 0.5f && size < 2.0f) || !std::isfinite(wrist[0] + wrist[1] + wrist[2])) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        from[k] = wrist[k] + fingers[k] / size * d.strike.from;
        to[k] = wrist[k] + fingers[k] / size * d.strike.to;
    }
    return true;
}

// The forearm's capsule: from the elbow (+ guard.from) to past the wrist (guard.to).
inline bool Forearm(const weapon::WeaponDef& d, const float elbow[3], const float wrist[3],
                    float from[3], float to[3]) {
    float way[3] = {wrist[0] - elbow[0], wrist[1] - elbow[1], wrist[2] - elbow[2]};
    const float size = Length(way);
    if (!(size > 5.0f && size < 60.0f) || !std::isfinite(size)) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        way[k] /= size;
        from[k] = elbow[k] + way[k] * d.guard.from;
        to[k] = wrist[k] + way[k] * d.guard.to;
    }
    return true;
}

// A forearm guards when its middle is in front of his torso and above his hips: arms hanging at
// his sides block nothing by accident. `forward` and `up` his torso's (1 long), `chest` and
// `hips` their joints' places. `always`: anywhere.
//
// Low too (the owner, 2026-12-11: "we need to make it so we can block that spear swipe. I keep
// trying to block it by putting my hand down, but it's not giving me the block"): below the hips,
// down to kLowest under them (about his shins), a forearm guards when it reaches forward (in
// front by kInFront) or is held out to the side (kOutSide from his middle), the way a hand put
// down meets a low sweep; an arm hanging at his side still does not. The live log of 13:08:03 and
// :07.954 that day: a spearman's and a halberd's attacks met no forearm ("block: an attack by
// 4E8B88D5000: none (... no blade)", no "armguard:" line), the hands down for the sweep.
inline constexpr float kInFront = 8.0f;   // cm in front of the chest joint's plane
inline constexpr float kLowest = 70.0f;   // cm under the hips joint: the lowest that guards
inline constexpr float kOutSide = 30.0f;  // cm out from his middle: held out to the side

enum class ArmPlace : uint8_t {
    Front,     // in front, above the hips (the guard as before)
    Low,       // below the hips, reaching forward (a hand put down)
    LowSide,   // below the hips, held out to the side
    Anywhere,  // `always`
    Behind,    // above the hips but not in front: no guard
    Hanging,   // below the hips, at his side: no guard
    TooLow,    // under kLowest: no guard
    Unknown,   // the numbers are not finite
};

inline bool Guards(ArmPlace p) {
    return p == ArmPlace::Front || p == ArmPlace::Low || p == ArmPlace::LowSide ||
           p == ArmPlace::Anywhere;
}

inline const char* PlaceName(ArmPlace p) {
    switch (p) {
        case ArmPlace::Front: return "in front";
        case ArmPlace::Low: return "low, in front";
        case ArmPlace::LowSide: return "low, out to the side";
        case ArmPlace::Anywhere: return "anywhere (always)";
        case ArmPlace::Behind: return "not in front of him";
        case ArmPlace::Hanging: return "hanging at his side";
        case ArmPlace::TooLow: return "under his shins";
        case ArmPlace::Unknown: return "not known";
    }
    return "?";
}

inline ArmPlace ArmPlaceOf(const float from[3], const float to[3], const float chest[3],
                           const float forward[3], const float up[3], const float hips[3],
                           bool always) {
    if (always) {
        return ArmPlace::Anywhere;
    }
    // His side: forward crossed with up.
    const float side[3] = {forward[1] * up[2] - forward[2] * up[1], forward[2] * up[0] - forward[0] * up[2],
                           forward[0] * up[1] - forward[1] * up[0]};
    float front = 0.0f, above = 0.0f, out = 0.0f;
    for (int k = 0; k < 3; ++k) {
        const float middle = 0.5f * (from[k] + to[k]);
        front += (middle - chest[k]) * forward[k];
        above += (middle - hips[k]) * up[k];
        out += (middle - hips[k]) * side[k];
    }
    if (!std::isfinite(front + above + out)) {
        return ArmPlace::Unknown;
    }
    if (above >= 0.0f) {
        return front >= kInFront ? ArmPlace::Front : ArmPlace::Behind;
    }
    if (above < -kLowest) {
        return ArmPlace::TooLow;
    }
    if (front >= kInFront) {
        return ArmPlace::Low;
    }
    return std::fabs(out) >= kOutSide ? ArmPlace::LowSide : ArmPlace::Hanging;
}

inline bool ArmInFront(const float from[3], const float to[3], const float chest[3],
                       const float forward[3], const float up[3], const float hips[3],
                       bool always) {
    return Guards(ArmPlaceOf(from, to, chest, forward, up, hips, always));
}

// The guard's capsule reaches over the hand (palm and fingers), not only 3 cm past the wrist: a
// hand put down against a sweep meets it with the hand first. cm past the wrist.
inline constexpr float kHandGuard = 14.0f;
inline bool GuardForearm(const weapon::WeaponDef& d, const float elbow[3], const float wrist[3],
                         float from[3], float to[3]) {
    if (!Forearm(d, elbow, wrist, from, to)) {
        return false;
    }
    float way[3] = {wrist[0] - elbow[0], wrist[1] - elbow[1], wrist[2] - elbow[2]};
    const float size = Length(way);
    for (int k = 0; k < 3; ++k) {
        to[k] = wrist[k] + way[k] / size * std::fmax(d.guard.to, kHandGuard);
    }
    return true;
}

// --- The punch ----------------------------------------------------------------------------------
// The fist's own speed scale: 0.6 at `light` (and slower), 1 at `firm`, 1.5 at `hard` and more.
inline float SpeedScale(float speed, const Config& c) { return weapon::ScaleAt(BandOf(c), speed); }

// A jab: the fist moves along its own way (from the wrist to the knuckles), as a scabbard's poke
// (Scabbard.h IsPoke: 80% of its speed).
inline constexpr float kJabShare = 0.8f;
inline bool IsJab(const float velocity[3], const float from[3], const float to[3]) {
    const float axis[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    const float length = Length(axis), speed = Length(velocity);
    if (!(length > 0.5f) || !(speed > 1.0f)) {
        return false;
    }
    const float along = (velocity[0] * axis[0] + velocity[1] * axis[1] + velocity[2] * axis[2]) / length;
    return along >= kJabShare * speed;
}

// What a punch does, from the katana's hit there (`plain`): its share, by the fist's speed, a
// jab's bonus and the part it lands on (`height` above his feet, cm; NaN: the body).
inline float PunchAmount(float plain, float speed, bool jab, float height, const Config& c) {
    return weapon::StrikeAmount(KnucklesOf(c), BandOf(c), plain, speed, jab, height);
}

// --- What a landed punch does besides its health (bout 229, 2026-12-07) ------------------------
// The owner: punches should stagger or stun and chip a little damage, more for faster ones. In
// bout 229 seven punches landed (17:31:51 to 17:32:15, 2.5 to 7.0 of a bandit's 120) with no
// stagger of their own and only the right hand's faint hit pulse, so they read as no damage.
// Now each landed punch also:
//   - wears his guard by `wear` of its most at a firm punch (the speed scale, 0.6 to 1.5 times),
//     as the game's heavy attacks do (Broken.h): a few punches reach the game's own guard break,
//     a stun he is open in;
//   - staggers him (a second hit with no damage and the blocked tag, as a strong two-hand swing
//     into his guard does, RealHit.cpp WearGuard) at `stagger` cm/s or faster, one a person
//     every kStaggerQuietMs;
//   - buzzes the hand that punched (PunchFeel), more for faster.

// Block damage of a landed punch on a guard of `most` block points, or 0.
inline float PunchWear(float most, float speed, const Config& c) {
    return weapon::StrikeWear(BareHands(c), most, speed);
}

// Whether a landed punch at `speed` staggers (the quiet time aside).
inline bool PunchStaggers(float speed, const Config& c) {
    return weapon::StrikeStaggers(BareHands(c).stagger, speed);
}

// How strongly the punching hand buzzes, 0.35 (light) to 0.8 (hard).
inline float PunchFeel(float speed, const Config& c) { return weapon::StrikeFeel(BareHands(c), speed); }

// One stagger a person every kStaggerQuietMs: a flurry of jabs is not a stun lock.
class StaggerQuiet {
public:
    static constexpr int kKept = weapon::StaggerQuiet::kKept;
    bool Take(uint64_t target, uint64_t now) { return quiet_.Take(target, now, kStaggerQuietMs); }

private:
    weapon::StaggerQuiet quiet_;
};

// One punch of one fist: fast enough to hit (`light` or more), each person hit once in it, at
// most kMost. It ends when the fist slows to half that.
class PunchSwing {
public:
    static constexpr int kMost = 4;

    void Update(float fastest, const Config& c) {
        fast_ = std::isfinite(fastest) && fastest >= c.light;
        if (!(std::isfinite(fastest) && fastest >= 0.5f * c.light)) {
            if (count_ > 0) {
                ++number_;
            }
            count_ = 0;
            peak_ = 0.0f;
        } else if (fastest > peak_) {
            peak_ = fastest;
        }
    }
    bool fast() const { return fast_; }
    // The punch's fastest so far (cm/s; 0 between punches): its damage, stagger and knock-down
    // read this, not the speed at contact (PunchAssist.h).
    float peak() const { return peak_; }
    int hits() const { return count_; }
    unsigned number() const { return number_; }
    bool May(uint64_t target) const {
        if (!fast_ || target == 0) {
            return false;
        }
        for (int i = 0; i < count_; ++i) {
            if (hit_[i] == target) {
                return false;
            }
        }
        return count_ < kMost;
    }
    void Hit(uint64_t target) {
        if (count_ < kMost) {
            hit_[count_++] = target;
        }
    }

private:
    bool fast_ = false;
    int count_ = 0;
    uint64_t hit_[kMost] = {};
    unsigned number_ = 0;
    float peak_ = 0.0f;
};

// --- The arm guards -----------------------------------------------------------------------------
// How a forearm moved just now, against Jin's root (his walk into an attack is no parry): its
// ends each image, and where along it a place moves (cm/s), over 0.02 to 0.06 s.
class ArmTrack {
public:
    void Add(double time, const float from[3], const float to[3], const float root[3]) {
        if (!std::isfinite(time) ||
            !std::isfinite(from[0] + from[1] + from[2] + to[0] + to[1] + to[2] + root[0] + root[1] + root[2])) {
            return;
        }
        if (count_ > 0 && time < places_[next_].time) {
            count_ = 0;  // time went back
        }
        next_ = (next_ + 1) % kPlaces;
        Place& p = places_[next_];
        p.time = time;
        for (int k = 0; k < 3; ++k) {
            p.from[k] = from[k] - root[k];
            p.to[k] = to[k] - root[k];
        }
        count_ = count_ < kPlaces ? count_ + 1 : kPlaces;
    }

    // The motion of the place `along` it (0 the elbow's end, 1 past the wrist). False if not known.
    bool MotionAt(float along, float out[3]) const {
        out[0] = out[1] = out[2] = 0.0f;
        if (count_ < 2) {
            return false;
        }
        const float t = std::isfinite(along) ? std::fmax(0.0f, std::fmin(1.0f, along)) : 0.5f;
        const Place& a = places_[next_];
        for (int i = 1; i < count_; ++i) {
            const Place& b = places_[(next_ - i + kPlaces) % kPlaces];
            const double dt = a.time - b.time;
            if (dt > 0.06) {
                return false;
            }
            if (dt >= 0.02) {
                for (int k = 0; k < 3; ++k) {
                    const float now = a.from[k] + (a.to[k] - a.from[k]) * t;
                    const float was = b.from[k] + (b.to[k] - b.from[k]) * t;
                    out[k] = (now - was) / static_cast<float>(dt);
                }
                return true;
            }
        }
        return false;
    }

    void Clear() { count_ = 0; }

private:
    struct Place {
        double time = 0.0;
        float from[3] = {};
        float to[3] = {};
    };
    static constexpr int kPlaces = 32;
    Place places_[kPlaces];
    int next_ = 0;
    int count_ = 0;
};

// What a forearm makes of an attack it crossed at `at` (blade::Cross with the forearm as the
// player's blade: `at.mine` is where along it), moving `arm` there (cm/s, ArmTrack). Within
// `reach` (times a pole's kPoleReach) it is met: a block, or with its hand empty and swung into
// the attack fast enough, a soft or a perfect parry (no turn test: an arm does not turn as a
// wrist turns a blade). A hand that holds something only blocks with its forearm. `swing`, if
// not null: the arm's speed there.
inline blade::Guard ArmGrade(const blade::Crossing& at, const float arm[3], bool mayParry,
                             const Config& c, float reachScale = 1.0f, float* swing = nullptr) {
    return weapon::GuardGrade(ForearmsOf(c), at, arm, mayParry, reachScale, swing);
}

// A pole's attack (a spear's or a naginata's sweep or thrust) met by a forearm or hand held
// across its shaft or head (the owner, 2026-12-11): within `reach` (times the pole's reach) it is
// at least a soft parry, and a quick flick into it (the arm at `perfect` or faster, not along
// with the pole) a perfect one, low or high; a hand that holds something only blocks. The
// blade's pole rule (PoleParry.h) grades a held-still blade across the line as soft too.
inline blade::Guard PoleArmGrade(const weapon::BlockSurface& s, const blade::Crossing& at,
                                 const float arm[3], bool mayParry, float reachScale = 1.0f,
                                 float* swing = nullptr) {
    const float speed = std::sqrt(arm[0] * arm[0] + arm[1] * arm[1] + arm[2] * arm[2]);
    if (swing) {
        *swing = std::isfinite(speed) ? speed : 0.0f;
    }
    if (!(at.distance <= s.reach * reachScale)) {
        return blade::Guard::None;
    }
    if (!mayParry) {
        return blade::Guard::Block;
    }
    if (std::isfinite(speed) && speed >= s.perfect && blade::IntoShaft(arm, at.move)) {
        return blade::Guard::Perfect;
    }
    return blade::Guard::Soft;
}

// Whether an arm's guard may press LB for the game's own block or parry: only with the katana
// in a hand (already drawn). Stored, LB would draw it into his hand (xr/SwordButtons.h), so the
// mod meets the attack itself.
inline bool ArmMayPressLB(bool katanaDrawn, bool gameParry) { return katanaDrawn && gameParry; }

// cm along the forearm from the elbow's end, for the log.
inline float AlongForearm(const float from[3], const float to[3], float mine) {
    const float way[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    const float t = std::isfinite(mine) ? std::fmax(0.0f, std::fmin(1.0f, mine)) : 0.5f;
    return Length(way) * t;
}

}  // namespace tsv::unarmed
