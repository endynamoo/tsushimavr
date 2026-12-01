#pragma once

// Keeps a drawn hand out of walls and other solid things. No game code here, so it can be
// tested on its own (hand_touch_selftest).
//
// Everything is in the game's world (cm). A hand is five points: the wrist, the knuckles,
// the fingertips, and both edges of the palm. Each one goes to where the player has it, from the last place where
// it was free, and stays out of what it meets on the way. The hand moves as one piece, so
// it slides along a wall. Going from the last free place lets it reach round a post.

#include <cmath>
#include <cstring>

namespace tsv::handtouch {

inline constexpr int kPoints = 5;
inline constexpr float kRadius[kPoints] = {4.0f, 3.0f, 1.5f, 1.8f, 1.8f};  // cm
inline constexpr float kAlong[kPoints] = {0.0f, 9.0f, 17.0f, 8.5f, 8.5f};  // from the wrist
inline constexpr float kAcross[kPoints] = {0.0f, 0.0f, 0.0f, 3.6f, -3.6f};  // to the thumb
inline constexpr int kPlanes = 15;         // at most
inline constexpr float kAhead = 8.0f;      // cm that a ray goes past its point
inline constexpr float kMost = 60.0f;      // cm from the player's hand: lets go
inline constexpr float kRound = 12.0f;     // cm: further than its own thickness, so
                                           // it may be behind something thin
inline constexpr float kFade = 0.12f;      // s to glide back after letting go
inline constexpr float kJump = 100.0f;     // cm in one update: a teleport

inline float Dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// One of the hand's points must stay on the side of this that `out` points to.
struct Plane {
    int point = 0;
    float at[3] = {};
    float out[3] = {};
};

// What the pose needs, to move a newer place of the same hand.
struct Contact {
    int count = 0;
    Plane planes[kPlanes];
    float extra[3] = {};  // added first, so that the planes still keep the hand out
};

// How far the hand has to move so that its points are out of every plane.
inline void Resolve(const float points[kPoints][3], const Plane* planes, int count,
                    float out[3]) {
    out[0] = out[1] = out[2] = 0.0f;
    for (int round = 0; round < 12; ++round) {
        float worst = 0.0f;
        for (int i = 0; i < count; ++i) {
            const Plane& plane = planes[i];
            float to[3];
            for (int k = 0; k < 3; ++k) {
                to[k] = points[plane.point][k] + out[k] - plane.at[k];
            }
            const float in = kRadius[plane.point] - Dot(to, plane.out);
            if (in > 0.0f) {
                worst = std::fmax(worst, in);
                for (int k = 0; k < 3; ++k) {
                    out[k] += plane.out[k] * in;
                }
            }
        }
        if (worst < 0.01f) {
            break;
        }
    }
}

// The same for the pose's newer place.
inline void Apply(const Contact& contact, const float points[kPoints][3], float out[3]) {
    float moved[kPoints][3];
    for (int i = 0; i < kPoints; ++i) {
        for (int k = 0; k < 3; ++k) {
            moved[i][k] = points[i][k] + contact.extra[k];
        }
    }
    Resolve(moved, contact.planes, contact.count, out);
    float size = 0.0f;
    for (int k = 0; k < 3; ++k) {
        out[k] += contact.extra[k];
        size += out[k] * out[k];
    }
    size = std::sqrt(size);
    if (!(size <= 2.0f * kMost)) {  // not a number, too
        out[0] = out[1] = out[2] = 0.0f;
    }
}

class Hand {
public:
    bool touching() const { return touching_; }
    const Contact& contact() const { return contact_; }
    const float* offset() const { return offset_; }  // from the player's hand
    unsigned released() const { return released_; }

    // `cast(from, to, at, out)` finds the first surface between two points, and the way it
    // faces. `anchor` is in the open, such as the shoulder.
    template <typename Cast>
    void Update(const float anchor[3], const float points[kPoints][3], bool active, float dt,
                Cast cast) {
        bool ok = dt > 0.0f && dt <= 0.5f;
        for (int k = 0; k < 3; ++k) {
            ok = ok && std::isfinite(anchor[k]);
            for (int i = 0; i < kPoints; ++i) {
                ok = ok && std::isfinite(points[i][k]);
            }
        }
        if (!ok || (valid_ && !(Distance(anchor, anchor_) < kJump))) {
            const unsigned released = released_;  // only counts up, for the log
            *this = Hand();
            released_ = released;
            return;
        }
        std::memcpy(anchor_, anchor, sizeof(anchor_));
        own_ = 0.0f;
        for (int i = 0; i < kPoints; ++i) {
            own_ = std::fmax(own_, valid_ ? Distance(points[i], last_[i]) : 0.0f);
            std::memcpy(last_[i], points[i], sizeof(last_[i]));
        }
        const float keep = std::exp(-dt / kFade);
        for (float& v : glide_) {
            v *= keep;
        }
        if (!active) {
            LetGo();
            started_ = false;
            valid_ = true;
            Finish(0, nullptr, nullptr);
            return;
        }
        valid_ = true;
        if (!started_) {
            started_ = true;
            for (int i = 0; i < kPoints; ++i) {
                std::memcpy(free_[i], anchor, sizeof(free_[i]));
            }
        }
        Plane planes[kPlanes];
        int count = 0;
        float off[3] = {};
        bool open = false;
        for (int round = 0; round < 3 && !open; ++round) {
            open = true;
            for (int i = 0; i < kPoints && count < kPlanes; ++i) {
                float to[3];
                for (int k = 0; k < 3; ++k) {
                    to[k] = points[i][k] + off[k];
                }
                Plane plane;
                // The first round also looks ahead, for the pose's newer place.
                if (Meets(free_[i], to, round == 0 ? kAhead : 0.0f, kRadius[i], cast, &plane)) {
                    const float gap[3] = {to[0] - plane.at[0], to[1] - plane.at[1],
                                          to[2] - plane.at[2]};
                    if (round > 0 && Dot(gap, plane.out) > kRadius[i] - 0.05f) {
                        continue;  // already out of it
                    }
                    plane.point = i;
                    planes[count++] = plane;
                    open = false;
                }
            }
            Resolve(points, planes, count, off);
        }
        if (!open) {  // whatever was met last has not been checked
            for (int i = 0; i < kPoints; ++i) {
                float to[3], at[3], out[3];
                for (int k = 0; k < 3; ++k) {
                    to[k] = points[i][k] + off[k];
                }
                if (cast(free_[i], to, at, out)) {
                    Hold(points);
                    return;
                }
            }
        }
        const float size = std::sqrt(Dot(off, off));
        if (size > kMost || (size > kRound && Clear(anchor, points, cast))) {
            std::memcpy(offset_, off, sizeof(offset_));
            LetGo();
            for (int i = 0; i < kPoints; ++i) {
                std::memcpy(free_[i], points[i], sizeof(free_[i]));
            }
            ++released_;
            Finish(0, nullptr, nullptr);
            return;
        }
        for (int i = 0; i < kPoints; ++i) {
            for (int k = 0; k < 3; ++k) {
                free_[i][k] = points[i][k] + off[k];
            }
        }
        Finish(count, planes, off);
    }

private:
    static float Distance(const float a[3], const float b[3]) {
        const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
        return std::sqrt(Dot(d, d));
    }

    template <typename Cast>
    static bool Meets(const float from[3], const float to[3], float ahead, float radius,
                      Cast cast, Plane* plane) {
        const float length = Distance(from, to);
        if (!(length > 0.01f)) {
            return false;
        }
        float end[3];
        for (int k = 0; k < 3; ++k) {
            end[k] = to[k] + (to[k] - from[k]) / length * (radius + ahead);
        }
        if (!cast(from, end, plane->at, plane->out)) {
            return false;
        }
        const float size = std::sqrt(Dot(plane->out, plane->out));
        const float way[3] = {end[0] - from[0], end[1] - from[1], end[2] - from[2]};
        return std::isfinite(plane->at[0] + plane->at[1] + plane->at[2]) &&
               std::fabs(size - 1.0f) < 0.05f && Dot(way, plane->out) < 0.0f;
    }

    // Nothing between the shoulder and the player's hand, or inside the hand.
    template <typename Cast>
    static bool Clear(const float anchor[3], const float points[kPoints][3], Cast cast) {
        float at[3], out[3];
        for (int i = 0; i < kPoints; ++i) {
            if (cast(anchor, points[i], at, out)) {
                return false;
            }
        }
        for (int i = 0; i < kPoints; ++i) {
            if (i != 1 && cast(points[1], points[i], at, out)) {
                return false;
            }
        }
        return true;
    }

    // From where it is drawn now, it glides to the player's hand.
    void LetGo() {
        for (int k = 0; k < 3; ++k) {
            glide_[k] += offset_[k];
            offset_[k] = 0.0f;
        }
        touching_ = false;
    }

    // In a tight corner: the knuckles stay where they were free.
    void Hold(const float points[kPoints][3]) {
        float off[3];
        for (int k = 0; k < 3; ++k) {
            off[k] = free_[1][k] - points[1][k];
        }
        if (!(std::sqrt(Dot(off, off)) <= kMost)) {
            LetGo();
            for (int i = 0; i < kPoints; ++i) {
                std::memcpy(free_[i], points[i], sizeof(free_[i]));
            }
            ++released_;
            Finish(0, nullptr, nullptr);
            return;
        }
        Finish(0, nullptr, off);
        for (int k = 0; k < 3; ++k) {
            contact_.extra[k] += off[k];
        }
        touching_ = true;
    }

    void Finish(int count, const Plane* planes, const float* off) {
        contact_.count = count;
        for (int i = 0; i < count; ++i) {
            contact_.planes[i] = planes[i];
        }
        // Past the edge of something, nothing holds the hand any more. It glides back
        // what the player did not move. Out of a surface, it moves at once.
        const float none[3] = {0.0f, 0.0f, 0.0f};
        const float* to = off ? off : none;
        const float change = Distance(offset_, to);
        if (Dot(to, to) < Dot(offset_, offset_) && change > own_ + 0.5f) {
            for (int k = 0; k < 3; ++k) {
                glide_[k] += offset_[k] - to[k];
            }
        }
        for (int k = 0; k < 3; ++k) {
            offset_[k] = to[k];
            contact_.extra[k] = glide_[k];
        }
        touching_ = Dot(offset_, offset_) > 0.01f;
    }

    bool valid_ = false;
    bool started_ = false;
    bool touching_ = false;
    float anchor_[3] = {};
    float last_[kPoints][3] = {};  // the player's hand
    float own_ = 0.0f;             // how far that moved
    float free_[kPoints][3] = {};
    float offset_[3] = {};
    float glide_[3] = {};
    Contact contact_;
    unsigned released_ = 0;
};

}  // namespace tsv::handtouch
