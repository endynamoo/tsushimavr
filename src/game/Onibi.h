#pragma once

// Onibi 鬼火, demon fire (docs/JUTSU-TREE.md 2.3, the Elements school; the owner 2026-12-16: "We
// need the basics like ... fireball", "Jutsus should always get sounds so it's more immersive").
//
// "A ball of ghost fire burns in your hand. Throw it." After the cast the fire burns over the open
// palm that made the last sign (the right with two hands) for `hold` s of the world's time. A throw
// sends it: the grip closed on it and let go at `throw` m/s or more, or an open-hand flick forward
// at `flick` m/s or more (Hold below; the hand's speed and way decide, as the kunai's). It leaves
// along the throw and bends into the nearest enemy within `range` and `cone` of it (KunaiArc.h's
// arc, `assist` 1). It flies on the game's own fire ammo where one is loaded (Carrier:
// ThrowingDaggerFire, else FireArrow, else FireBomb: the target burns), else as the mod's own
// (ArtFlightGame.h: drawn by the mod, stopped by walls, `damage` strikes by the mod's spell hit; no
// burning). Not thrown in `hold` s, it goes out (nothing back).
//
//   two hands   a bigger ball (x1.5), and its end bursts: the game's FireBomb there (an area burn),
//               or, not loaded, the mod's own hit on every enemy within kBurstReachCm
//   II  Hoka    every throw bursts
//   III Mitsu-bi three wisps in a fan, each to its own enemy: NOT BUILT (logged; one wisp)
//
// Its look is the mod's own fire (render/FlameMath.h, a "ball" of tongues, blue-white at the heart
// and green-yellow at the tips), drawn after frame generation in each eye (FgOverlayHold.h holds
// it over made frames). Its sounds are synthesized (JutsuSynth.h: the roar as it catches, the
// crackle while it burns, the whoosh of the throw, the burst). Its Ki is ki.txt's `cost onibi`.
//
// onibi.txt (the game folder, read live; empty or missing words: the defaults):
//   off                 the art does nothing (a cast is refused with a line)
//   hold <s>            2 to 60 (10): how long it burns in the hand
//   speed <m/s>         5 to 80 (22): its flight
//   range <m>           3 to 60 (25); cone <deg> 5 to 180 (60, from the throw's line)
//   assist <0..1>       (1): how surely it ends in its enemy
//   throw <m/s>         0.5 to 10 (2): the grip's let-go that throws
//   flick <m/s>         0 (no flick) or 1 to 15 (3.2): the open hand's flick that throws
//   size <x>            0.25 to 4 (1): the ball's size
//   palm <cm>           0 to 30 (9): how far out of the palm it burns
//   damage <strikes>    0.1 to 5 (1): the mod's own hit, in strikes of the enemy's hits to kill
//   carrier auto|own    own: never the game's ammo, always the mod's own (a test)
//   rank <1..3>         (1) the upgrade until the tree sets it
//
// Pure: no game or Windows code (tests/onibi_selftest.cpp). OnibiGame.cpp is the game side.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/ArtHelp.h"
#include "render/FlameMath.h"

namespace tsv::onibi {

inline constexpr const char* kName = "onibi";
inline constexpr float kPi = 3.14159265f;

struct Config {
    bool on = true;
    float holdS = 10.0f;
    float speed = 2200.0f;   // cm/s
    float rangeCm = 2500.0f;
    float coneDeg = 60.0f;
    float assist = 1.0f;
    float throwSpeed = 2.0f;  // m/s
    float flickSpeed = 3.2f;  // m/s, 0 none
    float size = 1.0f;
    float palmCm = 9.0f;
    float strikes = 1.0f;     // the mod's own hit
    bool own = false;         // carrier own
    int rank = 1;
    int badLines = 0;
    std::string firstBad;
};

inline std::vector<std::string> Words(const std::string& line) {
    std::vector<std::string> w;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) ++i;
        const size_t start = i;
        while (i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != '\r') ++i;
        if (i > start) w.push_back(line.substr(start, i - start));
    }
    return w;
}

inline bool Number(const std::string& word, float lo, float hi, float* out) {
    char* end = nullptr;
    const float v = std::strtof(word.c_str(), &end);
    if (end == word.c_str() || *end != '\0' || !(v >= lo) || !(v <= hi)) return false;
    *out = v;
    return true;
}

// onibi.txt's text (empty: the defaults). `on` alone is fine (the shipped file may say it).
inline Config Parse(const std::string& text) {
    Config c;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const std::vector<std::string> w = Words(line);
        for (size_t i = 0; i < w.size();) {
            bool ok = false;
            float v = 0.0f;
            const bool more = i + 1 < w.size();
            if (w[i] == "on") {
                c.on = true;
                ok = true;
                i += 1;
            } else if (w[i] == "off") {
                c.on = false;
                ok = true;
                i += 1;
            } else if (more) {
                const std::string& k = w[i];
                const std::string& n = w[i + 1];
                if (k == "hold") ok = Number(n, 2.0f, 60.0f, &c.holdS);
                else if (k == "speed" && (ok = Number(n, 5.0f, 80.0f, &v))) c.speed = v * 100.0f;
                else if (k == "range" && (ok = Number(n, 3.0f, 60.0f, &v))) c.rangeCm = v * 100.0f;
                else if (k == "cone") ok = Number(n, 5.0f, 180.0f, &c.coneDeg);
                else if (k == "assist") ok = Number(n, 0.0f, 1.0f, &c.assist);
                else if (k == "throw") ok = Number(n, 0.5f, 10.0f, &c.throwSpeed);
                else if (k == "flick") ok = Number(n, 1.0f, 15.0f, &c.flickSpeed) || Number(n, 0.0f, 0.0f, &c.flickSpeed);
                else if (k == "size") ok = Number(n, 0.25f, 4.0f, &c.size);
                else if (k == "palm") ok = Number(n, 0.0f, 30.0f, &c.palmCm);
                else if (k == "damage") ok = Number(n, 0.1f, 5.0f, &c.strikes);
                else if (k == "carrier" && (ok = n == "auto" || n == "own")) c.own = n == "own";
                else if (k == "rank" && (ok = Number(n, 1.0f, 3.0f, &v))) c.rank = arthelp::ClampRank(static_cast<int>(v));
                i += 2;
            } else {
                i += 1;
            }
            if (!ok && c.badLines++ == 0) c.firstBad = line;
            if (!ok) break;  // one bad word: the rest of its line is not read
        }
    }
    return c;
}

// --- The cast's numbers -------------------------------------------------------------------------

struct Numbers {
    float size = 1.0f;       // the ball (x1.5 with two hands)
    bool burst = false;      // its end bursts (the game's FireBomb): two hands, or II
    bool wispsAsked = false; // III's three: not built (logged; one)
};

inline constexpr float kEmpoweredSize = 1.5f;

inline Numbers NumbersFor(const Config& c, bool empowered) {
    Numbers n;
    n.size = c.size * (empowered ? kEmpoweredSize : 1.0f);
    const int rank = arthelp::ClampRank(c.rank);
    n.burst = empowered || rank >= 2;
    n.wispsAsked = rank >= 3;
    return n;
}

// --- The carrier: the game's own fire ammo ------------------------------------------------------
// ArtFlightGame.h Loaded: 1 loaded, 0 not, -1 not known. The fire kunai first (its hit
// burns one enemy), then the fire arrow (loaded with the bow), then the fire bomb (an area).

inline constexpr int kAmmoFireArrow = 1;
inline constexpr int kAmmoFireBomb = 11;
inline constexpr int kAmmoDaggerFire = 30;
inline constexpr int kCarriers[] = {kAmmoDaggerFire, kAmmoFireArrow, kAmmoFireBomb};
inline constexpr int kCarrierCount = 3;

// The first carrier loaded, else the first not known (the spawn may still make it), else -1 (the
// mod's own). `loaded(ammo)` gives Loaded's answer.
template <typename Loaded>
int Carrier(Loaded&& loaded) {
    int unknown = -1;
    for (int ammo : kCarriers) {
        const int state = loaded(ammo);
        if (state > 0) return ammo;
        if (state < 0 && unknown < 0) unknown = ammo;
    }
    return unknown;
}

// --- The hand that holds the fire (the throw) ---------------------------------------------------
// Room space (OpenXR stage, metres, Y up), as xr::HandPose gives it: the player's own hand, so the
// onryō's walk or turn is never a throw.

inline constexpr float kArmS = 0.3f;          // s after the cast before a throw counts (the hands leave the seal)
inline constexpr float kSpanS = 0.03f;        // s between the two samples of a speed
inline constexpr float kSpanMostS = 0.15f;    // older than this: no speed (the hand was lost)
inline constexpr float kPeakWindowS = 0.25f;  // a peak older than this is forgotten
inline constexpr float kReleaseShare = 0.6f;  // a flick has let go once the hand slows under this share of its peak
inline constexpr float kFlickForward = 0.3f;  // a flick goes forward: its line's share along the head's forward
inline constexpr float kGripForward = -0.2f;  // a grip throw may go a little back of sideways, not behind
inline constexpr float kLostSpeed = 14.0f;    // m/s from one sample to the next: the tracking jumped, no hand
inline constexpr float kGripHeldS = 0.08f;    // the grip closed at least this long before its let-go throws

struct HoldIn {
    double t = 0.0;            // s, the player's own time (never slowed)
    float burn = 0.0f;         // s of the world's time since the last update (ArtHelp.h WorldStep)
    bool valid = false;        // the hand's pose is known, and a throw may count (no menu, no seal)
    float hand[3] = {};        // room, m
    bool grip = false;         // the grip is held
    float headForward[3] = {0.0f, 0.0f, -1.0f};  // room, unit (the head's forward)
};

enum class Throw : uint8_t { None, Grip, Flick };
inline const char* ThrowName(Throw t) {
    return t == Throw::Grip ? "the grip let go" : t == Throw::Flick ? "an open-hand flick" : "none";
}

struct HoldOut {
    Throw thrown = Throw::None;
    float dir[3] = {};       // room, unit
    float speed = 0.0f;      // m/s, the peak's
    bool expired = false;    // `hold` s went by: it went out
    bool gripSlow = false;   // the grip let go under `throw` m/s (it stays in the hand)
    float slowSpeed = 0.0f;
};

inline float Len3(const float a[3]) { return std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }

class Hold {
public:
    static constexpr int kSamples = 16;

    void Start(int side, double t) {
        *this = Hold();
        held_ = true;
        side_ = side == 0 ? 0 : 1;
        start_ = t;
    }
    void Stop() { held_ = false; }
    bool held() const { return held_; }
    int side() const { return side_; }
    double start() const { return start_; }
    float age() const { return age_; }  // s it has burned, the world's

    HoldOut Update(const HoldIn& in, const Config& c) {
        HoldOut out;
        if (!held_) return out;
        age_ += in.burn > 0.0f ? in.burn : 0.0f;
        if (age_ >= c.holdS) {
            held_ = false;
            out.expired = true;
            return out;
        }
        if (!in.valid || !std::isfinite(in.hand[0] + in.hand[1] + in.hand[2])) {
            Forget();
            gripReady_ = !in.grip;
            return out;
        }
        if (count_ > 0 && in.t > At(0).t) {
            const float d[3] = {in.hand[0] - At(0).p[0], in.hand[1] - At(0).p[1], in.hand[2] - At(0).p[2]};
            if (Len3(d) > kLostSpeed * static_cast<float>(in.t - At(0).t)) Forget();  // never a throw from a jump
        }
        Add(in.t, in.hand);
        float v[3] = {};
        const float speed = Velocity(v);
        if (in.t - start_ < kArmS) {
            gripReady_ = !in.grip;  // a fist kept from the seal must open first
            gripWas_ = false;
            peak_ = 0.0f;
            return out;
        }
        if (speed > 0.0f && (speed >= peak_ || in.t - peakT_ > kPeakWindowS)) {
            peak_ = speed;
            peakT_ = in.t;
            for (int k = 0; k < 3; ++k) peakDir_[k] = v[k] / speed;
        } else if (in.t - peakT_ > kPeakWindowS) {
            peak_ = 0.0f;
        }
        float head[3] = {in.headForward[0], in.headForward[1], in.headForward[2]};
        const float hl = Len3(head);
        if (hl > 1.0e-4f) {
            for (float& h : head) h /= hl;
        } else {
            head[0] = 0.0f, head[1] = 0.0f, head[2] = -1.0f;
        }
        const float forward = peakDir_[0] * head[0] + peakDir_[1] * head[1] + peakDir_[2] * head[2];
        if (!in.grip) gripReady_ = true;
        const bool gripNow = in.grip && gripReady_;
        if (gripNow) gripHeldS_ = gripWas_ ? gripHeldS_ + static_cast<float>(in.t - lastT_) : 0.0f;
        if (gripWas_ && !gripNow && gripHeldS_ >= kGripHeldS) {
            if (peak_ >= c.throwSpeed && forward >= kGripForward) {
                Thrown(Throw::Grip, &out);
            } else {
                out.gripSlow = true;
                out.slowSpeed = peak_;
            }
        } else if (!gripNow && !in.grip && c.flickSpeed > 0.0f && peak_ >= c.flickSpeed && forward >= kFlickForward &&
                   speed <= kReleaseShare * peak_) {
            Thrown(Throw::Flick, &out);
        }
        gripWas_ = gripNow;
        lastT_ = in.t;
        return out;
    }

    // The hand's speed now (m/s) and its velocity, from the newest sample and the newest at least
    // kSpanS older (0 when none within kSpanMostS).
    float Velocity(float v[3]) const {
        v[0] = v[1] = v[2] = 0.0f;
        if (count_ < 2) return 0.0f;
        const Sample& n = At(0);
        for (int i = 1; i < count_; ++i) {
            const Sample& o = At(i);
            const double dt = n.t - o.t;
            if (dt < kSpanS) continue;
            if (dt > kSpanMostS) return 0.0f;
            for (int k = 0; k < 3; ++k) v[k] = static_cast<float>((n.p[k] - o.p[k]) / dt);
            return Len3(v);
        }
        return 0.0f;
    }

private:
    struct Sample {
        double t = 0.0;
        float p[3] = {};
    };
    void Forget() {
        count_ = 0;
        peak_ = 0.0f;
        gripWas_ = false;
        gripHeldS_ = 0.0f;
    }
    void Add(double t, const float p[3]) {
        if (count_ > 0 && !(t > At(0).t)) return;  // a repeat
        head_ = (head_ + 1) % kSamples;
        s_[head_].t = t;
        for (int k = 0; k < 3; ++k) s_[head_].p[k] = p[k];
        if (count_ < kSamples) ++count_;
    }
    const Sample& At(int i) const { return s_[(head_ - i + kSamples * 2) % kSamples]; }
    void Thrown(Throw how, HoldOut* out) {
        out->thrown = how;
        out->speed = peak_;
        for (int k = 0; k < 3; ++k) out->dir[k] = peakDir_[k];
        held_ = false;
    }

    bool held_ = false;
    int side_ = 1;
    double start_ = 0.0;
    float age_ = 0.0f;
    double lastT_ = 0.0;
    Sample s_[kSamples];
    int head_ = 0;
    int count_ = 0;
    float peak_ = 0.0f;
    double peakT_ = 0.0;
    float peakDir_[3] = {0.0f, 0.0f, -1.0f};
    bool gripReady_ = false;
    bool gripWas_ = false;
    float gripHeldS_ = 0.0f;
};

// The head's forward in the room from its turn (OpenXR: -Z forward), for HoldIn.
inline void ForwardOf(const float q[4], float out[3]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    // The rotated -Z.
    out[0] = -(2.0f * (x * z + w * y));
    out[1] = -(2.0f * (y * z - w * x));
    out[2] = -(1.0f - 2.0f * (x * x + y * y));
}

// Out of hand `side`'s open palm in the room, from the grip pose's turn (OpenXR: the grip pose's +X
// goes out of the left palm and into the right one).
inline void PalmOut(int side, const float q[4], float out[3]) {
    const float s = side == 0 ? 1.0f : -1.0f;
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    out[0] = s * (1.0f - 2.0f * (y * y + z * z));
    out[1] = s * 2.0f * (x * y + w * z);
    out[2] = s * 2.0f * (x * z - w * y);
}

// --- Its burst -------------------------------------------------------------------------------------
// The mod's own, where the game's FireBomb is not loaded: every enemy whose chest is within
// kBurstReachCm of it (no wall between) takes kBurstShare of the ball's strikes.
inline constexpr float kBurstReachCm = 250.0f;
inline constexpr float kBurstShare = 0.5f;

// --- Its look: a ball of tongues (render/FlameMath.h) -------------------------------------------

inline constexpr int kBallTongues = 8;
inline constexpr int kTrailTongues = 3;
inline constexpr float kBallRadius = 3.5f;    // cm, the ring the tongues' feet sit on
inline constexpr float kBallHeight = 13.0f;   // cm, how high a tongue rises
inline constexpr float kBallTongue = 3.2f;    // cm, a tongue's half width
inline constexpr float kBallCore = 3.0f;      // cm, the heart's glow
inline constexpr float kBallSpin = 2.2f;      // rad/s
inline constexpr float kIgniteS = 0.25f;      // the ball grows in the hand
inline constexpr float kFadeS = 1.0f;         // the last second in the hand it dies down
inline constexpr float kBurstS = 0.8f;        // a burst's flare
inline constexpr int kBurstTongues = 12;
inline constexpr float kBurstFromCm = 25.0f;
inline constexpr float kBurstGrowCm = 140.0f;  // over kBurstS
inline constexpr float kBurstHeight = 70.0f;

// The ramp (FlameMath.h Ramp): blue-white at the heart, green-yellow at the tips (onibi: ghost lights).
inline constexpr float kRamp[3][3] = {{0.25f, 0.35f, 0.75f}, {0.10f, 0.35f, 0.45f}, {0.55f, 0.85f, 0.20f}};

// The ball round `center` (its middle, cm) at `size`, its strength `s` (0 .. 1), spun by `t` s, into
// `out` (room for kBallTongues). Returns how many.
inline int BallTongues(const float center[3], float size, float s, float t, flame::Tongue* out) {
    if (!(s > 0.0f) || !std::isfinite(center[0] + center[1] + center[2] + t)) return 0;
    size = flame::Clamp(size, flame::kSizeLeast, flame::kSizeMost);
    s = s > 1.0f ? 1.0f : s;
    const float r = kBallRadius * size;
    const float h = kBallHeight * size;
    for (int i = 0; i < kBallTongues; ++i) {
        const float a = kBallSpin * t + 2.0f * kPi * static_cast<float>(i) / kBallTongues;
        flame::Tongue& g = out[i];
        const float tall = 0.8f + 0.25f * std::sin(1.7f * t + 1.3f * static_cast<float>(i));
        g.at[0] = center[0] + r * std::cos(a);
        g.at[1] = center[1] + r * std::sin(a);
        g.at[2] = center[2] - 0.45f * h;
        g.height = h * tall * (0.4f + 0.6f * s);
        g.radius = kBallTongue * size;
        g.bright = 0.9f * s;
        g.seed = 0.31f + 0.618034f * static_cast<float>(i);
        g.seed -= std::floor(g.seed);
        g.along = static_cast<float>(i) / kBallTongues;
        g.ember = g.bright;
    }
    return kBallTongues;
}

// A short trail behind a ball in flight: up to kTrailTongues at its last places (`trail`, newest
// first), each smaller and dimmer.
inline int TrailTongues(const float (*trail)[3], int count, float size, flame::Tongue* out) {
    int n = 0;
    for (int i = 0; i < count && i < kTrailTongues; ++i) {
        if (!std::isfinite(trail[i][0] + trail[i][1] + trail[i][2])) continue;
        const float k = 1.0f - 0.25f * static_cast<float>(i + 1);
        flame::Tongue& g = out[n++];
        for (int j = 0; j < 3; ++j) g.at[j] = trail[i][j];
        g.at[2] -= 0.3f * kBallHeight * size * k;
        g.height = kBallHeight * size * 0.8f * k;
        g.radius = kBallTongue * size * k;
        g.bright = 0.6f * k;
        g.seed = 0.77f + 0.381966f * static_cast<float>(i);
        g.seed -= std::floor(g.seed);
        g.along = 0.5f;
        g.ember = g.bright;
    }
    return n;
}

// How strong the ball in the hand is after burning `since` s of `hold` (the world's): it grows over kIgniteS
// and dies down over the last kFadeS.
inline float HeldStrength(float since, float hold) {
    if (!(since >= 0.0f) || !(hold > 0.0f) || since >= hold) return 0.0f;
    float s = kIgniteS > 0.0f ? since / kIgniteS : 1.0f;
    s = s > 1.0f ? 1.0f : s;
    const float left = hold - since;
    if (left < kFadeS) s *= left / kFadeS;
    return s;
}

// A burst at `at` (cm), `since` s after it: a ring of tongues spreading and dying. Returns how many.
inline int BurstTongues(const float at[3], float since, float size, flame::Tongue* out) {
    if (!(since >= 0.0f) || since >= kBurstS || !std::isfinite(at[0] + at[1] + at[2])) return 0;
    size = flame::Clamp(size, flame::kSizeLeast, flame::kSizeMost);
    const float k = since / kBurstS;              // 0 .. 1
    const float ring = (kBurstFromCm + kBurstGrowCm * std::sqrt(k)) * size;
    const float life = 1.0f - k;
    for (int i = 0; i < kBurstTongues; ++i) {
        const float a = 2.0f * kPi * static_cast<float>(i) / kBurstTongues + 0.4f * k;
        flame::Tongue& g = out[i];
        g.at[0] = at[0] + ring * std::cos(a);
        g.at[1] = at[1] + ring * std::sin(a);
        g.at[2] = at[2];
        g.height = kBurstHeight * size * (0.35f + 0.65f * life);
        g.radius = 9.0f * size * (0.6f + 0.4f * life);
        g.bright = 1.2f * life * life;
        g.seed = 0.13f + 0.618034f * static_cast<float>(i);
        g.seed -= std::floor(g.seed);
        g.along = static_cast<float>(i) / kBurstTongues;
        g.ember = 0.8f * life;
    }
    return kBurstTongues;
}

}  // namespace tsv::onibi
