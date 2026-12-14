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
//   head_fly clean|puppet  clean (the default since 2026-12-14; `hide` the same): the game's own
//                          decapitation look, nothing stretched; puppet: the head flies (its neck
//                          stretches: the weights blend it across the cut)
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

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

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

enum class Fly : uint8_t { Puppet, Hide };
enum class Seam : uint8_t { Base, Upper, Skull };

inline const char* FlyName(Fly f) { return f == Fly::Puppet ? "puppet" : "clean"; }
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
struct Settings {
    Fly fly = Fly::Hide;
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
    if (w == "bleed_ms") {
        float v = static_cast<float>(s->bleedMs);
        number(0.0f, 10000.0f, &v);
        s->bleedMs = static_cast<int>(v);
        return true;
    }
    return false;
}

inline int Describe(const Settings& s, char* out, size_t size) {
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

}  // namespace tsv::decap
