#pragma once

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "game/HandSigns.h"
#include "game/VrMenu.h"

// The one-hand seal (2026-12-11, the owner: jutsu "castable while holding weapons and in
// hand-to-hand"; docs/JUTSU.md "Three ways to cast"). The mod's own name.
//
// The gesture (2026-12-11, the owner: "only look for ... both the grip and the trigger and the
// thumb rest ... you'll be looking for 3 buttons, not 2"): any FREE hand makes a FIST with the
// thumb on the thumb rest (grip, trigger and the rest's touch, all three) and holds it STILL on
// the chest's centre line kHoldS. The grip alone (the point, every grab: a hilt, the reins, a
// haft) is never a seal, so it never takes a grab's grip (16:10:17, the left hand two-handing
// the katana sealed instead). A controller with no thumb rest (ThumbSense.h, 2026-12-12): the
// thumb resting on the stick instead (touched, not pressed, inside the dead zone), held
// kHoldNoRestS. No thumb sensor at all (-1): the grip and the trigger held kHoldNoRestS. Still: under kStillMS, and not within kPunchS of a move faster than
// kPunchMS (a punch). The other hand may hold the katana, the tanto, a spear or nothing; a free
// fist near it (within kOtherFist) is the fist seal's forming, not this. Raiken's stance (both
// fists at the ribs, 20-24 cm to each side) is never on the centre line (kChestSide). Then THAT hand is tipped about 90 degrees forward, back, in (toward the body's middle:
// the left hand to the right, the right hand to the left) or out, and held `hold` s (the same
// hum and ticks as the clap's stance).
//
// The tips are measured in the world, against the head's level frame taken when the seal began
// (not the controller's own axes, so they mean the same however the hand is held): the turn since
// the baseline as a rotation vector; forward = its part about the head's left (the fingertips go
// away from the chest), side = its part about the head's back (the fingertips to the player's
// right), and the part about the vertical (turning the hand like a key) is ignored. A tip counts
// within kTolerance of 90 with the other part under kPurity; back under kNeutral on both is
// upright, and a tip counts again only after upright.
//
// The mapping (2026-12-16, the onryō's arts, docs/JUTSU-TREE.md 2.1): the school's tips, then the
// art's, which mean the same in every school (forward strikes or sends out, in raises, out draws
// in or leaves behind, back veils). Up to kMaxTips; no chain is another's or the start of
// another's (Collisions), and in, back, out, "out, back" and "out, in" cast nothing alone:
//   forward             ghost_host   (the clap's R+90)
//   out, forward        genjutsu     (both forward, L+90R+90)
//   out, out            guide        (the VR menu, L-90)
//   in, forward         onibi        (Elements: L+90, then R+90)
//   in, in              ikazuchi     (Elements: L+90, then L+90)
//   back, forward       tsukumo      (Spirit: R-90, then R+90)
//   back, out           hitodama     (Spirit: R-90, then L-90)
//   back, in            gofu         (Spirit: R-90, then L+90)
//   out, back, forward  urami        (Combat: both back, then both forward)
//   out, in, back       sumigakure   (Stealth: L-90R+90, then R-90)
//   out, in, forward    kagefumi     (Stealth, then R+90)
//   out, in, in         reigan       (Stealth, then L+90)
//   out, in, out        nukegara     (Stealth, then L-90)
// Shijima and the secret are two hands only. Jutsu.h's kSpellTable gives each art the same tips
// (tests/jutsu_selftest.cpp). A tip counts again only after the hand was back upright (under
// kNeutral): the clasp between the school and the art, as the clap's `settle`.
// The effects are the jutsu rules' (Jutsu.h): cost, refusals and toggles as for the clap.
// Until each art that takes a Legends copy's place is registered, the copy keeps its own tips (in
// Chi-Homura, back Kemuri, "out, back" Hachiman's Fury, "out, in" the Spirit Dog: JutsuArts.h
// ActiveTips). Tips that are a spell and also start a longer chain cast when no other tip comes for
// HandSigns.h kAloneS, when the hand lets go, or when it leaves the chest.
//
// Cancels: the grip let go, the hand gone from the chest (more than kLeave from where the seal
// began, kLeaveS), the hand no longer free, riding, down, a cutscene, a menu, the bow, the clap's
// stance, `idle` s with no tip. Out with no second tip in `timeout` s fizzles.
//
// While the fist forms at the chest, the seal, and until the grip is let go after, that hand's
// grip and trigger are kept from the game (the left grip is the game's block).
//
// The fist seal (2026-12-11, for hand-to-hand): both FREE hands are fists (grip and trigger) held
// knuckle to knuckle at the middle of the chest kHoldS: the controllers within kFistApart of each
// other, each pointing at the other (its -Z, where a straight index would point, within kAim of
// the level right: the left one to the right, the right one to the left). The clap (palms
// together) points both the same way, so the two never mix (HandSigns.h Input::fistShape keeps
// the clap from forming on this shape). Raiken's stance (fists chambered at the ribs, 20-24 cm to
// each side, 44 cm apart, RAIKEN-POSE-2026-12-11.md) is never within kFistApart. Then the fists
// tip together (or one of them) with the same tips and the same mapping, read from both hands'
// mean turn with the right hand's in and out (to the player's right is out, to the left in).
// A fist-seal cast is EMPOWERED (two hands: Jutsu.h PowerOf), as the clap's is. It ends when a
// fist opens (a grip or trigger let go), the fists part (kLeave), or a hand takes something.
//
// Pure: tests/one_hand_seal_selftest.cpp; xr/HeadTracking.cpp runs it on the XR thread.
namespace tsv::onehandseal {

inline constexpr float kHoldS = 0.30f;       // the fist held at the chest
inline constexpr float kHoldNoRestS = 0.50f; // the same with no thumb rest (the stick)
inline constexpr float kStillMS = 0.40f;     // m/s: faster is not held still
inline constexpr float kPunchMS = 1.50f;     // m/s: a punch
inline constexpr float kPunchS = 0.40f;      // no seal this soon after one
inline constexpr float kOtherFist = 0.35f;   // m: the other free fist this near: the fist seal's
inline constexpr float kTipDeg = 90.0f;
inline constexpr float kTolerance = 30.0f;   // 60..120 is a tip
inline constexpr float kPurity = 45.0f;      // the other part under this
inline constexpr float kNeutral = 35.0f;     // upright again
inline constexpr float kChestSide = 0.10f;   // m across from the body's middle (the centre line)
inline constexpr float kLeave = 0.25f;       // m from where the seal began
inline constexpr float kLeaveS = 0.30f;
inline constexpr int kMaxTips = 3;   // the school (one or two tips) and the art (2026-12-16)
inline constexpr float kFistApart = 0.16f;   // m between the fists' controllers at most
inline constexpr float kAim = 0.5f;          // each pointing at the other (cos 60 deg)

enum class Tip { None, Forward, Back, In, Out };

inline const char* TipName(Tip t) {
    switch (t) {
        case Tip::Forward: return "forward";
        case Tip::Back: return "back";
        case Tip::In: return "in";
        case Tip::Out: return "out";
        default: return "upright";
    }
}

struct Entry {
    const char* effect;
    Tip tips[kMaxTips];
    int count;
};

inline constexpr Entry kTable[] = {
    {"ghost_host", {Tip::Forward, Tip::None, Tip::None}, 1},
    {"genjutsu", {Tip::Out, Tip::Forward, Tip::None}, 2},
    {"guide", {Tip::Out, Tip::Out, Tip::None}, 2},
    {"onibi", {Tip::In, Tip::Forward, Tip::None}, 2},
    {"ikazuchi", {Tip::In, Tip::In, Tip::None}, 2},
    {"tsukumo", {Tip::Back, Tip::Forward, Tip::None}, 2},
    {"hitodama", {Tip::Back, Tip::Out, Tip::None}, 2},
    {"gofu", {Tip::Back, Tip::In, Tip::None}, 2},
    {"urami", {Tip::Out, Tip::Back, Tip::Forward}, 3},
    {"sumigakure", {Tip::Out, Tip::In, Tip::Back}, 3},
    {"kagefumi", {Tip::Out, Tip::In, Tip::Forward}, 3},
    {"reigan", {Tip::Out, Tip::In, Tip::In}, 3},
    {"nukegara", {Tip::Out, Tip::In, Tip::Out}, 3},
};
inline constexpr int kChains = static_cast<int>(sizeof(kTable) / sizeof(kTable[0]));

// A table in use: the recognizer's, kTable unless given another (JutsuArts.h ActiveTips: the
// replaced spells' old tips until the arts that take their places are registered; JutsuSigns.h
// SealTable: a row a level of each art, and RecordSealTable's 84 chains while a chain is recorded). The
// effects are static strings.
struct Table {
    static constexpr int kMost = 96;
    Entry rows[kMost] = {};
    int count = 0;
    bool Add(const Entry& e) {
        if (count >= kMost) return false;
        rows[count++] = e;
        return true;
    }
};

inline Table FullTable() {
    Table t;
    for (const Entry& e : kTable) t.Add(e);
    return t;
}

// The tips of words ("out in back") into an entry of `effect`; false for anything else.
inline bool ParseTips(const char* effect, const std::string& words, Entry* out) {
    Entry e{effect, {}, 0};
    for (const std::string& w : handsigns::Words(words)) {
        Tip t = Tip::None;
        for (Tip k : {Tip::Forward, Tip::Back, Tip::In, Tip::Out}) {
            if (w == TipName(k)) t = k;
        }
        if (t == Tip::None || e.count >= kMaxTips) return false;
        e.tips[e.count++] = t;
    }
    if (e.count == 0) return false;
    *out = e;
    return true;
}

// Chains that would get in each other's way: one the same as, or the start of, another (the
// shorter would cast first). `first` gets the first pair ("a / b"). 0: every chain stands alone.
inline int Collisions(const Table& t, std::string* first = nullptr) {
    int n = 0;
    for (int a = 0; a < t.count; ++a) {
        for (int b = 0; b < t.count; ++b) {
            if (a == b) continue;
            const Entry& x = t.rows[a];
            const Entry& y = t.rows[b];
            if (x.count > y.count || (x.count == y.count && a > b)) continue;
            bool same = x.count > 0;
            for (int i = 0; i < x.count && same; ++i) same = x.tips[i] == y.tips[i];
            if (!same) continue;
            if (n++ == 0 && first) *first = std::string(x.effect) + " / " + y.effect;
        }
    }
    return n;
}

inline int Collisions(std::string* first = nullptr) { return Collisions(FullTable(), first); }

// The tips of `effect` as words ("out in back"), "" none.
inline std::string TipsOf(const std::string& effect) {
    for (const Entry& e : kTable) {
        if (effect != e.effect) continue;
        std::string out;
        for (int i = 0; i < e.count; ++i) out += (i ? " " : "") + std::string(TipName(e.tips[i]));
        return out;
    }
    return "";
}

// The effect the chain casts, or nullptr; `longer` whether a longer chain starts with it.
inline const char* EffectOf(const Table& table, const std::vector<Tip>& chain, bool* longer = nullptr) {
    const char* found = nullptr;
    bool more = false;
    for (int k = 0; k < table.count; ++k) {
        const Entry& e = table.rows[k];
        if (static_cast<int>(chain.size()) > e.count) continue;
        bool same = true;
        for (size_t i = 0; i < chain.size() && same; ++i) same = e.tips[i] == chain[i];
        if (!same) continue;
        if (static_cast<int>(chain.size()) == e.count) found = e.effect;
        else more = true;
    }
    if (longer) *longer = more;
    return found;
}

inline const char* EffectOf(const std::vector<Tip>& chain, bool* longer = nullptr) {
    return EffectOf(FullTable(), chain, longer);
}

// The chain's text ("out forward").
inline std::string ChainText(const std::vector<Tip>& chain) {
    std::string s;
    for (Tip t : chain) s += (s.empty() ? "" : " ") + std::string(TipName(t));
    return s.empty() ? "upright" : s;
}

// The tip's two parts (degrees) from the baseline `q0` to `q`, in the head's level frame
// (`forward`, `right`, unit, level): `fwd` + the fingertips away from the chest, `side` + to the
// player's right. False if either is no turn.
inline bool TipAngles(const float q0[4], const float q[4], const float forward[3],
                      const float right[3], float* fwd, float* side) {
    // The same measure as the clap's both-hands out and in (HandSigns.h WorldTip).
    return handsigns::WorldTip(q0, q, forward, right, fwd, side);
}

// Which tip the parts make for the hand `side` (0 left, 1 right), or None (also between tips).
inline Tip Classify(float fwd, float sideDeg, int hand, bool* upright) {
    const float f = std::fabs(fwd), s = std::fabs(sideDeg);
    if (upright) *upright = f < kNeutral && s < kNeutral;
    if (!std::isfinite(f) || !std::isfinite(s)) return Tip::None;
    if (std::fabs(f - kTipDeg) <= kTolerance && s < kPurity) {
        return fwd > 0.0f ? Tip::Forward : Tip::Back;
    }
    if (std::fabs(s - kTipDeg) <= kTolerance && f < kPurity) {
        const bool toRight = sideDeg > 0.0f;
        // The left hand in is to the right; the right hand in is to the left.
        return (hand == 0) == toRight ? Tip::In : Tip::Out;
    }
    return Tip::None;
}

// Where a hand is against the chest's middle (m): ahead of the eyes' plane, across, up.
inline void AtChest(const vrmenu::Hands& h, int side, float* ahead, float* across, float* up) {
    float forward[3], right[3];
    vrmenu::Level(h.headQ, forward, right);
    float d[3];
    for (int i = 0; i < 3; ++i) d[i] = h.at[side][i] - h.head[i];
    d[1] += vrmenu::kChestDown;
    *ahead = vrmenu::Dot3(d, forward);
    *across = vrmenu::Dot3(d, right);
    *up = d[1];
}

// The hand is a fist (grip and trigger) with the thumb on the rest (`rest` 1; -1 no sensor: the
// grip and trigger only), on the chest's centre line, tracked. The grip alone never is.
inline bool FistAtChest(const vrmenu::Hands& h, int side, int rest) {
    if (!h.valid[side] || !h.headValid) return false;
    if (!(h.grip[side] >= vrmenu::kPress) || !(h.trigger[side] >= vrmenu::kPress)) return false;
    if (rest == 0) return false;
    float ahead = 0.0f, across = 0.0f, up = 0.0f;
    AtChest(h, side, &ahead, &across, &up);
    return ahead <= vrmenu::kChestAhead && ahead >= -vrmenu::kChestBehind &&
           std::fabs(across) <= kChestSide && up <= vrmenu::kChestUp &&
           up >= -vrmenu::kChestBelow;
}

// The fists' shape (no buttons): both tracked, the controllers within kFistApart, their middle at
// the chest, each pointing at the other (knuckle to knuckle). `turn`: each controller's raw turn.
inline bool Knuckles(const vrmenu::Hands& h, const float turn[2][4]) {
    if (!h.valid[0] || !h.valid[1] || !h.headValid) return false;
    float gap[3];
    for (int i = 0; i < 3; ++i) gap[i] = h.at[1][i] - h.at[0][i];
    if (!(std::sqrt(vrmenu::Dot3(gap, gap)) <= kFistApart)) return false;
    float forward[3], right[3];
    vrmenu::Level(h.headQ, forward, right);
    float d[3];
    for (int i = 0; i < 3; ++i) d[i] = 0.5f * (h.at[0][i] + h.at[1][i]) - h.head[i];
    d[1] += vrmenu::kChestDown;
    const float ahead = vrmenu::Dot3(d, forward), across = vrmenu::Dot3(d, right);
    if (!(ahead <= vrmenu::kChestAhead) || !(ahead >= -vrmenu::kChestBehind) ||
        !(std::fabs(across) <= kChestSide) || !(d[1] <= vrmenu::kChestUp) ||
        !(d[1] >= -vrmenu::kChestBelow)) {
        return false;
    }
    static constexpr float kPoint[3] = {0.0f, 0.0f, -1.0f};
    float aim[2][3];
    for (int s = 0; s < 2; ++s) {
        float q[4];
        if (!handsigns::Normalized(turn[s], q)) return false;
        cameramath::Rotate(q, kPoint, aim[s]);
    }
    return vrmenu::Dot3(aim[0], right) >= kAim && vrmenu::Dot3(aim[1], right) <= -kAim;
}

// Both hands are fists (grip and trigger) knuckle to knuckle at the chest.
inline bool FistsAtChest(const vrmenu::Hands& h, const float turn[2][4]) {
    return vrmenu::AllPressed(h) && Knuckles(h, turn);
}

struct Busy {
    bool riding = false;
    bool down = false;
    bool cutscene = false;
    bool menu = false;
    bool bow = false;       // both hands on the bow
    bool clap = false;      // the clap's stance forms or runs (HandSigns.h)
    bool standoff = false;
    bool guard = false;     // the gesture guard: the horse call's whistle has the hands (GestureGuard.h)
};

inline bool AnyBusy(const Busy& b) {
    return b.riding || b.down || b.cutscene || b.menu || b.bow || b.clap || b.standoff || b.guard;
}

inline const char* BusyName(const Busy& b) {
    if (b.riding) return "riding";
    if (b.down) return "down";
    if (b.cutscene) return "cutscene";
    if (b.menu) return "menu";
    if (b.bow) return "bow up";
    if (b.clap) return "the clap's stance";
    if (b.standoff) return "standoff";
    if (b.guard) return "the horse call's whistle (the gesture guard)";
    return "";
}

struct Input {
    float dt = 0.0f;
    bool on = false;            // hand_signs.txt on
    bool inPlay = false;
    vrmenu::Hands hands;        // grips, triggers, the controllers (raw) and the head
    bool turnValid[2] = {false, false};
    float turn[2][4] = {{0, 0, 0, 1}, {0, 0, 0, 1}};
    bool free[2] = {false, false};  // the hand holds nothing (no weapon, gadget, scabbard, rein)
    int rest[2] = {-1, -1};     // the thumb down (ThumbSense.h DownOf): -1 no sensor, 0 or 1
    bool stickThumb[2] = {false, false};  // ... read on the stick (no thumb rest): kHoldNoRestS
    Busy busy;
    float hold = 0.2f;          // hand_signs.txt's hold
    float timeout = 2.0f;       // between tips
    float alone = handsigns::kAloneS;  // with no other tip, a chain that starts a longer one casts (`alone`)
    float idle = 8.0f;
};

enum class State { Idle, Forming, Seal, After };

enum class Cancel { None, Grip, Left, Busy, NotFree, Idle, Off };

inline const char* CancelName(Cancel c) {
    switch (c) {
        case Cancel::Grip: return "the grip let go";
        case Cancel::Left: return "the hand left the chest";
        case Cancel::Busy: return "busy";
        case Cancel::NotFree: return "the hand took something";
        case Cancel::Idle: return "no tip for too long";
        case Cancel::Off: return "turned off or out of play";
        default: return "";
    }
}

struct Output {
    bool entered = false;
    bool fist = false;          // the fist seal (both hands), not the one-hand one
    bool empowered = false;     // a cast now is empowered (the fist seal: two hands)
    int side = -1;              // the sealing hand (0 left, 1 right), -1 none
    Tip accepted = Tip::None;   // a tip accepted now
    const char* cast = nullptr; // the effect cast now
    bool alone = false;         // ... of tips that also start a longer chain (kAloneS, or let go)
    bool fizzled = false;       // no next tip in time, or no spell
    Cancel cancelled = Cancel::None;
    const char* busyWhy = "";
    bool seal = false;
    bool block[2] = {false, false};  // that hand's grip and trigger kept from the game
    float fwd = 0.0f;           // the sealing hand's tip now, degrees
    float sideDeg = 0.0f;
    int chain = 0;
};

class Recognizer {
public:
    State state() const { return state_; }
    int side() const { return side_; }
    bool fist() const { return fist_; }
    const std::vector<Tip>& chain() const { return chain_; }
    // The chains it looks for (kTable until set; kept over Reset).
    void SetTable(const Table& table) { table_ = table; }
    const Table& table() const { return table_; }

    Output Update(const Input& in) {
        Output out;
        float dt = in.dt;
        if (!(dt > 0.0f)) dt = 0.0f;
        if (dt > 0.1f) dt = 0.1f;
        const bool allowed = in.on && in.inPlay;
        const bool busy = AnyBusy(in.busy);
        // How fast each hand moves, and how long since a punch.
        bool still[2] = {false, false};
        for (int s = 0; s < 2; ++s) {
            float speed = 0.0f;
            if (seen_[s] && in.hands.valid[s] && dt > 0.0f) {
                float d[3];
                for (int i = 0; i < 3; ++i) d[i] = in.hands.at[s][i] - last_[s][i];
                speed = std::sqrt(vrmenu::Dot3(d, d)) / dt;
            }
            seen_[s] = in.hands.valid[s];
            std::memcpy(last_[s], in.hands.at[s], sizeof(last_[s]));
            sincePunch_[s] = speed > kPunchMS ? 0.0f : sincePunch_[s] + dt;
            still[s] = in.hands.valid[s] && speed <= kStillMS && sincePunch_[s] >= kPunchS;
        }
        if (state_ == State::Seal) {
            Seal(in, dt, allowed, busy, &out);
        } else if (state_ == State::After) {
            bool held = false;
            for (int s = 0; s < 2; ++s) {
                if (!fist_ && s != side_) continue;
                held = held || in.hands.grip[s] >= vrmenu::kRelease ||
                       in.hands.trigger[s] >= vrmenu::kRelease;
            }
            if (!held) state_ = State::Idle;
        }
        if (state_ == State::Idle || state_ == State::Forming) {
            int at = -1;
            const bool fists = allowed && !busy && in.free[0] && in.free[1] && in.turnValid[0] &&
                               in.turnValid[1] && FistsAtChest(in.hands, in.turn);
            for (int s = 0; s < 2 && allowed && !busy && !fists; ++s) {
                if (in.free[s] && in.turnValid[s] && still[s] && FistAtChest(in.hands, s, in.rest[s]) &&
                    !OtherFistNear(in, s)) {
                    // Both at once is the fist seal's forming (or nothing): neither.
                    at = at < 0 ? s : 2;
                }
            }
            if (fists) at = 3;
            if (at == 0 || at == 1 || at == 3) {
                const bool fist = at == 3;
                if (state_ != State::Forming || fist_ != fist || (!fist && side_ != at)) held_ = 0.0f;
                fist_ = fist;
                if (fist) at = 1;  // the fist seal reads in and out as the right hand's
                state_ = State::Forming;
                side_ = at;
                held_ += dt;
                // No real thumb rest (the stick, or no sensor): held longer.
                const float need = !fist && (in.rest[at] < 0 || in.stickThumb[at]) ? kHoldNoRestS : kHoldS;
                if (held_ >= need) Enter(in, &out);
            } else {
                state_ = State::Idle;
                held_ = 0.0f;
            }
        }
        out.seal = state_ == State::Seal;
        out.side = state_ == State::Idle ? -1 : side_;
        out.fist = state_ != State::Idle && fist_;
        if (state_ != State::Idle && side_ >= 0) out.block[side_] = true;
        if (out.fist) out.block[0] = out.block[1] = true;
        out.fwd = fwd_;
        out.sideDeg = sideDeg_;
        out.chain = static_cast<int>(chain_.size());
        return out;
    }

    void Reset() {
        const Table keep = table_;
        *this = Recognizer();
        table_ = keep;
    }

private:
    // The other hand a free fist near this one (the fist seal forming): not a one-hand seal.
    static bool OtherFistNear(const Input& in, int s) {
        const int o = 1 - s;
        if (!in.free[o] || !in.hands.valid[o]) return false;
        if (!(in.hands.grip[o] >= vrmenu::kPress) || !(in.hands.trigger[o] >= vrmenu::kPress)) return false;
        float d[3];
        for (int i = 0; i < 3; ++i) d[i] = in.hands.at[o][i] - in.hands.at[s][i];
        return std::sqrt(vrmenu::Dot3(d, d)) <= kOtherFist;
    }

    void Enter(const Input& in, Output* out) {
        state_ = State::Seal;
        held_ = 0.0f;
        handsigns::Normalized(in.turn[side_], base_);
        handsigns::Normalized(in.turn[0], baseL_);
        vrmenu::Level(in.hands.headQ, forward_, right_);
        std::memcpy(at_, in.hands.at[side_], sizeof(at_));
        std::memcpy(atL_, in.hands.at[0], sizeof(atL_));
        chain_.clear();
        upright_ = true;
        stable_ = Tip::None;
        stableFor_ = 0.0f;
        sinceTip_ = 0.0f;
        sinceAccept_ = 0.0f;
        restS_ = 0.0f;
        leftFor_ = 0.0f;
        fwd_ = sideDeg_ = 0.0f;
        out->entered = true;
        out->fist = fist_;
    }

    void End() {
        state_ = State::After;
        chain_.clear();
    }

    void Seal(const Input& in, float dt, bool allowed, bool busy, Output* out) {
        const int s = side_;
        if (!allowed) {
            out->cancelled = Cancel::Off;
            End();
            return;
        }
        const bool opened = fist_ ? in.hands.grip[0] < vrmenu::kRelease || in.hands.grip[1] < vrmenu::kRelease ||
                                        in.hands.trigger[0] < vrmenu::kRelease ||
                                        in.hands.trigger[1] < vrmenu::kRelease
                                  : in.hands.grip[s] < vrmenu::kRelease;
        if (opened) {
            if (CastAlone(out)) return;
            out->cancelled = Cancel::Grip;
            End();
            return;
        }
        if (busy) {
            out->cancelled = Cancel::Busy;
            out->busyWhy = BusyName(in.busy);
            End();
            return;
        }
        if (!in.free[s] || (fist_ && !in.free[0])) {
            out->cancelled = Cancel::NotFree;
            End();
            return;
        }
        float gap[3], gapL[3];
        for (int i = 0; i < 3; ++i) gap[i] = in.hands.at[s][i] - at_[i];
        for (int i = 0; i < 3; ++i) gapL[i] = in.hands.at[0][i] - atL_[i];
        bool tracked = in.hands.valid[s] && in.turnValid[s];
        bool stayed = std::sqrt(vrmenu::Dot3(gap, gap)) <= kLeave;
        if (fist_) {
            tracked = tracked && in.hands.valid[0] && in.turnValid[0];
            stayed = stayed && std::sqrt(vrmenu::Dot3(gapL, gapL)) <= kLeave;
        }
        if (!tracked || !stayed) {
            leftFor_ += dt;
            if (leftFor_ >= kLeaveS) {
                if (tracked && CastAlone(out)) return;
                out->cancelled = Cancel::Left;
                End();
                return;
            }
        } else {
            leftFor_ = 0.0f;
        }
        sinceTip_ += dt;
        if (sinceTip_ >= in.idle) {
            out->cancelled = Cancel::Idle;
            End();
            return;
        }
        if (!chain_.empty()) {
            sinceAccept_ += dt;
            // Tips that are a spell and also start a longer one: no other tip came (or is on its way,
            // the hand upright since) for kAloneS.
            const bool making = upright_ && stable_ != Tip::None;
            restS_ = making ? 0.0f : restS_ + dt;
            if (sinceAccept_ >= in.timeout || restS_ >= in.alone) {
                if (CastAlone(out)) return;
            }
            if (sinceAccept_ >= in.timeout) {
                out->fizzled = true;
                chain_.clear();
            }
        }
        if (!tracked) return;
        float fwd = 0.0f, sd = 0.0f;
        if (!TipAngles(base_, in.turn[s], forward_, right_, &fwd, &sd)) return;
        if (fist_) {  // both fists' mean tip
            float fwdL = 0.0f, sdL = 0.0f;
            if (!TipAngles(baseL_, in.turn[0], forward_, right_, &fwdL, &sdL)) return;
            fwd = 0.5f * (fwd + fwdL);
            sd = 0.5f * (sd + sdL);
        }
        fwd_ = fwd;
        sideDeg_ = sd;
        bool upright = false;
        const Tip now = Classify(fwd, sd, s, &upright);
        if (upright) upright_ = true;
        if (now != stable_) {
            stable_ = now;
            stableFor_ = 0.0f;
        } else {
            stableFor_ += dt;
        }
        if (now != Tip::None) sinceTip_ = 0.0f;
        if (now == Tip::None || !upright_ || stableFor_ < in.hold) return;
        // A tip held: accepted.
        upright_ = false;
        sinceAccept_ = 0.0f;
        restS_ = 0.0f;
        if (static_cast<int>(chain_.size()) >= kMaxTips) chain_.clear();
        chain_.push_back(now);
        out->accepted = now;
        bool longer = false;
        const char* effect = EffectOf(table_, chain_, &longer);
        if (effect && !longer) {
            out->cast = effect;
            out->empowered = fist_;
            End();
            return;
        }
        if (!effect && !longer) {
            out->fizzled = true;
            chain_.clear();
        }
    }

    // The chain is a spell that only waited because a longer one starts with it: cast it.
    bool CastAlone(Output* out) {
        const char* effect = chain_.empty() ? nullptr : EffectOf(table_, chain_);
        if (!effect) return false;
        out->cast = effect;
        out->alone = true;
        out->empowered = fist_;
        End();
        return true;
    }

    Table table_ = FullTable();
    State state_ = State::Idle;
    int side_ = -1;
    float held_ = 0.0f;
    bool fist_ = false;
    float base_[4] = {0, 0, 0, 1};
    float baseL_[4] = {0, 0, 0, 1};  // the fist seal: the left fist's
    float atL_[3] = {};
    float forward_[3] = {0, 0, -1};
    float right_[3] = {1, 0, 0};
    float at_[3] = {};
    std::vector<Tip> chain_;
    bool upright_ = true;
    Tip stable_ = Tip::None;
    float stableFor_ = 0.0f;
    float sinceTip_ = 0.0f;
    float sinceAccept_ = 0.0f;
    float restS_ = 0.0f;  // s since the last tip with none held (`alone`)
    float leftFor_ = 0.0f;
    float fwd_ = 0.0f;
    float sideDeg_ = 0.0f;
    bool seen_[2] = {false, false};
    float last_[2][3] = {};
    float sincePunch_[2] = {kPunchS, kPunchS};
};

}  // namespace tsv::onehandseal
