#pragma once

// His hurt goes the way the blow came from, and it is heard (2026-12-18). The owner, after bout 401:
// "Hit reactions are missing sound and need to react to the hit and the direction it came from, it
// can pull the inverse angle and play the subsequent animation."
//
// Pure: no game or Windows code (enemy_react_selftest). The game side is HurtReactGame.cpp; the why
// and the evidence are in docs/ENEMY-REACTIONS.md section 7.
//
// What the game does with a real hit [static, build v1053.9.1110.1020]:
//   - The damage step (+0x850CF0, its stun part +0x8524E9..+0x8571B3) gives every hit of the mod's
//     a Stumble (hit record flag 0x1000; KnockDown.h): `stun:` lines saw 11C01041 on all of them.
//   - Its way (+0xD0) is built at +0x85567D..+0x855819: from the attacker to him on the ground,
//     turned toward the hit's own velocity by 0.3 (the tagged hits 0, 0.6 or 1). So it is about
//     70 % "away from Jin" whatever the blade did: he always reels straight back.
//   - His stun skill (CNewStunSkill, class 0x232) takes the hit (+0xB85A00, from the AI's state
//     machine +0x8F8F16), picks his Stumble from his reaction set (person +0x1720, +0xB4F180 by the
//     hit's stun kind, +0x85A730) and, when the action starts (+0xB813F0), AIMS it along the hit's
//     way: +0xB820F0 reads flag 0x1000 and +0xD0 and calls +0xA2CDB0(action, way, ...). So the way
//     is the direction he is driven.
// So the mod sets that way, in its own hit record, at the start of his damage function (+0x694180,
// HitLog's hook), before the stun skill reads it: the way the blade drove him. A blow from his left
// drives him to his right: "the inverse angle" of where it came from.
//
// Its sound: the game spawns the katana's flesh cue (`wpn_hero_katana_hit_flesh`, and
// `fx_blood_light` on a firm one) for a hit made with the katana's data (bout 370: heard at every
// shield bash, ShieldSound.h). The owner hears none at a real hit. So each real hit listens at the
// audio spawn (+0x5B4615, SpiritGame.cpp) for a flesh cue on him or at the contact; when none came
// in kWaitMs, the game's own cue is played at the contact (ChiHomuraGame.h SoundPlayOnce). Never
// both: a heard one is never doubled. The audio spawn has no volume: a firm blow adds a second layer.

#include <cmath>
#include <cstdint>

#include "game/EffectCatalogue.h"
#include "game/KnockDown.h"

namespace tsv::hurtreact {

// --- The way of the blow ---------------------------------------------------------------------

enum class Side : uint8_t { Front, Left, Back, Right };

inline const char* SideName(Side s) {
    switch (s) {
        case Side::Front: return "front";
        case Side::Left: return "left";
        case Side::Back: return "back";
        case Side::Right: return "right";
    }
    return "?";
}

// What the way was read from.
enum class From : uint8_t { None, Blade, Point, Jin };

inline const char* FromName(From f) {
    switch (f) {
        case From::Blade: return "the blade's way";
        case From::Point: return "where it struck him";
        case From::Jin: return "from Jin (the game's own)";
        case From::None: break;
    }
    return "unknown";
}

inline constexpr float kMinFlatSpeed = 150.0f;  // cm/s: the blade's way on the ground counts from here
inline constexpr float kMinFlatShare = 0.3f;     // ... and when it is this much of its whole speed
inline constexpr float kMinOffsetCm = 8.0f;      // the contact this far off his middle names a side

// What is known of the blow, world (cm, cm/s; z up).
struct Blow {
    float forward[2] = {};  // his facing on the ground (any length; 0: unknown)
    float move[3] = {};     // the blade's velocity at the contact
    float at[3] = {};       // the contact
    float feet[3] = {};     // his place
    float jin[2] = {};      // Jin's place
};

struct Aim {
    From from = From::None;
    float way[2] = {};  // unit, on the ground: the way the blow drives him (the Stumble's way)
    float deg = 0.0f;   // where it came from, in his frame: 0 his front, 90 his left, 180 behind, -90 his right
    Side side = Side::Front;    // the side it came from
    Side toward = Side::Back;   // the side it drives him to
};

inline bool Unit2(float x, float y, float out[2]) {
    const float len = std::sqrt(x * x + y * y);
    if (!(std::isfinite(len) && len > 1e-4f)) return false;
    out[0] = x / len;
    out[1] = y / len;
    return true;
}

inline Side SideOfDeg(float deg) {
    if (!std::isfinite(deg)) return Side::Front;
    while (deg > 180.0f) deg -= 360.0f;
    while (deg <= -180.0f) deg += 360.0f;
    if (std::fabs(deg) <= 45.0f) return Side::Front;
    if (std::fabs(deg) >= 135.0f) return Side::Back;
    return deg > 0.0f ? Side::Left : Side::Right;
}

// The angle (deg) of world direction `d` in the frame of facing `f` (both unit): 0 ahead, 90 to his
// left (the facing turned counterclockwise, as EnemyAIReact.h ShapeOf), -90 to his right.
inline float DegIn(const float f[2], const float d[2]) {
    const float ahead = d[0] * f[0] + d[1] * f[1];
    const float left = d[0] * -f[1] + d[1] * f[0];
    return std::atan2(left, ahead) * 57.29578f;
}

// The way the blow drives him: the blade's travel on the ground when it has one; else away from the
// side the blade struck (the contact off his middle); else away from Jin (the game's own).
inline Aim AimOf(const Blow& b) {
    Aim a;
    const float flat = std::sqrt(b.move[0] * b.move[0] + b.move[1] * b.move[1]);
    const float full = std::sqrt(flat * flat + b.move[2] * b.move[2]);
    if (std::isfinite(full) && flat >= kMinFlatSpeed && flat >= kMinFlatShare * full &&
        Unit2(b.move[0], b.move[1], a.way)) {
        a.from = From::Blade;
    } else if (std::hypot(b.feet[0] - b.at[0], b.feet[1] - b.at[1]) >= kMinOffsetCm &&
               Unit2(b.feet[0] - b.at[0], b.feet[1] - b.at[1], a.way)) {
        a.from = From::Point;
    } else if (Unit2(b.feet[0] - b.jin[0], b.feet[1] - b.jin[1], a.way)) {
        a.from = From::Jin;
    } else {
        return a;
    }
    // His front: his facing, or toward Jin when it is not known.
    float f[2] = {};
    if (!Unit2(b.forward[0], b.forward[1], f) && !Unit2(b.jin[0] - b.feet[0], b.jin[1] - b.feet[1], f)) {
        f[0] = 1.0f;
        f[1] = 0.0f;
    }
    const float came[2] = {-a.way[0], -a.way[1]};
    a.deg = DegIn(f, came);
    a.side = SideOfDeg(a.deg);
    a.toward = SideOfDeg(DegIn(f, a.way));
    return a;
}

// --- At his damage function: what is done with the game's stun -------------------------------

enum class Act : uint8_t { Leave, AimStumble, ToFlinch, AimFlinch };

inline const char* ActName(Act a) {
    switch (a) {
        case Act::AimStumble: return "his Stumble";
        case Act::ToFlinch: return "his Flinch (a light blow: the Stumble made a Flinch)";
        case Act::AimFlinch: return "his Flinch";
        case Act::Leave: break;
    }
    return "the game's own";
}

struct HookIn {
    bool wayOn = true;        // enemy_react.txt hurt_way
    uint32_t flags = 0;       // the hit record's +0x90
    bool aimKnown = false;
    bool killed = false;      // the blow kills: his death plays
    bool down = false;        // life state 2 or 3
    bool bound = false;       // Kanashibari holds him
    bool inPair = false;      // a paired move holds him (grabbed, a kill, a deflect)
    bool staggerAsked = false;  // the guard stagger asks a reaction of its own for this swing
    float power = 0.0f;
    float flinchBelow = 0.0f;  // enemy_react.txt flinch: a blow under this power flinches (0: never)
};

struct HookOut {
    Act act = Act::Leave;
    const char* why = "";
};

inline HookOut AtDamage(const HookIn& in) {
    using namespace knockdown;
    if (!in.wayOn) return {Act::Leave, "enemy_react.txt hurt_way no"};
    if (!(in.flags & kModHitFlag)) return {Act::Leave, "not the mod's hit"};
    if (in.killed) return {Act::Leave, "the blow kills: his death plays"};
    if (in.down) return {Act::Leave, "he is down or dead"};
    if (in.bound) return {Act::Leave, "he is bound (Kanashibari)"};
    if (in.inPair) return {Act::Leave, "a paired move holds him"};
    if (in.staggerAsked) return {Act::Leave, "the guard stagger asks a reaction of its own"};
    if (!in.aimKnown) return {Act::Leave, "no way known for the blow"};
    if (in.flags & (kThrowFlag | kImmobilizeFlag | kDismountFlag | 0x4000u)) {
        return {Act::Leave, "the game gave a heavier stun: left as it is"};
    }
    if (in.flags & kStumbleFlag) {
        if (in.flinchBelow > 0.0f && in.power < in.flinchBelow) return {Act::ToFlinch, ""};
        return {Act::AimStumble, ""};
    }
    if (in.flags & kFlinchFlag) return {Act::AimFlinch, ""};
    return {Act::Leave, "the game gave him no stun"};
}

// The flags of a Stumble made a Flinch, as the game's own Flinch setter (+0x850B10) leaves them.
inline uint32_t FlinchFlags(uint32_t flags) {
    return (flags & ~knockdown::kStumbleFlag) | knockdown::kFlinchFlag;
}

// --- The sound --------------------------------------------------------------------------------

inline constexpr uint64_t kWaitMs = 150;   // for the game's own flesh cue, before the mod plays one
inline constexpr uint64_t kCloseMs = 450;  // the line, with everything heard on him by then
inline constexpr float kReachCm = 150.0f;  // a cue placed this near the contact is at it
inline constexpr float kFirmSpeed = 700.0f;  // cm/s: a firm blow adds the wet layer (CorpseHit.h firm)

inline constexpr const char* kCutCue = "wpn_hero_katana_hit_flesh";  // heard live at the katana's hits
inline constexpr const char* kStabCue = "wpn_hero_katana_stab";      // in the cue table, never heard
inline constexpr const char* kWetCue = "fx_blood_light";             // heard live with the flesh cue

enum class Sound : uint8_t { Off, Missing, Always };

inline const char* SoundName(Sound s) {
    switch (s) {
        case Sound::Off: return "off";
        case Sound::Missing: return "when the game's own is not heard";
        case Sound::Always: return "always";
    }
    return "?";
}

struct SoundPlan {
    const char* cue = kCutCue;
    const char* layer = nullptr;  // the firm blow's second cue, or none
};

inline SoundPlan SoundFor(bool thrust, float speed) {
    SoundPlan p;
    p.cue = thrust ? kStabCue : kCutCue;
    p.layer = std::isfinite(speed) && speed >= kFirmSpeed ? kWetCue : nullptr;
    return p;
}

// The game's cues that are a blow landing in flesh: one of these heard on him is his hit's sound.
inline constexpr const char* kFleshCues[] = {
    "wpn_hero_katana_hit_flesh", "wpn_hero_katana_hit",      "wpn_hero_katana_slice",
    "wpn_hero_katana_stab",      "wpn_hero_katana_stab_light", "wpn_hero_katana_stab_heavy",
    "fx_sword_impact_gore_spurt", "wpn_npc_katana_hit_flesh", "wpn_club_hit_flesh",
    "wpn_axe_large_hit_flesh",   "wpn_sword_large_hit_flesh", "wpn_spear_impact_slice",
    "wpn_spear_impact_stab",     "wpn_generic_melee_impact"};

inline const char* FleshName(uint64_t cue) {
    for (const char* n : kFleshCues) {
        if (fxcat::NameHash(n) == cue) return n;
    }
    return nullptr;
}

// Whether to play the mod's: never when off; when the game's own was heard only `always`.
inline bool ShouldPlay(Sound s, bool heard) {
    return s == Sound::Always || (s == Sound::Missing && !heard);
}

// A cue spawned on `owner`/`entity` or placed at `place` belongs to the blow on `target` at `at`.
inline bool AtBlow(uintptr_t target, uintptr_t owner, uintptr_t entity, bool placed, const float place[3],
                   const float at[3]) {
    if (target && (owner == target || entity == target)) return true;
    if (!placed) return false;
    const float x = place[0] - at[0], y = place[1] - at[1], z = place[2] - at[2];
    return x * x + y * y + z * z <= kReachCm * kReachCm;
}

}  // namespace tsv::hurtreact
