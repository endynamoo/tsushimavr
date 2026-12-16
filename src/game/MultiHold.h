#pragma once

// Multi-hold (multi_hold.txt; the owner 2026-12-16, in the headset: "Use the trigger to grab
// multiples ... so the bow can begin to be reworked with skills and multi-nocking"). One system
// for every item a hand can hold more than one of: today the kunai and the arrows. No game or
// Windows code here, so it is tested on its own (tests/multi_hold_selftest.cpp). The game side is
// xr/HeadTracking.cpp (PlayGadgets, PlayBowGrips: the counts, the triggers, the throws) and
// game/CameraProbe.cpp (the meshes between the fingers, the fanned throws and the extra arrows).
//
//   take     the grip takes one as before (the kunai on the left forearm, an arrow at the quiver)
//   more     while that grip is held at the source (Counter's `atSource`), each press of the same
//            hand's trigger adds one more (a haptic tick), up to the item's most (kunai_max 3,
//            arrows_max 4) and never more than the player has (Limit: the game's own count, the
//            kunai's KunaiClipSize-capped stock or the bow's arrows). The trigger pressed there
//            does not reach the game (no attack while counting)
//   show     each held one is drawn between the fingers, its slot from the hand's own knuckles
//            (Slots), so it follows the hand: kunai fanned out of the fist like claws, handles in
//            the fist and blades out between the knuckles; arrows parallel, one in each gap
//            (index-middle, middle-ring, ring-little) and the 4th over the index knuckle under
//            the thumb, nocks toward the wrist: with the fist up, a column
//   use      kunai: the throw lets go of all of them in a fan around the throw's line (Fan),
//            each arcing into its own nearest enemy where there are several (PickUntaken); or,
//            with `kunai_volley 0`, one after another along the line, `kunai_gap_ms` apart.
//            Arrows: the nocked shot fires them all in a fan `fan_deg` apart, centred on the aim;
//            the game shoots its own arrow, and the rest are made through the mod's projectile
//            spawn (SmokeAtPointGame.h Throw) with the game's own damage
//   put back a let-go with no throw (the kunai) or no shot (an arrow put away or let down) puts
//            them all back: nothing was spent, so the count stays
//
// Space for the slots: Jin's model space, cm (X forward, Y left, Z up), as the hands' targets
// (NativeArms.h HandTarget) and his joints.

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/KunaiArc.h"

namespace tsv::multihold {

inline constexpr float kDegree = 0.0174532925f;

enum class Kind { None = 0, Kunai = 1, Arrow = 2 };

inline const char* KindName(Kind kind) {
    switch (kind) {
        case Kind::Kunai: return "kunai";
        case Kind::Arrow: return "arrow";
        case Kind::None: return "nothing";
    }
    return "?";
}

inline constexpr int kMostKunai = 3;   // one per finger gap
inline constexpr int kMostArrows = 4;  // the three gaps and the thumb's
inline constexpr int kSlots = 4;       // 0..2 the gaps from the index side, 3 the thumb's

// ---------------------------------------------------------------------------------------
// The settings: multi_hold.txt, read live (every 2 s). The file there is the feature on; the
// word `off` turns it off. Each word is kept at its default when missing or out of range.

struct Config {
    bool on = false;
    int kunaiMax = kMostKunai;    // kunai_max 1..3
    int arrowsMax = kMostArrows;  // arrows_max 1..4
    float fanDeg = 4.0f;          // fan_deg 0..20: the arrows' fan, degrees between two
    float kunaiFanDeg = 8.0f;     // kunai_fan_deg 0..45: the kunai's fan, degrees between two
    bool volley = true;           // kunai_volley 1: all at once in a fan; 0: one after another
    uint32_t gapMs = 120;         // kunai_gap_ms 40..600: between two, with kunai_volley 0
    float sourceShare = 2.0f;     // source_share 1..4: "at the source" is within this many times
                                  // the take's own reach
};

inline bool HasWord(const char* text, const char* word) {
    if (!text || !word || !word[0]) return false;
    for (const char* p = text; *p; ++p) {
        int n = 0;
        while (word[n] && p[n] == word[n]) ++n;
        if (word[n]) continue;
        const bool before = p == text || !(std::isalnum(static_cast<unsigned char>(p[-1])) || p[-1] == '_');
        const char after = p[n];
        const bool end = !(std::isalnum(static_cast<unsigned char>(after)) || after == '_');
        if (before && end) return true;
    }
    return false;
}

inline Config Parse(bool exists, const char* text) {
    Config c;
    c.on = exists && !HasWord(text, "off");
    float v = 0.0f;
    if (kunai::WordValue(text, "kunai_max", &v) && v >= 1.0f && v <= static_cast<float>(kMostKunai)) {
        c.kunaiMax = static_cast<int>(v);
    }
    if (kunai::WordValue(text, "arrows_max", &v) && v >= 1.0f && v <= static_cast<float>(kMostArrows)) {
        c.arrowsMax = static_cast<int>(v);
    }
    if (kunai::WordValue(text, "fan_deg", &v) && v >= 0.0f && v <= 20.0f) c.fanDeg = v;
    if (kunai::WordValue(text, "kunai_fan_deg", &v) && v >= 0.0f && v <= 45.0f) c.kunaiFanDeg = v;
    if (kunai::WordValue(text, "kunai_volley", &v) && (v == 0.0f || v == 1.0f)) c.volley = v == 1.0f;
    if (kunai::WordValue(text, "kunai_gap_ms", &v) && v >= 40.0f && v <= 600.0f) {
        c.gapMs = static_cast<uint32_t>(v);
    }
    if (kunai::WordValue(text, "source_share", &v) && v >= 1.0f && v <= 4.0f) c.sourceShare = v;
    return c;
}

inline bool operator==(const Config& a, const Config& b) {
    return a.on == b.on && a.kunaiMax == b.kunaiMax && a.arrowsMax == b.arrowsMax &&
           a.fanDeg == b.fanDeg && a.kunaiFanDeg == b.kunaiFanDeg && a.volley == b.volley &&
           a.gapMs == b.gapMs && a.sourceShare == b.sourceShare;
}
inline bool operator!=(const Config& a, const Config& b) { return !(a == b); }

inline int Most(const Config& c, Kind kind) {
    return kind == Kind::Kunai ? c.kunaiMax : kind == Kind::Arrow ? c.arrowsMax : 1;
}

// ---------------------------------------------------------------------------------------
// The count.

// How many a hand may hold: the item's most, never more than the player has (`stock`, the
// game's count; -1 not known or not used up: the most). At least the one the grip took.
inline int Limit(int most, int stock) {
    if (most < 1) most = 1;
    if (stock < 0) return most;
    const int n = stock < most ? stock : most;
    return n < 1 ? 1 : n;
}

// The hand is at its source: within `share` times the take's reach (cm) of it (-1 not known).
inline bool AtSource(float cm, float reach, float share) {
    return cm >= 0.0f && std::isfinite(cm) && cm <= reach * share;
}

// The trigger's press and let-go, as the gourd's (TorsoGadgets.h kRtPress, kRtLetGo, kRtFree).
inline constexpr float kPress = 0.6f;
inline constexpr float kLetGo = 0.3f;
inline constexpr float kFree = 0.05f;

enum class Event {
    None,
    Started,  // the grip took the first
    Added,    // a trigger press at the source added one (`count` now)
    Full,     // a press at the source with the most held already
    NoStock,  // a press at the source with all the player has held already
    Ended,    // the hand holds none of them any more (`ended`: how many it held)
};

inline const char* EventName(Event e) {
    switch (e) {
        case Event::None: return "none";
        case Event::Started: return "started";
        case Event::Added: return "added";
        case Event::Full: return "full";
        case Event::NoStock: return "none left to add";
        case Event::Ended: return "ended";
    }
    return "?";
}

struct Input {
    bool holding = false;   // the hand holds the item (the grip took it and is still held)
    bool atSource = false;  // and is at its source (the forearm's kunai, the quiver)
    float trigger = 0.0f;   // the same hand's trigger, the player's own (0..1)
    int most = 1;           // Most(config, kind)
    int stock = -1;         // the player's count (-1 not known)
};

struct Output {
    Event event = Event::None;
    int count = 0;           // held now (0: none)
    int limit = 1;           // Limit(most, stock) now
    int ended = 0;           // with Ended: how many were held
    bool keepTrigger = false;  // the trigger does not reach the game now
};

class Counter {
public:
    Output Update(const Input& in) {
        Output out;
        const bool was = down_;
        down_ = in.trigger >= (was ? kLetGo : kPress);
        const bool pressed = down_ && !was;
        out.limit = Limit(in.most, in.stock);
        if (!in.holding) {
            if (count_ > 0) {
                out.event = Event::Ended;
                out.ended = count_;
            }
            count_ = 0;
        } else if (count_ == 0) {
            count_ = 1;
            out.event = Event::Started;
        }
        if (in.holding && pressed && in.atSource) {
            kept_ = true;  // a press at the source is the count's until fully let go
            if (count_ < out.limit) {
                ++count_;
                out.event = Event::Added;
            } else {
                out.event = count_ >= (in.most < 1 ? 1 : in.most) ? Event::Full : Event::NoStock;
            }
        }
        if (!(in.trigger > kFree)) {
            kept_ = false;
        }
        out.keepTrigger = (in.holding && in.atSource) || kept_;
        out.count = count_;
        return out;
    }
    int count() const { return count_; }
    void Reset() {
        count_ = 0;
        kept_ = false;
        down_ = false;
    }

private:
    int count_ = 0;
    bool down_ = false;
    bool kept_ = false;
};

// ---------------------------------------------------------------------------------------
// The fan.

// The i-th of n's offset (degrees) in a fan `deg` apart, centred on the aim.
inline float FanOffset(int i, int n, float deg) {
    if (n < 2) return 0.0f;
    return (static_cast<float>(i) - 0.5f * static_cast<float>(n - 1)) * deg;
}

// The kunai of a volley, each on its own hand's side (the owner, 2026-12-16: "Kunai need the
// OPPOSITE rotating math"): kunai i is held in gap i from the index, the thumb's side (KunaiPose
// fans it that way). The right hand's thumb side is its left in a throw (palm down or forward),
// the left hand's its right; the fan turns + to the left (FanDir), so the right hand's offsets
// are FanOffset's turned over. Before, the right hand's index-side kunai left to the right and
// its little-finger one to the left: the fan crossed over itself at the hand.
inline float VolleyOffset(int i, int n, float deg, int side) {
    const float offset = FanOffset(i, n, deg);
    return side == 1 ? -offset : offset;
}

// The one of n nearest the middle (the game's own arrow takes it; with an even n, the one just
// left of the middle).
inline int CenterIndex(int n) { return n < 1 ? 0 : (n - 1) / 2; }

inline float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline float Len(const float a[3]) { return std::sqrt(Dot(a, a)); }
inline void Cross(const float a[3], const float b[3], float out[3]) {
    const float c[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    std::memcpy(out, c, sizeof(c));
}
inline bool Unit(float v[3]) {
    const float l = Len(v);
    if (!(l > 1.0e-5f) || !std::isfinite(l)) return false;
    for (int k = 0; k < 3; ++k) v[k] /= l;
    return true;
}

// `v` turned about the unit `axis` by `rad`.
inline void Turn(const float v[3], const float axis[3], float rad, float out[3]) {
    const float c = std::cos(rad), s = std::sin(rad);
    float k[3];
    Cross(axis, v, k);
    const float d = Dot(axis, v);
    float r[3];
    for (int i = 0; i < 3; ++i) r[i] = v[i] * c + k[i] * s + axis[i] * d * (1.0f - c);
    std::memcpy(out, r, sizeof(r));
}

// `dir` turned `deg` about the world's `up` (a level fan: + turns toward the left of the line, by
// the right hand's rule about up). Its length is kept. False (and `dir` as it is) when the line
// is straight up or down, where a level turn means nothing.
inline bool FanDir(const float dir[3], const float up[3], float deg, float out[3]) {
    std::memcpy(out, dir, sizeof(float) * 3);
    float u[3] = {up[0], up[1], up[2]};
    float d[3] = {dir[0], dir[1], dir[2]};
    const float length = Len(d);
    if (!Unit(u) || !Unit(d) || std::fabs(Dot(u, d)) > 0.995f) return deg == 0.0f;
    float turned[3];
    Turn(d, u, deg * kDegree, turned);
    for (int k = 0; k < 3; ++k) out[k] = turned[k] * length;
    return true;
}

// The degrees between two lines.
inline float Apart(const float a[3], const float b[3]) {
    const float la = Len(a), lb = Len(b);
    if (!(la > 1.0e-6f) || !(lb > 1.0e-6f)) return 0.0f;
    float c = Dot(a, b) / (la * lb);
    c = c > 1.0f ? 1.0f : (c < -1.0f ? -1.0f : c);
    return std::acos(c) / kDegree;
}

// The kunai of one volley each take their own enemy where there are enough: the nearest in the
// cone of its own line that no earlier kunai of the volley took (`taken`, by index, may be null);
// when every one in its cone is taken, the nearest of them (two may share one).
inline kunai::Pick PickUntaken(const float from[3], const float dir[3], const float (*chests)[3], int count,
                               float rangeCm, float coneDeg, const bool* taken) {
    constexpr int kMost = 32;
    if (count > kMost) count = kMost;
    float free[kMost][3];
    int index[kMost];
    int n = 0;
    for (int i = 0; i < count; ++i) {
        if (taken && taken[i]) continue;
        std::memcpy(free[n], chests[i], sizeof(free[n]));
        index[n++] = i;
    }
    kunai::Pick pick = kunai::PickTarget(from, dir, free, n, rangeCm, coneDeg);
    if (pick.index >= 0) {
        pick.index = index[pick.index];
        return pick;
    }
    return kunai::PickTarget(from, dir, chests, count, rangeCm, coneDeg);
}

// The game's quick-fire ammo (TorsoGadgets.h AmmoName: 0 Arrow, 1 FireArrow, 4 SpiritArrow) for
// an extra arrow of the bow's craft kind (QuiverMesh.h: 0 normal, 1 fire, 2 heavy, 3 piercing,
// 4 explosive, 5 spirit). Kinds with no ammo of their own are the plain arrow.
inline int ArrowAmmo(int craftKind) {
    switch (craftKind) {
        case 1: return 1;
        case 5: return 4;
        default: return 0;
    }
}

// ---------------------------------------------------------------------------------------
// The slots between the fingers.

// A hand as posed: its wrist and the base joints of its four fingers (the knuckles: index,
// middle, ring, little; FingerPose.h's kChain[f][1]), model space.
struct Hand {
    int side = 1;  // 0 left, 1 right
    float wrist[3] = {};
    float knuckle[4][3] = {};
};

// The hand's own axes: `forward` from the wrist through the knuckles' middle, `across` along the
// knuckles toward the index (the thumb's side), `back` out of the back of the hand.
inline bool HandAxes(const Hand& h, float forward[3], float across[3], float back[3]) {
    for (int k = 0; k < 3; ++k) {
        const float mid = 0.25f * (h.knuckle[0][k] + h.knuckle[1][k] + h.knuckle[2][k] + h.knuckle[3][k]);
        forward[k] = mid - h.wrist[k];
        across[k] = h.knuckle[0][k] - h.knuckle[3][k];
    }
    if (!Unit(forward)) return false;
    const float along = Dot(across, forward);
    for (int k = 0; k < 3; ++k) across[k] -= forward[k] * along;
    if (!Unit(across)) return false;
    // Right hand palm down (X forward, the thumb to +Y): forward x across is +Z, out of its back;
    // the left hand is the mirror.
    Cross(forward, across, back);
    if (h.side == 0) {
        for (int k = 0; k < 3; ++k) back[k] = -back[k];
    }
    return Unit(back);
}

inline constexpr float kGapPalm = 1.5f;    // cm a gap's slot lies toward the palm from the knuckles
inline constexpr float kThumbBack = 1.2f;  // cm the thumb's slot lies over the index knuckle
inline constexpr float kThumbOut = 0.5f;   // of the index-middle spacing, out past the index
inline constexpr float kKunaiBack = 3.0f;  // cm the kunai's handle middle lies behind its gap
inline constexpr float kClawDeg = 12.0f;   // degrees between two kunai blades fanned out

// A slot's place and turn (model space): `z` along the hand (forward), `x` across it toward the
// thumb, `y` = z x x.
struct Pose {
    float at[3] = {};
    float x[3] = {1.0f, 0.0f, 0.0f};
    float y[3] = {0.0f, 1.0f, 0.0f};
    float z[3] = {0.0f, 0.0f, 1.0f};
};

// Slot `slot` (0..2: the index-middle, middle-ring and ring-little gaps; 3: over the index
// knuckle, under the thumb). False if the hand's joints say nothing usable.
inline bool SlotAt(const Hand& h, int slot, Pose* out) {
    float f[3], a[3], b[3];
    if (slot < 0 || slot >= kSlots || !HandAxes(h, f, a, b)) return false;
    for (int k = 0; k < 3; ++k) {
        if (slot < 3) {
            out->at[k] = 0.5f * (h.knuckle[slot][k] + h.knuckle[slot + 1][k]) - b[k] * kGapPalm;
        } else {
            out->at[k] = h.knuckle[0][k] + kThumbOut * (h.knuckle[0][k] - h.knuckle[1][k]) + b[k] * kThumbBack;
        }
        out->z[k] = f[k];
        out->x[k] = a[k];
        if (!std::isfinite(out->at[k])) return false;
    }
    Cross(out->z, out->x, out->y);
    return true;
}

// The i-th of n kunai held as claws: in gap i, its handle (the shape's 0) kKunaiBack behind the
// knuckles in the fist and its blade (the shape's +Z) out between them, fanned kClawDeg apart
// across the hand about its back (the middle one straight on).
inline bool KunaiPose(const Hand& h, int i, int n, Pose* out) {
    if (i < 0 || i >= 3 || n < 1) return false;
    Pose slot;
    float f[3], a[3], b[3];
    if (!SlotAt(h, i, &slot) || !HandAxes(h, f, a, b)) return false;
    const float rad = FanOffset(i, n < 3 ? n : 3, -kClawDeg) * kDegree;  // index side toward the thumb
    float z[3], x[3];
    // About the back, + turns forward toward the thumb's side (the left hand's back is mirrored).
    Turn(f, b, h.side == 1 ? rad : -rad, z);
    Turn(a, b, h.side == 1 ? rad : -rad, x);
    for (int k = 0; k < 3; ++k) {
        out->at[k] = slot.at[k] - f[k] * kKunaiBack;
        out->z[k] = z[k];
        out->x[k] = x[k];
    }
    Cross(out->z, out->x, out->y);
    return true;
}

// An extra arrow held (render/GadgetMeshData.h kArrowHeld: its 0 where the fingers hold it, its
// nock toward +Z): the i-th extra (0..2) in gap i, its nock toward the wrist, all parallel.
inline bool ArrowPose(const Hand& h, int i, Pose* out) {
    if (i < 0 || i >= 3) return false;
    Pose slot;
    if (!SlotAt(h, i, &slot)) return false;
    for (int k = 0; k < 3; ++k) {
        out->at[k] = slot.at[k];
        out->z[k] = -slot.z[k];
        out->x[k] = slot.x[k];
    }
    Cross(out->z, out->x, out->y);
    return true;
}

// ---------------------------------------------------------------------------------------
// The knuckles kept between two poses of the hand: in the frame of the hand's target (its wrist,
// along its fingers, toward its thumb), so the knuckles seen after the fingers were posed follow
// the next image's target (the slots are placed before the hands are posed).

struct Basis {
    float at[3] = {};
    float f[3] = {1.0f, 0.0f, 0.0f};  // along the fingers
    float t[3] = {0.0f, 1.0f, 0.0f};  // toward the thumb, square to f
    float n[3] = {0.0f, 0.0f, 1.0f};  // f x t
};

inline bool TargetBasis(const float wrist[3], const float fingers[3], const float thumb[3], Basis* out) {
    std::memcpy(out->at, wrist, sizeof(out->at));
    std::memcpy(out->f, fingers, sizeof(out->f));
    if (!Unit(out->f)) return false;
    std::memcpy(out->t, thumb, sizeof(out->t));
    const float along = Dot(out->t, out->f);
    for (int k = 0; k < 3; ++k) out->t[k] -= out->f[k] * along;
    if (!Unit(out->t)) return false;
    Cross(out->f, out->t, out->n);
    return Unit(out->n);
}

inline void ToLocal(const Basis& b, const float p[3], float out[3]) {
    const float d[3] = {p[0] - b.at[0], p[1] - b.at[1], p[2] - b.at[2]};
    out[0] = Dot(d, b.f);
    out[1] = Dot(d, b.t);
    out[2] = Dot(d, b.n);
}

inline void FromLocal(const Basis& b, const float l[3], float out[3]) {
    for (int k = 0; k < 3; ++k) out[k] = b.at[k] + b.f[k] * l[0] + b.t[k] * l[1] + b.n[k] * l[2];
}

// A knuckle this far from the wrist is not one of the hand's (a pose the game holds elsewhere).
inline constexpr float kKnuckleMost = 16.0f;

inline bool KnucklesSane(const float local[4][3]) {
    for (int i = 0; i < 4; ++i) {
        const float d = Len(local[i]);
        if (!std::isfinite(d) || d < 3.0f || d > kKnuckleMost) return false;
    }
    return true;
}

// A hand's knuckles before any were seen: about 9 cm along the fingers from the wrist, 1.9 cm
// apart across them from the index (toward the thumb) to the little finger, the little one a
// little shorter.
inline void DefaultKnuckles(float local[4][3]) {
    const float along[4] = {9.0f, 9.2f, 8.8f, 8.0f};
    const float across[4] = {2.8f, 0.9f, -1.0f, -2.8f};
    for (int i = 0; i < 4; ++i) {
        local[i][0] = along[i];
        local[i][1] = across[i];
        local[i][2] = 0.0f;
    }
}

// The hand from its target and its knuckles kept in the target's frame.
inline bool HandFrom(const Basis& b, int side, const float local[4][3], Hand* out) {
    out->side = side;
    std::memcpy(out->wrist, b.at, sizeof(out->wrist));
    for (int i = 0; i < 4; ++i) FromLocal(b, local[i], out->knuckle[i]);
    float f[3], a[3], n[3];
    return HandAxes(*out, f, a, n);
}

}  // namespace tsv::multihold
