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
//
// Words: "off", "pull", "take", "range 15" (m), "watch 120" (s), "every 1" (s), "max 8" (weapons
// followed), "turn 0", "slide 0", "damage 0".

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "game/DeathProbe.h"  // NextWord, NumberWord
#include "game/EnemyGuard.h"  // IsWeapon, IsShield
#include "game/ForcePull.h"
#include "game/Recoil.h"      // ClassOf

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

struct Switch {
    bool on = false;
    bool pull = false;
    bool take = false;      // E3: take them (implies pull)
    float range = 1500.0f;  // cm
    float watch = 120.0f;   // s
    float every = 1.0f;     // s
    int most = 8;
    float turn = 0.0f;      // degrees round its Z in the hand
    float slide = 0.0f;     // cm along its Z: the hand's place on its handle
    float damage = 0.0f;    // of the katana's hit; 0: the class's own
    bool operator==(const Switch&) const = default;
};
inline constexpr int kMostFollowed = 16;

inline Switch ParseSwitch(bool exists, const std::string& text) {
    Switch s;
    s.on = exists;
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
        else if (word == "on" || word == "probe") s.on = true;
        else if (word == "pull") s.pull = true;
        else if (word == "take") s.take = s.pull = true;
        else if (word == "turn" && number(-180.0f, 180.0f)) s.turn = v;
        else if (word == "slide" && number(-20.0f, 20.0f)) s.slide = v;
        else if (word == "damage" && number(0.0f, 3.0f)) s.damage = v;
        else if (word == "range" && number(1.0f, 100.0f)) s.range = v * 100.0f;
        else if (word == "watch" && number(1.0f, 1800.0f)) s.watch = v;
        else if (word == "every" && number(0.1f, 60.0f)) s.every = v;
        else if (word == "max" && number(1.0f, static_cast<float>(kMostFollowed))) s.most = static_cast<int>(v);
    }
    if (!s.on) s.pull = s.take = false;
    return s;
}

inline int DescribeSwitch(const Switch& s, char* out, size_t size) {
    if (!s.on) return std::snprintf(out, size, "off");
    if (s.take) {
        return std::snprintf(out, size,
                             "ON, TAKE: the weapons of enemies dying within %.0f m, followed (lines for "
                             "%.0f s, every %.1f s), at most %d; a grip at a dead swordsman's sword or a "
                             "force pull at it TAKES it into the hand (turn %.0f deg, slide %.1f cm, "
                             "damage %s%.2f)",
                             s.range / 100.0f, s.watch, s.every, s.most, s.turn, s.slide,
                             s.damage > 0.0f ? "" : "its class's, not ", s.damage);
    }
    return std::snprintf(out, size,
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
inline const char* TypeName(int32_t type) {
    switch (type) {
        case 7: return "katana";
        case 8: case 9: return "saber";
        case 15: return "spear";
        case 16: return "halberd";
        case 17: return "round shield";
        case 18: return "tall shield";
        case 56: return "buckler";
        case 33: return "mace";
        case 44: case 45: return "hook sword";
        case 48: return "pike";
        case 49: return "elite sword";
        case 50: return "heavy axe";
        case 53: return "glaive";
        case 59: return "bladed staff";
        case 10: return "bow";
        case 20: return "an archer's (20, not in the table)";
        default: return "?";
    }
}
// The force pull may see it (E3 takes swords first; poles and heavy ones are seen too).
inline bool Pullable(Class c) { return c == Class::Sword || c == Class::Pole || c == Class::Heavy; }

// A box's length along Z, or NAN when it cannot be a weapon's (20 to 400 cm).
inline float BoxLength(const float low[4], const float high[4]) {
    const float l = high[2] - low[2];
    return std::isfinite(l) && l >= 20.0f && l <= 400.0f ? l : NAN;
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
