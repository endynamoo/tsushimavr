#pragma once

// The ragdoll after death (2026-12-18, docs/RAGDOLL.md "Alive after death"). The owner: "Make the
// ragdolls a bit more action dramatic and make it so the ragdoll stays active after death so you can
// still dismember them more or move them with collisions."
//
// Pure: no game or Windows code (ragdoll_alive_selftest). RagdollGame.cpp reads the game and uses it.
//
// 1. The dramatic death (DeathKick): the killing blow's throw (RagdollDrive.h ThrowOf) times
//    `impulse` along the ground, `lift` of that up, the blow's own push at the point times `impulse`,
//    and a turn of the whole body from a cut that passes off its middle (the blow's lever) times
//    `spin`. The blow's power carries the heavy swing and the two hands (DamagePower.h), so those
//    throw harder. Bounded: kThrowMost along the ground, kMostUp up, kMostSpin; the solver caps every
//    body at 9 m/s, and the leash holds a corpse within 3 m of where the game has him.
// 2. The live corpses (HandBack): at most `max` slots. A new death always gets one: a corpse that
//    writes nothing, then the farthest asleep beyond 8 m (SlotToFree, as before), then the farthest
//    beyond `keep`, then the oldest asleep, then the oldest (over kLeastAgeS). One within `keep`
//    goes back to the game eased over 0.3 s (no pop) and the new death waits for its slot
//    (RetryOf). A death a finisher's pair move holds waits for the move's end, then is taken lying.
// 3. Touch: the player's blade, hands and feet, and other corpses, against a corpse's 12 capsules
//    (Meet, PushOf, BodyPush, Takes). The impulses go in at its next pose job. A sleeping corpse
//    wakes only for a real push (kWakeSpeed). A blade that enters its neck or an arm fast enough
//    (`corpse_cut`) is a cut for the dismemberment, which decides as for any cut (CutsCorpse).

#include <cmath>
#include <cstdint>

#include "game/RagdollDrive.h"

namespace tsv::ragdoll::alive {

// --- 1. The dramatic death -------------------------------------------------------------------------

inline constexpr float kMostUp = 2.5f;       // m/s: the most the throw lifts him
inline constexpr float kSpinPerHit = 1.5f;   // rad/s: a firm cut (8 m/s, power 1) through kSpinLever
inline constexpr float kSpinLever = 0.5f;    // m from the body's middle: a full lever
inline constexpr float kLeastLever = 0.05f;  // m: a blow through the middle turns nothing
inline constexpr float kMostSpin = 6.0f;     // rad/s

struct Kick {
    Vec3 throwV;            // m/s, every body by its mass
    Vec3 spin;              // rad/s, the whole body about `centre`
    float pointScale = 1.0f;  // times KillImpulse's share at the point (and its cap)
};

// `thrown`: ThrowOf's throw, times the suffering share (0 for a man who already lay); `centre` the
// body's middle (m, the solver's frame, as `b.at`); `share` scales the spin the same way.
inline Kick DeathKick(const Blow& b, Vec3 thrown, Vec3 centre, float impulse, float lift, float spin,
                      float share = 1.0f) {
    Kick k;
    if (!std::isfinite(impulse) || impulse < 0.0f) impulse = 1.0f;
    if (!std::isfinite(lift) || lift < 0.0f) lift = 0.0f;
    if (!std::isfinite(share) || share < 0.0f) share = 0.0f;
    k.pointScale = impulse;
    const Vec3 flat = V3(thrown.x, thrown.y, 0.0f);
    const float speed = Finite(flat) ? Length(flat) : 0.0f;
    if (speed > 1e-4f) {
        const float s = Clamp(speed * impulse, 0.0f, kThrowMost);
        k.throwV = flat * (s / speed) + V3(0.0f, 0.0f, Clamp(s * lift, 0.0f, kMostUp));
    }
    if (!b.known || !(spin > 0.0f) || !(share > 0.0f) || !Finite(b.at) || !Finite(b.velocity) || !Finite(centre) ||
        !std::isfinite(b.power) || !(b.power > 0.0f)) {
        return k;
    }
    const float v = Length(b.velocity);
    if (!(v > 1e-3f)) return k;
    const Vec3 axis = Cross(b.at - centre, b.velocity * (1.0f / v));
    const float lever = Length(axis);
    if (!(lever > kLeastLever)) return k;
    const float mag = Clamp(kSpinPerHit * spin * share * Clamp(v / kThrowRefSpeed, kThrowLeast, kThrowMore) * b.power *
                                Clamp(lever / kSpinLever, 0.0f, 1.0f),
                            0.0f, kMostSpin);
    k.spin = axis * (mag / lever);
    return k;
}

// The blow's push at the point, made dramatic: KillImpulse's share and cap times `pointScale`.
inline HitTuning DramaTuning(float pointScale) {
    HitTuning t;
    if (std::isfinite(pointScale) && pointScale > 0.0f) {
        t.share *= pointScale;
        t.most *= pointScale;
    }
    return t;
}

// --- 2. The live corpses ------------------------------------------------------------------------------

inline constexpr double kLeastAgeS = 2.0;  // s: a corpse younger than this keeps its slot

struct HandBackPick {
    int slot = -1;
    bool ease = false;  // within `keep` and drawn by the ragdoll: back to the game over 0.3 s
    const char* why = "";
};
// Which corpse goes back to the game for a new death (all `n` slots used), or slot -1.
inline HandBackPick HandBack(const SlotView* v, int n, float keepCm, double now) {
    HandBackPick p;
    const auto open = [&](int i) { return v[i].used && !v[i].live && !v[i].leaving; };
    int best = SlotToFree(v, n);
    if (best >= 0) {
        p.why = v[best].judged && !v[best].writes ? "it wrote nothing" : "the farthest asleep beyond 8 m";
    }
    if (best < 0) {
        for (int i = 0; i < n; ++i) {
            if (!open(i) || !(v[i].distanceCm > keepCm)) continue;
            if (best < 0 || v[i].distanceCm > v[best].distanceCm) best = i;
        }
        if (best >= 0) p.why = "the farthest beyond `keep`";
    }
    if (best < 0) {
        for (int i = 0; i < n; ++i) {
            if (!open(i) || !v[i].asleep) continue;
            if (best < 0 || v[i].start < v[best].start) best = i;
        }
        if (best >= 0) p.why = "the oldest asleep";
    }
    if (best < 0) {
        for (int i = 0; i < n; ++i) {
            if (!open(i) || !(now - v[i].start >= kLeastAgeS)) continue;
            if (best < 0 || v[i].start < v[best].start) best = i;
        }
        if (best >= 0) p.why = "the oldest";
    }
    p.slot = best;
    p.ease = best >= 0 && v[best].writes && !(v[best].distanceCm > keepCm);
    return p;
}

// A death that could not be taken at once waits: for a slot (one easing back), or for the end of a
// finisher's pair move that has him (then he is taken lying, a little after: kSettleMs).
enum class WaitFor : uint8_t { Slot, Finisher };
inline const char* WaitName(WaitFor w) {
    return w == WaitFor::Slot ? "a slot (a corpse goes back to the game)" : "the end of the finisher's pair move";
}
inline constexpr uint64_t kWaitSlotMs = 800;
inline constexpr uint64_t kWaitFinisherMs = 15000;
inline constexpr uint64_t kSettleMs = 400;
enum class Retry : uint8_t { Wait, Now, Drop };
// `since`: when it began to wait; `clearSince`: since when the reason is gone (0 not yet). ms.
inline Retry RetryOf(WaitFor why, uint64_t now, uint64_t since, uint64_t clearSince) {
    const uint64_t settle = why == WaitFor::Finisher ? kSettleMs : 0;
    if (clearSince && now >= clearSince && now - clearSince >= settle) return Retry::Now;
    const uint64_t most = (why == WaitFor::Slot ? kWaitSlotMs : kWaitFinisherMs) + settle;
    if (now >= since && now - since > most) return Retry::Drop;
    return Retry::Wait;
}

// --- 3. Touch -----------------------------------------------------------------------------------------

enum class By : uint8_t { Blade, Hand, Foot, Body };
inline const char* ByName(By k) {
    return k == By::Blade ? "blade" : k == By::Hand ? "hand" : k == By::Foot ? "foot" : "body";
}

// A capsule in the world (m), with the velocity of each end (m/s).
struct Shape {
    Vec3 a, b;
    float radius = 0.0f;
    Vec3 va, vb;
};
inline Vec3 Lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }

struct Contact {
    bool met = false;
    Vec3 at;          // on the source's surface, m
    Vec3 normal;      // from the source into the body
    float depth = 0.0f;
    float along = 0.0f;  // where on the body's capsule, 0 its a end, 1 its b
    Vec3 rel;         // the source's velocity there less the body's (m/s)
};
inline Contact Meet(const Shape& src, const Shape& body) {
    Contact c;
    if (!Finite(src.a) || !Finite(src.b) || !Finite(body.a) || !Finite(body.b)) return c;
    float s = 0.0f, t = 0.0f;
    ClosestSegments(src.a, src.b, body.a, body.b, &s, &t);
    const Vec3 p = Lerp(src.a, src.b, s), q = Lerp(body.a, body.b, t);
    const Vec3 d = q - p;
    const float dist = Length(d);
    const float depth = src.radius + body.radius - dist;
    if (!(depth > 0.0f)) return c;
    c.met = true;
    c.depth = depth;
    c.along = t;
    c.rel = Lerp(src.va, src.vb, s) - Lerp(body.va, body.vb, t);
    if (!Finite(c.rel)) c.rel = Vec3{};
    // On the line (a blade through the middle of a limb): across both axes, along the motion's side.
    Vec3 n = dist > 1e-5f ? d * (1.0f / dist) : Vec3{};
    if (!(dist > 1e-5f)) {
        const Vec3 across = Cross(src.b - src.a, body.b - body.a);
        n = Unit(Dot(across, c.rel) >= 0.0f ? across : -across, V3(0.0f, 0.0f, -1.0f));
    }
    c.normal = n;
    c.at = p + n * src.radius;
    return c;
}

// A ball round all of a body's shapes: one that does not reach it meets none of them (fourteen corpses in a heap are 91
// pairs of 144 shapes).
struct Ball {
    Vec3 centre;
    float radius = 0.0f;
};
inline Ball BallOf(const Shape* s, int n) {
    Vec3 lo = V3(1e9f, 1e9f, 1e9f), hi = -lo;
    float most = 0.0f;
    for (int i = 0; i < n; ++i) {
        for (const Vec3& p : {s[i].a, s[i].b}) {
            lo = V3(std::fmin(lo.x, p.x), std::fmin(lo.y, p.y), std::fmin(lo.z, p.z));
            hi = V3(std::fmax(hi.x, p.x), std::fmax(hi.y, p.y), std::fmax(hi.z, p.z));
        }
        most = std::fmax(most, s[i].radius);
    }
    Ball b;
    b.centre = (lo + hi) * 0.5f;
    b.radius = Length(hi - lo) * 0.5f + most;
    return b;
}
inline bool MayMeet(const Shape& s, const Ball& b) {
    const float reach = Length(s.b - s.a) * 0.5f + s.radius + b.radius;
    return !(Length(Lerp(s.a, s.b, 0.5f) - b.centre) > reach);  // not a number: ask Meet
}

inline constexpr float kLeastClosing = 0.4f;  // m/s: slower is resting on him, no push
inline constexpr float kBladeShare = 0.35f;   // a blade cuts more than it shoves
inline constexpr float kMostTouch = 40.0f;    // N s at once (about 0.5 m/s on the whole man)
inline constexpr float kWakeSpeed = 0.15f;    // m/s a push must give the struck body to wake a sleeper
inline constexpr float kLeastSpeed = 0.01f;   // m/s: less is nothing, awake or not

inline Vec3 CapTouch(Vec3 j) {
    const float l = Length(j);
    if (!Finite(j)) return Vec3{};
    return l > kMostTouch ? j * (kMostTouch / l) : j;
}

// The player's push on a body of `bodyMass` (kg): a hand or foot carries it along the contact at its
// closing speed; a blade drags it along its own way at kBladeShare. Zero below kLeastClosing.
inline Vec3 PushOf(By k, const Contact& c, float bodyMass, float push) {
    if (!c.met || !(push > 0.0f) || !(bodyMass > 0.0f)) return Vec3{};
    if (k == By::Blade) {
        const float speed = Length(c.rel);
        if (!(speed >= kLeastClosing)) return Vec3{};
        return CapTouch(c.rel * (bodyMass * kBladeShare * push));
    }
    const float closing = Dot(c.rel, c.normal);
    if (!(closing >= kLeastClosing)) return Vec3{};
    return CapTouch(c.normal * (closing * bodyMass * push));
}

inline constexpr float kSeparate = 4.0f;      // 1/s: an overlap's depth as the speed that parts them
inline constexpr float kMostSeparate = 1.0f;  // m/s
// One corpse's body (the source, A) against another's (B): the impulse on B (A takes its opposite),
// enough that they close no more and part at the overlap's pace.
inline Vec3 BodyPush(const Contact& c, float massA, float massB, float push) {
    if (!c.met || !(push > 0.0f) || !(massA > 0.0f) || !(massB > 0.0f)) return Vec3{};
    const float closing = Dot(c.rel, c.normal);
    const float need = closing + std::fmin(c.depth * kSeparate, kMostSeparate);
    if (!(need > 0.0f)) return Vec3{};
    const float meff = massA * massB / (massA + massB);
    return CapTouch(c.normal * (meff * need * push));
}

// Whether a body of `bodyMass` takes impulse `j`: a sleeping corpse only for a real push (it wakes).
inline bool Takes(bool asleep, Vec3 j, float bodyMass) {
    if (!(bodyMass > 0.0f) || !Finite(j)) return false;
    const float dv = Length(j) / bodyMass;
    return dv >= (asleep ? kWakeSpeed : kLeastSpeed);
}

// A cut on a corpse: the blade ENTERS (it was not in that body the image before) his neck (the head's
// body) or an arm at `cutCmS` or faster. Where it is cut, and whether, is then the dismemberment's.
enum class CutAt : uint8_t { None, Neck, ArmL, ArmR };
inline const char* CutName(CutAt c) {
    return c == CutAt::Neck ? "neck" : c == CutAt::ArmL ? "left arm" : c == CutAt::ArmR ? "right arm" : "none";
}
inline CutAt CutAtBody(int body) {
    switch (body) {
        case kBHead: return CutAt::Neck;
        case kBUpperArmL:
        case kBForearmL: return CutAt::ArmL;
        case kBUpperArmR:
        case kBForearmR: return CutAt::ArmR;
        default: return CutAt::None;
    }
}
inline constexpr double kCutGapS = 0.4;  // s: one cut try per corpse in this
inline bool CutsCorpse(By k, const Contact& c, bool wasIn, float cutCmS, int body) {
    return k == By::Blade && c.met && !wasIn && cutCmS > 0.0f && Length(c.rel) * 100.0f >= cutCmS &&
           CutAtBody(body) != CutAt::None;
}

}  // namespace tsv::ragdoll::alive
