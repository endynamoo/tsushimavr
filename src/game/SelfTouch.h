#pragma once

// Keeps a drawn hand out of Jin's own body, his other arm and hand, the hilt and the
// scabbard. The game's rays leave all of these out. No game code here, so it can be tested
// on its own (self_touch_selftest).
//
// Everything is in Jin's own space (cm), so that walking and turning move nothing. The
// things are capsules, and the hand is a few balls that move as one. From its last place,
// the hand goes toward the player's in small steps, and is pushed out after each one. So
// it cannot jump through something thin, and it slides round things.

#include <cmath>
#include <cstring>

namespace tsv::selftouch {

struct Capsule {
    float a[3];
    float b[3];
    float radius;
};

// The hand: the wrist, the middle of the palm, the knuckles, both edges of the palm, and the
// fingertips. Along the fingers and toward the thumb from the wrist (cm).
inline constexpr int kBalls = 6;
inline constexpr float kAlong[kBalls] = {0.0f, 5.0f, 9.0f, 8.5f, 8.5f, 17.0f};
inline constexpr float kAcross[kBalls] = {0.0f, 0.0f, 0.0f, 3.6f, -3.6f, 0.0f};
inline constexpr float kRadius[kBalls] = {2.5f, 1.6f, 1.5f, 1.5f, 1.5f, 0.8f};

inline constexpr float kStep = 0.8f;    // cm: less than the thinnest thing and a ball
inline constexpr float kSlide = 250.0f;  // cm/s that it may catch up, beyond the player's move
// cm from the player's hand: lets go. Only this does. A hand whose way is clear gets to the
// player's by itself, so one that does not has something in between. Letting go because the
// player's hand was free behind a thin thing let it go through that.
inline constexpr float kMost = 35.0f;
inline constexpr float kFade = 0.12f;   // s to glide back after that
inline constexpr float kJump = 60.0f;   // cm in one update: not a move

inline float Dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline float Length(const float v[3]) { return std::sqrt(Dot(v, v)); }

// The balls of a hand, from its wrist and directions.
inline void Balls(const float wrist[3], const float fingers[3], const float thumb[3],
                  float out[kBalls][3]) {
    for (int i = 0; i < kBalls; ++i) {
        for (int k = 0; k < 3; ++k) {
            out[i][k] = wrist[k] + fingers[k] * kAlong[i] + thumb[k] * kAcross[i];
        }
    }
}

// From the capsule's surface to the ball's, and the way out of it.
inline float Apart(const float p[3], float radius, const Capsule& c, float way[3]) {
    float ab[3], ap[3];
    for (int k = 0; k < 3; ++k) {
        ab[k] = c.b[k] - c.a[k];
        ap[k] = p[k] - c.a[k];
    }
    const float size = Dot(ab, ab);
    const float t = size > 1.0e-6f ? std::fmax(0.0f, std::fmin(1.0f, Dot(ap, ab) / size)) : 0.0f;
    for (int k = 0; k < 3; ++k) {
        way[k] = ap[k] - ab[k] * t;
    }
    const float distance = Length(way);
    if (distance > 1.0e-4f) {
        for (int k = 0; k < 3; ++k) {
            way[k] /= distance;
        }
    } else {  // exactly on its line: any way that is across it
        const float other[3] = {std::fabs(ab[0]) < std::fabs(ab[2]) ? 1.0f : 0.0f, 0.0f,
                                std::fabs(ab[0]) < std::fabs(ab[2]) ? 0.0f : 1.0f};
        way[0] = ab[1] * other[2] - ab[2] * other[1];
        way[1] = ab[2] * other[0] - ab[0] * other[2];
        way[2] = ab[0] * other[1] - ab[1] * other[0];
        const float length = Length(way);
        for (int k = 0; k < 3; ++k) {
            way[k] = length > 1.0e-6f ? way[k] / length : (k == 2 ? 1.0f : 0.0f);
        }
    }
    return distance - radius - c.radius;
}

// Adds to `off` until the hand is out of everything, as far as it can be.
inline void PushOut(const float balls[kBalls][3], const Capsule* things, int count,
                    float off[3]) {
    for (int round = 0; round < 8; ++round) {
        float worst = 0.0f;
        for (int n = 0; n < count; ++n) {
            for (int i = 0; i < kBalls; ++i) {
                float p[3], way[3];
                for (int k = 0; k < 3; ++k) {
                    p[k] = balls[i][k] + off[k];
                }
                const float in = -Apart(p, kRadius[i], things[n], way);
                if (in > 0.0f) {
                    worst = std::fmax(worst, in);
                    for (int k = 0; k < 3; ++k) {
                        off[k] += way[k] * in;
                    }
                }
            }
        }
        if (worst < 0.01f) {
            break;
        }
    }
}

class Hand {
public:
    bool touching() const { return Length(off_) > 0.1f; }
    unsigned released() const { return released_; }

    // `balls` is the player's own hand. `share` is how much of this there is, 0 to 1. `out`
    // gets how far to move the drawn hand.
    void Update(const float balls[kBalls][3], const Capsule* things, int count, float share,
                float dt, float out[3]) {
        out[0] = out[1] = out[2] = 0.0f;
        bool ok = dt > 0.0f && dt <= 0.5f;
        for (int i = 0; i < kBalls; ++i) {
            ok = ok && std::isfinite(balls[i][0] + balls[i][1] + balls[i][2]);
        }
        for (int n = 0; n < count; ++n) {
            ok = ok && things[n].radius > 0.0f &&
                 std::isfinite(Dot(things[n].a, things[n].a) + Dot(things[n].b, things[n].b) +
                               things[n].radius);
        }
        float own = 0.0f;
        for (int i = 0; i < kBalls && ok && known_; ++i) {
            const float d[3] = {balls[i][0] - real_[i][0], balls[i][1] - real_[i][1],
                                balls[i][2] - real_[i][2]};
            own = std::fmax(own, Length(d));
        }
        if (!ok || own > kJump) {
            const unsigned released = released_;  // only counts up, for the log
            *this = Hand();
            released_ = released;
            return;
        }
        const float keep = std::exp(-dt / kFade);
        for (float& v : glide_) {
            v *= keep;
        }
        if (!(share > 0.0f)) {
            LetGo();
        } else {
            Move(balls, things, count, own, dt);
        }
        std::memcpy(real_, balls, sizeof(real_));
        known_ = true;
        const float amount = std::fmax(0.0f, std::fmin(1.0f, share));
        for (int k = 0; k < 3; ++k) {
            out[k] = off_[k] * amount + glide_[k];
        }
    }

private:
    void Move(const float balls[kBalls][3], const Capsule* things, int count, float own,
              float dt) {
        // How far the player's own hand is from being free. After it was let go too far in
        // something, nothing starts again before it is out: that would flicker.
        float free[3] = {};
        PushOut(balls, things, count, free);
        const bool isFree = Length(free) < 0.01f;
        waits_ = waits_ && !isFree;
        if (waits_) {
            return;
        }
        // From where it was drawn. The palm is the middle of the hand, so turning the hand
        // moves it as little as can be.
        float off[3];
        for (int k = 0; k < 3; ++k) {
            off[k] = known_ && started_ ? real_[1][k] + off_[k] - balls[1][k] : 0.0f;
        }
        started_ = true;
        const int steps = 1 + static_cast<int>(std::ceil((own + kSlide * dt) / kStep));
        PushOut(balls, things, count, off);
        for (int n = 0; n < steps; ++n) {
            const float left = Length(off);
            if (left < 1.0e-4f) {
                break;
            }
            const float size = std::fmin(kStep, left);
            float next[3];
            for (int k = 0; k < 3; ++k) {
                next[k] = off[k] * (1.0f - size / left);
            }
            PushOut(balls, things, count, next);
            // Against something, with no way round that is nearer.
            if (!(Length(next) < left - 0.002f)) {
                break;
            }
            std::memcpy(off, next, sizeof(off));
        }
        std::memcpy(off_, off, sizeof(off_));
        if (Length(off_) > kMost) {
            LetGo();
            waits_ = !isFree;
            ++released_;
        }
    }

    // From where it is drawn now, it glides to the player's hand.
    void LetGo() {
        for (int k = 0; k < 3; ++k) {
            glide_[k] += off_[k];
            off_[k] = 0.0f;
        }
        started_ = false;
    }

    bool known_ = false;
    bool started_ = false;
    bool waits_ = false;  // let go, and not free yet
    float real_[kBalls][3] = {};  // the player's hand
    float off_[3] = {};
    float glide_[3] = {};
    unsigned released_ = 0;
};

}  // namespace tsv::selftouch
