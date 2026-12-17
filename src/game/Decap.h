#pragma once

// Decapitation, stages 2 and 3 (docs/DECAPITATION.md "(b1) Puppet head" and "Blood at the stump",
// 2026-12-11). Pure: no game memory, no Windows; DecapGame.cpp reads and writes the game.
//
// The owner: decapitations in the dismemberment system, with a real severed head for every enemy
// type. Stage 1 hid the head's groups and showed the stump; only the Halberdman (the game's own
// head row) had a head that flew. Here every other kind gets one with no spawn at all: his head's
// groups stay shown, his neck stump is shown, and from the cut on the head block of his skeleton
// (his joints named as Jin's neck .. last head joint, 12..493) is moved as one rigid body at the
// pose hook (+0xB2E6AC, OnModelPoseDone), before skinning. The face, hair, beard and any skinned
// helmet or mask go with it, because their vertices are skinned to those joints.
//
// The flight is a closed-form path on the world clock (RagdollDrive.h Clock): the head leaves the
// neck along the blade at `head_push` of its speed (at most `head_push_most`) plus `head_lift`
// up, falls under gravity, bounces (restitution kRestitution), slides to rest with friction and
// tumbles about the axis across its path, the spin falling at each bounce. The whole path is
// planned once at the cut, so two jobs at the same age (both eyes) give the same pose, slow
// motion stretches it and a pause holds it. Its horizontal reach is capped at `fly_most`, so the
// head stays inside his body's culling bounds.
//
// The ground is one ray at the planned landing spot (the camera update casts it), else his feet.
//
// Blood (stage 2): spots of the game's own blood (gash.txt's ADD_BLOOD_AT_FIXED_POS, Gash.h, the
// call proven live by the gashes) at the cut, on the stump and on the head's underside, then
// `bleed_ms` of pulses at the stump as he falls (every kPulseMs, smaller each time).
//
// Words in dismember.txt (no file of their own: the head is a part of that system):
//   head_fly fragment|clean|puppet  fragment (the default since 2026-12-14, flying-head): the clean
//                          stump AND a flying head: his head's own meshes drawn with a palette of
//                          their own (see "The head's own palette" below); clean (`hide` the same):
//                          the game's own decapitation look, no flight; puppet: the head flies by
//                          his joints (its neck stretches: the weights blend it across the cut)
//   fly_most <cm>          the most the head lands from the neck, across the ground (350)
//   head_push <x>          of the blade's speed given to the head (0.6)
//   head_push_most <cm/s>  at most (1000)
//   head_lift <cm/s>       up (450)
//   head_pop <cm>, pop_ms <ms>  the pop straight up off the neck before the arc (10 cm, 60 ms)
//   neck_collapse on|off   the seam's two sides collapsed (on: no skin spans the cut; Collapse)
//   head_spray on|off      the game's blood particle system at the neck and on the head (on)
//   spray_kind <0..8|-1>   which of the game's blood psys (-1, the default: the first set)
//   head_trail on|off      the spray on the flying head too (on)
//   head_spin <deg/s>      the tumble at a full swing (720)
//   head_seam base|upper|skull  where the head block starts: the neck's base, the joint above it
//                          (the default), or the skull (c_head)
//   head_bleed on|off      the blood at the neck (on)
//   bleed_ms <ms>          how long the stump bleeds (1500)
//   head_gear hide|rigid   the head's gear that the game simulates (the Oni masks, their hair and
//                          ropes, hanging hair and helmet cloth): hidden with the cut (`hide`, the
//                          default again since bout 357, 2026-12-16: drawn rigid it was mangled),
//                          or rigid on the flying head (`rigid`, an A/B). See "The head's
//                          simulated gear".
//   neck_cap on|off        the flying head's neck closed with one of the arm's gore caps (on). See
//                          "The head's neck closed"
//   neck_cap_out <cm>      the cap farther out of the neck (below 0: into it) (0)
//   neck_cap_size <x>      its size, of what closes the neck (1)
//   neck_cap_turn <deg>    turned about the neck (0)
//   neck_shrink <x>        how far the skin of the collar is drawn in to the neck's end, 0.2 to 1 (1: left
//                          as it is, a wide collar; without the word: 0.36, a brute's 0.42)
//   body_cap on|off        a man with no neck stump (a brute) gets the other arm's cap on his shoulders (on)
//   body_cap_up <cm>, body_cap_size <x>  that one, higher and larger (0, 1)

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/NeckCaps.h"

namespace tsv::decap {

inline constexpr char kName[] = "decap";
inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kDegree = kPi / 180.0f;

inline constexpr float kGravity = 980.0f;      // cm/s2, the world's Z is up
inline constexpr float kRestitution = 0.30f;   // of the fall's speed back up at a bounce
inline constexpr float kBounceKeep = 0.55f;    // of the speed along the ground kept at a bounce
inline constexpr float kSpinKeep = 0.5f;       // of the spin kept at a bounce
inline constexpr float kLeastBounce = 60.0f;   // cm/s: a slower landing does not bounce (it slides)
inline constexpr float kSlideDecel = 600.0f;   // cm/s2 along the ground while it slides
inline constexpr float kHeadRadius = 11.0f;    // cm: the skull joint rests this high above ground
inline constexpr int kMostSegments = 8;

// The head block (as HitReact.h's stage 1, by Jin's names; enemies' rigs are not Jin's: the
// 656-joint rig's block was 9-531 with the skull at 14, 523 joints, 87% Jin's names, 2026-12-11).
inline constexpr int kMostBlock = 640;
inline constexpr float kNearSkullCm = 40.0f;   // a block joint farther from his skull stays (not the head)
inline constexpr float kLeastHeadShare = 0.7f; // at least this share of the block within kNearSkullCm
inline constexpr float kMostFromPivotCm = 60.0f;  // a written joint this far from the skull: refused

inline constexpr int kPulseMs = 250;  // the stump's pulses

// --- The words ------------------------------------------------------------------------------------

enum class Fly : uint8_t { Puppet, Hide, Fragment };
enum class Seam : uint8_t { Base, Upper, Skull };

inline const char* FlyName(Fly f) {
    return f == Fly::Puppet ? "puppet" : f == Fly::Fragment ? "fragment" : "clean";
}
inline const char* SeamName(Seam s) {
    return s == Seam::Base ? "base" : s == Seam::Skull ? "skull" : "upper";
}

// 2026-12-11, bout 293 (the owner: "It also needs to pop off and fly"): the defaults are the
// owner's live dismember.txt (head_push 0.6, head_push_most 1000, head_lift 450, fly_most 350; the
// first build's 0.35, 600, 220 and 150 landed the head 84 cm out), and a pop off the neck first.
//
// 2026-12-14 (dismember: the owner, "there's still a mingling of meshes when the heads pop off"):
// the default is `head_fly clean`, the game's own decapitation look (his head groups hidden, his
// neck stump shown, his skeleton left as the game and the ragdoll pose it). The puppet head cannot
// part cleanly: it is his own skinned mesh posed apart, and the game's weights blend the neck
// across the cut (docs/DECAPITATION.md "Bout 322: why the puppet head stretches"). `head_fly
// puppet` keeps the flight for A/B.
//
// 2026-12-14 (flying-head; the owner: "Clean stump with truly flying head."): the default is
// `head_fly fragment`: the clean stump as above, and his head's own meshes fly apart from it, drawn
// with a palette of their own (below). Anything it cannot do falls back to `clean`.
struct Settings {
    Fly fly = Fly::Fragment;
    float flyMost = 350.0f;    // cm
    float push = 0.6f;         // of the blade's speed
    float pushMost = 1000.0f;  // cm/s
    float lift = 450.0f;       // cm/s
    float spin = 720.0f;       // deg/s at strength 1
    float pop = 10.0f;         // cm: the pop straight up off the neck before the arc
    int popMs = 60;            // its time
    Seam seam = Seam::Upper;
    // The seam's collapse (Collapse below): the joints on both sides of the cut shrink onto two
    // points, so no skin spans the gap between the body and the flying head (bout 293's stretch).
    bool collapse = true;
    bool bleed = true;
    int bleedMs = 1500;
    // The spray (DecapGame.cpp): the game's own blood particle system (the blood manager's
    // table, SET_WEAPON_BLOOD_PSYS's) on his upper chest at each pulse, and on the flying head.
    bool spray = true;
    int sprayKind = -1;  // the table's entry (0 to 8); -1: the first one set
    bool trail = true;   // a spray on the flying head too, for the first pulses
    // `head_gear rigid` (2026-12-16; the owner: "when they're wearing a mask it stops it from
    // working"): the head's gear the game simulates flies rigid on the skull (PartWhy::Gear). On
    // again since bout 368 ("the head comes off but without the helmet"): what mangled the hair in
    // bout 357 was the shader's row, not the gear (ShaderRow below).
    bool gearRigid = true;
    // "The head's neck closed" (2026-12-17).
    bool neckCap = true;
    float capOut = 0.0f;     // cm
    float capSize = 1.0f;
    float capTurn = 0.0f;    // deg
    float neckShrink = 0.0f; // 0: the neck shape's own (NeckShape::shrink)
    bool bodyCap = true;
    float bodyCapUp = 0.0f;  // cm
    float bodyCapSize = 1.0f;
    bool operator==(const Settings&) const = default;
};

// One word of dismember.txt (lower case) at words[*i]; the value, if any, follows. True when it was
// one of ours (then *i is on its last word).
inline bool ParseWord(const std::string* words, int count, int* i, Settings* s) {
    const std::string& w = words[*i];
    const bool more = *i + 1 < count;
    const std::string next = more ? words[*i + 1] : std::string();
    const auto number = [&](float low, float high, float* out) {
        if (!more) return;
        char* end = nullptr;
        const float v = std::strtof(next.c_str(), &end);
        if (end && *end == '\0' && std::isfinite(v) && v >= low && v <= high) {
            *out = v;
            ++*i;
        }
    };
    if (w == "head_fly") {
        if (next == "puppet" || next == "on") s->fly = Fly::Puppet, ++*i;
        else if (next == "fragment" || next == "palette") s->fly = Fly::Fragment, ++*i;
        else if (next == "clean" || next == "hide" || next == "off") s->fly = Fly::Hide, ++*i;
        return true;
    }
    if (w == "fly_most") { number(0.0f, 600.0f, &s->flyMost); return true; }
    if (w == "head_pop") { number(0.0f, 40.0f, &s->pop); return true; }
    if (w == "pop_ms") {
        float v = static_cast<float>(s->popMs);
        number(0.0f, 300.0f, &v);
        s->popMs = static_cast<int>(v);
        return true;
    }
    if (w == "neck_collapse" || w == "head_spray" || w == "head_trail") {
        bool* b = w == "neck_collapse" ? &s->collapse : w == "head_spray" ? &s->spray : &s->trail;
        if (next == "on") *b = true, ++*i;
        else if (next == "off") *b = false, ++*i;
        return true;
    }
    if (w == "spray_kind") {
        float v = static_cast<float>(s->sprayKind);
        number(-1.0f, 8.0f, &v);
        s->sprayKind = static_cast<int>(v);
        return true;
    }
    if (w == "head_push") { number(0.0f, 2.0f, &s->push); return true; }
    if (w == "head_push_most") { number(0.0f, 3000.0f, &s->pushMost); return true; }
    if (w == "head_lift") { number(0.0f, 1000.0f, &s->lift); return true; }
    if (w == "head_spin") { number(0.0f, 3000.0f, &s->spin); return true; }
    if (w == "head_seam") {
        if (next == "base") s->seam = Seam::Base, ++*i;
        else if (next == "upper") s->seam = Seam::Upper, ++*i;
        else if (next == "skull") s->seam = Seam::Skull, ++*i;
        return true;
    }
    if (w == "head_bleed") {
        if (next == "on") s->bleed = true, ++*i;
        else if (next == "off") s->bleed = false, ++*i;
        return true;
    }
    if (w == "head_gear") {
        if (next == "rigid" || next == "on") s->gearRigid = true, ++*i;
        else if (next == "hide" || next == "off") s->gearRigid = false, ++*i;
        return true;
    }
    if (w == "neck_cap" || w == "body_cap") {
        bool* b = w == "neck_cap" ? &s->neckCap : &s->bodyCap;
        if (next == "on") *b = true, ++*i;
        else if (next == "off") *b = false, ++*i;
        return true;
    }
    if (w == "neck_cap_out") { number(-15.0f, 15.0f, &s->capOut); return true; }
    if (w == "neck_cap_size") { number(0.2f, 4.0f, &s->capSize); return true; }
    if (w == "neck_cap_turn") { number(-360.0f, 360.0f, &s->capTurn); return true; }
    if (w == "neck_shrink") { number(0.2f, 1.0f, &s->neckShrink); return true; }
    if (w == "body_cap_up") { number(-20.0f, 20.0f, &s->bodyCapUp); return true; }
    if (w == "body_cap_size") { number(0.2f, 4.0f, &s->bodyCapSize); return true; }
    if (w == "bleed_ms") {
        float v = static_cast<float>(s->bleedMs);
        number(0.0f, 10000.0f, &v);
        s->bleedMs = static_cast<int>(v);
        return true;
    }
    return false;
}

inline int Describe(const Settings& s, char* out, size_t size) {
    if (s.fly == Fly::Fragment) {
        char cap[200];
        if (!s.neckCap) {
            std::snprintf(cap, sizeof(cap), "open (`neck_cap off`)");
        } else {
            char shrink[24];
            if (s.neckShrink > 0.0f) std::snprintf(shrink, sizeof(shrink), "x%.2f", s.neckShrink);
            else std::snprintf(shrink, sizeof(shrink), "as measured");
            std::snprintf(cap, sizeof(cap),
                          "closed with an arm's gore cap (%.1f cm out, size x%.2f, turned %.0f deg, the collar drawn "
                          "in %s%s)",
                          s.capOut, s.capSize, s.capTurn, shrink,
                          s.bodyCap ? "; the other arm's on a body with no stump" : "; `body_cap off`");
        }
        return std::snprintf(out, size,
                             "head_fly fragment (the clean stump and a flying head: his head, hair, helmet and mask "
                             "meshes drawn with a palette of their own, his skeleton untouched; it pops %.0f cm up in "
                             "%d ms, then flies (%.2f of the blade's speed, at most %.0f cm/s, %.0f cm/s up, %.0f "
                             "deg/s tumble), bounces, rolls and rests within %.0f cm; anything it cannot do: `clean`; "
                             "%s; its neck %s); the neck %s%s",
                             s.pop, s.popMs, s.push, s.pushMost, s.lift, s.spin, s.flyMost,
                             s.gearRigid ? "the gear the game simulates (masks, their hair and ropes) rigid on the "
                                           "flying head (`head_gear rigid`)"
                                         : "the gear the game simulates (masks, their hair and ropes) HIDDEN with the "
                                           "cut (`head_gear hide`)",
                             cap, s.bleed ? "bleeds" : "does not bleed (`head_bleed off`)",
                             s.bleed && s.spray ? ", the spray at the stump" : "");
    }
    if (s.fly == Fly::Hide) {
        return std::snprintf(out, size,
                             "head_fly clean (the game's own decapitation look: his head groups hidden, his neck "
                             "stump shown, his skeleton untouched, so nothing stretches; no flight but the game's "
                             "own head row's, `head_fly puppet` for the old flight); the neck %s%s",
                             s.bleed ? "bleeds" : "does not bleed (`head_bleed off`)",
                             s.bleed && s.spray ? ", the spray at the stump" : "");
    }
    char bleed[48];
    if (s.bleed) std::snprintf(bleed, sizeof(bleed), "bleeds for %d ms", s.bleedMs);
    else std::snprintf(bleed, sizeof(bleed), "does not bleed (`head_bleed off`)");
    char spray[64];
    if (!s.spray) std::snprintf(spray, sizeof(spray), "no spray (`head_spray off`)");
    else if (s.sprayKind < 0) std::snprintf(spray, sizeof(spray), "the spray: the first blood psys set%s",
                                            s.trail ? ", and on the head" : "");
    else std::snprintf(spray, sizeof(spray), "the spray: blood psys %d%s", s.sprayKind, s.trail ? ", and on the head" : "");
    return std::snprintf(out, size,
                         "head_fly puppet: the head pops %.0f cm up in %d ms, then flies (%.2f of the blade's "
                         "speed, at most %.0f cm/s, %.0f cm/s up, %.0f deg/s tumble, lands within %.0f cm; the "
                         "block from the neck's %s, the seam %s); the neck %s; %s",
                         s.pop, s.popMs, s.push, s.pushMost, s.lift, s.spin, s.flyMost, SeamName(s.seam),
                         s.collapse ? "collapsed on both sides" : "NOT collapsed (`neck_collapse off`)", bleed,
                         spray);
}

// --- Vectors --------------------------------------------------------------------------------------

inline float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline void Cross(const float a[3], const float b[3], float o[3]) {
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}
inline float Length(const float a[3]) { return std::sqrt(Dot(a, a)); }
inline bool Normalize(float a[3]) {
    const float l = Length(a);
    if (!(l > 1.0e-6f) || !std::isfinite(l)) return false;
    a[0] /= l;
    a[1] /= l;
    a[2] /= l;
    return true;
}
inline float Apart(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return Length(d);
}

// `v` turned by `angle` about the unit `axis` (Rodrigues).
inline void Rotate(const float axis[3], float angle, const float v[3], float out[3]) {
    const float c = std::cos(angle), s = std::sin(angle);
    float kv[3];
    Cross(axis, v, kv);
    const float kd = Dot(axis, v) * (1.0f - c);
    for (int k = 0; k < 3; ++k) out[k] = v[k] * c + kv[k] * s + axis[k] * kd;
}

// The job's world matrix: rows X, Y, Z, place (DeathProbe.h ModelToWorld), any scale.
inline void ModelToWorld(const float w[16], const float p[3], float out[3], bool point = true) {
    for (int i = 0; i < 3; ++i) {
        out[i] = p[0] * w[i] + p[1] * w[4 + i] + p[2] * w[8 + i] + (point ? w[12 + i] : 0.0f);
    }
}
// Its inverse (the rows orthogonal). False when the matrix is degenerate.
inline bool WorldToModel(const float w[16], const float p[3], float out[3], bool point = true) {
    const float d[3] = {p[0] - (point ? w[12] : 0.0f), p[1] - (point ? w[13] : 0.0f),
                        p[2] - (point ? w[14] : 0.0f)};
    for (int i = 0; i < 3; ++i) {
        const float* r = w + i * 4;
        const float len2 = r[0] * r[0] + r[1] * r[1] + r[2] * r[2];
        if (!(len2 > 1.0e-8f) || !std::isfinite(len2)) return false;
        out[i] = (d[0] * r[0] + d[1] * r[1] + d[2] * r[2]) / len2;
    }
    return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
}

// --- The launch -----------------------------------------------------------------------------------

// The least speed across the ground and up of a puppet head given `away` (cm/s), 2026-12-14: bout
// 322's Kage-Kubi kills had no blade motion and launched (0 0 450), so the head went straight up
// off the neck and fell back onto the body; a downward swing (bout 9.log's Archer, -163 cm/s up)
// sent it down through the chest.
inline constexpr float kLeastFlat = 250.0f;
inline constexpr float kLeastRise = 0.5f;  // of `lift`

// The head's first velocity (cm/s): along the blade's motion at `push` of its speed (at most
// `pushMost`), plus `lift` up. With `away` (a direction across the ground away from the player,
// any length; dismember, 2026-12-14) it also leaves the body: at least kLeastFlat across the
// ground (the blade's own way if it has one, else `away`) and never less than kLeastRise of
// `lift` up.
inline float LaunchVelocity(const Settings& s, const float move[3], float out[3], const float* away = nullptr) {
    const float speed = Length(move);
    float along = std::isfinite(speed) ? speed * s.push : 0.0f;
    along = along > s.pushMost ? s.pushMost : along;
    for (int k = 0; k < 3; ++k) out[k] = speed > 1.0e-3f ? move[k] / speed * along : 0.0f;
    out[2] += s.lift;
    if (away) {
        float flat = std::sqrt(out[0] * out[0] + out[1] * out[1]);
        if (flat < kLeastFlat) {
            float dir[2] = {out[0], out[1]};
            if (flat < 1.0f) {
                const float a = std::sqrt(away[0] * away[0] + away[1] * away[1]);
                dir[0] = a > 1.0e-3f && std::isfinite(a) ? away[0] : 1.0f;
                dir[1] = a > 1.0e-3f && std::isfinite(a) ? away[1] : 0.0f;
            }
            const float d = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1]);
            out[0] = dir[0] / d * kLeastFlat;
            out[1] = dir[1] / d * kLeastFlat;
        }
        const float rise = kLeastRise * s.lift;
        if (!(out[2] >= rise)) out[2] = rise;
    }
    return Length(out);
}

// The tumble's axis (unit): across the head's path on the ground (it rolls the way it goes); with
// no path across the ground, the normal of the blade's swept plane; else X.
inline void SpinAxis(const float vel[3], const float blade[3], const float move[3], float out[3]) {
    const float up[3] = {0.0f, 0.0f, 1.0f};
    const float flat[3] = {vel[0], vel[1], 0.0f};
    if (Length(flat) > 1.0f) {
        Cross(up, flat, out);
        if (Normalize(out)) return;
    }
    Cross(blade, move, out);
    if (Normalize(out)) return;
    out[0] = 1.0f;
    out[1] = out[2] = 0.0f;
}

// --- The flight -----------------------------------------------------------------------------------

struct Launch {
    float at[3] = {};      // the skull's world place at the cut (cm)
    float vel[3] = {};     // cm/s
    float axis[3] = {1.0f, 0.0f, 0.0f};
    float spin = 0.0f;     // rad/s
    float ground = 0.0f;   // the ground's height under the landing (cm)
    float most = 150.0f;   // the farthest across the ground from `at` (cm)
    float pop = 0.0f;      // cm straight up off the neck first (Settings.pop)
    float popS = 0.0f;     // in this many seconds, before the arc
};

// One piece of the path: in the air (a parabola) or sliding (a straight line, slowing to rest).
struct Segment {
    float t0 = 0.0f, t1 = 0.0f;  // world seconds from the cut
    float p0[3] = {};
    float v0[3] = {};
    float a0 = 0.0f;   // the tumble's angle at t0 (rad)
    float w = 0.0f;    // its rate (rad/s), at t0
    bool air = true;
};

struct Flight {
    Segment seg[kMostSegments];
    int n = 0;
    float axis[3] = {1.0f, 0.0f, 0.0f};
    float rest[3] = {};    // where it stops
    float restAngle = 0.0f;
    float restAt = 0.0f;   // s
    float landAt = -1.0f;  // s: the first touch of the ground (-1: none planned)
    float landed[3] = {};  // there
    int bounces = 0;
    float reach = 0.0f;    // cm across the ground from the cut to the rest
    float scaled = 1.0f;   // the speed across the ground was scaled by this to keep `most`
    float rise = 0.0f;     // cm: the highest above the cut
    float start[3] = {};   // the cut (the pop starts here)
    float pop = 0.0f;      // cm
    float popS = 0.0f;     // s: the arc starts then, `pop` above the cut
};

inline Flight PlanOnce(const Launch& l, float scale) {
    Flight f;
    f.scaled = scale;
    for (int k = 0; k < 3; ++k) f.axis[k] = l.axis[k];
    float p[3] = {l.at[0], l.at[1], l.at[2]};
    float v[3] = {l.vel[0] * scale, l.vel[1] * scale, l.vel[2]};
    // The skull rests kHeadRadius above the ground; a cut lower than that (a kneeling man on a
    // slope) lands where it is.
    const float floor = std::fmin(l.ground + kHeadRadius, p[2]);
    float t = 0.0f, angle = 0.0f, w = l.spin;
    f.rise = 0.0f;
    if (v[2] > 0.0f) f.rise = v[2] * v[2] / (2.0f * kGravity);
    while (f.n < kMostSegments - 1) {
        // In the air until z = floor.
        const float h = p[2] - floor;
        const float disc = v[2] * v[2] + 2.0f * kGravity * (h > 0.0f ? h : 0.0f);
        const float dt = (v[2] + std::sqrt(disc)) / kGravity;
        Segment& s = f.seg[f.n++];
        s.air = true;
        s.t0 = t;
        s.t1 = t + dt;
        for (int k = 0; k < 3; ++k) {
            s.p0[k] = p[k];
            s.v0[k] = v[k];
        }
        s.a0 = angle;
        s.w = w;
        t += dt;
        angle += w * dt;
        p[0] += v[0] * dt;
        p[1] += v[1] * dt;
        p[2] = floor;
        const float vz = v[2] - kGravity * dt;  // down: negative
        if (f.landAt < 0.0f) {
            f.landAt = t;
            for (int k = 0; k < 3; ++k) f.landed[k] = p[k];
        }
        const float fall = -vz;
        if (fall * kRestitution >= kLeastBounce && f.n < kMostSegments - 1) {
            ++f.bounces;
            v[0] *= kBounceKeep;
            v[1] *= kBounceKeep;
            v[2] = fall * kRestitution;
            w *= kSpinKeep;
            continue;
        }
        break;
    }
    // Slide to rest along the ground; the spin stops with it.
    const float flat = std::sqrt(v[0] * v[0] + v[1] * v[1]);
    Segment& s = f.seg[f.n++];
    s.air = false;
    s.t0 = t;
    const float dt = flat / kSlideDecel;
    s.t1 = t + dt;
    for (int k = 0; k < 3; ++k) s.p0[k] = p[k];
    s.v0[0] = v[0];
    s.v0[1] = v[1];
    s.v0[2] = 0.0f;
    s.a0 = angle;
    s.w = w;
    const float travel = flat * dt * 0.5f;
    if (flat > 1.0e-3f) {
        p[0] += v[0] / flat * travel;
        p[1] += v[1] / flat * travel;
    }
    angle += w * dt * 0.5f;
    for (int k = 0; k < 3; ++k) f.rest[k] = p[k];
    f.restAngle = angle;
    f.restAt = s.t1;
    const float dx = p[0] - l.at[0], dy = p[1] - l.at[1];
    f.reach = std::sqrt(dx * dx + dy * dy);
    return f;
}

// The path, its speed across the ground scaled down until it rests within `most`. With a pop, the
// head first rises `pop` cm straight off the neck in `popS` s (easing out), and the arc starts there.
inline Flight Plan(const Launch& given) {
    const bool popping = given.pop > 0.0f && given.popS > 0.0f;
    Launch l = given;
    if (popping) l.at[2] += given.pop;
    float scale = 1.0f;
    Flight f = PlanOnce(l, scale);
    for (int i = 0; i < 8 && l.most >= 0.0f && f.reach > l.most; ++i) {
        scale *= (l.most / f.reach) * 0.98f;
        f = PlanOnce(l, scale);
    }
    for (int k = 0; k < 3; ++k) f.start[k] = given.at[k];
    if (popping) {
        f.pop = given.pop;
        f.popS = given.popS;
        for (int i = 0; i < f.n; ++i) {
            f.seg[i].t0 += given.popS;
            f.seg[i].t1 += given.popS;
        }
        if (f.landAt >= 0.0f) f.landAt += given.popS;
        f.restAt += given.popS;
        f.rise += given.pop;
    }
    return f;
}

// Where the skull is `t` world seconds after the cut, and the tumble's angle.
inline void At(const Flight& f, float t, float pos[3], float* angle) {
    if (f.n <= 0) {
        pos[0] = pos[1] = pos[2] = 0.0f;
        *angle = 0.0f;
        return;
    }
    if (!(t > 0.0f)) t = 0.0f;
    if (t < f.popS) {
        const float u = t / f.popS;
        for (int k = 0; k < 3; ++k) pos[k] = f.start[k];
        pos[2] += f.pop * (1.0f - (1.0f - u) * (1.0f - u));
        *angle = 0.0f;
        return;
    }
    if (t >= f.restAt) {
        for (int k = 0; k < 3; ++k) pos[k] = f.rest[k];
        *angle = f.restAngle;
        return;
    }
    int i = 0;
    while (i + 1 < f.n && t >= f.seg[i].t1) ++i;
    const Segment& s = f.seg[i];
    const float dt = t - s.t0;
    if (s.air) {
        pos[0] = s.p0[0] + s.v0[0] * dt;
        pos[1] = s.p0[1] + s.v0[1] * dt;
        pos[2] = s.p0[2] + s.v0[2] * dt - 0.5f * kGravity * dt * dt;
        *angle = s.a0 + s.w * dt;
        return;
    }
    const float flat = std::sqrt(s.v0[0] * s.v0[0] + s.v0[1] * s.v0[1]);
    const float span = s.t1 - s.t0;
    const float along = flat * dt - 0.5f * kSlideDecel * dt * dt;
    pos[2] = s.p0[2];
    pos[0] = s.p0[0] + (flat > 1.0e-3f ? s.v0[0] / flat * along : 0.0f);
    pos[1] = s.p0[1] + (flat > 1.0e-3f ? s.v0[1] / flat * along : 0.0f);
    *angle = s.a0 + (span > 1.0e-6f ? s.w * (dt - 0.5f * dt * dt / span) : 0.0f);
}

// The planned landing spot across the ground, before the ground is known (for the ray): the path
// with the ground at his feet.
inline void Guess(const Launch& l, float out[3]) {
    const Flight f = Plan(l);
    for (int k = 0; k < 3; ++k) out[k] = f.landAt >= 0.0f ? f.landed[k] : f.rest[k];
}

// --- The head block -------------------------------------------------------------------------------

enum class BlockWhy : uint8_t { Ok, NoSkull, NoNeck, NoLast, Order, Size };

inline const char* BlockWhyName(BlockWhy w) {
    switch (w) {
        case BlockWhy::Ok: return "the head block passes";
        case BlockWhy::NoSkull: return "his rig has no skull (c_head) by name";
        case BlockWhy::NoNeck: return "his rig has no neck's base by name (`head_seam base|upper` needs it)";
        case BlockWhy::NoLast: return "his rig has no last head joint by Jin's name";
        case BlockWhy::Order: return "the neck, skull and last head joint are out of order";
        case BlockWhy::Size: return "the head block is bigger than 640 joints";
    }
    return "?";
}

// The joints written: from `low` to `last`. From `first` they move with the head; `low` up to
// `first` are the body's side of the cut (the neck's lowest joints), only collapsed (Collapse).
struct Block {
    BlockWhy why = BlockWhy::NoSkull;
    int low = -1, first = -1, skull = -1, last = -1;
    int size() const { return last - low + 1; }      // written
    int moved() const { return last - first + 1; }   // moved with the head
    bool ok() const { return why == BlockWhy::Ok; }
};

// The block to move: from the seam (`neck` his neck's base, -1 if none) to his joint named as
// Jin's last head joint (`last`), with the skull `skull` (c_head) inside it.
inline Block PickBlock(Seam seam, int neck, int skull, int last) {
    Block b;
    b.skull = skull;
    b.last = last;
    if (skull < 0) { b.why = BlockWhy::NoSkull; return b; }
    if (last < 0) { b.why = BlockWhy::NoLast; return b; }
    if (seam == Seam::Skull) {
        b.first = skull;
    } else {
        if (neck < 0) { b.why = BlockWhy::NoNeck; return b; }
        b.first = seam == Seam::Base ? neck : (neck + 1 <= skull ? neck + 1 : skull);
    }
    if (!(b.first <= b.skull && b.skull < b.last)) { b.why = BlockWhy::Order; return b; }
    b.low = neck >= 0 && neck < b.first ? neck : b.first;
    if (b.size() > kMostBlock) { b.why = BlockWhy::Size; return b; }
    b.why = BlockWhy::Ok;
    return b;
}

// Which joints of the block (`n` model matrices, 16 floats each; the skull `skull` in it) are the
// head: within kNearSkullCm of the skull. `head` gets 1 or 0 for each; the count, or -1 when a
// place is not finite.
inline int MarkHead(const float* block, int n, int skull, uint8_t* head) {
    const float* s = block + static_cast<size_t>(skull) * 16 + 12;
    int count = 0;
    for (int i = 0; i < n; ++i) {
        const float* p = block + static_cast<size_t>(i) * 16 + 12;
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return -1;
        head[i] = Apart(p, s) <= kNearSkullCm ? 1 : 0;
        count += head[i];
    }
    return count;
}

// One head joint in the world at the cut: its rows (X, Y, Z directions) and place, the place taken
// from the skull's.
struct Rigid {
    float rows[9] = {};
    float off[3] = {};  // from the skull, world cm
};

// A joint of the job (model matrix `m`) into the world, relative to the skull's world place.
inline void ToRigid(const float w[16], const float m[16], const float skullWorld[3], Rigid* r) {
    for (int row = 0; row < 3; ++row) ModelToWorld(w, m + row * 4, r->rows + row * 3, false);
    float p[3];
    ModelToWorld(w, m + 12, p);
    for (int k = 0; k < 3; ++k) r->off[k] = p[k] - skullWorld[k];
}

// The joint at the head's place now (`skull` world, turned by `angle` about `axis`), back into the
// job's model space (`w` this job's world matrix) in `m` (its 4th column kept). False when not
// finite or the matrix is degenerate.
inline bool FromRigid(const float w[16], const Rigid& r, const float skull[3], const float axis[3],
                      float angle, float m[16]) {
    for (int row = 0; row < 3; ++row) {
        float d[3], md[3];
        Rotate(axis, angle, r.rows + row * 3, d);
        if (!WorldToModel(w, d, md, false)) return false;
        for (int k = 0; k < 3; ++k) m[row * 4 + k] = md[k];
    }
    float off[3], p[3], mp[3];
    Rotate(axis, angle, r.off, off);
    for (int k = 0; k < 3; ++k) p[k] = skull[k] + off[k];
    if (!WorldToModel(w, p, mp)) return false;
    for (int k = 0; k < 3; ++k) m[12 + k] = mp[k];
    for (int k = 0; k < 16; ++k) {
        if (!std::isfinite(m[k])) return false;
    }
    return true;
}

// --- The seam's collapse ----------------------------------------------------------------------------
//
// Bout 293 (the owner: "Let's see if we can figure out why the meshes are stretching"): his skin
// is weighted to several joints, and the neck's skin (in his head's mesh group, which the game
// hides whole for its own decapitation) is weighted across the cut: to the neck's lowest joint,
// which stayed with the body, and to the joints above it, which flew. Each such vertex was drawn
// between the two, a sheet of skin from the stump to the flying head. A joint cannot be in two
// places, and the neck's lowest joint also holds the body's collar and the stump, so no seam
// choice alone ends it (the skull's own subtree as the seam, Jin's 17..493, left the joints
// between the neck and the skull on the body, the same sheet from there).
//
// So, as CameraProbe's CollapseHead hides Jin's head (every head joint onto one point at the neck's
// base, scaled to 1e-4, the skin closing over a short distance), the cut's two sides are each
// collapsed onto one point: the body's side (`low` .. `first` - 1) onto the lowest neck joint's own
// place P, the head's neck (`first` .. `skull` - 1, after the flight's move) onto the moved
// `first`'s place Q. A vertex weighted only to joints of the two sides is then drawn on the line PQ,
// so its triangles have no area: nothing spans the gap. A vertex weighted to the body's side and to
// the chest pinches toward P over a few cm (the collar closes, as Jin's neck does); one weighted to
// the head's neck and the skull pinches toward Q (the flying head's neck closes under the jaw).
// What it cannot reach: a vertex weighted to a moved joint and an unmoved one outside the neck (the
// spine's top), which the log's "drawn from" check and the headset would show.
inline constexpr float kCollapseScale = 1.0e-4f;

// The body's side (collapsed onto P), the head's neck (moved, collapsed onto Q), the head (moved),
// a joint that stays with the body (written back as the game has it), and an extra not yet placed.
enum class Role : uint8_t { Body, Neck, Head, Stay, Extra };

inline const char* RoleName(Role r) {
    switch (r) {
        case Role::Body: return "body";
        case Role::Neck: return "neck";
        case Role::Head: return "head";
        case Role::Stay: return "stay";
        case Role::Extra: return "extra";
    }
    return "?";
}

// The role of written joint `j` (an index of his rig) in the block, by its index alone.
inline Role RoleOf(const Block& b, int j) {
    if (j < b.first) return Role::Body;
    if (j < b.skull) return Role::Neck;
    return Role::Head;
}

// --- Which joints are the head: by Jin's names, then by place (bout 303) ---------------------------
//
// Bout 303 (2026-12-11, an EliteSwordman in the game's finisher; the owner: "Can you see why the
// neck mesh is still getting exploded? It's getting all mangled"): the recording shows a wide sheet
// of his lacquered collar armour from his shoulders up to the flying head, 3 m and more. The seam's
// collapse ran (the neck's skin closed); this was not the neck. The block (his joints named as Jin's
// neck .. Jin's last head joint, 10-531) is 522 joints where Jin's is 482, and only 87% of its names
// are Jin's (hit_react's census of the same rig): the other ~70 are his own joints that sit among
// the head's in his rig's order, and 521 of 523 were within 40 cm of his skull, so they all flew.
// Some are the collar's and shoulder armour's (cloth and plate joints round the neck), whose skin is
// also weighted to his chest and shoulders: each such vertex was drawn between the body and the
// flying head. Jin's head block, 17..493, is his skull's own subtree (CameraProbe.cpp, read from
// the skeleton's parents), so a joint named as one of those is the head; a joint named as Jin's neck
// (12..16) is the neck; a joint Jin does not have is placed by where it is at the cut: it flies only
// above the neck's middle (along the neck from its base to the skull, at least kExtraAlong) and
// within kExtraNearCm of the skull (a helmet's, a hat's, a topknot's), else it stays with the body.
inline constexpr float kExtraAlong = 0.5f;
inline constexpr float kExtraNearCm = 30.0f;

inline bool Sorted(const uint64_t* set, int n, uint64_t h) {
    int lo = 0, hi = n;
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (set[mid] < h) lo = mid + 1;
        else hi = mid;
    }
    return lo < n && set[lo] == h;
}

// The roles of the written joints low .. last by name (`hashes` his rig's, by joint index; `head`
// and `neck` Jin's 17..493 and 12..16 names, sorted). `counts` per Role. Extras are placed later
// (PlaceExtra), at the first job.
inline void Classify(const Block& b, const uint64_t* hashes, const uint64_t* head, int heads, const uint64_t* neck,
                     int necks, uint8_t* role, int counts[5]) {
    for (int k = 0; k < 5; ++k) counts[k] = 0;
    for (int j = b.low; j <= b.last; ++j) {
        Role r;
        if (j < b.first) r = Role::Body;
        else if (j < b.skull) r = Role::Neck;
        else if (j == b.skull) r = Role::Head;
        else if (Sorted(head, heads, hashes[j])) r = Role::Head;
        else if (Sorted(neck, necks, hashes[j])) r = Role::Neck;
        else r = Role::Extra;
        role[j - b.low] = static_cast<uint8_t>(r);
        ++counts[static_cast<int>(r)];
    }
}

// An extra joint at `p` (model cm) with the neck's base `base` and the skull `skull`: the head's?
inline bool ExtraIsHead(const float p[3], const float base[3], const float skull[3]) {
    const float axis[3] = {skull[0] - base[0], skull[1] - base[1], skull[2] - base[2]};
    const float len2 = Dot(axis, axis);
    if (!(len2 > 1.0f) || !std::isfinite(len2)) return false;
    const float d[3] = {p[0] - base[0], p[1] - base[1], p[2] - base[2]};
    const float along = Dot(d, axis) / len2;
    return std::isfinite(along) && along >= kExtraAlong && Apart(p, skull) <= kExtraNearCm;
}

// One joint onto the point `at` (model space): its rows to ~0, its place there.
inline void Collapse(float m[16], const float at[3]) {
    for (int row = 0; row < 3; ++row) {
        for (int k = 0; k < 3; ++k) m[row * 4 + k] *= kCollapseScale;
    }
    for (int k = 0; k < 3; ++k) m[12 + k] = at[k];
}

// --- Does the write stick? ------------------------------------------------------------------------

// The camera reads his palette's skull (what is drawn) after a write, against the written place and
// the game's own (world cm). A check counts once the written skull is at least kMinOffCm from the
// game's; it matches when the drawn one is nearer the written than a third of that. Known after
// kChecks; it sticks when most matched.
class StickCheck {
public:
    static constexpr int kChecks = 6;
    static constexpr float kMinOffCm = 6.0f;
    void Add(float drawnToWritten, float writtenToGame) {
        if (!std::isfinite(drawnToWritten) || !std::isfinite(writtenToGame) || writtenToGame < kMinOffCm ||
            Known()) {
            return;
        }
        ++checks_;
        if (drawnToWritten < writtenToGame / 3.0f) ++matched_;
    }
    bool Known() const { return checks_ >= kChecks; }
    bool Sticks() const { return matched_ * 2 > checks_; }
    int checks() const { return checks_; }
    int matched() const { return matched_; }

private:
    int checks_ = 0, matched_ = 0;
};

// --- Blood ----------------------------------------------------------------------------------------

// The stump's pulses: the k-th (from 0) at k * kPulseMs, while under `bleedMs`; each smaller.
inline int Pulses(int bleedMs) { return bleedMs > 0 ? bleedMs / kPulseMs : 0; }
inline float PulseAmount(int k, int pulses) {
    if (pulses <= 0 || k < 0 || k >= pulses) return 0.0f;
    return 1.0f - 0.6f * static_cast<float>(k) / static_cast<float>(pulses);
}


// --- The head's own palette (`head_fly fragment`, flying-head, 2026-12-14) -------------------------
//
// The owner: "Clean stump with truly flying head." Bout 322 showed why no pose of his skeleton can
// part the head from the body: one palette skins all his meshes, and the game's weights blend the
// neck across the cut (c_neck carries half of both rings; the stump is weighted to head joints too).
// The game's own decapitation works because its flying head is a model of its own. So is this one,
// without a spawn: his head's meshes are drawn with a palette of their own.
//
// How the game skins him [static, build v1053.9.1110.1020, disassembled 2026-12-14]:
//   - Each frame his render model (the draw records' binding, [person+0x2E8]; its owner +0x68 is
//     the person) gets a fresh palette: +0x59F880 asks +0x5793B0 for the palette's size (the sum of
//     his skin records' joint counts, each record's start written at its +0x9C), allocates that many
//     0x30-byte matrices from the frame's ring ([[binding+8]]) and grows the GPU buffer
//     ([[binding+8]+8]) to fit.
//   - A worker fills it (+0x59EC90 or +0x59F050, two lists of bindings): for each of his joints j
//     (his joint count [person+0x280] less the root) the skinning matrix: his pose ring's model
//     matrix ([person+0x508 + 0x18 * [person+0x2DA]]) times the joint's inverse bind
//     ([[[person+0x2F8]+0x660]+0xA8]), turned and placed by his world matrix less the camera's
//     place ([MainView+0x550]: xmm6 in the first worker, xmm14 in the second). Three rows of four
//     floats: world_i = row_i.xyz . v + row_i.w, relative to the camera. Then +0x5063C0 copies the
//     rows to the GPU buffer.
//   - Each skinned part's draw (+0xAAD940, the palette binder, the main view's and the shadows'
//     draws alike) writes a 0x94-byte block: +0x10 the part's start (+0x9D8770: [binding+0x78] +
//     [part+0x16] * 0xD0, +0x9C), +0x14 the palette buffer's index in the descriptor heap
//     (+0x7E2460 of [[binding+8]+8]), +0x54 the last frame's palette's index.
//   - A part is entry i of [binding+0x70] (0x20 bytes, +0x10 bit 0 hidden); a group's mesh range
//     (its record's u16 pair at +0) indexes them (the group workers hide them so, +0x9D9F90).
//
// How the shader reads it (bout 368, 2026-12-17; all 318 skinned vertex shaders of the game's
// core_common package, the G-buffer's, the depth's and the shadows', disassembled): a vertex's joint
// j is SIGNED, and its row is ShaderRow(start, j) = j < -1 ? start - 2 - j : j. So a vertex of his
// skeleton (j >= 0) reads row j of the palette and NEVER the start; only a simulated vertex (j <= -2,
// a particle of its part's own record) reads from the start. The head's copy used to sit in his own
// palette at [B, B + L), with the draws' starts moved by B: that moved no skeleton vertex at all. His
// head stayed on his shoulders in every pass while the log counted its draws as flying, and the
// simulated hair (`head_gear rigid`), weighted to both kinds, was torn between the two ("the hair
// bug is back").
//
// So the head has a palette BUFFER of its own (OwnRows): rows [0, L) his rows as at the cut, moved by
// the flight; rows [L, L + G) his skull's moved row, G times, for his simulated gear. Two of them,
// this frame's and the last's, as his own palettes are (the last's is for the motion vectors). Made
// with the game's own code, filled by its own upload. The mid hooks, each checked by its bytes:
//   1. size (+0x59F93B, his palette made for this frame): the two buffers change places;
//   2. fill (+0x59EFC8 / +0x59F352, before the copy): the first time, his rows as the worker wrote
//      them are kept, made absolute (+ the camera); every frame each kept row is moved by the flight
//      and made relative to this frame's camera, and uploaded into the head's buffer;
//   3. draw (+0xAADA10, the binder): a simulated part of his head takes start L (its rigid rows);
//   4. the palette (+0xAADA34): a part of his head takes the head's buffer, not his;
//   5. the last palette (+0xAADA6C): the head's last buffer, once it has one.
// His own palette is not touched: the body, the stump and every other part are posed by the game and
// the ragdoll, so nothing stretches. The head keeps its whole mesh as it was at the cut (the neck's
// ring included, as the game's own head piece), turned and moved as one, in every pass.
inline constexpr int kRowFloats = 12;      // one skinning matrix: three rows of four floats
inline constexpr int kRowBytes = 0x30;
inline constexpr int kMostPaletteJoints = 1024;
inline constexpr int kMostParts = 4096;    // parts of one model

// A rigid move of the world: x -> R x + t (R by rows: R[i * 3 + m]).
struct Move {
    float R[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    float t[3] = {};
};

// R for a turn of `angle` about the unit `axis` (its columns: Rotate of each axis).
inline void TurnRows(const float axis[3], float angle, float R[9]) {
    for (int m = 0; m < 3; ++m) {
        float e[3] = {0.0f, 0.0f, 0.0f}, col[3];
        e[m] = 1.0f;
        Rotate(axis, angle, e, col);
        for (int i = 0; i < 3; ++i) R[i * 3 + m] = col[i];
    }
}

// The flight's move: the head's skull at `from` (where it was when its rows were kept) to `pos`,
// turned by `angle` about `axis` round the skull: x -> pos + R (x - from).
inline Move FlightMove(const float from[3], const float pos[3], const float axis[3], float angle) {
    Move m;
    TurnRows(axis, angle, m.R);
    for (int i = 0; i < 3; ++i) {
        m.t[i] = pos[i] - (m.R[i * 3] * from[0] + m.R[i * 3 + 1] * from[1] + m.R[i * 3 + 2] * from[2]);
    }
    return m;
}

// The worker's rows (relative to the camera at `cam`) made absolute: each row's place plus the camera.
inline void Absolute(const float* rows, int joints, const float cam[3], float* out) {
    for (int j = 0; j < joints; ++j) {
        const float* r = rows + static_cast<size_t>(j) * kRowFloats;
        float* o = out + static_cast<size_t>(j) * kRowFloats;
        for (int i = 0; i < 3; ++i) {
            for (int k = 0; k < 3; ++k) o[i * 4 + k] = r[i * 4 + k];
            o[i * 4 + 3] = r[i * 4 + 3] + cam[i];
        }
    }
}

// The kept absolute rows moved by `m` and made relative to the camera at `cam` (this frame's).
// False (nothing written past the bad row) when a value is not finite.
inline bool Moved(const float* kept, int joints, const Move& m, const float cam[3], float* out) {
    for (int j = 0; j < joints; ++j) {
        const float* r = kept + static_cast<size_t>(j) * kRowFloats;
        float o[kRowFloats];
        for (int i = 0; i < 3; ++i) {
            for (int k = 0; k < 4; ++k) {
                o[i * 4 + k] = m.R[i * 3] * r[k] + m.R[i * 3 + 1] * r[4 + k] + m.R[i * 3 + 2] * r[8 + k];
            }
            o[i * 4 + 3] += m.t[i] - cam[i];
        }
        for (const float v : o) {
            if (!std::isfinite(v)) return false;
        }
        std::memcpy(out + static_cast<size_t>(j) * kRowFloats, o, sizeof(o));
    }
    return true;
}

// One row's matrix applied to a point (the skin's vertex `v`, one joint at full weight): what the
// shader draws, relative to its camera.
inline void Apply(const float* row, const float v[3], float out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = row[i * 4] * v[0] + row[i * 4 + 1] * v[1] + row[i * 4 + 2] * v[2] + row[i * 4 + 3];
}

// The row of the bound palette that the game's vertex shaders read for a vertex's joint `j` (signed,
// R16_SINT) in a part whose start is `start`: j itself for his skeleton's joints, whatever the start;
// the part's own rows only for a simulated vertex (-2 is its first particle, -3 its second, ...).
inline constexpr int32_t ShaderRow(int32_t start, int32_t j) { return j < -1 ? start - 2 - j : j; }

// The head's own palette: `joints` (L) rows of his skeleton's, then `gearRows` (G) rigid rows for his
// simulated gear. False when out of bounds (the head is then hidden on his body instead).
inline constexpr int kMostGearRows = 512;  // one simulated piece's rows at most (its particles)
inline constexpr int kOwnRows = kMostPaletteJoints + kMostGearRows;  // each buffer's size, made once
inline bool OwnRows(int32_t joints, int32_t gearRows, int32_t* out) {
    if (joints <= 0 || joints > kMostPaletteJoints || gearRows < 0 || gearRows > kMostGearRows) return false;
    *out = joints + gearRows;
    return true;
}

// The start a part of the head takes in the head's own palette: a simulated one its rigid rows at L;
// any other keeps its own (its vertices never read it: ShaderRow).
inline constexpr uint32_t OwnStart(bool gear, uint32_t start, int32_t joints) {
    return gear ? static_cast<uint32_t>(joints) : start;
}

// A draw of his head takes the head's palette whenever it was turned over for this frame: the draw
// lists record a draw before the bone job has filled the rows (bout 355), and the fill always writes
// them in such a frame (the game's own rows when the head cannot be moved).
inline bool DrawTakesOwn(uint32_t bindingFrame, uint32_t sizedFrame) {
    return sizedFrame != 0xFFFFFFFFu && bindingFrame == sizedFrame;
}

// The palette index for the last frame's place (the motion vectors): `chosen` what the game picked,
// `current` his own this frame's (it picks that for a thing with no motion of its own). The head's
// last buffer once it has rows (`lastWritten`); before that his own last palette, where the head
// still sat on his shoulders.
inline constexpr int32_t LastPalette(int32_t chosen, int32_t current, int32_t ownNow, int32_t ownLast,
                                     bool lastWritten) {
    return chosen == current ? ownNow : lastWritten ? ownLast : chosen;
}

// A palette buffer's holder, as the game's constructor (+0x7E2340) leaves one in zeroed memory: the
// game's make (+0x7E2A20) fills it, its index function (+0x7E2460) caches the buffer's index in the
// descriptor heap at +0x14.
struct alignas(16) Holder {
    uintptr_t buffer = 0;   // +0x00
    uintptr_t upload = 0;   // +0x08
    int32_t unknown = -1;   // +0x10
    int32_t srv = -1;       // +0x14
    int32_t uav = -1;       // +0x18
    uint32_t flags = 0x200; // +0x1C
};
static_assert(sizeof(Holder) == 0x20);
// The make's arguments, as the palette's own size function passes them (+0x59F9E6).
inline constexpr uint32_t kMakeR9 = 4, kMakeFlags = 0x20042, kMakeHeap = 0x2D;

// The head's parts, a bit each.
struct PartSet {
    uint64_t bits[kMostParts / 64] = {};
    int count = 0;
    bool Has(int i) const { return i >= 0 && i < kMostParts && (bits[i / 64] >> (i % 64)) & 1u; }
    void Add(int i) {
        if (i < 0 || i >= kMostParts || Has(i)) return;
        bits[i / 64] |= 1ull << (i % 64);
        ++count;
    }
};

// What one part of a head group is, as the binder will see it.
struct PartFacts {
    bool mesh = false;      // [part] (its mesh) is there
    int16_t record = -1;    // [part+0x16]: his skin record
    bool skinned = false;   // the record's +0x18 is set (+0x5793B0 gives it a start)
    int32_t start = -1;     // the record's +0x9C
    int32_t joints = 0;     // [[record+0x10]]
};

enum class PartWhy : uint8_t { Ok, NoMesh, NoRecord, NotSkinned, NoStart, PastHim, Gear };

inline const char* PartWhyName(PartWhy w) {
    switch (w) {
        case PartWhy::Ok: return "flies";
        case PartWhy::NoMesh: return "no mesh (nothing drawn)";
        case PartWhy::NoRecord: return "no skin record";
        case PartWhy::NotSkinned: return "its skin record has no palette";
        case PartWhy::NoStart: return "its skin record has no start";
        case PartWhy::PastHim: return "its skin record lies past his joints (not the worker's)";
        case PartWhy::Gear: return "the game simulates it (its rows are the GPU's, after his joints)";
    }
    return "?";
}

// Whether a part can be drawn from the head's copy: its record's matrices lie in the worker's rows
// [0, `joints`).
//
// A part with no skin record ([part+0x16] < 0) is skinned on his skeleton's own rows: the binder's
// lookup (+0x9D8770: `movsx rax, word [part+0x16]; js -> xor eax, eax`) gives it start 0, and the
// palette's size (+0x5793B0) puts his skeleton's rows first (the word at +0x90 of its second argument),
// the records' after them. So it reads rows [0, his joints), which the head's own
// palette holds: it flies.
// (2026-12-15: every mod-own head that day was refused as "no skin record", 6 of 6: the head was
// hidden and only the stump seen.) The draw hook's own tests (the binding's palette, a part drawn
// within 500 ms) still hide the head if such a part is not drawn from the palette after all.
//
// A part whose record's rows lie wholly after his joints (start >= L) is one the game SIMULATES:
// PartWhy::Gear (below, "The head's simulated gear").
inline PartWhy PartFlies(const PartFacts& p, int32_t joints) {
    if (!p.mesh) return PartWhy::NoMesh;
    if (p.record < 0) return joints > 0 ? PartWhy::Ok : PartWhy::PastHim;
    if (!p.skinned) return PartWhy::NotSkinned;
    if (p.start < 0) return PartWhy::NoStart;
    if (p.joints <= 0) return PartWhy::PastHim;
    if (static_cast<int64_t>(p.start) + p.joints <= joints) return PartWhy::Ok;
    if (joints > 0 && p.start >= joints && p.joints <= kMostGearRows) return PartWhy::Gear;
    return PartWhy::PastHim;  // straddles his joints, or too many rows
}

// --- The head's simulated gear (2026-12-16, fix/decap-masked-heads) --------------------------------
//
// The owner (headset, 2026-12-16): "When I dismember enemies I don't see their head pops, and it
// looks like when they're wearing a mask it stops it from working ... whatever they wear on the head
// before the cut is what flies." Today's log: every head cut was a masked Oni, and every one hid
// the mask: "2 of 4 head group(s) fly ..., 2 hidden (0 with attached things, 2 with a part that
// cannot fly: its skin record lies past his joints)". The masks are model GROUPS (OniMasks.h), found
// by name as the head's (HeadGroups.h), but their parts are skinned by skin records of their own.
//
// What those records are [static, v1053.9.1110.1020, read 2026-12-16]:
//   - +0x5793B0 (the palette's size) gives each record with [rec+0x18] set a section of its own
//     after his skeleton's rows (the u16 at [binding+0x90]): start [rec+0x9C], [[rec+0x10]] rows.
//   - [rec+0x18] and [rec+0x20] are two GPU buffers of [[rec+0x10]] float3s (+0x57A570), made for
//     every record a SHOWN part uses and dropped for the rest (+0x9D7070, called by the group
//     workers): a particle simulation's positions, now and before.
//   - +0x57D2A0 builds that record's simulation job each frame: its time step, damping and gravity
//     from the record's data ([rec+0x10]+0x20..+0x28), the camera it last ran for (+0x50/+0x60),
//     and the palette section it writes, [job+0x100] = the start of its record ([rec+8]+0xC).
//   - Neither CPU worker (+0x59EC90, +0x59F050) writes past his joints: they fill and upload his
//     skeleton's L rows. The simulated rows are written on the GPU.
// So the masks (and their hair and ropes, the heavy's hair, any hanging helmet cloth) are the
// game's simulated gear. The head's copy (his skeleton's rows moved by the flight) cannot carry
// rows the GPU writes, so such a part was hidden with the cut and the head flew bare.
//
// The fix: the gear flies RIGID on the skull. Its vertices are in his model's bind space (a skinned
// vertex weighted to several particles needs one space; the mask sits on the head as authored), so
// the skull's own skinning row (his skeleton's, kept at the cut and moved by the flight) draws it
// where it sits on the skull in his bind pose, moved as one with the head. The head's own palette has
// G rows for it after his skeleton's ([L, L + G), G the most rows of any flying piece of gear), each
// the skull's moved row; a gear part's draw takes start L. Its vertices of both kinds (his skeleton's
// joints and its own particles: a helmet's fur is sewn to the helmet) then move with the skull. The
// gear keeps its authored shape (no swing) on the flying head; on his body it is drawn nowhere.
//
// It was off from bout 357 to bout 368: the start moved the particles' vertices only, so the hair
// was torn between the skull's row and his body (ShaderRow above). With a palette of its own the
// cause is gone, and it is on again: hiding it took the helmet off the flying head.
//
// A check at the cut: the skull's kept row applied to the skull's bind place (its inverse bind,
// BindPlace) must land within kGearCheckCm of where the game has his skull; else the gear is not
// drawn rigid and is hidden on his body instead (dismember's group hide), as a gear draw with no
// palette of his is. `head_gear hide` hides it with the cut, as before.
inline constexpr float kGearCheckCm = 15.0f;  // a frame of his motion at most; a wrong layout is metres off

// Whether a part of that kind is drawn from the head's own rows.
inline bool PartCanFly(PartWhy w, bool gearRigid) { return w == PartWhy::Ok || (w == PartWhy::Gear && gearRigid); }

// A joint's bind place (his model space) from its inverse bind: three rows of four floats, local_i
// = row_i.xyz . x + row_i.w (as the workers read it: [[[person+0x2F8]+0x660]+0xA8] + j * 0x30).
// The place maps to the joint's own origin: M p + t = 0. False when M is not invertible.
inline bool BindPlace(const float ib[12], float out[3]) {
    const float a = ib[0], b = ib[1], c = ib[2], d = ib[4], e = ib[5], f = ib[6], g = ib[8], h = ib[9], k = ib[10];
    const float det = a * (e * k - f * h) - b * (d * k - f * g) + c * (d * h - e * g);
    if (!std::isfinite(det) || std::fabs(det) < 1e-6f) return false;
    const float inv[9] = {(e * k - f * h) / det, (c * h - b * k) / det, (b * f - c * e) / det,
                          (f * g - d * k) / det, (a * k - c * g) / det, (c * d - a * f) / det,
                          (d * h - e * g) / det, (b * g - a * h) / det, (a * e - b * d) / det};
    const float t[3] = {ib[3], ib[7], ib[11]};
    for (int i = 0; i < 3; ++i) out[i] = -(inv[i * 3] * t[0] + inv[i * 3 + 1] * t[1] + inv[i * 3 + 2] * t[2]);
    return std::isfinite(out[0] + out[1] + out[2]);
}

// The check at the cut: the skull's kept (absolute) row draws its bind place `bind` at `skull`
// (where the game has it). `off` gets the distance.
inline bool GearRowChecks(const float* skullRow, const float bind[3], const float skull[3], float* off) {
    float at[3];
    Apply(skullRow, bind, at);
    *off = Apart(at, skull);
    return std::isfinite(*off) && *off <= kGearCheckCm;
}

// What a head group does: its parts fly; a group with a part that cannot fly, or with attached
// things (children: a hat or helmet hung on a joint would stay on his body), is hidden as `clean`
// hides it.
enum class GroupFate : uint8_t { Flies, Hidden, Empty };
inline GroupFate GroupFateOf(int parts, int flying, int children) {
    if (children > 0) return GroupFate::Hidden;
    if (parts <= 0) return GroupFate::Empty;
    return flying == parts ? GroupFate::Flies : GroupFate::Hidden;
}

// One head group's parts, counted at the cut (the pure plan of Take).
struct GroupParts {
    int parts = 0;     // drawn parts (a mesh)
    int skeleton = 0;  // drawn from his skeleton's rows (PartWhy::Ok)
    int gear = 0;      // the game's simulated gear (PartWhy::Gear)
    int gearRows = 0;  // the most rows of one of its gear parts
    int children = 0;
    PartWhy firstNo = PartWhy::Ok;  // the first part that cannot fly, if any
    void Add(PartWhy w, int32_t rows) {
        if (w == PartWhy::NoMesh) return;
        ++parts;
        if (w == PartWhy::Ok) {
            ++skeleton;
        } else if (w == PartWhy::Gear) {
            ++gear;
            if (rows > gearRows) gearRows = rows;
        } else if (firstNo == PartWhy::Ok) {
            firstNo = w;
        }
    }
    int Flying(bool gearRigid) const { return skeleton + (gearRigid ? gear : 0); }
    GroupFate Fate(bool gearRigid) const { return GroupFateOf(parts, Flying(gearRigid), children); }
    // Why it does not fly (for the log), when it does not.
    const char* Why(bool gearRigid) const {
        if (children > 0) return "attached things";
        if (firstNo != PartWhy::Ok) return PartWhyName(firstNo);
        if (gear > 0 && !gearRigid) return "the game simulates it (`head_gear hide`)";
        return "";
    }
};

// --- The head's neck closed (2026-12-17, feat/head-gore-cap) ----------------------------------------
//
// The owner: "head dismemberments need they bottom of the flying head to be closed with gore it's
// currently open". A head mesh ends in a wide open collar: one rim of 64 vertices, 25 cm across at the
// shoulders, the same on every Mongol head and every Japanese man's (a larger one on the brutes').
// The neck stump closes the body's side and is drawn there, once.
//
// The gore is his own arm's. His model carries the caps the game shows on an arm it has cut off
// (NeckCaps.h), hidden while the arm is on. One of them is shown at the cut and drawn from the head's
// palette like his head. In THAT palette only, two kinds of rows are not his skeleton's (no vertex of
// a head reads the first, and the second only the collar's, checked over every head, hair and gear
// mesh, docs/DECAPITATION.md):
//   - the joints that cap is weighted to: neck x CapPlace, the cap turned from his elbow to the neck's
//     end, gore out, sized to it;
//   - every joint below the neck and from the left shoulder on (the spine, the clavicles): neck x
//     NeckPull, the collar drawn in to a flat end of the neck's own width, which the cap covers.
// `neck` is c_neck's row as kept at the cut, so the cap and the skin's end always meet, however the
// neck was bent, and both fly with the head.
//
// A brute's model has no neck stump, so his body's hole is open too. His other arm's cap closes it: its
// rows are the hole's own place on his body this frame (RimRow: the spine and the two clavicles, with
// the weights of the rim), not the flight's.
//
// The shapes are his model's bind space (cm), measured offline from the meshes.
struct NeckShape {
    const char* name;
    float neck[3];      // c_neck's bind place: which shape a man has
    float ring[3];      // the middle of the collar's rim
    float to[3];        // the middle of the neck's new end
    float up[3];        // the neck's direction there, into the head
    float at[3];        // the middle of the cap's rim: a little out of that end
    float shrink;       // the rim drawn in to this much of its width
    float half[2];      // the cap's half sizes: across his shoulders, front to back
    float bodyTo[3];    // the same for the hole in his body
    float bodyUp[3];
    float bodyHalf[2];
};
inline constexpr NeckShape kNeckShapes[] = {
    {"a man's", {0.3f, 0.0f, 152.8f}, {0.5f, 0.0f, 148.1f}, {-0.4f, 0.0f, 147.3f}, {0.2f, 0.0f, 0.98f},
     {-0.4f, 0.0f, 147.1f}, 0.36f, {6.3f, 6.2f}, {0.5f, 0.0f, 144.3f}, {0.27f, 0.0f, 0.96f}, {16.0f, 11.5f}},
    {"a brute's", {-0.3f, 0.0f, 175.3f}, {-0.95f, 0.0f, 170.5f}, {-1.8f, 0.0f, 167.0f}, {0.15f, 0.0f, 0.99f},
     {-1.8f, 0.0f, 166.8f}, 0.42f, {9.2f, 9.2f}, {-0.4f, 0.0f, 164.8f}, {0.17f, 0.0f, 0.98f}, {22.0f, 15.5f}},
};
inline constexpr float kNeckShapeCm = 3.0f;   // c_neck's bind place this near a shape's: that shape
inline constexpr float kCapElbowCm = 25.0f;   // a cap's rim this near his elbow's bind place: his arm's
inline constexpr float kPullFlat = 0.08f;     // of the collar's height left: never a row with no height (its normals)
inline constexpr float kCapDepth = 0.9f;      // of the cap's own depth
inline constexpr float kRimWeights[3] = {0.42f, 0.29f, 0.29f};  // the rim's: the spine, the two clavicles

inline const NeckShape* PickNeckShape(const float neckBind[3]) {
    for (const NeckShape& s : kNeckShapes) {
        if (Apart(neckBind, s.neck) <= kNeckShapeCm) return &s;
    }
    return nullptr;
}

inline const NeckCap* FindNeckCap(uint64_t hash) {
    int lo = 0, hi = kNeckCapCount;
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (kNeckCaps[mid].hash < hash) lo = mid + 1;
        else hi = mid;
    }
    return lo < kNeckCapCount && kNeckCaps[lo].hash == hash ? &kNeckCaps[lo] : nullptr;
}
inline bool CapHasJoint(const NeckCap& c, int j) {
    return j >= c.joint && j < c.joint + 32 && ((c.joints >> (j - c.joint)) & 1u);
}
inline int CapLastJoint(const NeckCap& c) {
    int last = c.joint;
    for (int b = 0; b < 32; ++b) {
        if ((c.joints >> b) & 1u) last = c.joint + b;
    }
    return last;
}

// out = a x b, both three rows of four floats (b first).
inline void Compose(const float* a, const float* b, float* out) {
    for (int i = 0; i < 3; ++i) {
        for (int k = 0; k < 4; ++k) {
            out[i * 4 + k] = a[i * 4] * b[k] + a[i * 4 + 1] * b[4 + k] + a[i * 4 + 2] * b[8 + k] +
                             (k == 3 ? a[i * 4 + 3] : 0.0f);
        }
    }
}

inline void Unit(const float v[3], float out[3]) {
    const float len = std::sqrt(Dot(v, v));
    for (int k = 0; k < 3; ++k) out[k] = len > 1e-6f ? v[k] / len : (k == 2 ? 1.0f : 0.0f);
}
inline void Cross3(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

// The collar drawn in (bind space to bind space): about the rim's middle, `shrink` across the neck and
// kPullFlat along it, the middle to the neck's new end.
inline void NeckPull(const NeckShape& s, float shrink, float row[kRowFloats]) {
    float n[3];
    Unit(s.up, n);
    for (int i = 0; i < 3; ++i) {
        row[i * 4 + 3] = s.to[i];
        for (int k = 0; k < 3; ++k) {
            row[i * 4 + k] = (i == k ? shrink : 0.0f) + (kPullFlat - shrink) * n[i] * n[k];
            row[i * 4 + 3] -= row[i * 4 + k] * s.ring[k];
        }
    }
}

// The cap from his elbow (bind space) to `to`, its gore facing `out`, its rim's half sizes `half`
// (across his shoulders, front to back) turned by `turn` radians about `out`. Never mirrored.
inline void CapPlace(const NeckCap& c, const float to[3], const float out[3], const float half[2], float turn,
                     float row[kRowFloats]) {
    float n[3], a[3], b[3], tn[3], ta[3], tb[3];
    Unit(c.normal, n);
    const float up[3] = {-n[2] * n[0], -n[2] * n[1], 1.0f - n[2] * n[2]};
    Unit(up, a);
    Cross3(n, a, b);
    Unit(out, tn);
    const float side[3] = {-tn[1] * tn[0], 1.0f - tn[1] * tn[1], -tn[1] * tn[2]};
    Unit(side, ta);
    Cross3(tn, ta, tb);
    const float cs = std::cos(turn), sn = std::sin(turn);
    const float sa = half[0] / c.half[0], sb = half[1] / c.half[1];
    for (int i = 0; i < 3; ++i) {
        const float ua = ta[i] * cs + tb[i] * sn, ub = tb[i] * cs - ta[i] * sn;
        row[i * 4 + 3] = to[i];
        for (int k = 0; k < 3; ++k) {
            row[i * 4 + k] = sa * ua * a[k] + sb * ub * b[k] + kCapDepth * tn[i] * n[k];
            row[i * 4 + 3] -= row[i * 4 + k] * c.at[k];
        }
    }
}

// The cap under the head, and the one on a body with no stump, with the live words.
inline void HeadCapPlace(const NeckShape& s, const NeckCap& c, const Settings& w, float row[kRowFloats]) {
    float n[3], out[3], to[3];
    Unit(s.up, n);
    for (int k = 0; k < 3; ++k) out[k] = -n[k], to[k] = s.at[k] + out[k] * w.capOut;
    const float half[2] = {s.half[0] * w.capSize, s.half[1] * w.capSize};
    CapPlace(c, to, out, half, w.capTurn * kDegree, row);
}
inline void BodyCapPlace(const NeckShape& s, const NeckCap& c, const Settings& w, float row[kRowFloats]) {
    float n[3], to[3];
    Unit(s.bodyUp, n);
    for (int k = 0; k < 3; ++k) to[k] = s.bodyTo[k] + n[k] * w.bodyCapUp;
    const float half[2] = {s.bodyHalf[0] * w.bodyCapSize, s.bodyHalf[1] * w.bodyCapSize};
    CapPlace(c, to, n, half, 0.0f, row);
}

// The rim's place on his body: its three joints' rows with the rim's weights, as the game skins it.
inline void RimRow(const float* spine, const float* left, const float* right, float out[kRowFloats]) {
    for (int k = 0; k < kRowFloats; ++k) {
        out[k] = kRimWeights[0] * spine[k] + kRimWeights[1] * left[k] + kRimWeights[2] * right[k];
    }
}

// Which arm's cap goes where: under the head the left arm's, else the right's; on a body with no stump
// the other one. An arm that is off keeps its own cap. -1: none.
struct CapPlan {
    int head = -1, body = -1;
};
inline CapPlan PlanCaps(const bool usable[2], bool bodyOpen) {
    CapPlan p;
    p.head = usable[0] ? 0 : usable[1] ? 1 : -1;
    if (bodyOpen && p.head == 0 && usable[1]) p.body = 1;
    return p;
}

// The sites (build v1053.9.1110.1020), each found at its place by its bytes, else by its
// pattern once in .text. `hook` from the pattern's start to the hooked instruction.
struct Site {
    const char* name;
    uint32_t rva;      // the pattern's start on the pinned build
    const char* pattern;
    uint32_t hook;     // the hooked instruction, from the pattern's start
};
// 1. +0x59F880 after `call +0x5793B0`: rax the palette's size, rbx the binding, rsi the person.
//    `cmp qword [rbx+8], 0; mov edi, eax` (the hook) uses it.
inline constexpr Site kSizeSite = {"the palette's size (+0x59F880)", 0x59F936,
                                   "E8 ?? ?? ?? ?? 48 83 7B 08 00 8B F8 75 ?? B9 60 00 00 00", 5};
// 2a. The first worker (+0x59EC90) before its copy: `mov edx, [rax+0x280]` (his joints), then the
//     hooked `lea edx, [rdx+rdx*2]; shl edx, 4; sub edx, 0x30; call +0x5063C0`: rdx his joints
//     (the copy is rdx - 1 rows), r10 the rows, rbx the binding, rax the person, xmm6 the camera.
inline constexpr Site kFillSiteA = {"the palette's first worker (+0x59EC90)", 0x59EFC2,
                                    "8B 90 80 02 00 00 8D 14 52 C1 E2 04 83 EA 30 E8", 6};
// 2b. The second worker (+0x59F050) before its copy: the hooked `mov rax, [rbx+8]; lea edx,
//     [r9+r9*2]; shl edx, 4; xor r9d, r9d; mov rcx, r11`: r9 the rows to copy, r11 the rows, rbx
//     the binding, xmm14 the camera.
inline constexpr Site kFillSiteB = {"the palette's second worker (+0x59F050)", 0x59F352,
                                    "48 8B 43 08 43 8D 14 49 C1 E2 04 45 33 C9 49 8B CB", 0};
// 3. The binder (+0xAAD940) after `call +0x9D8770`: the hooked `mov [rsp+0x30], eax; test bl, 1`:
//    rax the part's start, rdi the binding, r15 the part, bl bit 0 the binding's own palette.
inline constexpr Site kDrawSite = {"the palette binder (+0xAAD940)", 0xAADA0B,
                                   "E8 ?? ?? ?? ?? 89 44 24 30 F6 C3 01 74 ?? 48 8B 47 08", 5};
// 4. The skinning job (+0x778B70, the main view's skinned meshes, skinned on the GPU before they
//    are drawn) after its `call +0x9D8770` (the part's start, as the binder's): the hooked
//    `movups xmm0, [rsp+0xB0]`: rax the start, r14 the binding ([item+0x10]), r15 the job's item
//    ([item+0x18] the part). (bout 355/357, 2026-12-16: whenever the copy was used the main view
//    still drew his head on his body; only the binder's passes took B.)
inline constexpr Site kPreSkinSite = {"the skinning job's start (+0x778B70)", 0x778CC9,
                                      "49 8B 57 18 49 8B CE E8 ?? ?? ?? ?? 0F 10 84 24 B0 00 00 00", 12};
//    Its item's palette holder waits at [rsp+0xA8] for the job's own call (+0x778DA1): the head's
//    buffer goes there.
// 5. The binder's palette index: the hooked `mov [rsp+0x34], eax; cmp bl, 2` after +0x7E2460 (or
//    the stand-in's index): eax what the shader reads as the palette (its block's +0x14).
inline constexpr Site kPaletteSite = {"the palette's index (+0xAAD940)", 0xAADA34, "89 44 24 34 80 FB 02 0F 82", 0};
// 6. The binder's last palette's index (only for a moving draw that keeps motion vectors): the hooked
//    `mov [rsp+0x74], eax; mov rax, [rsi+0x10]` after its +0x7E2460: the block's +0x54.
inline constexpr Site kLastPaletteSite = {"the last palette's index (+0xAAD940)", 0xAADA63,
                                          "48 8B 48 08 E8 ?? ?? ?? ?? 89 44 24 74 48 8B 46 10", 9};
inline constexpr const Site* kSites[] = {&kSizeSite,    &kFillSiteA,   &kFillSiteB,      &kDrawSite,
                                         &kPreSkinSite, &kPaletteSite, &kLastPaletteSite};
inline constexpr int kSiteCount = 7;
inline constexpr int kAtSize = 0, kAtFillA = 1, kAtFillB = 2, kAtDraw = 3;  // their places in kSites

// Milliseconds from `since` to `now`, 0 when `now` is earlier (the camera update reads its clock
// before a cut is taken in it: 11:20:57.103, the take's own update judged "not made in 500 ms" by
// an unsigned `now - since` and hid the head at once).
inline uint64_t Elapsed(uint64_t now, uint64_t since) { return now > since ? now - since : 0; }

// Whether the main view drew the flying copy (bout 359, 2026-12-16 12:48: "Still on body"; the
// skinning job never saw these men, C = 0, so the job alone cannot say). `mainMoved`: his head's
// draws in the main view that took the copy (the binder's, told by Headwear's draw sites, and the
// skinning job's). None `waitMs` after the first copy: the view still draws his head on his
// shoulders, so it is hidden instead with the stump shown (`clean`). Never left on his shoulders,
// also when the passes cannot be told apart (then nothing counts as the main view's).
inline bool MainViewMissed(uint32_t mainMoved, uint64_t sinceFirstCopyMs, uint64_t waitMs) {
    return mainMoved == 0 && sinceFirstCopyMs > waitMs;
}

// The main view's census (after bout 359; no cut happened in the 13:27-13:54 sessions, so the next
// one must settle it): what the main view's records at Headwear's sites A/B were for him in the
// first 300 ms after the first copy, and which cause that points to.
struct Census {
    static constexpr int kMostBindings = 6, kMostKeys = 12;
    uint32_t ownHead = 0;    // records of his flying binding, a part of his head
    uint32_t ownBody = 0;    // records of his flying binding, any other part
    uint32_t other = 0;      // records of another binding of his (owned by him or by his model)
    uintptr_t bindings[kMostBindings] = {};
    int bindingCount = 0;
    uint64_t keys[kMostKeys] = {};  // those records' mesh keys (mesh +0x50), distinct
    int keyCount = 0;
    void AddOther(uintptr_t binding, uint64_t key) {
        ++other;
        bool seen = false;
        for (int i = 0; i < bindingCount; ++i) seen = seen || bindings[i] == binding;
        if (!seen && bindingCount < kMostBindings) bindings[bindingCount++] = binding;
        seen = key == 0;
        for (int i = 0; i < keyCount && !seen; ++i) seen = keys[i] == key;
        if (!seen && keyCount < kMostKeys) keys[keyCount++] = key;
    }
};

enum class MainCause : uint8_t { Flies, KeptOnRows, OtherModel, HeadElsewhere, NotSeen };
// `mainMoved`: his head's main-view binder draws that took the head's own palette.
inline MainCause CauseOf(const Census& c, uint32_t mainMoved) {
    if (mainMoved > 0) return MainCause::Flies;
    if (c.ownHead > 0) return MainCause::KeptOnRows;
    if (c.other > 0) return MainCause::OtherModel;
    if (c.ownBody > 0) return MainCause::HeadElsewhere;
    return MainCause::NotSeen;
}
inline const char* CauseName(MainCause c) {
    switch (c) {
        case MainCause::Flies: return "the main view's draws of his head read the head's own palette";
        case MainCause::KeptOnRows:
            return "his head's main-view records reach the sites but the binder left them on his palette (a frame "
                   "with no turn of the head's own, or a refusal)";
        case MainCause::OtherModel:
            return "the main view draws him through ANOTHER MODEL of his (a binding owned by him or his model, "
                   "not [person+0x2E8]): the copy must be built for it";
        case MainCause::HeadElsewhere:
            return "the main view draws his body at the sites but none of his head's parts (his head drawn by "
                   "another path)";
        case MainCause::NotSeen:
            return "no main-view record of his at the sites (not in view, or the sites not watched)";
    }
    return "?";
}

// Whether `code` (at least the pattern's length) matches `pattern` ("?? " any byte).
inline bool PatternAt(const uint8_t* code, const char* pattern) {
    if (!code) return false;
    size_t i = 0;
    for (const char* p = pattern; *p;) {
        while (*p == ' ') ++p;
        if (!*p) break;
        if (p[0] != '?') {
            const auto hex = [](char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
            if (code[i] != static_cast<uint8_t>(hex(p[0]) * 16 + hex(p[1]))) return false;
        }
        p += 2;
        ++i;
    }
    return true;
}
inline size_t PatternSize(const char* pattern) {
    size_t n = 0;
    for (const char* p = pattern; *p;) {
        while (*p == ' ') ++p;
        if (!*p) break;
        p += 2;
        ++n;
    }
    return n;
}

// The game's upload +0x5063C0, as both workers call it right after their fill hooks: at the first's
// hook + 9 (`call`), at the second's hook + 17 (`mov r8, [rax+8]; mov r8, [r8]; call`). Its RVA when
// both calls are there and agree, else 0 (then nothing is hooked: `clean`).
inline constexpr char kFillBUploadTail[] = "4C 8B 40 08 4D 8B 00 E8";
inline constexpr uint32_t kFillAUploadAt = 9, kFillBUploadAt = 17;
template <typename Fetch>
inline uint32_t UploadTarget(Fetch&& fetch, uint32_t fillA, uint32_t fillB) {
    if (!fillA || !fillB) return 0;
    const uint8_t* a = fetch(fillA + kFillAUploadAt, 5);
    const uint8_t* b = fetch(fillB + kFillBUploadAt, 12);
    if (!a || a[0] != 0xE8 || !b || !PatternAt(b, kFillBUploadTail)) return 0;
    int32_t ra = 0, rb = 0;
    std::memcpy(&ra, a + 1, 4);
    std::memcpy(&rb, b + 8, 4);
    const uint32_t ta = fillA + kFillAUploadAt + 5 + static_cast<uint32_t>(ra);
    const uint32_t tb = fillB + kFillBUploadAt + 12 + static_cast<uint32_t>(rb);
    return ta == tb ? ta : 0;
}

// The game's two functions for a palette's buffer, read from the calls beside the hooks: the make
// (+0x7E2A20) as the size function calls it (its hook + 0x9A, the whole argument set checked), the
// index (+0x7E2460) as the binder calls it (its hook + 9). Zero when not as expected (then nothing is
// hooked: `clean`).
inline constexpr char kMakeCall[] = "48 8B 4B 08 48 8B 49 08 E8 ?? ?? ?? ?? 48 8B 4B 08 41 B9 04 00 00 00 C7 44 24 28 "
                                    "2D 00 00 00 44 8B C7 C7 44 24 20 42 00 02 00 48 8B 49 08 41 8D 51 2C E8";
inline constexpr char kIndexCall[] = "48 8B 47 08 48 8B 48 08 E8";
inline constexpr uint32_t kMakeCallAt = 0x9A, kIndexCallAt = 9;
template <typename Fetch>
inline uint32_t CallTarget(Fetch&& fetch, uint32_t at, const char* pattern) {
    const uint32_t size = static_cast<uint32_t>(PatternSize(pattern));
    const uint8_t* code = at ? fetch(at, size + 4) : nullptr;
    if (!code || !PatternAt(code, pattern)) return 0;
    int32_t rel = 0;
    std::memcpy(&rel, code + size, 4);
    return at + size + 4 + static_cast<uint32_t>(rel);
}

// Each site's hooked instruction (an RVA), 0 when not found: at its place, else by `find` (the
// pattern's start once in .text, 0 otherwise). `fetch(rva, size)` the image's bytes or null.
template <typename Fetch, typename Find>
inline void LocateSites(Fetch&& fetch, Find&& find, uint32_t out[kSiteCount]) {
    for (int k = 0; k < kSiteCount; ++k) {
        const Site& s = *kSites[k];
        uint32_t at = PatternAt(fetch(s.rva, PatternSize(s.pattern)), s.pattern) ? s.rva : find(s.pattern);
        out[k] = at ? at + s.hook : 0;
    }
}

}  // namespace tsv::decap
