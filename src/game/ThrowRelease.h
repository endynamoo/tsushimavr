#pragma once

// How fast a weapon leaves the hand (the weapon system, docs/WEAPON-SYSTEM.md): from the
// player's real hand motion, for every weapon. No game code here, so it can be tested on its
// own (throw_release_selftest).
//
// The owner, bout 226: "When you throw weapons between your hands, they float a little
// unrealistically. They should have a bit more velocity [...] make sure that we're applying
// force relative to the force of the user's hand."
//
// Until now a release took the wrist's speed through a 40 ms exponential filter fed every
// image (NativeDrop.h HandSpeed), and the spin from the SHOWN blade's frame (WeaponPhysics.h
// HandSpin, the same filter). But the hand pose is sampled once per AER pair: the right eye's
// image reuses the left one's sample (CameraProbe.cpp SampleHands), so every other sample
// moved 0 cm, the filter rippled about +/-14% and lagged a short flick by 40 ms; and the shown
// blade is held back by Jin's arm, walls and his body.
//
// Here:
//   - HandHistory keeps the last kSize DISTINCT samples of a hand (its joint in the world: cm,
//     its turn), each with the pose's own sample number and time: a repeat (the second eye's
//     image) is never a sample;
//   - Velocity: a least-squares fit over the last samples within kWindow (a line, or a
//     parabola for `order` 2, its slope at the newest sample), and never less than kPeakShare of
//     the fastest two-sample speed in the last kPeakWindow (a flick still speeding up);
//   - Spin: the least-squares slope of the hand's turn over the same samples (rad/s);
//   - AtPoint: the speed of a point carried by the hand, v + w x r (the weapon's centre of mass,
//     or its frame's origin for the rigid body, which adds its own w x com);
//   - Launch: the weapon's throw scale on both (WeaponDef throwScale, 1 by default; gravity
//     stays real, in WeaponPhysics.h).

#include <cmath>
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "game/WeaponPhysics.h"

namespace tsv::weapon {

inline constexpr int kHistory = 8;
inline constexpr double kGap = 0.1;          // s between samples: older ones say nothing now
inline constexpr float kWindow = 0.11f;      // s of samples for the fit
inline constexpr int kFitMost = 5;
inline constexpr float kPeakWindow = 0.06f;  // s
inline constexpr float kPeakShare = 0.9f;

struct HandSample {
    uint64_t seq = 0;
    double t = 0.0;       // s
    float p[3] = {};      // cm, the world
    float q[4] = {0.0f, 0.0f, 0.0f, 1.0f};
};

class HandHistory {
public:
    // A sample of the hand (`frame`, rows X Y Z and its place, the world's) numbered `seq` by
    // the pose's sampler, taken at `t` (s). False, and nothing kept, for a repeat (the same
    // number, the same time or older, or exactly the same place and turn). A gap longer than
    // kGap forgets the older ones.
    bool Add(uint64_t seq, double t, const float frame[16]) {
        if (!frame || !std::isfinite(t) || !nativesword::Rigid(frame)) {
            return false;
        }
        HandSample s;
        s.seq = seq;
        s.t = t;
        std::memcpy(s.p, frame + 12, sizeof(s.p));
        weaponphysics::math::FromRows(frame, s.q);
        if (count_ > 0) {
            const HandSample& n = newest();
            if (seq == n.seq || !(t > n.t)) {
                ++repeats_;
                return false;
            }
            if (std::memcmp(s.p, n.p, sizeof(s.p)) == 0 && std::memcmp(s.q, n.q, sizeof(s.q)) == 0) {
                ++repeats_;
                return false;
            }
            if (t - n.t > kGap) {
                count_ = 0;
            }
        }
        head_ = (head_ + 1) % kHistory;
        samples_[head_] = s;
        count_ = count_ < kHistory ? count_ + 1 : kHistory;
        ++distinct_;
        return true;
    }
    void Clear() { count_ = 0; }

    int count() const { return count_; }
    // The i-th newest (0 the newest).
    const HandSample& at(int i) const { return samples_[(head_ - i + kHistory * 2) % kHistory]; }
    const HandSample& newest() const { return at(0); }
    // How many samples were kept and how many were repeats, since the start (for the log).
    uint64_t distinct() const { return distinct_; }
    uint64_t repeats() const { return repeats_; }

    // The samples the fit uses: the newest up to kFitMost within kWindow of the newest.
    int Used() const {
        int n = 0;
        while (n < count_ && n < kFitMost && newest().t - at(n).t <= kWindow + 1e-6) {
            ++n;
        }
        return n;
    }

    // The hand's velocity (cm/s) at the newest sample. False with fewer than two samples.
    // `order` 1 a line, 2 a parabola (with three samples or more). `span` gets the seconds
    // the samples cover, `used` how many.
    bool Velocity(float out[3], int order = 1, int* used = nullptr, float* span = nullptr) const {
        const int n = Used();
        if (used) {
            *used = n;
        }
        if (n < 2) {
            out[0] = out[1] = out[2] = 0.0f;
            return false;
        }
        if (span) {
            *span = static_cast<float>(newest().t - at(n - 1).t);
        }
        double ts[kFitMost];
        for (int i = 0; i < n; ++i) {
            ts[i] = at(i).t - newest().t;  // 0 and below
        }
        for (int k = 0; k < 3; ++k) {
            double ys[kFitMost];
            for (int i = 0; i < n; ++i) {
                ys[i] = at(i).p[k];
            }
            out[k] = static_cast<float>(Slope(ts, ys, n, order >= 2 && n >= 3 ? 2 : 1));
        }
        float peak[3];
        const float fastest = Peak(peak);
        const float fit = weaponphysics::math::Length(out);
        if (fastest * kPeakShare > fit) {
            for (int k = 0; k < 3; ++k) {
                out[k] = peak[k] * kPeakShare;
            }
        }
        return true;
    }

    // The fastest two-sample speed (cm/s) of the last kPeakWindow, and its velocity.
    float Peak(float velocity[3]) const {
        float best = 0.0f;
        velocity[0] = velocity[1] = velocity[2] = 0.0f;
        for (int i = 0; i + 1 < count_; ++i) {
            const HandSample& a = at(i + 1);
            const HandSample& b = at(i);
            if (newest().t - a.t > kPeakWindow + 1e-6) {
                break;
            }
            const double dt = b.t - a.t;
            if (!(dt > 1e-4)) {
                continue;
            }
            float v[3];
            for (int k = 0; k < 3; ++k) {
                v[k] = static_cast<float>((b.p[k] - a.p[k]) / dt);
            }
            const float s = weaponphysics::math::Length(v);
            if (s > best) {
                best = s;
                std::memcpy(velocity, v, sizeof(v));
            }
        }
        return best;
    }

    // The hand's spin (rad/s, the world's) over the same samples: the slope of its turn from
    // the oldest of them. False with fewer than two.
    bool Spin(float out[3]) const {
        const int n = Used();
        out[0] = out[1] = out[2] = 0.0f;
        if (n < 2) {
            return false;
        }
        const HandSample& first = at(n - 1);
        double ts[kFitMost], turn[3][kFitMost];
        for (int i = 0; i < n; ++i) {
            ts[i] = at(i).t - newest().t;
            float r[3];
            weaponphysics::math::Between(first.q, at(i).q, r);
            for (int k = 0; k < 3; ++k) {
                turn[k][i] = r[k];
            }
        }
        for (int k = 0; k < 3; ++k) {
            out[k] = static_cast<float>(Slope(ts, turn[k], n, 1));
        }
        return true;
    }

private:
    // The least-squares slope at t = 0 of a line (order 1) or a parabola (order 2) through
    // (ts, ys).
    static double Slope(const double* ts, const double* ys, int n, int order) {
        if (order >= 2) {
            // Normal equations for y = a + b t + c t^2; the slope at 0 is b.
            double s[5] = {}, r[3] = {};
            for (int i = 0; i < n; ++i) {
                double p = 1.0;
                for (int j = 0; j < 5; ++j) {
                    s[j] += p;
                    if (j < 3) {
                        r[j] += p * ys[i];
                    }
                    p *= ts[i];
                }
            }
            const double m[3][3] = {{s[0], s[1], s[2]}, {s[1], s[2], s[3]}, {s[2], s[3], s[4]}};
            const double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) -
                               m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                               m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
            if (std::fabs(det) > 1e-18) {
                // Cramer's rule for b (the second unknown).
                const double db = m[0][0] * (r[1] * m[2][2] - m[1][2] * r[2]) -
                                  r[0] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                                  m[0][2] * (m[1][0] * r[2] - r[1] * m[2][0]);
                return db / det;
            }
        }
        double mt = 0.0, my = 0.0;
        for (int i = 0; i < n; ++i) {
            mt += ts[i];
            my += ys[i];
        }
        mt /= n;
        my /= n;
        double num = 0.0, den = 0.0;
        for (int i = 0; i < n; ++i) {
            num += (ts[i] - mt) * (ys[i] - my);
            den += (ts[i] - mt) * (ts[i] - mt);
        }
        return den > 1e-12 ? num / den : 0.0;
    }

    HandSample samples_[kHistory];
    int head_ = 0;
    int count_ = 0;
    uint64_t distinct_ = 0;
    uint64_t repeats_ = 0;
};

// The speed of a point the hand carries: v + w x (point - hand), all the world's (cm, cm/s,
// rad/s).
inline void AtPoint(const float v[3], const float w[3], const float hand[3], const float point[3],
                    float out[3]) {
    const float r[3] = {point[0] - hand[0], point[1] - hand[1], point[2] - hand[2]};
    float around[3];
    weaponphysics::math::Cross(w, r, around);
    for (int k = 0; k < 3; ++k) {
        out[k] = v[k] + around[k];
    }
}

// A weapon's launch from the hand: its velocity at its frame's origin (the rigid body adds its
// own w x com: WeaponPhysics.h Rigid::Start), its spin, and its centre of mass's velocity for
// the log, all times `scale` (WeaponDef throwScale: 0.5 to 2, 1 is the hand's own). `hand` the
// hand's place, `origin` the weapon frame's, `com` its centre of mass, the world's.
struct Launch {
    float origin[3] = {};  // cm/s, for Fallen::Drop
    float spin[3] = {};    // rad/s
    float com[3] = {};     // cm/s, for the log
};
inline float ValidThrowScale(float scale) {
    return std::isfinite(scale) && scale >= 0.5f && scale <= 2.0f ? scale : 1.0f;
}
inline Launch LaunchFrom(const float v[3], const float w[3], const float hand[3],
                         const float origin[3], const float com[3], float scale) {
    const float s = ValidThrowScale(scale);
    Launch l;
    float sv[3], sw[3];
    for (int k = 0; k < 3; ++k) {
        sv[k] = v[k] * s;
        sw[k] = w[k] * s;
        l.spin[k] = sw[k];
    }
    AtPoint(sv, sw, hand, origin, l.origin);
    AtPoint(sv, sw, hand, com, l.com);
    return l;
}

// --- Death release (the owner, 2026-12-10, 13:37) ----------------------------------------------
// "When Jin dies, every held weapon is let go at once like released grips": the katana, the tanto
// and an enemy's weapon leave his hands as a release of the grip does, with the hand's own
// velocity and spin (Launch above), not stopped where they were. The death is the game's life
// state 3 (RealHit.cpp g_dead; at 13:37:30.625 today, 1.2 s before the MissionFail screen 77 at
// 13:37:31.842; "downed", life 2 at 13:37:26.288, is not death: the game may still revive him).
// Today the katana stayed in his hand: its release waited for a grip release seen with the hand
// known (NativeDraw.h State::Held), and his arms were the game's.
class DeathEdge {
public:
    // True once, as he dies.
    bool Update(bool dead) {
        const bool edge = dead && !was_;
        was_ = dead;
        return edge;
    }

private:
    bool was_ = false;
};

// "the katana (right hand), the tanto (left hand), an enemy's saber (right hand)", or "nothing".
// A hand of -1 is not held.
inline void DeathList(int katanaHand, int tantoHand, const char* foreign, int foreignHand, char* out,
                      size_t size, const char* foreign2 = "", int foreignHand2 = -1) {
    if (!out || size == 0) {
        return;
    }
    out[0] = '\0';
    size_t at = 0;
    const auto add = [&](const char* name, int hand) {
        if (hand < 0 || hand > 1) {
            return;
        }
        const int n = std::snprintf(out + at, size - at, "%s%s (%s hand)", at ? ", " : "", name,
                                    hand == 0 ? "left" : "right");
        if (n > 0 && static_cast<size_t>(n) < size - at) {
            at += static_cast<size_t>(n);
        }
    };
    add("the katana", katanaHand);
    add("the tanto", tantoHand);
    add(foreign && foreign[0] ? foreign : "an enemy's weapon", foreignHand);
    add(foreign2 && foreign2[0] ? foreign2 : "an enemy's weapon", foreignHand2);
    if (at == 0) {
        std::snprintf(out, size, "nothing");
    }
}

}  // namespace tsv::weapon
