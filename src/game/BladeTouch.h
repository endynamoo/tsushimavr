#pragma once

// Keeps the drawn katana out of walls, rocks, trees, buildings and the ground, as
// HandTouch.h does for empty hands. No game code here, so it can be tested on its own
// (blade_touch_selftest).
//
// Everything is in the game's world (cm). The sword is a few points along it, in its own
// space (Z from the hilt to the tip, as the game's joint 637). Each point goes to where the
// player's sword has it, from the last place where it was free, and stays out of what it
// meets on the way. A ray along the blade finds what is between the points, such as a thin
// post. The sword moves as one piece: it slides along a surface, and it turns round the hand
// as well as moving it, more for a touch near the tip. The hand is then drawn where the
// stopped sword is held.
//
// What it must not stop at (people, horses, what anybody carries, grass, water, invisible
// walls) is left out by the ray (groundray::CastSolid), and when it is on at all by the
// caller (finishers, climbs and rolls, the draw and the sheathe).

#include <cmath>
#include <cstring>

namespace tsv::bladetouch {

inline constexpr int kPoints = 6;
// The pommel, the hand, the guard, two on the blade and the tip: along the sword's Z, in cm.
// The tip is at 85.6 and the bottom of the hilt at -23.7 (the katana's box).
inline constexpr float kAlong[kPoints] = {-20.0f, 1.75f, 9.0f, 35.0f, 60.0f, 85.0f};
inline constexpr float kRadius[kPoints] = {2.5f, 4.0f, 3.0f, 1.2f, 1.2f, 0.8f};
inline constexpr int kHand = 1;  // what it turns round
inline constexpr int kTip = kPoints - 1;
inline constexpr int kPlanes = 16;         // at most
inline constexpr int kExtra = 4;           // places between the points, kept while touching
inline constexpr float kInto = 2.0f;       // cm past where a ray along the blade meets it
inline constexpr float kFast = 4.0f;       // cm of the blade's middle in one update
inline constexpr float kAhead = 8.0f;      // cm that a ray goes past its point
inline constexpr float kMost = 60.0f;      // cm of any point from the player's: lets go
inline constexpr float kMostTurn = 1.2f;   // rad (69 deg) from the player's: lets go
inline constexpr float kRound = 15.0f;     // cm: it may be behind something thin
inline constexpr float kFade = 0.12f;      // s to glide back after letting go
inline constexpr float kJump = 100.0f;     // cm of the hand in one update: a teleport
// How readily it turns round the hand rather than moving it: a touch this far from the
// hand is shared half and half. 0 only moves it.
inline constexpr float kTurnLength = 30.0f;  // cm

inline float Dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline void Cross(const float a[3], const float b[3], float out[3]) {
    const float c[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
                        a[0] * b[1] - a[1] * b[0]};
    std::memcpy(out, c, sizeof(c));
}

inline float Distance(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(Dot(d, d));
}

// A point of a joint's space in the world: the game's rows are X, Y, Z and the place.
inline void ToWorld(const float local[3], const float matrix[16], float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = matrix[12 + k] + local[0] * matrix[k] + local[1] * matrix[4 + k] +
                 local[2] * matrix[8 + k];
    }
}

// A turn as a 3x3 matrix (rows), from its axis times its angle.
inline void TurnMatrix(const float turn[3], float out[9]) {
    const float angle = std::sqrt(Dot(turn, turn));
    if (!(angle > 1.0e-7f)) {
        const float same[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        std::memcpy(out, same, sizeof(same));
        return;
    }
    const float a[3] = {turn[0] / angle, turn[1] / angle, turn[2] / angle};
    const float c = std::cos(angle), s = std::sin(angle), t = 1.0f - c;
    out[0] = t * a[0] * a[0] + c;
    out[1] = t * a[0] * a[1] - s * a[2];
    out[2] = t * a[0] * a[2] + s * a[1];
    out[3] = t * a[0] * a[1] + s * a[2];
    out[4] = t * a[1] * a[1] + c;
    out[5] = t * a[1] * a[2] - s * a[0];
    out[6] = t * a[0] * a[2] - s * a[1];
    out[7] = t * a[1] * a[2] + s * a[0];
    out[8] = t * a[2] * a[2] + c;
}

// Back from the matrix to the axis times the angle.
inline void TurnVector(const float m[9], float out[3]) {
    const float cosine = std::fmax(-1.0f, std::fmin(1.0f, 0.5f * (m[0] + m[4] + m[8] - 1.0f)));
    const float angle = std::acos(cosine);
    const float v[3] = {m[7] - m[5], m[2] - m[6], m[3] - m[1]};
    const float s = std::sin(angle);
    if (!(angle > 1.0e-6f)) {
        out[0] = 0.5f * v[0];
        out[1] = 0.5f * v[1];
        out[2] = 0.5f * v[2];
        return;
    }
    if (s > 1.0e-4f) {
        const float f = angle / (2.0f * s);
        for (int k = 0; k < 3; ++k) {
            out[k] = v[k] * f;
        }
        return;
    }
    // Close to half a turn: from the diagonal.
    float axis[3] = {std::sqrt(std::fmax(0.0f, (m[0] + 1.0f) * 0.5f)),
                     std::sqrt(std::fmax(0.0f, (m[4] + 1.0f) * 0.5f)),
                     std::sqrt(std::fmax(0.0f, (m[8] + 1.0f) * 0.5f))};
    if (m[1] + m[3] < 0.0f) axis[1] = -axis[1];
    if (m[2] + m[6] < 0.0f) axis[2] = -axis[2];
    for (int k = 0; k < 3; ++k) {
        out[k] = axis[k] * angle;
    }
}

inline void Turn(const float m[9], const float v[3], float out[3]) {
    const float r[3] = {m[0] * v[0] + m[1] * v[1] + m[2] * v[2],
                        m[3] * v[0] + m[4] * v[1] + m[5] * v[2],
                        m[6] * v[0] + m[7] * v[1] + m[8] * v[2]};
    std::memcpy(out, r, sizeof(r));
}

inline void Multiply(const float a[9], const float b[9], float out[9]) {
    float r[9];
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            r[i * 3 + j] = a[i * 3] * b[j] + a[i * 3 + 1] * b[3 + j] + a[i * 3 + 2] * b[6 + j];
        }
    }
    std::memcpy(out, r, sizeof(r));
}

// The sword's points in its own space, and how thick it is there.
struct Shape {
    float local[kPoints][3] = {};
    float radius[kPoints] = {};
};

// A straight sword held at `handZ` along it (hilt::Middle). The caller may add the curve.
inline Shape Straight(float handZ) {
    Shape shape;
    for (int i = 0; i < kPoints; ++i) {
        shape.local[i][2] = i == kHand ? handZ : kAlong[i];
        shape.radius[i] = kRadius[i];
    }
    return shape;
}

// How the drawn sword differs from the player's: turned round the player's hand point, and
// then moved.
struct Correction {
    float turn[3] = {};  // axis times angle, rad
    float move[3] = {};  // cm
};

inline float Angle(const Correction& c) { return std::sqrt(Dot(c.turn, c.turn)); }

// A point of the player's sword, where the drawn one has it. `pivot` is the player's hand.
inline void Place(const Correction& c, const float pivot[3], const float point[3],
                  float out[3]) {
    float m[9], rel[3];
    TurnMatrix(c.turn, m);
    for (int k = 0; k < 3; ++k) {
        rel[k] = point[k] - pivot[k];
    }
    Turn(m, rel, rel);
    for (int k = 0; k < 3; ++k) {
        out[k] = pivot[k] + c.move[k] + rel[k];
    }
}

// The same for a direction.
inline void PlaceDirection(const Correction& c, const float v[3], float out[3]) {
    float m[9];
    TurnMatrix(c.turn, m);
    Turn(m, v, out);
}

// One point of the sword must stay on the side of this that `out` points to.
struct Plane {
    float local[3] = {};  // in the sword's space
    float radius = 0.0f;
    float at[3] = {};
    float out[3] = {};
};

// What the pose needs, to correct a newer place of the same sword.
struct Contact {
    int count = 0;
    Plane planes[kPlanes];
    Correction extra;  // first, so that the planes still keep it out
};

// Something that a ray along the blade met, between the points.
struct Spot {
    float at[3] = {};
    float way = 1.0f;  // 1: toward the tip from the hand, -1: toward the pommel
    float z = 0.0f;    // along the sword
};

// The smallest change from `start` that keeps every point out of its plane. The sword
// turns round the hand (`turnLength`, see kTurnLength) and moves.
inline Correction Solve(const float sword[16], const Shape& shape, const Plane* planes,
                        int count, const Correction& start, float turnLength) {
    const float share = turnLength > 0.0f ? 1.0f / (turnLength * turnLength) : 0.0f;
    float pivot[3];
    ToWorld(shape.local[kHand], sword, pivot);
    float m[9], move[3];
    TurnMatrix(start.turn, m);
    std::memcpy(move, start.move, sizeof(move));
    for (int round = 0; round < 16 && count > 0; ++round) {
        float worst = 0.0f;
        for (int i = 0; i < count; ++i) {
            const Plane& plane = planes[i];
            float point[3], rel[3], to[3];
            ToWorld(plane.local, sword, point);
            for (int k = 0; k < 3; ++k) {
                rel[k] = point[k] - pivot[k];
            }
            Turn(m, rel, rel);
            for (int k = 0; k < 3; ++k) {
                to[k] = pivot[k] + move[k] + rel[k] - plane.at[k];
            }
            const float in = plane.radius - Dot(to, plane.out);
            if (!(in > 0.0f)) {
                continue;
            }
            worst = std::fmax(worst, in);
            float lever[3];
            Cross(rel, plane.out, lever);
            const float turnShare = share * Dot(lever, lever);
            const float amount = in / (1.0f + turnShare);
            for (int k = 0; k < 3; ++k) {
                move[k] += plane.out[k] * amount;
            }
            if (turnShare > 0.0f) {
                const float small[3] = {lever[0] * amount * share, lever[1] * amount * share,
                                        lever[2] * amount * share};
                float step[9];
                TurnMatrix(small, step);
                Multiply(step, m, m);
            }
        }
        if (worst < 0.01f) {
            break;
        }
    }
    Correction out;
    TurnVector(m, out.turn);
    std::memcpy(out.move, move, sizeof(move));
    return out;
}

// The pose's side: the correction for a newer place of the sword.
inline Correction Apply(const Contact& contact, const float sword[16], const Shape& shape,
                        float turnLength) {
    Correction out = Solve(sword, shape, contact.planes, contact.count, contact.extra,
                           turnLength);
    const float size = std::sqrt(Dot(out.move, out.move));
    if (!(size <= 2.0f * kMost) || !(Angle(out) <= 2.0f * kMostTurn)) {  // not a number, too
        return Correction();
    }
    return out;
}

class Blade {
public:
    bool touching() const { return touching_; }
    bool through() const { return through_; }  // let go, and still in something
    const Contact& contact() const { return contact_; }
    const Correction& correction() const { return correction_; }
    float pushed() const { return size_; }  // cm the furthest point is from the player's
    unsigned released() const { return released_; }
    unsigned missed() const { return missed_; }  // between the points, and not found
    // Why it let go: too far, turned too far, round something, or held in a corner too far.
    enum { kFar, kTurned, kRoundIt, kCorner, kWhys };
    unsigned letGo(int why) const { return why >= 0 && why < kWhys ? why_[why] : 0; }

    // `sword` is the player's (the game's matrix, in the world). `cast(from, to, at, out)`
    // finds the first surface between two points, and the way it faces. `anchor` is in the
    // open, such as the shoulder.
    template <typename Cast>
    void Update(const float anchor[3], const float sword[16], const Shape& shape, bool active,
                float dt, float turnLength, Cast cast) {
        bool ok = dt > 0.0f && dt <= 0.5f;
        for (int k = 0; k < 16; ++k) {
            ok = ok && std::isfinite(sword[k]);
        }
        for (int k = 0; k < 3; ++k) {
            ok = ok && std::isfinite(anchor[k]);
        }
        float points[kPoints][3];
        for (int i = 0; i < kPoints && ok; ++i) {
            ToWorld(shape.local[i], sword, points[i]);
        }
        if (!ok || (valid_ && !(Distance(points[kHand], last_[kHand]) < kJump))) {
            Blade fresh;  // the counts only count up, for the log
            fresh.released_ = released_;
            fresh.missed_ = missed_;
            std::memcpy(fresh.why_, why_, sizeof(why_));
            *this = fresh;
            return;
        }
        own_ = 0.0f;
        for (int i = 0; i < kPoints; ++i) {
            own_ = std::fmax(own_, valid_ ? Distance(points[i], last_[i]) : 0.0f);
            std::memcpy(last_[i], points[i], sizeof(last_[i]));
        }
        const float keep = std::exp(-dt / kFade);
        for (int k = 0; k < 3; ++k) {
            glide_.turn[k] *= keep;
            glide_.move[k] *= keep;
        }
        if (!active) {
            LetGo();
            started_ = false;
            valid_ = true;
            Finish(0, nullptr, Correction(), 0.0f);
            return;
        }
        valid_ = true;
        if (through_) {
            // Let go inside something: it goes on through until the player's sword is out
            // of everything, rather than stopping again part way in.
            float at[3], out[3];
            if (cast(anchor, points[kHand], at, out) ||
                cast(points[kHand], points[kTip], at, out) ||
                cast(points[kHand], points[0], at, out)) {
                for (int i = 0; i < kPoints; ++i) {
                    std::memcpy(free_[i], points[i], sizeof(free_[i]));
                }
                Finish(0, nullptr, Correction(), 0.0f);
                return;
            }
            through_ = false;
        }
        if (!started_) {
            started_ = true;
            for (int i = 0; i < kPoints; ++i) {
                std::memcpy(free_[i], anchor, sizeof(free_[i]));
            }
        }
        float pivot[3];
        std::memcpy(pivot, points[kHand], sizeof(pivot));
        Plane planes[kPlanes];
        int count = 0;
        Correction fix;
        bool open = false;
        float now[kPoints][3];
        Spot kept[kExtra];
        int keptCount = 0;
        for (int round = 0; round < 3 && !open; ++round) {
            open = true;
            const float ahead = round == 0 ? kAhead : 0.0f;  // for the pose's newer place
            for (int i = 0; i < kPoints; ++i) {
                Place(fix, pivot, points[i], now[i]);
            }
            for (int i = 0; i < kPoints && count < kPlanes; ++i) {
                Plane plane;
                if (Add(free_[i], now[i], shape.local[i], shape.radius[i], ahead, round, cast,
                        &plane)) {
                    planes[count++] = plane;
                    open = false;
                }
            }
            // What is between the points: what it met there before (the place along the
            // sword nearest to it now, as it slides round a corner), and rays along the blade
            // and to the pommel, where it is now and, in a fast move, half way there.
            Spot spots[kExtra + 4];
            int spotCount = 0;
            for (int e = 0; e < extraCount_; ++e) {
                spots[spotCount] = extra_[e];
                spots[spotCount++].z = ZFor(shape, free_, extra_[e].at, extra_[e].way);
            }
            const bool fast = round == 0 && Distance(free_[3], now[3]) > kFast;
            for (int pass = 0; pass < (fast ? 2 : 1); ++pass) {
                float line[kPoints][3];
                for (int i = 0; i < kPoints; ++i) {
                    for (int k = 0; k < 3; ++k) {
                        line[i][k] = pass == 0 ? now[i][k] : 0.5f * (now[i][k] + free_[i][k]);
                    }
                }
                for (const int end : {kTip, 0}) {
                    if (Along(line, shape, end, cast, &spots[spotCount])) {
                        ++spotCount;
                    }
                }
            }
            for (int a = 0; a < spotCount && count < kPlanes; ++a) {
                float local[3], from[3], here[3], radius = 0.0f;
                Between(shape, spots[a].z, now, local, from, here, &radius);
                Plane plane;
                if (Add(from, here, local, radius, ahead, round, cast, &plane)) {
                    planes[count++] = plane;
                    open = false;
                    bool known = false;
                    for (int e = 0; e < keptCount; ++e) {
                        known = known || Distance(kept[e].at, spots[a].at) < 1.0f;
                    }
                    if (!known && keptCount < kExtra) {
                        kept[keptCount++] = spots[a];
                    }
                } else if (round == 0 && a >= extraCount_) {
                    ++missed_;
                }
            }
            fix = Solve(sword, shape, planes, count, Correction(), turnLength);
        }
        for (int i = 0; i < kPoints; ++i) {
            Place(fix, pivot, points[i], now[i]);
        }
        if (!open) {  // whatever was met last has not been checked
            for (int i = 0; i < kPoints; ++i) {
                float at[3], out[3];
                if (cast(free_[i], now[i], at, out)) {
                    Hold(points);
                    return;
                }
            }
        }
        const float size = Size(points, now);
        const int why = size > kMost                ? kFar
                        : Angle(fix) > kMostTurn    ? kTurned
                        : size > kRound && Clear(anchor, sword, shape, points, now, kept,
                                                 keptCount, cast)
                            ? kRoundIt
                            : -1;
        if (why >= 0) {
            ++why_[why];
            Release(points, fix, size);
            return;
        }
        for (int i = 0; i < kPoints; ++i) {
            std::memcpy(free_[i], now[i], sizeof(free_[i]));
        }
        extraCount_ = keptCount;
        for (int e = 0; e < keptCount; ++e) {
            extra_[e] = kept[e];
        }
        Finish(count, planes, fix, size);
    }

private:
    // Where a ray along the blade, from the hand to `end`, meets something.
    template <typename Cast>
    static bool Along(const float line[kPoints][3], const Shape& shape, int end, Cast cast,
                      Spot* spot) {
        float to[3], out[3];
        const float length = Distance(line[kHand], line[end]);
        if (!(length > 0.1f)) {
            return false;
        }
        for (int k = 0; k < 3; ++k) {
            to[k] = line[end][k] + (line[end][k] - line[kHand][k]) / length * shape.radius[end];
        }
        if (!cast(line[kHand], to, spot->at, out) ||
            !std::isfinite(spot->at[0] + spot->at[1] + spot->at[2])) {
            return false;
        }
        spot->way = end == kTip ? 1.0f : -1.0f;
        spot->z = ZFor(shape, line, spot->at, spot->way);
        return true;
    }

    // How far along the sword (its Z) `line` comes nearest to `at`, and a little further
    // into what was met, so that a sweep there crosses it.
    static float ZFor(const Shape& shape, const float line[kPoints][3], const float at[3],
                      float way) {
        float axis[3], to[3];
        for (int k = 0; k < 3; ++k) {
            axis[k] = line[kTip][k] - line[0][k];
            to[k] = at[k] - line[kHand][k];
        }
        const float length = std::sqrt(Dot(axis, axis));
        const float along = length > 0.1f ? Dot(to, axis) / length : 0.0f;
        const float lowest = std::fmin(shape.local[0][2], shape.local[kTip][2]);
        const float highest = std::fmax(shape.local[0][2], shape.local[kTip][2]);
        return std::fmax(lowest, std::fmin(highest, shape.local[kHand][2] + along + way * kInto));
    }

    // The place `z` along the sword: in its space, where it was free, and where it is now.
    void Between(const Shape& shape, float z, const float now[kPoints][3], float local[3],
                 float from[3], float here[3], float* radius) const {
        int j = 0;
        while (j < kPoints - 2 && z > shape.local[j + 1][2]) {
            ++j;
        }
        const float span = shape.local[j + 1][2] - shape.local[j][2];
        const float f =
            span > 0.0f ? std::fmax(0.0f, std::fmin(1.0f, (z - shape.local[j][2]) / span)) : 0.0f;
        for (int k = 0; k < 3; ++k) {
            local[k] = shape.local[j][k] + (shape.local[j + 1][k] - shape.local[j][k]) * f;
            from[k] = free_[j][k] + (free_[j + 1][k] - free_[j][k]) * f;
            here[k] = now[j][k] + (now[j + 1][k] - now[j][k]) * f;
        }
        *radius = shape.radius[j] + (shape.radius[j + 1] - shape.radius[j]) * f;
    }

    static float Size(const float a[kPoints][3], const float b[kPoints][3]) {
        float most = 0.0f;
        for (int i = 0; i < kPoints; ++i) {
            most = std::fmax(most, Distance(a[i], b[i]));
        }
        return most;
    }

    // A plane for one point, if it meets something on its way from where it was free.
    template <typename Cast>
    static bool Add(const float from[3], const float to[3], const float local[3], float radius,
                    float ahead, int round, Cast cast, Plane* plane) {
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
        if (!std::isfinite(plane->at[0] + plane->at[1] + plane->at[2]) ||
            !(std::fabs(size - 1.0f) < 0.05f) || !(Dot(way, plane->out) < 0.0f)) {
            return false;
        }
        const float gap[3] = {to[0] - plane->at[0], to[1] - plane->at[1], to[2] - plane->at[2]};
        if (round > 0 && Dot(gap, plane->out) > radius - 0.05f) {
            return false;  // already out of it
        }
        std::memcpy(plane->local, local, sizeof(plane->local));
        plane->radius = radius;
        return true;
    }

    // The player's sword is round something (as a hand round a post): nothing between the
    // shoulder and the player's hand, or along the player's sword, or between any place of
    // the drawn sword and the same place of the player's.
    template <typename Cast>
    bool Clear(const float anchor[3], const float sword[16], const Shape& shape,
               const float points[kPoints][3], const float now[kPoints][3], const Spot* kept,
               int keptCount, Cast cast) const {
        float at[3], out[3];
        if (cast(anchor, points[kHand], at, out) || cast(points[kHand], points[0], at, out) ||
            cast(points[kHand], points[kTip], at, out)) {
            return false;
        }
        for (int i = 0; i < kPoints; ++i) {
            if (cast(now[i], points[i], at, out)) {
                return false;
            }
        }
        // What was met between the points: from the drawn sword's nearest place to it, to the
        // player's sword's nearest place, as it may have turned since.
        for (int e = 0; e < keptCount; ++e) {
            float local[3], from[3], here[3], real[3], radius = 0.0f;
            Between(shape, ZFor(shape, now, kept[e].at, kept[e].way), now, local, from, here,
                    &radius);
            Between(shape, ZFor(shape, points, kept[e].at, kept[e].way), now, local, from,
                    real, &radius);
            ToWorld(local, sword, real);
            if (cast(here, real, at, out)) {
                return false;
            }
        }
        return true;
    }

    // It lets go, and glides to the player's sword.
    void Release(const float points[kPoints][3], const Correction& fix, float size) {
        correction_ = fix;
        size_ = size;
        LetGo();
        for (int i = 0; i < kPoints; ++i) {
            std::memcpy(free_[i], points[i], sizeof(free_[i]));
        }
        ++released_;
        through_ = true;
        Finish(0, nullptr, Correction(), 0.0f);
    }

    void LetGo() {
        extraCount_ = 0;
        for (int k = 0; k < 3; ++k) {
            glide_.turn[k] += correction_.turn[k];
            glide_.move[k] += correction_.move[k];
        }
        correction_ = Correction();
        size_ = 0.0f;
        touching_ = false;
    }

    // In a tight corner: it stays where it was free, turned only as far as its line.
    void Hold(const float points[kPoints][3]) {
        Correction fix;
        float want[3], was[3];
        for (int k = 0; k < 3; ++k) {
            want[k] = points[kTip][k] - points[0][k];
            was[k] = free_[kTip][k] - free_[0][k];
        }
        const float a = std::sqrt(Dot(want, want)), b = std::sqrt(Dot(was, was));
        if (a > 1.0f && b > 1.0f) {
            float axis[3];
            Cross(want, was, axis);
            const float s = std::sqrt(Dot(axis, axis)) / (a * b);
            const float c = Dot(want, was) / (a * b);
            const float angle = std::atan2(s, c);
            if (s > 1.0e-6f) {
                for (int k = 0; k < 3; ++k) {
                    fix.turn[k] = axis[k] / (s * a * b) * angle;
                }
            }
        }
        for (int k = 0; k < 3; ++k) {
            fix.move[k] = free_[kHand][k] - points[kHand][k];
        }
        float now[kPoints][3];
        for (int i = 0; i < kPoints; ++i) {
            Place(fix, points[kHand], points[i], now[i]);
        }
        const float size = Size(points, now);
        if (!(size <= kMost) || !(Angle(fix) <= kMostTurn)) {
            ++why_[kCorner];
            Release(points, fix, size);
            return;
        }
        Finish(0, nullptr, fix, size);
        for (int k = 0; k < 3; ++k) {
            contact_.extra.turn[k] += fix.turn[k];
            contact_.extra.move[k] += fix.move[k];
        }
        touching_ = true;
    }

    void Finish(int count, const Plane* planes, const Correction& fix, float size) {
        contact_.count = count;
        for (int i = 0; i < count; ++i) {
            contact_.planes[i] = planes[i];
        }
        // Past the edge of something, nothing holds it any more. It glides back what the
        // player did not move. Out of a surface, it moves at once. While something still
        // holds it, the turn and the move may trade places from one update to the next, so
        // only the end of a touch glides.
        if (count == 0 && size_ > size + own_ + 0.5f) {
            for (int k = 0; k < 3; ++k) {
                glide_.turn[k] += correction_.turn[k] - fix.turn[k];
                glide_.move[k] += correction_.move[k] - fix.move[k];
            }
        }
        correction_ = fix;
        size_ = size;
        contact_.extra = glide_;
        touching_ = size > 0.1f;
    }

    bool valid_ = false;
    bool started_ = false;
    bool touching_ = false;
    bool through_ = false;  // let go, and not out yet
    float last_[kPoints][3] = {};  // the player's sword
    float own_ = 0.0f;             // how far that moved
    float free_[kPoints][3] = {};
    Correction correction_;
    float size_ = 0.0f;
    Correction glide_;
    Contact contact_;
    Spot extra_[kExtra];  // what it met between the points last time
    int extraCount_ = 0;
    unsigned released_ = 0;
    unsigned missed_ = 0;
    unsigned why_[kWhys] = {};
};

}  // namespace tsv::bladetouch
