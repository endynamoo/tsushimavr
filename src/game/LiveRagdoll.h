#pragma once

// A living enemy ragdolled for a moment by a hard head punch (the owner, 2026-12-08: "When you
// punch somebody in the head, I want it to ragdoll the enemy"). docs/LIVE-RAGDOLL.md has the
// research; in short:
//   - Ghost of Tsushima has no ragdoll at all (no "ragdoll" string in the exe, no physics
//     middleware's names). Its knock-downs of living people are animations: the stun skill
//     (CNewStunSkill) picks a stun clip by the stun map (STUN_ANIMATION_MAP; stun kinds Flinch,
//     Stumble, Throw, ...), played by the CAnimTumble / CAnimStumble / CAnimFallDown nodes, and the
//     clip itself gets him up again.
//   - So the mod's own XPBD ragdoll (Ragdoll.h) is the only ragdoll there is. For a living man it
//     runs ON TOP of the game's reaction (the head punch's Stun and knock-back stay, HeadKnock.h):
//     the drives keep following his clip (no fade) and a soft root drive keeps the pelvis on the
//     clip's, so the punch's impulse throws his head and trunk while his feet stay his; the weight
//     of the ragdoll rises in `inMs`, holds `hold` s, and falls back to the clip in `outMs`. The
//     clip is the get-up: he is never left lying where the game thinks he stands.
//
// ragdoll.txt `live` turns it on (`live_hold 0.45`); with `probe` it is simulated and logged only.
// No game or Windows code here (live_ragdoll_selftest); RagdollGame.cpp runs it.

#include <cmath>

#include "game/Ragdoll.h"

namespace tsv::liveragdoll {

using ragdoll::Config;
using ragdoll::Vec3;

struct Settings {
    float inMs = 60.0f;      // to full weight: the punch lands at once
    float hold = 0.45f;      // s at full weight
    float outMs = 450.0f;    // back to his own clip
    float strength = 0.5f;  // the joint drives toward his clip (of the solver's k0)
    float root = 2e4f;       // N/m: the pelvis on his clip's (a standing man's is 2e5)
    float rootTurn = 2e4f;   // N m/rad
    float jointDamping = 6.0f;  // x each joint's own: a living man's muscles stop the sway
    float turnDamping = 4.0f;   // 1/s
    float fistMass = 3.0f;   // kg: the fist and the forearm behind it
    float slowest = 3.0f;    // m/s: a punch that passed head_speed hits at least this hard
    float fastest = 10.0f;   // m/s
    float most = 60.0f;      // N s
};

inline float Smooth(float t) {
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

// The ragdoll's weight over his clip, `t` s after the punch (0..1).
inline float Weight(const Settings& s, float t) {
    if (!std::isfinite(t) || t <= 0.0f) return 0.0f;
    const float up = s.inMs > 0.0f ? Smooth(t * 1000.0f / s.inMs) : 1.0f;
    const float fallStart = s.inMs / 1000.0f + s.hold;
    if (t <= fallStart) return up;
    const float down = s.outMs > 0.0f ? 1.0f - Smooth((t - fallStart) * 1000.0f / s.outMs) : 0.0f;
    return up < down ? up : down;
}
inline float Length(const Settings& s) { return (s.inMs + s.outMs) / 1000.0f + s.hold; }
inline bool Over(const Settings& s, float t) { return std::isfinite(t) && t >= Length(s); }

// The solver's tuning for a living body, from the death tuning `base` (gravity, substeps).
inline Config ConfigFor(const Config& base, const Settings& s) {
    Config c = base;
    c.fade = false;
    c.strength = s.strength;
    c.rootStiffness = s.root;
    c.rootTurnStiffness = s.rootTurn;
    c.limp = 1e9f;
    c.jointDamping = s.jointDamping;
    c.turnDamping = s.turnDamping;
    return c;
}

// The punch's impulse (N s) from the fist's velocity (m/s): along it, its speed held between
// `slowest` and `fastest`, times the fist's mass, times `scale` (ragdoll.txt `hit`). `away` (Jin
// to him) when the fist's way is not known.
inline Vec3 PunchImpulse(Vec3 fist, Vec3 away, float scale, const Settings& s) {
    if (!std::isfinite(scale) || scale <= 0.0f) return Vec3{};
    const float speed = ragdoll::Length(fist);
    Vec3 dir = speed > 1e-3f && ragdoll::Finite(fist) ? fist * (1.0f / speed) : ragdoll::Unit(away, Vec3{});
    if (ragdoll::Length(dir) < 0.5f) return Vec3{};
    float v = std::isfinite(speed) ? speed : 0.0f;
    v = v < s.slowest ? s.slowest : (v > s.fastest ? s.fastest : v);
    float j = v * s.fistMass * scale;
    if (j > s.most) j = s.most;
    return dir * j;
}

// Whether a head punch starts one.
enum class Start { Yes, Off, NotKnock, NotWriting };
inline const char* StartName(Start s) {
    switch (s) {
        case Start::Yes: return "a live ragdoll";
        case Start::Off: return "no live ragdoll (ragdoll.txt has no `live`)";
        case Start::NotKnock: return "no live ragdoll (not a knock-down)";
        case Start::NotWriting: return "a live ragdoll, simulated for the log only (ragdoll.txt probe)";
    }
    return "?";
}
// `fileOn`: ragdoll.txt exists and is not off; `live`: its `live` word; `writes`: its mode is `on`;
// `knock`: the head punch knocked him down (HeadKnock.h Result::Knock, his reaction or the push).
inline Start Decide(bool fileOn, bool live, bool writes, bool knock) {
    if (!fileOn || !live) return Start::Off;
    if (!knock) return Start::NotKnock;
    return writes ? Start::Yes : Start::NotWriting;
}

}  // namespace tsv::liveragdoll
