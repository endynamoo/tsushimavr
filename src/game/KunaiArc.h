#pragma once

// The kunai's arc, count and recovery (the owner, 2026-12-15 ~09:35): no game or Windows code
// here, so it is tested on its own (tests/kunai_arc_selftest.cpp). The game side is
// CameraProbe.cpp (KunaiTick, ThrowReleasedGadgets) and HeadTracking.cpp (PlayGadgets).
//
//   1. Every throw gesture releases a kunai: a kunai let go fast enough is thrown, one let go
//      slower is dropped (Decide), never put back on the forearm unseen. The hand's speed is
//      kept through a short tracking loss (TorsoGadgets.h Motion), and a throw whose held place
//      was not drawn lately is made at the hand's last place, else at the chest, not handed to
//      the old RB throw (which threw nothing when the game had another quick-fire tool).
//   2. Every kunai arcs from the hand into the nearest living hostile in a cone in front of the
//      throw (PickTarget: within `rangeCm` and `coneDeg` of the throw's line): it leaves along
//      the throw and bends into that enemy (Arc: a quadratic curve from the hand, its first
//      control point along the throw, its end on the enemy's chest, followed each frame as he
//      moves). `assist` 1 always ends in him (the owner: "heavy aim assist, soft lock"); 0 is
//      the plain throw. No enemy in the cone: it flies straight along the throw.
//   3. Its speed is the bow's arrow speed (the game's own, read at each of Jin's arrow launches,
//      CameraProbe.cpp OnArrowLaunch), else kArrowSpeedCm until one was seen.
//   4. At most `most` (5) kunai: the count the game keeps is capped there (CapCount), and one
//      model per kunai on the forearm (WornShown, WornOffset), less the one in a hand.
//   5. A kunai let go without a throw drops to the ground below the hand (Field::AddGround): its
//      model lies there, and a grip within `handCm` of it picks it back up.
//   6. A kunai that hit an enemy stays with his body (Field::AddOnBody), fastened to the bone it
//      went into (StuckFollow.h: it rides his fall, the ragdoll and a cut-off part); once he is
//      down it is taken back by walking within `recoverCm` of him (automatic: the cleaner of the two, no
//      reaching into a body on the ground), or by a grip near him. A body the game removes
//      leaves its kunai on the ground where it lay. A dropped or missed kunai on the ground is
//      also taken back by walking over it, once Jin has been `kArmCm` away from it (so a drop at
//      the feet stays on the ground).
//
//   7. It arcs over and down, never up or back (the owner, 2026-12-16 in the headset: "Kunai need
//      the OPPOSITE rotating math - it feels like it rolls away from me naturally"). The game turns
//      a flying kunai to its flight every update (CBullet's constructor +0xBA9150 sets +0x679;
//      the ammo tick +0xBAC9B0 then rebuilds its turn with X along +0x200 through +0x977E10,
//      keeping its roll; static, build v1053.9.1110.1020): what turns is the line the mod steers
//      it along. Thrown level at an enemy as high as the hand or higher, the arc bent UP into him
//      (the kunai's point rising, turning toward the thrower), and a kunai that passed the end of
//      its arc between two updates was steered straight back at it (bout 358 at 08:36: the
//      trails hook back toward the player). Now the arc's middle is never below the line from the
//      hand to its end, by at least what gravity would drop it over the flight (Lift: a thrown
//      thing's arc, its point only ever turning forward and down, away from the thrower), and the
//      steer never sends it back against the arc's way (Steer).
//
// torso_gadgets.txt's words (after its numbers): "kunai_assist <0..1>", "kunai_most <1..5>",
// "kunai_speed <m/s, 0 the arrow's>", "kunai_range <m>", "kunai_cone <deg>",
// "kunai_recover <m>", "kunai_hand <cm>", "kunai_model own|game" (the owner, 2026-12-16 ~15:35:
// "Give kunai your darker model with rough metal": every kunai the mod draws is its own model,
// render/GadgetMeshData.h kKunaiOwn; `game` the models file's, where it has one).
//
// The pick (PickTarget, Toward), the arc (MakeArc, Lift, OverTheTop) and the steer (Steer) are
// shared with the bow's arrows (ArrowAim.h, the owner 2026-12-16: "Arrows should get the same
// kunai treatment"): an arc carries its projectile's own gravity and the most the steer may drive
// it (Arc::gravity, Arc::mostSpeed); the kunai's are kGravityCm and kMostSpeed, as before.

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>

#include "game/StuckFollow.h"

namespace tsv::kunai {

inline constexpr float kDegree = 0.0174532925f;
inline constexpr int kMostKunai = 5;           // the owner's cap, and the most the words allow
inline constexpr float kArrowSpeedCm = 5500.0f;  // until the game's own arrow speed is seen
inline constexpr float kChestCm = 130.0f;      // an enemy's chest above his feet
inline constexpr float kArmCm = 200.0f;        // a ground kunai is walked over once Jin was this far
inline constexpr float kBodyHandCm = 80.0f;    // a grip this near a downed body's root takes its kunai
inline constexpr float kHitCm = 90.0f;         // a flight that came this near its enemy's chest hit him
inline constexpr float kFlightMostS = 3.0f;    // a flight is followed at most this long
inline constexpr float kBend = 0.5f;           // the first control point, along the throw, of the distance
inline constexpr float kGravityCm = 980.0f;    // cm/s^2: the drop a thrown kunai's arc has at least
inline constexpr float kMostTurnCos = 0.5f;    // past its end, a kunai turns at most 60 degrees into it
inline constexpr float kMostSpeed = 1.6f;      // the steer drives a kunai at most this times its speed

struct Config {
    float assist = 1.0f;      // 0 the plain throw .. 1 always ends in the enemy
    int most = kMostKunai;    // kunai Jin may carry
    float speed = 0.0f;       // cm/s; 0: the game's arrow speed
    float rangeCm = 2500.0f;  // the farthest enemy taken
    float coneDeg = 90.0f;    // from the throw's line to the enemy's chest
    float recoverCm = 150.0f; // walked this near a downed body (or a ground kunai), it is taken
    float handCm = 25.0f;     // a grip this near a ground kunai takes it
    bool ownModel = true;     // kunai_model own (the mod's model) | game (the models file's)
};

// "<word> <text>": true when `word` stands alone in `text` followed by `value` (after a space,
// '=' or ':').
inline bool WordIs(const char* text, const char* word, const char* value) {
    if (!text || !word || !word[0] || !value) return false;
    for (const char* p = text; *p; ++p) {
        int n = 0;
        while (word[n] && p[n] == word[n]) ++n;
        if (word[n]) continue;
        if (p > text && (std::isalnum(static_cast<unsigned char>(p[-1])) || p[-1] == '_')) continue;
        const char* q = p + n;
        if (*q != ' ' && *q != '\t' && *q != '=' && *q != ':') continue;
        while (*q == ' ' || *q == '\t' || *q == '=' || *q == ':') ++q;
        int m = 0;
        while (value[m] && q[m] == value[m]) ++m;
        return !value[m] && !(std::isalnum(static_cast<unsigned char>(q[m])) || q[m] == '_');
    }
    return false;
}

// Where the value of "<word> <value>" starts in `text` (the word on its own, followed by a space,
// '=' or ':'), or null when the word is not there. WordValue's, and ArrowAim.h's words.
inline const char* WordAt(const char* text, const char* word) {
    if (!text || !word || !word[0]) return nullptr;
    for (const char* p = text; *p; ++p) {
        int n = 0;
        while (word[n] && p[n] == word[n]) ++n;
        if (word[n]) continue;
        if (p > text && (std::isalnum(static_cast<unsigned char>(p[-1])) || p[-1] == '_')) continue;
        const char* q = p + n;
        if (*q != ' ' && *q != '\t' && *q != '=' && *q != ':') continue;
        while (*q == ' ' || *q == '\t' || *q == '=' || *q == ':') ++q;
        return q;
    }
    return nullptr;
}

// "<word> <number>" anywhere in `text`: true and the number when it is there and a number.
inline bool WordValue(const char* text, const char* word, float* out) {
    const char* q = WordAt(text, word);
    if (!q) return false;
    char* end = nullptr;
    const double v = std::strtod(q, &end);
    if (end == q || !std::isfinite(v)) return false;
    *out = static_cast<float>(v);
    return true;
}

// The words, each kept at its default when missing or out of range.
inline Config Parse(const char* text) {
    Config c;
    float v = 0.0f;
    if (WordValue(text, "kunai_assist", &v) && v >= 0.0f && v <= 1.0f) c.assist = v;
    if (WordValue(text, "kunai_most", &v) && v >= 1.0f && v <= static_cast<float>(kMostKunai)) {
        c.most = static_cast<int>(v);
    }
    if (WordValue(text, "kunai_speed", &v) && (v == 0.0f || (v >= 10.0f && v <= 150.0f))) {
        c.speed = v * 100.0f;
    }
    if (WordValue(text, "kunai_range", &v) && v >= 3.0f && v <= 60.0f) c.rangeCm = v * 100.0f;
    if (WordValue(text, "kunai_cone", &v) && v >= 5.0f && v <= 180.0f) c.coneDeg = v;
    if (WordValue(text, "kunai_recover", &v) && v >= 0.5f && v <= 5.0f) c.recoverCm = v * 100.0f;
    if (WordValue(text, "kunai_hand", &v) && v >= 5.0f && v <= 60.0f) c.handCm = v;
    if (WordIs(text, "kunai_model", "game")) c.ownModel = false;
    return c;
}

// The speed a kunai leaves at (cm/s): the words', else the game's arrow speed (0 not seen yet),
// else kArrowSpeedCm. `why` says which, for the log.
inline float LaunchSpeed(const Config& c, float arrowSpeed, const char** why) {
    if (c.speed > 0.0f) {
        if (why) *why = "kunai_speed";
        return c.speed;
    }
    if (std::isfinite(arrowSpeed) && arrowSpeed >= 1500.0f && arrowSpeed <= 20000.0f) {
        if (why) *why = "the game's arrow speed";
        return arrowSpeed;
    }
    if (why) *why = "the arrow speed's default (no arrow of Jin's seen yet)";
    return kArrowSpeedCm;
}

// --- Small vector help ---------------------------------------------------------------------
inline float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline float Len(const float a[3]) { return std::sqrt(Dot(a, a)); }
inline float Dist(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return Len(d);
}
inline float Flat(const float a[3], const float b[3]) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]));
}
inline bool Unit(const float in[3], float out[3]) {
    const float l = Len(in);
    if (!(l > 1.0e-5f) || !std::isfinite(l)) return false;
    for (int k = 0; k < 3; ++k) out[k] = in[k] / l;
    return true;
}

// --- 1. Thrown or dropped ------------------------------------------------------------------
enum class Release { Throw, Drop };
inline const char* ReleaseName(Release r) { return r == Release::Throw ? "thrown" : "dropped"; }

// A kunai let go at `speed` (m/s, the fastest of the hand just before): thrown at `throwSpeed`
// or more, else dropped. Never put back: the owner, "no dud throws".
inline Release Decide(float speed, float throwSpeed) {
    return std::isfinite(speed) && speed >= throwSpeed ? Release::Throw : Release::Drop;
}

// --- 2. The nearest enemy ------------------------------------------------------------------
struct Pick {
    int index = -1;        // of the chest taken, -1 none
    float cm = 0.0f;       // to it
    float offDeg = 0.0f;   // from the throw's line
    int inRange = 0;       // how many were within range (for the log)
    int inCone = 0;        // and of them in the cone
};

// `point` from `from` against the unit `line`: false when it means nothing (at `from`, or not a
// number), else its distance in `cm` and the cosine of its angle off the line in `cosOff`.
inline bool Toward(const float from[3], const float line[3], const float point[3], float* cm, float* cosOff) {
    const float d[3] = {point[0] - from[0], point[1] - from[1], point[2] - from[2]};
    *cm = Len(d);
    if (!std::isfinite(*cm) || *cm < 1.0f) return false;
    *cosOff = Dot(d, line) / *cm;
    return true;
}

// The degrees of an angle from its cosine.
inline float DegreesOf(float cosine) {
    return std::acos(cosine > 1.0f ? 1.0f : (cosine < -1.0f ? -1.0f : cosine)) / kDegree;
}

// `from` the hand, `dir` the throw's line (any length), `chests` the living hostiles' chests
// (cm, the game's space). The nearest within `rangeCm` whose chest lies within `coneDeg` of the
// line.
inline Pick PickTarget(const float from[3], const float dir[3], const float (*chests)[3], int count,
                       float rangeCm, float coneDeg) {
    Pick pick;
    float line[3];
    if (!Unit(dir, line) || !chests) return pick;
    const float cosCone = std::cos(coneDeg * kDegree);
    for (int i = 0; i < count; ++i) {
        float cm = 0.0f, c = 0.0f;
        if (!Toward(from, line, chests[i], &cm, &c) || cm > rangeCm) continue;
        ++pick.inRange;
        if (c < cosCone - 1.0e-6f) continue;
        ++pick.inCone;
        if (pick.index < 0 || cm < pick.cm) {
            pick.index = i;
            pick.cm = cm;
            pick.offDeg = DegreesOf(c);
        }
    }
    return pick;
}

// --- 2. The arc ----------------------------------------------------------------------------
// A quadratic curve from the hand (p0) through a control point along the throw (p1) to its end:
// the enemy's chest (moving: given each frame), or with less assist a point between the
// straight throw's and his.
struct Arc {
    bool aimed = false;      // an enemy was taken (else straight along the throw)
    float p0[3] = {};
    float p1[3] = {};
    float straight[3] = {};  // the straight throw's point at the enemy's distance
    float dir[3] = {1.0f, 0.0f, 0.0f};  // the throw's line (unit)
    float speed = kArrowSpeedCm;
    float seconds = 0.0f;    // the flight to the end, at launch
    float assist = 1.0f;
    float gravity = kGravityCm;   // cm/s^2 down: the projectile's own (its arc bows over by its drop)
    float mostSpeed = kMostSpeed; // the steer drives it at most this times `speed`
};

inline void Bezier(const float p0[3], const float p1[3], const float p2[3], float u, float out[3]) {
    const float a = (1.0f - u) * (1.0f - u), b = 2.0f * (1.0f - u) * u, c = u * u;
    for (int k = 0; k < 3; ++k) out[k] = a * p0[k] + b * p1[k] + c * p2[k];
}

inline float CurveLength(const float p0[3], const float p1[3], const float p2[3]) {
    float last[3] = {p0[0], p0[1], p0[2]}, sum = 0.0f;
    for (int i = 1; i <= 16; ++i) {
        float p[3];
        Bezier(p0, p1, p2, static_cast<float>(i) / 16.0f, p);
        sum += Dist(p, last);
        for (int k = 0; k < 3; ++k) last[k] = p[k];
    }
    return sum;
}

// Where the arc ends now, from the enemy's chest now.
inline void EndOf(const Arc& arc, const float chest[3], float out[3]) {
    const float a = arc.assist < 0.0f ? 0.0f : (arc.assist > 1.0f ? 1.0f : arc.assist);
    for (int k = 0; k < 3; ++k) out[k] = arc.straight[k] + (chest[k] - arc.straight[k]) * a;
}

// 7. How high the control point stands at least over the middle of the line from `p0` to `end`
// (game world, z up): a quadratic's middle lies half that over the line, so twice the drop
// gravity gives a flight of `seconds` at its middle (g t^2 / 8): g t^2 / 4. That is the control
// point of the thrown thing's own parabola from `p0` to `end` in `seconds`. `gravity` cm/s^2.
inline float Lift(float seconds, float gravity = kGravityCm) {
    const float t = std::isfinite(seconds) && seconds > 0.0f ? seconds : 0.0f;
    const float g = std::isfinite(gravity) && gravity > 0.0f ? gravity : 0.0f;
    return g * t * t * 0.25f;
}

// The control point `p1` raised so the arc from `p0` to `end` bows up over that line, never
// down below it (a throw at an enemy above the hand's line arcs over into him, not up into
// him). Its place across the line (a throw to his side) stays. `seconds` the flight's.
inline void OverTheTop(const float p0[3], const float end[3], float seconds, float p1[3],
                       float gravity = kGravityCm) {
    const float mid = 0.5f * (p0[2] + end[2]);
    const float least = mid + Lift(seconds, gravity);
    if (p1[2] < least) p1[2] = least;
}

// The arc's way at `u` (0..1), any length: the curve's derivative.
inline void WayAt(const float p0[3], const float p1[3], const float p2[3], float u, float out[3]) {
    for (int k = 0; k < 3; ++k) out[k] = 2.0f * (1.0f - u) * (p1[k] - p0[k]) + 2.0f * u * (p2[k] - p1[k]);
}

// The arc of a throw from `from` along `dir` at `speed` (cm/s) to `chest` (null: no enemy,
// straight). False for a line or speed that means nothing. `gravity` (cm/s^2) and `mostSpeed`
// (times `speed`) are the projectile's: the kunai's by default, an arrow's own (ArrowAim.h).
inline bool MakeArc(const float from[3], const float dir[3], const float* chest, float speed,
                    float assist, Arc* out, float gravity = kGravityCm, float mostSpeed = kMostSpeed) {
    Arc arc;
    if (!Unit(dir, arc.dir) || !(speed > 1.0f) || !std::isfinite(speed)) return false;
    arc.speed = speed;
    arc.assist = assist;
    arc.gravity = std::isfinite(gravity) && gravity >= 0.0f ? gravity : kGravityCm;
    arc.mostSpeed = std::isfinite(mostSpeed) && mostSpeed >= 1.0f ? mostSpeed : kMostSpeed;
    for (int k = 0; k < 3; ++k) arc.p0[k] = from[k];
    if (!chest) {
        for (int k = 0; k < 3; ++k) {
            arc.straight[k] = from[k] + arc.dir[k] * 1000.0f;
            arc.p1[k] = from[k] + arc.dir[k] * 500.0f;
        }
        arc.seconds = 1000.0f / speed;
        *out = arc;
        return true;
    }
    const float d = Dist(chest, from);
    if (!(d > 1.0f) || !std::isfinite(d)) return false;
    arc.aimed = true;
    for (int k = 0; k < 3; ++k) {
        arc.straight[k] = from[k] + arc.dir[k] * d;
        arc.p1[k] = from[k] + arc.dir[k] * (kBend * d);
    }
    float end[3];
    EndOf(arc, chest, end);
    // 7. Over the top: by the straight line's time, the curve's own after.
    OverTheTop(arc.p0, end, Dist(end, arc.p0) / speed, arc.p1, arc.gravity);
    arc.seconds = CurveLength(arc.p0, arc.p1, end) / speed;
    *out = arc;
    return true;
}

// The velocity (cm/s) to give the kunai now, `t` s after its launch, at `now` (its place), so it
// is on the arc `dt` s later. Past the end it keeps on toward the end at the arc's speed (into
// the enemy). Never more than the arc's `mostSpeed` (1.6 for a kunai) times its speed. `chest` the
// enemy's chest now (null: none, the straight line's end).
inline void Steer(const Arc& arc, const float* chest, float t, float dt, const float now[3],
                  float out[3]) {
    float end[3];
    if (arc.aimed && chest) {
        EndOf(arc, chest, end);
    } else {
        for (int k = 0; k < 3; ++k) end[k] = arc.straight[k];
    }
    if (!(dt > 1.0e-4f) || !std::isfinite(dt)) dt = 1.0f / 90.0f;
    const float seconds = arc.seconds > 1.0e-3f ? arc.seconds : 1.0e-3f;
    const float u = (t + dt) / seconds;
    float v[3];
    if (u < 1.0f) {
        float want[3];
        Bezier(arc.p0, arc.p1, end, u, want);
        for (int k = 0; k < 3; ++k) v[k] = (want[k] - now[k]) / dt;
        // 7. Never back against the arc's way (a kunai ahead of its place on the curve waits
        // for it by flying on along the curve, not by turning round).
        float way[3], wayUnit[3];
        WayAt(arc.p0, arc.p1, end, u, way);
        if (Unit(way, wayUnit) && Dot(v, wayUnit) <= 0.0f) {
            for (int k = 0; k < 3; ++k) v[k] = wayUnit[k] * arc.speed;
        }
    } else {
        // Past its end: into the end while it is still ahead along the arc's last way (within
        // 60 degrees), else on along that way; never back toward the thrower (7.).
        float last[3], lastUnit[3];
        for (int k = 0; k < 3; ++k) last[k] = end[k] - arc.p1[k];
        if (!Unit(last, lastUnit)) {
            for (int k = 0; k < 3; ++k) lastUnit[k] = arc.dir[k];
        }
        const float to[3] = {end[0] - now[0], end[1] - now[1], end[2] - now[2]};
        float line[3];
        const bool ahead = Unit(to, line) && Len(to) >= 1.0f && Dot(line, lastUnit) >= kMostTurnCos;
        if (!ahead) {
            for (int k = 0; k < 3; ++k) line[k] = lastUnit[k];
        }
        for (int k = 0; k < 3; ++k) v[k] = line[k] * arc.speed;
    }
    const float s = Len(v), most = arc.mostSpeed * arc.speed;
    if (s > most && s > 0.0f) {
        for (int k = 0; k < 3; ++k) v[k] *= most / s;
    }
    for (int k = 0; k < 3; ++k) out[k] = v[k];
}

// How far the arc bends: the most its curve strays from the straight line hand-to-end (cm), for
// the log.
inline float Bow(const Arc& arc, const float end[3]) {
    float line[3] = {end[0] - arc.p0[0], end[1] - arc.p0[1], end[2] - arc.p0[2]};
    float unit[3];
    if (!Unit(line, unit)) return 0.0f;
    float most = 0.0f;
    for (int i = 1; i < 16; ++i) {
        float p[3];
        Bezier(arc.p0, arc.p1, end, static_cast<float>(i) / 16.0f, p);
        const float d[3] = {p[0] - arc.p0[0], p[1] - arc.p0[1], p[2] - arc.p0[2]};
        const float along = Dot(d, unit);
        const float off[3] = {d[0] - unit[0] * along, d[1] - unit[1] * along, d[2] - unit[2] * along};
        const float o = Len(off);
        if (o > most) most = o;
    }
    return most;
}

// --- 4. The count --------------------------------------------------------------------------
// The count the game may set: never over `most` (-1 not known stays).
inline int CapCount(int wanted, int most) {
    if (wanted < 0 || most < 1) return wanted;
    return wanted > most ? most : wanted;
}

// Models on the forearm: one per kunai carried, at most `most`, less the one in a hand.
inline int WornShown(int count, int most, bool inHand) {
    if (count < 0) count = 1;  // not known: one, as before
    int n = count > most ? most : count;
    if (inHand) --n;
    return n < 0 ? 0 : n;
}

// The worn row (the owner, bout 366: "Kunai disappear when I pick up one, it should just remove one
// and so on"): one model per kunai carried, at most `most`, less those `held` in the hands (a
// multi-hold holds up to 3), so each take removes one and each put-back brings it back. A count not
// known (-1: infinite_arrows.txt `all` with none left, or not readable) shows the most.
inline int WornRow(int count, int most, int held) {
    if (most < 0) most = 0;
    int n = count < 0 || count > most ? most : count;
    n -= held < 0 ? 0 : held;
    return n < 0 ? 0 : n;
}

// The `i`-th of `n` worn kunai: its offset (cm) across the forearm (along the worn pose's X) and
// along it (its Z), side by side and a little staggered, the middle one on the old place.
inline constexpr float kWornSpacing = 1.9f;
inline constexpr float kWornStagger = 1.2f;
inline void WornOffset(int i, int n, float* across, float* along) {
    const float mid = 0.5f * static_cast<float>(n - 1);
    *across = (static_cast<float>(i) - mid) * kWornSpacing;
    *along = (i % 2 == 0 ? 0.0f : 1.0f) * kWornStagger;
}

// A recovered kunai is taken while the count is under `most` (or not known).
inline bool CanTake(int count, int most) { return count < 0 || count < most; }

// --- 5., 6. Kunai in the world -------------------------------------------------------------
struct Lying {
    bool used = false;
    bool onBody = false;    // stuck in an enemy (else on the ground)
    uintptr_t who = 0;      // the enemy, with onBody
    float at[3] = {};       // the ground place, or the body's place (his feet) as last read
    bool armed = false;     // a ground kunai: Jin has been kArmCm away since (walking takes it)
    uint32_t id = 0;
    stuck::Hold hold;       // with onBody: the bone it is fastened to (StuckFollow.h)
};

enum class Take { None, Walked, Hand };
inline const char* TakeName(Take t) {
    return t == Take::Walked ? "walked over" : t == Take::Hand ? "taken by hand" : "none";
}

// Whether `k` is taken now: `feet` Jin's feet, `hands` the grips just pressed (null each if not),
// `down` the body's enemy is down (or dead). Ground: a grip within handCm, or walked within
// recoverCm once armed. A body: only when down, walked within recoverCm or a grip within
// kBodyHandCm of his place.
inline Take TakeNow(const Config& c, const Lying& k, const float feet[3], const float* hands[2],
                    bool down) {
    if (!k.used) return Take::None;
    if (k.onBody) {
        if (!down) return Take::None;
        for (int s = 0; s < 2; ++s) {
            if (hands[s] && Dist(hands[s], k.at) <= kBodyHandCm + 100.0f &&
                Flat(hands[s], k.at) <= kBodyHandCm) {
                return Take::Hand;
            }
        }
        return feet && Flat(feet, k.at) <= c.recoverCm ? Take::Walked : Take::None;
    }
    for (int s = 0; s < 2; ++s) {
        if (hands[s] && Dist(hands[s], k.at) <= c.handCm) return Take::Hand;
    }
    return k.armed && feet && Flat(feet, k.at) <= c.recoverCm ? Take::Walked : Take::None;
}

class Field {
public:
    static constexpr int kMost = 8;

    // A kunai on the ground at `at`. Returns its id (the oldest goes when full).
    uint32_t AddGround(const float at[3]) { return Add(false, 0, at); }
    // A kunai in enemy `who`, whose place is `at`; `hold` the bone it is fastened to (StuckFollow.h).
    uint32_t AddOnBody(uintptr_t who, const float at[3]) { return Add(true, who, at); }
    uint32_t AddOnBody(uintptr_t who, const float at[3], const stuck::Hold& hold) {
        const uint32_t id = Add(true, who, at);
        if (Lying* k = Find(id)) k->hold = hold;
        return id;
    }
    // The kunai of id `id`, or null (taken back, or pushed out by a newer one).
    Lying* Find(uint32_t id) {
        for (Lying& k : k_) {
            if (k.used && k.id == id) return &k;
        }
        return nullptr;
    }

    // Each frame: a ground kunai is armed once Jin is kArmCm away.
    void Arm(const float feet[3]) {
        for (Lying& k : k_) {
            if (k.used && !k.onBody && !k.armed && Flat(feet, k.at) > kArmCm) k.armed = true;
        }
    }
    // A body gone (the game removed it): its kunai lie on the ground where it was, armed.
    int BodyGone(uintptr_t who) {
        int n = 0;
        for (Lying& k : k_) {
            if (k.used && k.onBody && k.who == who) {
                k.onBody = false;
                k.who = 0;
                k.armed = true;
                ++n;
            }
        }
        return n;
    }
    void Remove(int i) { k_[i] = Lying{}; }
    int Count() const {
        int n = 0;
        for (const Lying& k : k_) n += k.used ? 1 : 0;
        return n;
    }
    Lying& at(int i) { return k_[i]; }
    const Lying& at(int i) const { return k_[i]; }
    void Clear() {
        for (Lying& k : k_) k = Lying{};
    }

private:
    uint32_t Add(bool onBody, uintptr_t who, const float at[3]) {
        int slot = -1;
        for (int i = 0; i < kMost; ++i) {
            if (!k_[i].used) {
                slot = i;
                break;
            }
        }
        if (slot < 0) {  // full: the oldest goes
            slot = 0;
            for (int i = 1; i < kMost; ++i) {
                if (k_[i].id < k_[slot].id) slot = i;
            }
        }
        Lying k;
        k.used = true;
        k.onBody = onBody;
        k.who = who;
        for (int j = 0; j < 3; ++j) k.at[j] = at[j];
        k.id = ++next_;
        k_[slot] = k;
        return k.id;
    }
    Lying k_[kMost];
    uint32_t next_ = 0;
};

}  // namespace tsv::kunai
