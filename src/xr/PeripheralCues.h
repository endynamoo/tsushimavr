#pragma once

#include <cmath>
#include <cstdint>
#include <string>

#include "xr/Comfort.h"

// The peripheral cues (docs/HUD-PERIPHERAL-CUES.md section 6): an FPS-style glow at the edge of
// the view toward what threatens the samurai. The owner, 2026-12-16: "What we need is more of an
// FPS-style blur around your peripheral to let you know that you're being seen or you're being
// targeted, or if you got hit, from which side did you get hit, you'll see blood come from that
// side."
//
//   Seen      an enemy's awareness meter of the samurai filling: a soft glow toward him, white to
//             yellow as it fills; once it is full ("spotted") one short yellow-to-orange flash,
//             then his glow ends (he is in the fight).
//   Targeted  an attack on the samurai starting (the game's queue of attackers, an enemy's hit
//             window opening) or an arrow in flight at the samurai: a red-orange pulse toward it.
//   Hit       the samurai's health dropping: blood from the side of the attacker of the last
//             hit, patchy, fading in about a second, stronger at low health.
//   Low       under 30 % health: a slow dark-red beat in the outermost band, all round (the game's
//             own low-health vignette is drawn in its UI pass, which the eyes leave out in a
//             fight: render/HudTint.h).
//   Warded    a hit Gofu's ward took (game/jutsu/Gofu.h, docs/JUTSU-TREE.md 2.3): no blood, a short
//             white-gold flash from the side of its attacker (the `hit` word shows or hides it too).
//
// Drawn in the comfort vignette's pass (shaders/vignette.hlsl, render/Vignette.cpp) after frame
// generation, round in each eye's own frustum, the same lobes for both eyes. Up to kLobes lobes on
// a ring from kInner (clear inside) to kOuter (full), each centred on its source's direction from
// the head, the way to turn toward it. Fixed to the view: a lobe slides round the rim as the head
// turns toward its source, which is the information. Comfort: nothing inside kInner, never the
// whole view, at most kMostAlpha, no flicker faster than 2 Hz (one pulse per attack).
//
//   peripheral_cues.txt     the cues, shipped. Its words (one a line, or on one line):
//                           "seen 0", "targeted 0", "hit 0", "low 0" (each kind alone, 1 brings it
//                           back), "strength 0.5" (0 to 1, all of them), "inner 30", "outer 55"
//                           (the ring, degrees), "probe" (logged, nothing drawn), "off".
//   no_peripheral_cues.txt  no cues (A/B), whatever peripheral_cues.txt says.
//
// Pure logic, no game, OpenXR or D3D code: tests/peripheral_cues_selftest.cpp.
namespace tsv::cues {

inline constexpr float kDeg = 0.0174532925f;

// --- The ring and the comfort limits --------------------------------------------------------

inline constexpr float kInner = 30.0f;  // degrees from straight ahead: clear inside
inline constexpr float kOuter = 55.0f;  // full strength from here out (CombatFx.h's ring)
inline constexpr float kRingLowest = 10.0f;
inline constexpr float kRingHighest = 85.0f;
inline constexpr int kLobes = 4;           // drawn at once (the shader's constants)
inline constexpr float kMostAlpha = 0.55f; // no cue is stronger than this
inline constexpr float kMergeDeg = 25.0f;  // lobes closer than this become one

// --- Each kind (docs/HUD-PERIPHERAL-CUES.md 6.2) -------------------------------------------

inline constexpr float kWhite[3] = {0.95f, 0.95f, 0.95f};
inline constexpr float kYellow[3] = {1.0f, 0.78f, 0.15f};
inline constexpr float kOrange[3] = {1.0f, 0.33f, 0.08f};
inline constexpr float kBlood[3] = {0.55f, 0.03f, 0.02f};  // the shader darkens it to 0.30 in patches
inline constexpr float kLowColour[3] = {0.35f, 0.0f, 0.0f};  // the shader's own (vignette.hlsl)

// Seen: the meter (0 to 1) of one onlooker.
inline constexpr float kSeenLeast = 0.15f;   // a meter under this shows nothing
inline constexpr float kSeenWhiteAt = 0.25f; // white up to here, yellow at 1
inline constexpr float kSeenBase = 0.12f;    // the alpha: kSeenBase + kSeenGain x meter
inline constexpr float kSeenGain = 0.28f;
inline constexpr float kSeenWidth = 40.0f;   // half width, degrees
inline constexpr float kSeenFollowMs = 150.0f;
inline constexpr float kSeenHoldMs = 300.0f;  // after the last fill
inline constexpr float kSeenOutMs = 800.0f;
inline constexpr float kSeenFarthestM = 35.0f;
// Spotted: the meter full.
inline constexpr float kSpottedAt = 0.995f;
inline constexpr float kSpottedAlpha = 0.5f;
inline constexpr float kSpottedInMs = 60.0f;
inline constexpr float kSpottedHoldMs = 120.0f;
inline constexpr float kSpottedEndMs = 480.0f;  // in, hold, then 300 ms out
// Targeted: an attack on the samurai.
inline constexpr float kTargetedAlpha = 0.45f;
inline constexpr float kTargetedWidth = 30.0f;
inline constexpr float kTargetedInMs = 100.0f;
inline constexpr float kTargetedMostMs = 700.0f;  // the pulse holds no longer than this
inline constexpr float kTargetedOutMs = 200.0f;
inline constexpr float kTargetedStillMs = 80.0f;  // the attack is still seen if this recent
// The next pulse from the same attacker waits this long after the last one ended (2 Hz at most).
inline constexpr float kTargetedRearmMs = 500.0f;
// Arrows: 0.45 x (1 - eta / 1 s), so it grows over the last second.
inline constexpr float kArrowAlpha = 0.45f;
inline constexpr float kArrowWidth = 25.0f;
inline constexpr float kArrowSeconds = 1.0f;
inline constexpr float kArrowStillMs = 100.0f;
inline constexpr float kArrowOutMs = 150.0f;
// Hit: the blood.
inline constexpr float kHitAlpha = 0.55f;
inline constexpr float kHitWidth = 45.0f;
inline constexpr float kHitInMs = 60.0f;
inline constexpr float kHitHoldMs = 150.0f;
inline constexpr float kHitEndMs = 1000.0f;
inline constexpr float kHitCreepDeg = 3.0f;  // the blood's edge creeps inward as it fades
// The game's damage step repeats for about 0.5 s with one hit (20 steps from 09:05:50.978 to
// :51.523 in the log of 2026-12-16): drops within this of a hit's start are that hit.
inline constexpr float kHitJoinMs = 600.0f;
inline constexpr float kHitLeastDrop = 0.05f;  // health points
// Warded: a blow the ward took, white-gold, shorter than the blood.
inline constexpr float kWarded[3] = {0.95f, 0.88f, 0.62f};
inline constexpr float kWardedAlpha = 0.45f;
inline constexpr float kWardedWidth = 40.0f;
inline constexpr float kWardedInMs = 40.0f;
inline constexpr float kWardedHoldMs = 80.0f;
inline constexpr float kWardedEndMs = 450.0f;
// Low health: the outermost band, all round, a slow beat.
inline constexpr float kLowShare = 0.30f;
inline constexpr float kLowLeast = 0.15f;
inline constexpr float kLowMost = 0.30f;
inline constexpr float kLowHz = 0.8f;
inline constexpr float kLowInner = 40.0f;
inline constexpr float kLowOuter = 60.0f;

enum class Kind : int { Seen, Spotted, Targeted, Arrow, Hit, Warded };
inline constexpr int kKinds = 6;

inline const char* KindName(Kind kind) {
    switch (kind) {
        case Kind::Seen: return "seen";
        case Kind::Spotted: return "spotted";
        case Kind::Targeted: return "targeted";
        case Kind::Arrow: return "arrow";
        case Kind::Warded: return "warded";
        default: return "hit";
    }
}

// The order kept when more than kLobes want the rim: hit, then targeted, then seen.
inline int Priority(Kind kind) {
    switch (kind) {
        case Kind::Hit:
        case Kind::Warded: return 3;
        case Kind::Targeted:
        case Kind::Arrow: return 2;
        default: return 1;
    }
}

inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float Clamp01(float v) { return Clamp(v, 0.0f, 1.0f); }
inline float Smooth(float t) {
    t = Clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}
inline void Mix(const float a[3], const float b[3], float t, float out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = a[i] + (b[i] - a[i]) * t;
}

// --- peripheral_cues.txt ----------------------------------------------------------------------

struct Settings {
    bool on = false;      // the cues run (logged; drawn unless `probe`)
    bool file = false;    // peripheral_cues.txt is there
    bool noFile = false;  // no_peripheral_cues.txt is there
    bool offWord = false; // "off"
    bool probe = false;   // logged only, nothing drawn
    bool seen = true;
    bool targeted = true;
    bool hit = true;
    bool low = true;
    float strength = 1.0f;
    float inner = kInner;
    float outer = kOuter;
    int unknown = 0;  // words not understood
};

inline bool Same(const Settings& a, const Settings& b) {
    return a.on == b.on && a.file == b.file && a.noFile == b.noFile && a.offWord == b.offWord &&
           a.probe == b.probe && a.seen == b.seen && a.targeted == b.targeted && a.hit == b.hit &&
           a.low == b.low && a.strength == b.strength && a.inner == b.inner && a.outer == b.outer &&
           a.unknown == b.unknown;
}

// What peripheral_cues.txt (`exists`, `text`) and no_peripheral_cues.txt (`noFile`) say.
inline Settings Parse(bool exists, const std::string& text, bool noFile) {
    Settings s;
    s.file = exists;
    s.noFile = noFile;
    if (exists) {
        const std::string lower = comfort::detail::Lower(text);
        size_t at = 0;
        float number = 0.0f;
        for (std::string word = comfort::detail::Word(lower, &at); !word.empty();
             word = comfort::detail::Word(lower, &at)) {
            if (word == "off") {
                s.offWord = true;
            } else if (word == "on") {
                // the default
            } else if (word == "probe") {
                s.probe = true;
            } else if (word == "seen" || word == "targeted" || word == "hit" || word == "low") {
                bool& flag = word == "seen" ? s.seen : word == "targeted" ? s.targeted
                                                      : word == "hit"    ? s.hit
                                                                         : s.low;
                size_t next = at;
                if (comfort::detail::Number(comfort::detail::Word(lower, &next), &number)) {
                    flag = number != 0.0f;
                    at = next;
                } else {
                    flag = true;  // the word alone brings it back
                }
            } else if (word == "strength" || word == "inner" || word == "outer") {
                size_t next = at;
                if (comfort::detail::Number(comfort::detail::Word(lower, &next), &number)) {
                    (word == "strength" ? s.strength : word == "inner" ? s.inner : s.outer) = number;
                    at = next;
                } else {
                    ++s.unknown;
                }
            } else {
                ++s.unknown;
            }
        }
    }
    s.strength = Clamp(std::isfinite(s.strength) ? s.strength : 1.0f, 0.0f, 1.0f);
    s.inner = Clamp(std::isfinite(s.inner) ? s.inner : kInner, kRingLowest, kRingHighest - 5.0f);
    s.outer = Clamp(std::isfinite(s.outer) ? s.outer : kOuter, s.inner + 5.0f, kRingHighest);
    s.on = exists && !noFile && !s.offWord && s.strength > 0.0f &&
           (s.seen || s.targeted || s.hit || s.low);
    return s;
}

inline bool KindWanted(const Settings& s, Kind kind) {
    switch (kind) {
        case Kind::Seen:
        case Kind::Spotted: return s.seen;
        case Kind::Targeted:
        case Kind::Arrow: return s.targeted;
        default: return s.hit;
    }
}

// --- Where on the rim (6.4) -----------------------------------------------------------------

// A direction on the rim of the view (x right, y up, unit length), and its share of the cue.
struct Way {
    float x = 0.0f;
    float y = -1.0f;
    float weight = 1.0f;
};

// The ways toward a source at (x right, y up, z forward) from the head: the shorter way to turn.
// In front, simply its direction across the view. Behind (z < 0): its height counts a third, and
// it is pushed to the side it is on (|x| at least 0.3 |z|), so "behind" never reads as "above";
// straight behind (|x| under 0.1 |z|) it is two half lobes, low left and low right. A source
// dead ahead (no direction across) is the bottom of the rim. Returns how many (0 if not finite).
inline int Ways(float x, float y, float z, Way out[2]) {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return 0;
    if (z < 0.0f) {
        const float behind = -z;
        y *= 0.3f;
        if (std::fabs(x) < 0.1f * behind) {
            const float s = 1.0f / std::sqrt(1.0f + 0.25f);
            out[0] = {-s, -0.5f * s, 0.5f};
            out[1] = {s, -0.5f * s, 0.5f};
            return 2;
        }
        if (std::fabs(x) < 0.3f * behind) x = std::copysign(0.3f * behind, x);
    }
    const float length = std::sqrt(x * x + y * y);
    if (!(length > 1e-4f)) {
        out[0] = {0.0f, -1.0f, 1.0f};
        return 1;
    }
    out[0] = {x / length, y / length, 1.0f};
    return 1;
}

// For the log: degrees to the right (negative left) and above (negative below) of straight ahead.
inline void Bearing(float x, float y, float z, float* rightDeg, float* upDeg) {
    *rightDeg = std::atan2(x, z) / kDeg;
    *upDeg = std::atan2(y, std::sqrt(x * x + z * z)) / kDeg;
}

// --- The amounts ------------------------------------------------------------------------------

// A course 0..1..0 over `ms`: up smoothly in `in`, held for `hold`, then smoothly down to 0 at
// `end`. 0 before 0 and from `end`.
inline float Envelope(float ms, float in, float hold, float end) {
    if (!(ms >= 0.0f) || !(ms < end)) return 0.0f;
    if (ms < in) return Smooth(ms / in);
    if (ms < in + hold) return 1.0f;
    return 1.0f - Smooth((ms - in - hold) / (end - in - hold));
}

inline float SeenAlpha(float meter) {
    if (!(meter >= kSeenLeast)) return 0.0f;
    return kSeenBase + kSeenGain * Clamp01(meter);
}

inline void SeenColour(float meter, float out[3]) {
    Mix(kWhite, kYellow, Clamp01((meter - kSeenWhiteAt) / (1.0f - kSeenWhiteAt)), out);
}

inline float ArrowAlpha(float eta) {
    if (!std::isfinite(eta)) return 0.0f;
    return kArrowAlpha * Clamp01(1.0f - eta / kArrowSeconds);
}

// The blood's strength for `damage` of `most` health, with `share` of it left after:
// clamp(4 x damage / most, 0.35, 1) x (1 + 0.5 x (1 - share)). 1 is a full lobe; up to 1.5 at
// the lowest health, which widens it (the alpha stays at kHitAlpha).
inline float BloodStrength(float damage, float most, float share) {
    if (!(most > 0.0f) || !(damage > 0.0f)) return 0.0f;
    return Clamp(4.0f * damage / most, 0.35f, 1.0f) * (1.0f + 0.5f * (1.0f - Clamp01(share)));
}

// The low-health beat (0 to kLowMost), `ms` a running clock: under kLowShare of the health, from
// kLowLeast to kLowMost as it falls, beating at kLowHz between 0.6 and 1 of that. 0 when dead (no
// health) or not low.
inline float LowAmount(float share, uint64_t ms) {
    if (!(share > 0.0f) || !(share < kLowShare)) return 0.0f;
    const float base = kLowLeast + (kLowMost - kLowLeast) * (1.0f - share / kLowShare);
    const float phase = static_cast<float>(ms % 100000u) * 0.001f * kLowHz * 6.2831853f;
    const float beat = 0.5f + 0.5f * std::cos(phase);
    return base * (0.6f + 0.4f * beat);
}

// --- The hit, from the health dropping (6.3) ---------------------------------------------------

struct HitEvent {
    bool started = false;  // a new hit: its blood starts now
    bool grew = false;     // more of the same hit's damage
    float damage = 0.0f;   // the hit's damage so far
    float strength = 0.0f; // BloodStrength now
    float share = 1.0f;    // the health left, 0 to 1
};

// The game's damage step can run for about 0.5 s with one hit, so the trigger is the health
// dropping, and drops within kHitJoinMs of a hit's start are that hit.
class HitTracker {
public:
    // Once a frame: the samurai's health and its most, `read` whether they could be read.
    HitEvent Update(bool read, float health, float most, uint64_t now) {
        HitEvent e;
        if (!read || !std::isfinite(health) || !std::isfinite(most) || !(most > 0.0f)) {
            known_ = false;
            return e;
        }
        e.share = Clamp01(health / most);
        if (!known_) {
            known_ = true;
            last_ = health;
            return e;
        }
        const float drop = last_ - health;
        last_ = health;
        if (!(drop > kHitLeastDrop)) return e;
        if (open_ && static_cast<float>(now - startAt_) <= kHitJoinMs) {
            damage_ += drop;
            e.grew = true;
        } else {
            open_ = true;
            startAt_ = now;
            damage_ = drop;
            e.started = true;
        }
        e.damage = damage_;
        e.strength = BloodStrength(damage_, most, e.share);
        return e;
    }
    void Forget() { known_ = false; open_ = false; }

private:
    bool known_ = false;
    float last_ = 0.0f;
    bool open_ = false;
    uint64_t startAt_ = 0;
    float damage_ = 0.0f;
};

// --- Lobes, and the merge (6.2) -----------------------------------------------------------------

struct Lobe {
    Kind kind = Kind::Seen;
    float x = 0.0f, y = -1.0f;  // unit direction on the rim
    float width = kSeenWidth;   // half width, degrees
    float amount = 0.0f;        // the alpha at its centre
    float colour[3] = {1.0f, 1.0f, 1.0f};
    float seed = 0.0f;          // the blood's splatter (> 0), 0 none
    float creep = 0.0f;         // degrees its ring has moved inward
};

struct Resolved {
    Lobe lobe[kLobes];
    int count = 0;
    int merged = 0;   // lobes folded into a nearby stronger one
    int dropped = 0;  // lobes left out (more than kLobes)
};

// Merges lobes within kMergeDeg (the stronger's colour, the larger amount), then keeps the
// strongest kLobes by priority (hit, targeted, seen) and amount.
inline Resolved Resolve(const Lobe* in, int n) {
    Resolved r;
    constexpr int kMost = 64;
    int order[kMost];
    int m = 0;
    for (int i = 0; i < n && m < kMost; ++i) {
        if (in[i].amount > 0.002f) order[m++] = i;
    }
    const auto before = [&](const Lobe& a, const Lobe& b) {
        const int pa = Priority(a.kind), pb = Priority(b.kind);
        return pa != pb ? pa > pb : a.amount > b.amount;
    };
    for (int i = 1; i < m; ++i) {  // insertion sort: a few lobes
        const int v = order[i];
        int j = i - 1;
        while (j >= 0 && before(in[v], in[order[j]])) {
            order[j + 1] = order[j];
            --j;
        }
        order[j + 1] = v;
    }
    const float close = std::cos(kMergeDeg * kDeg);
    for (int k = 0; k < m; ++k) {
        const Lobe& lobe = in[order[k]];
        bool folded = false;
        for (int j = 0; j < r.count && !folded; ++j) {
            Lobe& kept = r.lobe[j];
            if (kept.x * lobe.x + kept.y * lobe.y >= close) {
                kept.amount = std::fmax(kept.amount, lobe.amount);
                ++r.merged;
                folded = true;
            }
        }
        if (folded) continue;
        if (r.count < kLobes) {
            r.lobe[r.count++] = lobe;
        } else {
            ++r.dropped;
        }
    }
    return r;
}

// --- The sources over time ----------------------------------------------------------------------

// One frame's look at one source, from the head (cm): x right, y up, z forward.
struct Observation {
    Kind kind = Kind::Seen;  // Seen, Targeted, Arrow or Hit (Spotted comes from Seen)
    uint64_t key = 0;        // the person, the arrow, or the hit's number
    bool known = true;       // where it is is known
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float value = 0.0f;      // Seen: the meter; Arrow: s to land; Hit: BloodStrength
    bool edge = false;       // Targeted: an attack's start (a hit window opened); Hit: it started now
};

struct Stats {
    int started[kKinds] = {};
    int mostLobes = 0;
    int merged = 0;
    int dropped = 0;
};

// A seed for a hit's splatter, from its number: 1 to 10, different for each hit (kept small, so
// the shader's sines stay precise).
inline float SeedFor(uint64_t key) {
    const uint32_t h = static_cast<uint32_t>(key * 2654435761ull) >> 8;
    return 1.0f + static_cast<float>(h % 1000u) * 0.009f;
}

// The cues' sources, followed from frame to frame (the headset's thread).
class Engine {
public:
    static constexpr int kTracks = 24;

    // Takes one frame's look at a source. Returns what it started (`*started` true), for the log:
    // a seen glow (a new onlooker, or one filling again after his glow went), a spotted flash,
    // a targeted pulse, an arrow, a hit.
    Kind Observe(const Observation& o, uint64_t now, bool* started) {
        *started = false;
        Track* t = Find(o.kind == Kind::Spotted ? Kind::Seen : o.kind, o.key);
        const bool fresh = t == nullptr;
        if (fresh) {
            if ((o.kind == Kind::Hit || o.kind == Kind::Warded) && !o.edge) return o.kind;  // made by its start
            t = Free(now);
            *t = Track();
            t->used = true;
            t->kind = o.kind == Kind::Spotted ? Kind::Seen : o.kind;
            t->key = o.key;
            t->first = now;
            t->levelAt = now;
        }
        const uint64_t gap = fresh ? 0 : now - t->last;
        t->known = o.known;
        t->x = o.x;
        t->y = o.y;
        t->z = o.z;
        t->last = now;
        switch (t->kind) {
            case Kind::Seen: {
                const float was = t->value;
                t->value = o.value;
                if (t->spotted && o.value < 0.5f) t->spotted = false;  // drained, and filling again
                if (!t->spotted && o.value >= kSpottedAt) {
                    t->spotted = true;
                    t->spottedAt = now;
                    *started = true;
                    Count(Kind::Spotted);
                    return Kind::Spotted;
                }
                if (o.value >= kSeenLeast && !t->spotted &&
                    (fresh || t->released || was < kSeenLeast)) {
                    t->released = false;
                    *started = true;
                    Count(Kind::Seen);
                }
                t->released = false;
                return Kind::Seen;
            }
            case Kind::Targeted: {
                if (fresh || (!t->pulsing &&
                              (o.edge || static_cast<float>(gap) >= kTargetedRearmMs) &&
                              static_cast<float>(now - t->pulseEnd) >= kTargetedRearmMs)) {
                    t->pulsing = true;
                    t->pulseAt = now;
                    *started = true;
                    Count(Kind::Targeted);
                }
                return Kind::Targeted;
            }
            case Kind::Arrow: {
                t->value = o.value;
                if (fresh) {
                    *started = true;
                    Count(Kind::Arrow);
                }
                return Kind::Arrow;
            }
            case Kind::Warded: {
                if (o.edge && fresh) {
                    *started = true;
                    Count(Kind::Warded);
                }
                return Kind::Warded;
            }
            default: {  // Hit
                t->value = o.value;
                if (o.edge && fresh) {
                    t->seed = SeedFor(o.key);
                    *started = true;
                    Count(Kind::Hit);
                }
                return Kind::Hit;
            }
        }
    }

    // Every lobe now, before the merge (into `out`, up to `most`), with the settings' kinds and
    // strength. Ages the sources out.
    int Lobes(uint64_t now, const Settings& s, Lobe* out, int most) {
        int n = 0;
        const auto add = [&](const Track& t, Kind kind, float amount, float width,
                             const float colour[3], float seed, float creep) {
            if (!(amount > 0.002f) || !KindWanted(s, kind)) return;
            Way ways[2];
            int count = 0;
            if (t.known) {
                count = Ways(t.x, t.y, t.z, ways);
            } else {  // no direction (no attacker read): both sides, a little less
                ways[0] = {-1.0f, 0.0f, 0.7f};
                ways[1] = {1.0f, 0.0f, 0.7f};
                count = 2;
            }
            for (int i = 0; i < count && n < most; ++i) {
                Lobe& lobe = out[n++];
                lobe.kind = kind;
                lobe.x = ways[i].x;
                lobe.y = ways[i].y;
                lobe.width = width;
                lobe.amount = std::fmin(kMostAlpha, amount * ways[i].weight * s.strength);
                for (int c = 0; c < 3; ++c) lobe.colour[c] = colour[c];
                lobe.seed = seed;
                lobe.creep = creep;
            }
        };
        for (Track& t : tracks_) {
            if (!t.used) continue;
            const float since = static_cast<float>(now - t.last);
            switch (t.kind) {
                case Kind::Seen: {
                    const float dt = static_cast<float>(now - t.levelAt);
                    t.levelAt = now;
                    if (since <= kSeenHoldMs) {
                        const float target = t.spotted ? 0.0f : SeenAlpha(t.value);
                        t.level += (target - t.level) * (1.0f - std::exp(-dt / kSeenFollowMs));
                    } else {
                        if (!t.released) {  // the fade out runs from the hold's end
                            t.released = true;
                            t.outFrom = t.level;
                            t.releasedAt = t.last + static_cast<uint64_t>(kSeenHoldMs);
                        }
                        t.level = t.outFrom *
                                  (1.0f - Clamp01(static_cast<float>(now - t.releasedAt) / kSeenOutMs));
                    }
                    float colour[3];
                    SeenColour(t.value, colour);
                    add(t, Kind::Seen, t.level, kSeenWidth, colour, 0.0f, 0.0f);
                    const float spottedMs = static_cast<float>(now - t.spottedAt);
                    const bool flashing = t.spottedAt != 0 && spottedMs < kSpottedEndMs;
                    if (flashing) {
                        float flash[3];
                        Mix(kYellow, kOrange, Smooth(spottedMs / (kSpottedInMs + kSpottedHoldMs)), flash);
                        add(t, Kind::Spotted,
                            kSpottedAlpha *
                                Envelope(spottedMs, kSpottedInMs, kSpottedHoldMs, kSpottedEndMs),
                            kSeenWidth, flash, 0.0f, 0.0f);
                    }
                    if (t.released && t.level <= 0.0f && !flashing) t.used = false;
                    break;
                }
                case Kind::Targeted: {
                    float amount = 0.0f;
                    if (t.pulsing) {
                        const float age = static_cast<float>(now - t.pulseAt);
                        const float up = kTargetedAlpha * Smooth(age / kTargetedInMs);
                        if (since <= kTargetedStillMs && age <= kTargetedMostMs) {
                            amount = up;
                        } else {
                            t.pulsing = false;
                            t.pulseEnd = now;
                            t.outFrom = up;
                            amount = up;
                        }
                    } else {
                        amount = t.outFrom *
                                 (1.0f - Clamp01(static_cast<float>(now - t.pulseEnd) / kTargetedOutMs));
                        if (static_cast<float>(now - t.pulseEnd) >= kTargetedOutMs &&
                            since >= kTargetedRearmMs) {
                            t.used = false;
                        }
                    }
                    add(t, Kind::Targeted, amount, kTargetedWidth, kOrange, 0.0f, 0.0f);
                    break;
                }
                case Kind::Arrow: {
                    float amount = 0.0f;
                    if (since <= kArrowStillMs) {
                        amount = ArrowAlpha(t.value);
                        t.outFrom = amount;
                    } else {
                        amount = t.outFrom * (1.0f - Clamp01((since - kArrowStillMs) / kArrowOutMs));
                        if (since >= kArrowStillMs + kArrowOutMs) t.used = false;
                    }
                    add(t, Kind::Arrow, amount, kArrowWidth, kOrange, 0.0f, 0.0f);
                    break;
                }
                case Kind::Warded: {
                    const float age = static_cast<float>(now - t.first);
                    if (!(age < kWardedEndMs)) {
                        t.used = false;
                        break;
                    }
                    add(t, Kind::Warded, kWardedAlpha * Envelope(age, kWardedInMs, kWardedHoldMs, kWardedEndMs),
                        kWardedWidth, kWarded, 0.0f, 0.0f);
                    break;
                }
                default: {  // Hit
                    const float age = static_cast<float>(now - t.first);
                    if (!(age < kHitEndMs)) {
                        t.used = false;
                        break;
                    }
                    const float strength = std::fmax(t.value, 0.0f);
                    const float fading = kHitInMs + kHitHoldMs;
                    const float creep =
                        age > fading ? kHitCreepDeg * (age - fading) / (kHitEndMs - fading) : 0.0f;
                    add(t, Kind::Hit,
                        kHitAlpha * std::fmin(strength, 1.0f) *
                            Envelope(age, kHitInMs, kHitHoldMs, kHitEndMs),
                        kHitWidth * (1.0f + 0.33f * std::fmax(strength - 1.0f, 0.0f)), kBlood,
                        t.seed, creep);
                    break;
                }
            }
        }
        return n;
    }

    // The merge's counts, for the 10 s line.
    void NoteResolved(const Resolved& r) {
        stats_.mostLobes = r.count > stats_.mostLobes ? r.count : stats_.mostLobes;
        stats_.merged += r.merged;
        stats_.dropped += r.dropped;
    }
    Stats TakeStats() {
        const Stats s = stats_;
        stats_ = Stats();
        return s;
    }
    int Active() const {
        int n = 0;
        for (const Track& t : tracks_) n += t.used ? 1 : 0;
        return n;
    }
    void Reset() {
        for (Track& t : tracks_) t = Track();
    }

private:
    struct Track {
        bool used = false;
        Kind kind = Kind::Seen;
        uint64_t key = 0;
        bool known = true;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        uint64_t first = 0, last = 0;  // ms
        float value = 0.0f;
        // Seen
        float level = 0.0f;
        uint64_t levelAt = 0;
        bool released = false;
        uint64_t releasedAt = 0;
        bool spotted = false;
        uint64_t spottedAt = 0;
        // Targeted
        bool pulsing = false;
        uint64_t pulseAt = 0;
        uint64_t pulseEnd = 0;
        // Seen, targeted and arrows: the amount when the fade out began
        float outFrom = 0.0f;
        // Hit
        float seed = 0.0f;
    };

    Track* Find(Kind kind, uint64_t key) {
        for (Track& t : tracks_) {
            if (t.used && t.kind == kind && t.key == key) return &t;
        }
        return nullptr;
    }
    // A free track, or the one seen longest ago.
    Track* Free(uint64_t now) {
        Track* oldest = &tracks_[0];
        for (Track& t : tracks_) {
            if (!t.used) return &t;
            if (now - t.last > now - oldest->last) oldest = &t;
        }
        return oldest;
    }
    void Count(Kind kind) { ++stats_.started[static_cast<int>(kind)]; }

    Track tracks_[kTracks];
    Stats stats_;
};

// --- Into the vignette's shape --------------------------------------------------------------------

// The cues over a shape (render/Vignette.cpp passes them to the shader): the lobes on their ring,
// and the low-health band at `low`. Nothing more is drawn when all of it is 0.
inline comfort::Shape Apply(comfort::Shape shape, const Resolved& r, float low, const Settings& s) {
    shape.cueInnerTan = std::tan(s.inner * kDeg);
    shape.cueOuterTan = std::tan(s.outer * kDeg);
    shape.lowInnerTan = std::tan(kLowInner * kDeg);
    shape.lowOuterTan = std::tan(kLowOuter * kDeg);
    shape.low = Clamp01(low * s.strength);
    bool any = shape.low > 0.002f;
    for (int i = 0; i < kLobes; ++i) {
        float* c = shape.cue[i];
        for (int k = 0; k < 8; ++k) c[k] = 0.0f;
        shape.cueInset[i] = 0.0f;
        if (i >= r.count) continue;
        const Lobe& lobe = r.lobe[i];
        c[0] = lobe.x;
        c[1] = lobe.y;
        c[2] = std::cos(Clamp(lobe.width, 1.0f, 179.0f) * kDeg);
        c[3] = Clamp(lobe.amount, 0.0f, kMostAlpha);
        c[4] = lobe.colour[0];
        c[5] = lobe.colour[1];
        c[6] = lobe.colour[2];
        c[7] = lobe.seed;
        const float inner = Clamp(s.inner - lobe.creep, 1.0f, s.inner);
        shape.cueInset[i] = shape.cueInnerTan - std::tan(inner * kDeg);
        any = any || c[3] > 0.002f;
    }
    if (any) shape.draw = true;
    return shape;
}

// --- The shader, on the CPU (shaders/vignette.hlsl), for the self-test and the previews --------

// The splatter's noise (0 to 1) at the direction `dx, dy` (unit) and tangent radius `r`: two
// octaves of sines with whole multiples of the angle, so it has no seam.
inline float Noise(float dx, float dy, float r, float seed) {
    const float a = std::atan2(dy, dx);
    const float n1 = std::sin(a * 7.0f + seed * 1.7f) * std::sin(r * 9.0f + a * 3.0f + seed * 2.3f);
    const float n2 = std::sin(a * 19.0f + r * 17.0f + seed * 3.1f) * std::sin(r * 23.0f - a * 5.0f + seed * 0.7f);
    return Clamp01(0.5f + 0.35f * n1 + 0.15f * n2);
}

inline float SmoothStep(float a, float b, float x) { return Smooth((x - a) / (b - a)); }

// One lobe at a point: its alpha, and its colour in `rgb`.
inline float LobeAt(const comfort::Shape& shape, int i, float dx, float dy, float r, float rgb[3]) {
    const float* c = shape.cue[i];
    const float ins = shape.cueInset[i];
    const float ring = SmoothStep(shape.cueInnerTan - ins,
                                  std::fmax(shape.cueOuterTan - ins, shape.cueInnerTan - ins + 1e-4f), r);
    const float along = SmoothStep(c[2], 1.0f, dx * c[0] + dy * c[1]);
    const float n = Noise(dx, dy, r, c[7]);
    const float blood = c[7] >= 0.001f ? 1.0f : 0.0f;
    const float patch = 1.0f + (0.15f + 0.85f * SmoothStep(0.4f, 0.6f, n) - 1.0f) * blood;
    const float shade = 1.0f + (0.55f + 0.45f * n - 1.0f) * blood;
    for (int k = 0; k < 3; ++k) rgb[k] = c[4 + k] * shade;
    return Clamp01(ring * along * c[3] * patch);
}

// What the vignette's pass draws at a point of the view whose tangents from straight ahead are
// (x, y): its colour (not premultiplied) and alpha, blended over the image by the alpha. The
// comfort vignette and the sting (as comfort::DarknessAt), then the cues over them.
inline void Draw(const comfort::Shape& shape, float x, float y, float rgb[3], float* alpha) {
    const float r = std::sqrt(x * x + y * y);
    const float span = std::fmax(shape.outerTan - shape.innerTan, 1e-4f);
    const float ring = Smooth((r - shape.innerTan) / span);
    const float dark = Clamp01(std::fmax(ring, shape.fade));
    const float s = comfort::StingAt(shape, x, y);
    const float a0 = 1.0f - (1.0f - dark) * (1.0f - s);
    float premult[3];
    for (int k = 0; k < 3; ++k) premult[k] = shape.tint[k] * s * (1.0f - dark);
    const float dx = x / std::fmax(r, 1e-4f), dy = y / std::fmax(r, 1e-4f);
    float sum = 0.0f, keep = 1.0f, colour[3] = {0.0f, 0.0f, 0.0f};
    for (int i = 0; i < kLobes; ++i) {
        float c[3];
        const float a = LobeAt(shape, i, dx, dy, r, c);
        sum += a;
        keep *= 1.0f - a;
        for (int k = 0; k < 3; ++k) colour[k] += c[k] * a;
    }
    const float low = SmoothStep(shape.lowInnerTan, std::fmax(shape.lowOuterTan, shape.lowInnerTan + 1e-4f), r) *
                      shape.low;
    sum += low;
    keep *= 1.0f - low;
    for (int k = 0; k < 3; ++k) colour[k] += kLowColour[k] * low;
    const float cueAlpha = 1.0f - keep;
    const float out = 1.0f - (1.0f - a0) * (1.0f - cueAlpha);
    for (int k = 0; k < 3; ++k) {
        const float cue = colour[k] / std::fmax(sum, 1e-4f);
        rgb[k] = (premult[k] * (1.0f - cueAlpha) + cue * cueAlpha) / std::fmax(out, 1e-4f);
    }
    *alpha = out;
}

}  // namespace tsv::cues
