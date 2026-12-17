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
//            hand's trigger adds one more (a haptic tick), up to the item's most (kunai_max 5,
//            arrows_max 4) and never more than the player can pay for (Limit: what their Ki buys,
//            GadgetKi.h; with ki.txt `gadgets ammo` the game's own count). The trigger pressed
//            there does not reach the game (no attack while counting)
//   show     each held one is drawn between the fingers, its slot from the hand's own knuckles
//            (Slots), so it follows the hand: kunai fanned out of the fist like claws, handles in
//            the fist and blades out between the knuckles, the 4th beside the index finger and
//            the 5th beside the little one (four fingers have three gaps); arrows parallel, one in each gap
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
#include <cstdlib>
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

// The three finger gaps, then one on either side of the fingers (2026-12-17, the owner: "Fan should
// be 5 since we have 5 and all 5 cost 1 ki"; it was 3).
inline constexpr int kMostKunai = 5;
inline constexpr int kMostArrows = 4;  // the three gaps and the thumb's
inline constexpr int kSlots = 4;       // 0..2 the gaps from the index side, 3 the thumb's

// ---------------------------------------------------------------------------------------
// The settings: multi_hold.txt, read live (every 2 s). The file there is the feature on; the
// word `off` turns it off. Each word is kept at its default when missing or out of range.

struct Config {
    bool on = false;
    int kunaiMax = kMostKunai;    // kunai_max 1..5
    int arrowsMax = kMostArrows;  // arrows_max 1..4
    float fanDeg = 4.0f;          // fan_deg 0..20: the arrows' fan, degrees between two
    float kunaiFanDeg = 8.0f;     // kunai_fan_deg 0..45: the kunai's fan, degrees between two
    bool volley = true;           // kunai_volley 1: all at once in a fan; 0: one after another
    uint32_t gapMs = 120;         // kunai_gap_ms 40..600: between two, with kunai_volley 0
    float sourceShare = 2.0f;     // source_share 1..4: "at the source" is within this many times
                                  // the take's own reach
    float kunaiShift = 4.5f;      // kunai_hold_shift -10..15 cm: a held kunai's handle middle out
                                  // from its finger gap along it (kKunaiRing: its ring at the gap)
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
    if (kunai::WordValue(text, "kunai_hold_shift", &v) && v >= -10.0f && v <= 15.0f) c.kunaiShift = v;
    return c;
}

inline bool operator==(const Config& a, const Config& b) {
    return a.on == b.on && a.kunaiMax == b.kunaiMax && a.arrowsMax == b.arrowsMax &&
           a.fanDeg == b.fanDeg && a.kunaiFanDeg == b.kunaiFanDeg && a.volley == b.volley &&
           a.gapMs == b.gapMs && a.sourceShare == b.sourceShare && a.kunaiShift == b.kunaiShift;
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
// The kunai's place across the hand, 0 from the thumb's side: the first three in the gaps from the
// index, the 4th beside the index finger, the 5th beside the little one.
inline int KunaiPlace(int i, int n) {
    if (n <= 3) return i;
    return i == 3 ? 0 : i == 4 ? 4 : i + 1;
}

inline float VolleyOffset(int i, int n, float deg, int side) {
    const float offset = FanOffset(KunaiPlace(i, n), n, deg);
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
// cm from a held kunai's handle middle (the shape's 0) out along it to where its gap holds it: its
// ring sits there (the ring at about -4 in the game's model, -6.3 in ours), so the fingers hold the
// rings and the handles and blades stand out (the owner, bout 366: "the kunai in the hands also need
// the handles where the blades are so the three circle hilts look held by the fingers"). Before, the
// handle's middle sat 3 cm behind the gap, its ring hidden in the palm. multi_hold.txt
// `kunai_hold_shift` tunes it live.
inline constexpr float kKunaiRing = 4.5f;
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

// Where the i-th kunai is held: gap i, then the two outside ones, in the gaps' own plane (a level
// fan): the 4th past the index finger by half a knuckle's spacing, which lays it between that finger
// and the thumb of the hand's own pose, the 5th against the little finger's outside, a little more
// (kLittleOut: clear of its skin; tests/kunai_hand_selftest.cpp).
inline constexpr float kLittleOut = 0.65f;
inline bool KunaiSlotAt(const Hand& h, int i, Pose* out) {
    if (i < 3) return SlotAt(h, i, out);
    float f[3], a[3], b[3];
    if (i >= kMostKunai || !HandAxes(h, f, a, b)) return false;
    const int edge = i == 3 ? 0 : 3;   // the index's knuckle, the little finger's
    const int next = i == 3 ? 1 : 2;
    const float past = i == 3 ? kThumbOut : kLittleOut;
    for (int k = 0; k < 3; ++k) {
        out->at[k] = h.knuckle[edge][k] + past * (h.knuckle[edge][k] - h.knuckle[next][k]) - b[k] * kGapPalm;
        out->z[k] = f[k];
        out->x[k] = a[k];
        if (!std::isfinite(out->at[k])) return false;
    }
    Cross(out->z, out->x, out->y);
    return true;
}

// The i-th of n kunai held as claws: in its slot, held by its ring there (its handle middle, the
// shape's 0, `shift` cm out along it, kKunaiRing by default), its handle and blade (the shape's +Z)
// out between the knuckles, fanned kClawDeg apart across the hand about its back (the middle one
// straight on).
inline bool KunaiPose(const Hand& h, int i, int n, Pose* out, float shift = kKunaiRing) {
    if (i < 0 || i >= kMostKunai || n < 1 || (i >= 3 && i >= n)) return false;
    Pose slot;
    float f[3], a[3], b[3];
    if (!KunaiSlotAt(h, i, &slot) || !HandAxes(h, f, a, b)) return false;
    // Index side toward the thumb. From three on each keeps its line as more are added (the middle
    // gap's straight on): a 4th and a 5th come outside them.
    const float rad = (n < 3 ? FanOffset(i, n, -kClawDeg) : FanOffset(KunaiPlace(i, 5), 5, -kClawDeg)) * kDegree;
    float z[3], x[3];
    // About the back, + turns forward toward the thumb's side (the left hand's back is mirrored).
    Turn(f, b, h.side == 1 ? rad : -rad, z);
    Turn(a, b, h.side == 1 ? rad : -rad, x);
    for (int k = 0; k < 3; ++k) {
        out->at[k] = slot.at[k] + z[k] * shift;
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

// ---------------------------------------------------------------------------------------
// The extra arrows as children of the game's own arrow (the owner, 2026-12-16 ~14:30: "Generated
// arrows need to line up with the animation arrow and follow it like children"). A PROTOTYPE for
// live tuning: every number below is a word in multi_hold.txt, read by the settings loop (about
// every 0.5 s). Held at the quiver, before the nock, they keep the finger-gap layout (ArrowPose);
// once nocked they blend (`arrow_nock_blend` ms) to fixed places in the game arrow's own frame
// and follow every image of its animation (nock, draw, aim) from there.
//
// The game arrow's frame (ArrowFrameOf): its joint (637) as posed, `along` its length toward the
// tip (the axis the game's own draw taught, ArrowNock.h), `side` across the fan, `third` = along x
// side. Which way `side` lies is `arrow_child_frame`:
//   string  along the bowstring: Jin's up made square to the arrow (the default: with the bow
//           upright the nocks stack on the string)
//   shaft   the arrow joint's own axis least along the arrow (it rolls with the game's arrow)
//   hand    the draw hand's knuckle line (index to little finger) made square to the arrow
// A child j of the n held (the game's own takes CenterIndex(n)) sits `step` = j - centre steps
// out: at `arrow_child_shift` cm along the arrow (where the shape's 0 is from the joint: the joint
// is at the nock, the shape's nock 6 cm behind its 0), step x `arrow_child_spread` cm along side,
// turned step x `arrow_child_angle` degrees about third. `arrow_child_offset <i> <along> <side>
// <third>` (cm, i = 1..3, the extras in order) replaces one child's place outright.

enum class ChildFrame { String = 0, Shaft = 1, Hand = 2 };

inline const char* ChildFrameName(ChildFrame f) {
    switch (f) {
        case ChildFrame::String: return "string";
        case ChildFrame::Shaft: return "shaft";
        case ChildFrame::Hand: return "hand";
    }
    return "?";
}

struct ArrowChildren {
    ChildFrame frame = ChildFrame::String;
    float spread = 1.6f;    // arrow_child_spread 0..10 cm between two shafts
    float angleDeg = 0.0f;  // arrow_child_angle -20..20 deg a step (0: parallel)
    float shift = 6.0f;     // arrow_child_shift -80..80 cm along the arrow from its joint
    float blendMs = 100.0f; // arrow_nock_blend 0..1000 ms, the finger gaps to the children
    bool debug = false;     // arrow_child_debug 1: the frame and each child logged once a second
    bool gizmo = false;     // arrow_child_debug 2: and a small axis gizmo at the game arrow's joint:
                            // thin tinted sticks (along red, side green, third blue), never an arrow
                            // shape (bout 365: the old gizmo, short arrow shafts, read as "one arrow
                            // at the back ... perpendicular, but just the end of it")
    bool launchDrawn = false;  // arrow_launch_plane drawn: the shot's fan in the drawn children's
                               // plane (about `third`, step x fan_deg, the game's own on the aim);
                               // level (the default): a level fan centred on the aim, as verified
    bool custom[3] = {};    // arrow_child_offset <i> ... given
    float offset[3][3] = {};
};

// The numbers after `word` (up to `most`), from its first place in `text`: how many were read.
inline int WordNumbers(const char* text, const char* word, float* out, int most, const char** after = nullptr) {
    if (!text || !word || !word[0]) return 0;
    for (const char* p = text; *p; ++p) {
        int n = 0;
        while (word[n] && p[n] == word[n]) ++n;
        if (word[n]) continue;
        if (p > text && (std::isalnum(static_cast<unsigned char>(p[-1])) || p[-1] == '_')) continue;
        const char* q = p + n;
        if (*q != ' ' && *q != '\t' && *q != '=' && *q != ':') continue;
        int got = 0;
        while (got < most) {
            while (*q == ' ' || *q == '\t' || *q == '=' || *q == ':' || *q == ',') ++q;
            char* end = nullptr;
            const double v = std::strtod(q, &end);
            if (end == q || !std::isfinite(v)) break;
            out[got++] = static_cast<float>(v);
            q = end;
        }
        if (after) *after = q;
        return got;
    }
    return 0;
}

inline ArrowChildren ParseChildren(const char* text) {
    ArrowChildren c;
    float v = 0.0f;
    if (kunai::WordValue(text, "arrow_child_spread", &v) && v >= 0.0f && v <= 10.0f) c.spread = v;
    if (kunai::WordValue(text, "arrow_child_angle", &v) && v >= -20.0f && v <= 20.0f) c.angleDeg = v;
    if (kunai::WordValue(text, "arrow_child_shift", &v) && v >= -80.0f && v <= 80.0f) c.shift = v;
    if (kunai::WordValue(text, "arrow_nock_blend", &v) && v >= 0.0f && v <= 1000.0f) c.blendMs = v;
    if (kunai::WordValue(text, "arrow_child_debug", &v)) {
        c.debug = v >= 1.0f;
        c.gizmo = v >= 2.0f;
    }
    {
        const char* at = std::strstr(text ? text : "", "arrow_launch_plane");
        if (at) {
            at += sizeof("arrow_launch_plane") - 1;
            while (*at == ' ' || *at == '\t' || *at == '=' || *at == ':') ++at;
            c.launchDrawn = std::strncmp(at, "drawn", 5) == 0;
        }
    }
    // "arrow_child_frame string|shaft|hand": the word right after it.
    for (const char* p = text; p && *p; ++p) {
        static constexpr char kWord[] = "arrow_child_frame";
        if (std::strncmp(p, kWord, sizeof(kWord) - 1) != 0) continue;
        if (p > text && (std::isalnum(static_cast<unsigned char>(p[-1])) || p[-1] == '_')) continue;
        const char* q = p + sizeof(kWord) - 1;
        if (*q != ' ' && *q != '\t' && *q != '=' && *q != ':') continue;
        while (*q == ' ' || *q == '\t' || *q == '=' || *q == ':') ++q;
        if (std::strncmp(q, "shaft", 5) == 0) c.frame = ChildFrame::Shaft;
        else if (std::strncmp(q, "hand", 4) == 0) c.frame = ChildFrame::Hand;
        else if (std::strncmp(q, "string", 6) == 0) c.frame = ChildFrame::String;
        break;
    }
    // Every "arrow_child_offset <i> <along> <side> <third>" line.
    const char* from = text;
    while (from && *from) {
        float n[4] = {};
        const char* after = nullptr;
        const int got = WordNumbers(from, "arrow_child_offset", n, 4, &after);
        if (got == 0 && !after) break;
        if (got == 4 && n[0] >= 1.0f && n[0] <= 3.0f) {
            const int i = static_cast<int>(n[0]) - 1;
            bool sane = true;
            for (int k = 1; k < 4; ++k) sane = sane && std::fabs(n[k]) <= 100.0f;
            if (sane) {
                c.custom[i] = true;
                c.offset[i][0] = n[1];
                c.offset[i][1] = n[2];
                c.offset[i][2] = n[3];
            }
        }
        if (!after || after == from) break;
        from = after;
    }
    return c;
}

inline bool operator==(const ArrowChildren& a, const ArrowChildren& b) {
    if (a.frame != b.frame || a.spread != b.spread || a.angleDeg != b.angleDeg || a.shift != b.shift ||
        a.blendMs != b.blendMs || a.debug != b.debug || a.gizmo != b.gizmo || a.launchDrawn != b.launchDrawn)
        return false;
    for (int i = 0; i < 3; ++i) {
        if (a.custom[i] != b.custom[i]) return false;
        for (int k = 0; k < 3; ++k) {
            if (a.offset[i][k] != b.offset[i][k]) return false;
        }
    }
    return true;
}
inline bool operator!=(const ArrowChildren& a, const ArrowChildren& b) { return !(a == b); }

struct ArrowFrame {
    float at[3] = {};
    float along[3] = {1.0f, 0.0f, 0.0f};
    float side[3] = {0.0f, 1.0f, 0.0f};
    float third[3] = {0.0f, 0.0f, 1.0f};
};

// The game arrow's frame from its joint (row-vector matrix: rows X, Y, Z and the place at 12) and
// its length's axis in that joint (unit, toward the tip). `up` Jin's up (String), `across` the draw
// hand's knuckle line (Hand; null: String's). False when nothing usable (never a NaN out).
inline bool ArrowFrameOf(const float joint[16], const float axisLocal[3], ChildFrame frame, const float up[3],
                         const float* across, ArrowFrame* out) {
    for (int k = 0; k < 16; ++k) {
        if (!std::isfinite(joint[k])) return false;
    }
    float along[3];
    for (int k = 0; k < 3; ++k) {
        along[k] = axisLocal[0] * joint[k] + axisLocal[1] * joint[4 + k] + axisLocal[2] * joint[8 + k];
    }
    if (!Unit(along)) return false;
    // The side's reference, then the others as fallbacks when it lies along the arrow.
    float refs[3][3];
    int count = 0;
    const auto push = [&](const float* r) {
        if (r) {
            std::memcpy(refs[count], r, sizeof(refs[count]));
            ++count;
        }
    };
    float shaftRef[3] = {joint[4], joint[5], joint[6]};
    {
        // The joint's axis least along the arrow.
        float best = 2.0f;
        for (int r = 0; r < 3; ++r) {
            float axis[3] = {joint[4 * r], joint[4 * r + 1], joint[4 * r + 2]};
            if (!Unit(axis)) continue;
            const float d = std::fabs(Dot(axis, along));
            if (d < best) {
                best = d;
                std::memcpy(shaftRef, axis, sizeof(shaftRef));
            }
        }
    }
    if (frame == ChildFrame::Shaft) push(shaftRef);
    if (frame == ChildFrame::Hand) push(across);
    push(up);
    push(shaftRef);
    for (int r = 0; r < count; ++r) {
        float side[3] = {refs[r][0], refs[r][1], refs[r][2]};
        const float d = Dot(side, along);
        for (int k = 0; k < 3; ++k) side[k] -= along[k] * d;
        if (!Unit(side)) continue;
        std::memcpy(out->at, joint + 12, sizeof(out->at));
        std::memcpy(out->along, along, sizeof(out->along));
        std::memcpy(out->side, side, sizeof(out->side));
        Cross(along, side, out->third);
        return Unit(out->third);
    }
    return false;
}

// The step out from the middle of extra `k` (0-based) of n held: the fan's places skip the game's
// own (CenterIndex). For 4: -1, +1, +2; for 3: -1, +1; for 2: +1.
inline int ChildStep(int k, int n) {
    const int c = CenterIndex(n);
    const int j = k < c ? k : k + 1;
    return j - c;
}

// Extra `k` of n held, as a kArrowHeld pose (its +Z toward the nock: backward along the arrow), in
// the game arrow's frame `f`.
inline bool ChildPose(const ArrowFrame& f, const ArrowChildren& c, int k, int n, Pose* out) {
    if (k < 0 || k >= 3 || n < 2 || k > n - 2) return false;
    const int step = ChildStep(k, n);
    float local[3] = {c.shift, static_cast<float>(step) * c.spread, 0.0f};
    if (c.custom[k]) std::memcpy(local, c.offset[k], sizeof(local));
    float along[3], side[3];
    const float rad = static_cast<float>(step) * c.angleDeg * kDegree;
    Turn(f.along, f.third, rad, along);
    Turn(f.side, f.third, rad, side);
    for (int i = 0; i < 3; ++i) {
        out->at[i] = f.at[i] + f.along[i] * local[0] + f.side[i] * local[1] + f.third[i] * local[2];
        out->z[i] = -along[i];
        out->x[i] = side[i];
        if (!std::isfinite(out->at[i]) || !std::isfinite(out->z[i])) return false;
    }
    Cross(out->z, out->x, out->y);
    return true;
}

// The step from the game's arrow (its frame `f`) to extra `k`, in the extra's own space (its pose
// `pose`'s x, y, z): ChildPose's step sideways and across (its turn, arrow_child_angle, left aside:
// about parallel). A point of the extra less this is the same point of the game's arrow: the copy
// of its look (render/GadgetMeshData.h Placed::copy, render/GadgetShade.h CopyTrust).
inline bool ChildToGame(const ArrowFrame& f, const ArrowChildren& c, int k, int n, const Pose& pose, float out[3]) {
    if (k < 0 || k >= 3 || n < 2 || k > n - 2) return false;
    const int step = ChildStep(k, n);
    float local[3] = {c.shift, static_cast<float>(step) * c.spread, 0.0f};
    if (c.custom[k]) std::memcpy(local, c.offset[k], sizeof(local));
    float away[3];
    for (int i = 0; i < 3; ++i) away[i] = f.side[i] * local[1] + f.third[i] * local[2];
    out[0] = Dot(away, pose.x);
    out[1] = Dot(away, pose.y);
    out[2] = Dot(away, pose.z);
    return std::isfinite(out[0] + out[1] + out[2]);
}

// The extra arrows' look (multi_hold.txt, read live with the children's words; the owner,
// 2026-12-16 ~15:10: "the shading should match more"):
//   arrow_match <0..1>       the share of each pixel's look taken from the game's arrow beside it
//                            where alike (render/GadgetShade.h CopyTrust); 0: the mod's own shading
//   arrow_tint <r> <g> <b>   times their colour (each 0.2..3)
//   arrow_brightness <x>     times their brightness (0.2..3)
struct ArrowLookTrim {
    float match = 0.9f;
    float tint[3] = {1.0f, 1.0f, 1.0f};
    float brightness = 1.0f;
};

inline ArrowLookTrim ParseArrowLook(const char* text) {
    ArrowLookTrim t;
    float v = 0.0f;
    if (kunai::WordValue(text, "arrow_match", &v) && v >= 0.0f && v <= 1.0f) t.match = v;
    if (kunai::WordValue(text, "arrow_brightness", &v) && v >= 0.2f && v <= 3.0f) t.brightness = v;
    float rgb[3] = {};
    if (WordNumbers(text, "arrow_tint", rgb, 3, nullptr) == 3) {
        bool sane = true;
        for (float x : rgb) sane = sane && x >= 0.2f && x <= 3.0f;
        if (sane) std::memcpy(t.tint, rgb, sizeof(rgb));
    }
    return t;
}

inline bool operator==(const ArrowLookTrim& a, const ArrowLookTrim& b) {
    return a.match == b.match && a.brightness == b.brightness && a.tint[0] == b.tint[0] && a.tint[1] == b.tint[1] &&
           a.tint[2] == b.tint[2];
}
inline bool operator!=(const ArrowLookTrim& a, const ArrowLookTrim& b) { return !(a == b); }

// The line of arrow `i` of the n loosed together (the game's own is CenterIndex(n)), from the aim's
// `v`: level (`plane` null), FanOffset's level fan about `up`; or in the drawn children's plane
// (`plane` their frame's third, unit), turned (i - centre) x `deg` about it, so the one drawn at
// +side flies toward +side and the game's own stays on the aim.
inline void FanLine(const float v[3], int i, int n, float deg, const float up[3], const float* plane, float out[3]) {
    if (!plane) {
        FanDir(v, up, FanOffset(i, n, deg), out);
        return;
    }
    Turn(v, plane, static_cast<float>(i - CenterIndex(n)) * deg * kDegree, out);
}

// The blend's share now: toward 1 while nocked, toward 0 off the string, over `ms` (0: at once),
// eased at both ends by the caller's smoothstep (Ease).
inline float BlendStep(float share, bool nocked, float dtSeconds, float ms) {
    const float target = nocked ? 1.0f : 0.0f;
    if (!(ms > 0.5f) || !(dtSeconds >= 0.0f)) return target;
    const float step = dtSeconds * 1000.0f / ms;
    if (share < target) return share + step > target ? target : share + step;
    return share - step < target ? target : share - step;
}

inline float Ease(float t) {
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

// Two poses mixed: places along the line, axes mixed and made square again (z kept first).
inline void BlendPose(const Pose& a, const Pose& b, float t, Pose* out) {
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    Pose r;
    for (int k = 0; k < 3; ++k) {
        r.at[k] = a.at[k] + (b.at[k] - a.at[k]) * t;
        r.z[k] = a.z[k] + (b.z[k] - a.z[k]) * t;
        r.x[k] = a.x[k] + (b.x[k] - a.x[k]) * t;
    }
    if (!Unit(r.z)) std::memcpy(r.z, t < 0.5f ? a.z : b.z, sizeof(r.z));
    const float d = Dot(r.x, r.z);
    for (int k = 0; k < 3; ++k) r.x[k] -= r.z[k] * d;
    if (!Unit(r.x)) {
        std::memcpy(r.x, t < 0.5f ? a.x : b.x, sizeof(r.x));
    }
    Cross(r.z, r.x, r.y);
    *out = r;
}

}  // namespace tsv::multihold
