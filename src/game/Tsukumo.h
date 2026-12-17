#pragma once

// Tsukumo 付喪, tools with a soul (docs/JUTSU-TREE.md 2.3, the Spirit school; the owner 2026-12-16:
// "ghost kunai that auto attack"). Replaces the Spirit Dog (its cost, 2 Ki).
//
// "The kunai have served long enough to wake. They circle the onryō and strike on their own."
// `kunai` spectral kunai circle you at chest height, `radius` cm out, for `life` s of the world's
// time or `strikes` strikes. Every `every` s, if an enemy who is in the fight (aware of you) is
// within `range` with no wall between, one kunai flies: at the one you look at (within `gaze`
// degrees of your view), else at the nearest, a different one each while there are several. It is
// steered along KunaiArc.h's arc into the chest and reforms in the ring. It flies on the game's own
// kunai where one is loaded (ThrowingDaggerSpirit, else ThrowingDagger: its own hit and stagger),
// else as the mod's own (ArtFlightGame.h: `damage` strikes by the mod's spell hit). They never
// strike an enemy who has not seen you (so they never spoil a sneak). They are never the onryō's
// own kunai: none is spent, none is left to pick up (the kunai field never sees them).
//
// The ring keeps clear of you (Clear below): a kunai that comes near one of your hands, or into
// the middle of your view, thins out and comes back past it.
//
//   two hands   x5/3: 5 kunai, 50 s, 15 strikes
//   II          5 kunai always (7 with two hands, the most drawn), a strike every 0.8 s
//   III Kakure-tsukumo: also unaware enemies, silently, at the head: NOT BUILT (logged; `unaware`
//               in tsukumo.txt lets them strike unaware enemies for a test)
//
// The look is the mod's own: the kunai mesh (render/GadgetMeshData.h kKunai) tinted a pale ghost
// blue with a spirit flame at its handle (FlameMath.h's "spirit" ramp), drawn after frame
// generation in each eye (FgOverlayHold.h holds both); the flying one is drawn on the game's kunai.
// The sounds are synthesized (JutsuSynth.h): a whispering hum while the ring lasts, a ping at each
// launch, a glassy hit. Its Ki is ki.txt's `cost tsukumo`.
//
// tsukumo.txt (the game folder, read live; empty or missing words: the defaults):
//   off                 the art does nothing (a cast is refused with a line)
//   kunai <n>           1 to 7 (3)
//   life <s>            5 to 300 (30)
//   strikes <n>         1 to 60 (9)
//   every <s>           0.3 to 5 (1.2)
//   range <m>           2 to 20 (7)
//   gaze <deg>          0 to 90 (15): how near your view's middle an enemy is the one you look at
//   radius <cm>         30 to 150 (60); height <cm> 0 to 100 (45): below the eyes
//   clear <x>           0 to 3 (1): how wide the ring keeps clear of your hands and view; 0 not at all
//   speed <m/s>         10 to 80 (30): a strike's flight
//   damage <strikes>    0.05 to 5 (0.5): the mod's own hit, in strikes of the enemy's hits to kill
//   carrier auto|own    own: never the game's kunai, always the mod's own (a test)
//   rank <1..3>         (1) the upgrade until the tree sets it
//   unaware             strike enemies who have not seen you too (III's, for a test)
//
// Pure: no game or Windows code (tests/tsukumo_selftest.cpp). TsukumoGame.cpp is the game side.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/ArtHelp.h"
#include "game/Onibi.h"  // Words, Number
#include "render/FlameMath.h"

namespace tsv::tsukumo {

inline constexpr const char* kName = "tsukumo";
inline constexpr float kPi = 3.14159265f;
inline constexpr int kMostKunai = 7;  // the most drawn (II with two hands)

struct Config {
    bool on = true;
    int kunai = 3;
    float lifeS = 30.0f;
    int strikes = 9;
    float everyS = 1.2f;
    float rangeCm = 700.0f;
    float radiusCm = 60.0f;
    float heightCm = 45.0f;  // below the eyes: the chest
    float speed = 3000.0f;   // cm/s
    float gazeDeg = 15.0f;
    float clear = 1.0f;      // Clear's size
    float damage = 0.5f;   // the mod's own hit, in strikes
    bool own = false;        // carrier own
    int rank = 1;
    bool unaware = false;
    int badLines = 0;
    std::string firstBad;
};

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
        const std::vector<std::string> w = onibi::Words(line);
        for (size_t i = 0; i < w.size();) {
            bool ok = false;
            float v = 0.0f;
            if (w[i] == "on" || w[i] == "off" || w[i] == "unaware") {
                if (w[i] == "unaware") c.unaware = true;
                else c.on = w[i] == "on";
                ok = true;
                i += 1;
            } else if (i + 1 < w.size()) {
                const std::string& k = w[i];
                const std::string& n = w[i + 1];
                if (k == "kunai" && (ok = onibi::Number(n, 1.0f, static_cast<float>(kMostKunai), &v))) c.kunai = static_cast<int>(v);
                else if (k == "life") ok = onibi::Number(n, 5.0f, 300.0f, &c.lifeS);
                else if (k == "strikes" && (ok = onibi::Number(n, 1.0f, 60.0f, &v))) c.strikes = static_cast<int>(v);
                else if (k == "every") ok = onibi::Number(n, 0.3f, 5.0f, &c.everyS);
                else if (k == "range" && (ok = onibi::Number(n, 2.0f, 20.0f, &v))) c.rangeCm = v * 100.0f;
                else if (k == "radius") ok = onibi::Number(n, 30.0f, 150.0f, &c.radiusCm);
                else if (k == "height") ok = onibi::Number(n, 0.0f, 100.0f, &c.heightCm);
                else if (k == "speed" && (ok = onibi::Number(n, 10.0f, 80.0f, &v))) c.speed = v * 100.0f;
                else if (k == "gaze") ok = onibi::Number(n, 0.0f, 90.0f, &c.gazeDeg);
                else if (k == "clear") ok = onibi::Number(n, 0.0f, 3.0f, &c.clear);
                else if (k == "damage") ok = onibi::Number(n, 0.05f, 5.0f, &c.damage);
                else if (k == "carrier" && (ok = n == "auto" || n == "own")) c.own = n == "own";
                else if (k == "rank" && (ok = onibi::Number(n, 1.0f, 3.0f, &v))) c.rank = arthelp::ClampRank(static_cast<int>(v));
                i += 2;
            } else {
                i += 1;
            }
            if (!ok && c.badLines++ == 0) c.firstBad = line;
            if (!ok) break;
        }
    }
    return c;
}

// --- A cast's numbers ---------------------------------------------------------------------------

struct Numbers {
    int kunai = 3;
    float lifeS = 30.0f;
    int strikes = 9;
    float everyS = 1.2f;
    bool unaware = false;       // strike enemies who have not seen you (III's: the file's `unaware`)
    bool unawareAsked = false;  // III asked it (logged: not built)
};

inline constexpr float kEmpoweredPower = 5.0f / 3.0f;  // Jutsu.h's row
inline constexpr int kRankTwoKunai = 5;
inline constexpr float kRankTwoEveryS = 0.8f;

inline int Scaled(int base, float power, int most) {
    int n = static_cast<int>(std::lround(static_cast<float>(base) * power));
    return n < 1 ? 1 : n > most ? most : n;
}

inline Numbers NumbersFor(const Config& c, bool empowered) {
    Numbers n;
    const int rank = arthelp::ClampRank(c.rank);
    const float power = empowered ? kEmpoweredPower : 1.0f;
    const int base = rank >= 2 && c.kunai < kRankTwoKunai ? kRankTwoKunai : c.kunai;
    n.kunai = Scaled(base, power, kMostKunai);
    n.lifeS = c.lifeS * power;
    n.strikes = Scaled(c.strikes, power, 99);
    n.everyS = rank >= 2 && c.everyS > kRankTwoEveryS ? kRankTwoEveryS : c.everyS;
    n.unawareAsked = rank >= 3;
    n.unaware = c.unaware;  // III "Kakure-tsukumo" (at the head, an assassination's Ki): a hook, not built
    return n;
}

// --- The ring -----------------------------------------------------------------------------------

enum class Slot : uint8_t { Orbit, Flying, Reforming, Gone };
inline const char* SlotName(Slot s) {
    switch (s) {
        case Slot::Orbit: return "in the ring";
        case Slot::Flying: return "flying";
        case Slot::Reforming: return "reforming";
        case Slot::Gone: return "gone";
        default: return "?";
    }
}

inline constexpr float kReformS = 0.5f;  // a kunai back in the ring after its flight
inline constexpr float kFormS = 0.4f;    // the ring forms at the cast
inline constexpr float kFirstStrikeS = 0.6f;  // the first strike after the cast, at the soonest

enum class End : uint8_t { None, Time, Strikes, Stopped };
inline const char* EndName(End e) {
    switch (e) {
        case End::Time: return "its time";
        case End::Strikes: return "its strikes are spent";
        case End::Stopped: return "stopped";
        default: return "none";
    }
}

struct RingStep {
    bool launch = false;  // send kunai `index` now
    int index = -1;
    End ended = End::None;  // the ring ended this step
};

class Ring {
public:
    void Start(const Numbers& n, double t) {
        n_ = n;
        up_ = true;
        start_ = t;
        endAt_ = t + n.lifeS;
        left_ = n.strikes;
        next_ = t + kFirstStrikeS;
        made_ = 0;
        hits_ = 0;
        count_ = n.kunai < 1 ? 1 : n.kunai > kMostKunai ? kMostKunai : n.kunai;
        for (int i = 0; i < kMostKunai; ++i) {
            slot_[i] = i < count_ ? Slot::Orbit : Slot::Gone;
            since_[i] = t;
        }
    }
    End Stop() {
        if (!up_) return End::None;
        up_ = false;
        for (Slot& s : slot_) s = Slot::Gone;
        return End::Stopped;
    }

    // Each step. `reach`: an enemy it may strike is within range now.
    RingStep Update(double t, bool reach) {
        RingStep out;
        if (!up_) return out;
        for (int i = 0; i < count_; ++i) {
            if (slot_[i] == Slot::Reforming && t - since_[i] >= kReformS) {
                slot_[i] = left_ > 0 ? Slot::Orbit : Slot::Gone;
                since_[i] = t;
            }
        }
        if (t >= endAt_) {
            up_ = false;
            out.ended = End::Time;
            return out;
        }
        if (left_ <= 0 && Flying() == 0 && Reforming() == 0) {
            up_ = false;
            out.ended = End::Strikes;
            return out;
        }
        if (reach && left_ > 0 && t >= next_) {
            // The kunai longest in the ring goes.
            int pick = -1;
            for (int i = 0; i < count_; ++i) {
                if (slot_[i] == Slot::Orbit && (pick < 0 || since_[i] < since_[pick])) pick = i;
            }
            if (pick >= 0) {
                out.launch = true;
                out.index = pick;
            }
        }
        return out;
    }

    // Kunai `i` was sent: a strike spent.
    void Launched(int i, double t) {
        if (i < 0 || i >= count_) return;
        slot_[i] = Slot::Flying;
        since_[i] = t;
        --left_;
        ++made_;
        next_ = t + n_.everyS;
    }
    // The game made nothing for it: no strike spent, the next try after `every`.
    void Failed(double t) { next_ = t + n_.everyS; }
    // Its flight is over: it reforms (or is gone when no strike is left for it).
    void Landed(int i, double t, bool hit) {
        if (i < 0 || i >= count_ || slot_[i] != Slot::Flying) return;
        slot_[i] = up_ ? Slot::Reforming : Slot::Gone;
        since_[i] = t;
        hits_ += hit ? 1 : 0;
    }

    bool up() const { return up_; }
    int count() const { return count_; }
    Slot slot(int i) const { return i >= 0 && i < kMostKunai ? slot_[i] : Slot::Gone; }
    // How much of kunai `i` is shown in the ring (0 .. 1): forming, reforming, or there.
    float Shown(int i, double t) const {
        if (i < 0 || i >= count_) return 0.0f;
        const float form = static_cast<float>((t - start_) / kFormS);
        float s = form < 0.0f ? 0.0f : form > 1.0f ? 1.0f : form;
        if (slot_[i] == Slot::Orbit) return s;
        if (slot_[i] == Slot::Reforming) {
            const float r = static_cast<float>((t - since_[i]) / kReformS);
            return s * (r < 0.0f ? 0.0f : r > 1.0f ? 1.0f : r);
        }
        return 0.0f;
    }
    int strikesLeft() const { return left_; }
    int made() const { return made_; }
    int hits() const { return hits_; }
    float leftS(double t) const { return up_ && endAt_ > t ? static_cast<float>(endAt_ - t) : 0.0f; }
    const Numbers& numbers() const { return n_; }
    int InRing() const { return Count(Slot::Orbit); }
    int Flying() const { return Count(Slot::Flying); }
    int Reforming() const { return Count(Slot::Reforming); }

private:
    int Count(Slot s) const {
        int n = 0;
        for (int i = 0; i < count_; ++i) n += slot_[i] == s ? 1 : 0;
        return n;
    }
    Numbers n_;
    bool up_ = false;
    double start_ = 0.0, endAt_ = 0.0, next_ = 0.0;
    int left_ = 0, made_ = 0, hits_ = 0, count_ = 0;
    Slot slot_[kMostKunai] = {};
    double since_[kMostKunai] = {};
};

// --- The orbit ----------------------------------------------------------------------------------

inline constexpr float kTurn = 1.6f;      // rad/s round the onryō (counter-clockwise from above)
inline constexpr float kBobCm = 3.0f;     // up and down
inline constexpr float kBobHz = 0.7f;
inline constexpr float kTipDownDeg = 12.0f;  // the tip a little down along its path

// Kunai `i` of `n` at `t` s: its handle's place round `center` (cm) at `radius`, and its path's
// tangent (unit, level).
inline void OrbitPlace(int i, int n, float t, const float center[3], float radius, float at[3], float tangent[3]) {
    if (n < 1) n = 1;
    const float a = kTurn * t + 2.0f * kPi * static_cast<float>(i) / static_cast<float>(n);
    at[0] = center[0] + radius * std::cos(a);
    at[1] = center[1] + radius * std::sin(a);
    at[2] = center[2] + kBobCm * std::sin(2.0f * kPi * kBobHz * t + 1.9f * static_cast<float>(i));
    tangent[0] = -std::sin(a);
    tangent[1] = std::cos(a);
    tangent[2] = 0.0f;
}

// How much of a kunai at `at` shows, 0 .. 1, so the ring never blocks you: it thins out within
// kHandFarCm of a hand (`hands`, `known`; gone at kHandNearCm) and, within arm's reach of the eyes,
// within kViewFarDeg of the middle of the view (gone at kViewNearDeg). `size` widens both (0: none).
inline constexpr float kHandNearCm = 16.0f, kHandFarCm = 32.0f;
inline constexpr float kViewNearDeg = 22.0f, kViewFarDeg = 34.0f;
inline constexpr float kViewReachCm = 200.0f;
inline float Clear(const float at[3], const float eye[3], const float view[3], const float (*hands)[3],
                   const bool known[2], float size) {
    if (!(size > 0.0f)) return 1.0f;
    float shown = 1.0f;
    for (int side = 0; side < 2; ++side) {
        if (!known[side]) continue;
        const float d[3] = {at[0] - hands[side][0], at[1] - hands[side][1], at[2] - hands[side][2]};
        shown = std::fmin(shown, arthelp::Smooth(onibi::Len3(d), kHandNearCm * size, kHandFarCm * size));
    }
    const float e[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]};
    const float away = onibi::Len3(e), v = onibi::Len3(view);
    if (away > 1.0e-3f && away < kViewReachCm && v > 1.0e-3f) {
        float c = (e[0] * view[0] + e[1] * view[1] + e[2] * view[2]) / (away * v);
        c = c < -1.0f ? -1.0f : c > 1.0f ? 1.0f : c;
        shown = std::fmin(shown, arthelp::Smooth(std::acos(c) * 180.0f / kPi, kViewNearDeg * size, kViewFarDeg * size));
    }
    return std::isfinite(shown) ? shown : 1.0f;
}

// A kunai's frame (GadgetMeshData.h: the blade along +Z from the handle at 0): its +Z along `dir`
// (tipped down by `downDeg`), its +X as near the world's up as that allows. False for no line.
inline bool KunaiFrame(const float dir[3], float downDeg, float x[3], float y[3], float z[3]) {
    float d[3] = {dir[0], dir[1], dir[2]};
    const float l = onibi::Len3(d);
    if (!(l > 1.0e-5f) || !std::isfinite(l)) return false;
    for (float& v : d) v /= l;
    const float flat = std::sqrt(d[0] * d[0] + d[1] * d[1]);
    if (flat > 1.0e-4f) {
        // Tip it down about the level side.
        const float h[2] = {d[0] / flat, d[1] / flat};
        const float pitch = std::atan2(d[2], flat) - downDeg * kPi / 180.0f;
        const float cp = std::cos(pitch), sp = std::sin(pitch);
        d[0] = h[0] * cp;
        d[1] = h[1] * cp;
        d[2] = sp;
    }
    for (int k = 0; k < 3; ++k) z[k] = d[k];
    // X: the world's up without its share along Z.
    const float up[3] = {0.0f, 0.0f, 1.0f};
    const float along = z[2];
    float xx[3] = {up[0] - along * z[0], up[1] - along * z[1], up[2] - along * z[2]};
    float lx = onibi::Len3(xx);
    if (!(lx > 1.0e-4f)) {
        xx[0] = 1.0f, xx[1] = 0.0f, xx[2] = 0.0f;  // straight up or down: any side
        lx = 1.0f;
    }
    for (int k = 0; k < 3; ++k) x[k] = xx[k] / lx;
    // Y = Z x X.
    y[0] = z[1] * x[2] - z[2] * x[1];
    y[1] = z[2] * x[0] - z[0] * x[2];
    y[2] = z[0] * x[1] - z[1] * x[0];
    return true;
}

// --- Who it strikes -----------------------------------------------------------------------------

struct Foe {
    uintptr_t who = 0;
    float chest[3] = {};
    bool aware = true;   // in the fight with you
    bool down = false;
    bool blocked = false;  // a wall was between (until the enemies are read again)
};

struct Pick {
    int index = -1;
    float cm = 0.0f;
    int inReach = 0;     // enemies it may strike within range
    bool looked = false;  // the one you look at
    float offDeg = 0.0f;  // and how far off the view's middle
    int blocked = 0;     // in range, but a wall between
    bool shared = false; // every one in reach was already a flying kunai's: the nearest anyway
};

// Who the next kunai goes at: of the foes within `rangeCm` of `from` it may strike (aware, or any
// with `unaware`; never down, never behind a wall), the one nearest the middle of the view within
// `gazeDeg` of it (`eye`, `view`), else the nearest, preferring one no flying kunai is after
// (`taken`, `takenCount`).
inline Pick PickTarget(const Foe* foes, int count, const float from[3], float rangeCm, bool unaware,
                       const uintptr_t* taken, int takenCount, const float eye[3], const float view[3],
                       float gazeDeg) {
    Pick p;
    int free = -1, any = -1;
    float freeCm = 0.0f, anyCm = 0.0f;
    for (int i = 0; i < count; ++i) {
        const Foe& f = foes[i];
        if (!f.who || f.down || (!f.aware && !unaware)) continue;
        const float d[3] = {f.chest[0] - from[0], f.chest[1] - from[1], f.chest[2] - from[2]};
        const float cm = onibi::Len3(d);
        if (!std::isfinite(cm) || cm > rangeCm) continue;
        if (f.blocked) {
            ++p.blocked;
            continue;
        }
        ++p.inReach;
        const float e[3] = {f.chest[0] - eye[0], f.chest[1] - eye[1], f.chest[2] - eye[2]};
        const float len = onibi::Len3(e) * onibi::Len3(view);
        if (len > 1.0e-3f) {
            float c = (e[0] * view[0] + e[1] * view[1] + e[2] * view[2]) / len;
            c = c < -1.0f ? -1.0f : c > 1.0f ? 1.0f : c;
            const float off = std::acos(c) * 180.0f / kPi;
            if (off <= gazeDeg && (!p.looked || off < p.offDeg)) {
                p.looked = true;
                p.offDeg = off;
                p.index = i;
                p.cm = cm;
            }
        }
        bool isTaken = false;
        for (int k = 0; k < takenCount; ++k) isTaken = isTaken || taken[k] == f.who;
        if (!isTaken && (free < 0 || cm < freeCm)) {
            free = i;
            freeCm = cm;
        }
        if (any < 0 || cm < anyCm) {
            any = i;
            anyCm = cm;
        }
    }
    if (p.looked) return p;
    if (free >= 0) {
        p.index = free;
        p.cm = freeCm;
    } else if (any >= 0) {
        p.index = any;
        p.cm = anyCm;
        p.shared = true;
    }
    return p;
}

// --- The spirit's light (render/FlameMath.h, the "spirit" ramp) ---------------------------------

inline constexpr float kWispHeight = 7.0f;
inline constexpr float kWispRadius = 1.8f;
inline constexpr float kSparkS = 0.35f;  // a hit's spirit flash

// A small spirit flame at a kunai's handle (`at`), `shown` 0 .. 1, `i` its own flicker. One tongue.
inline void Wisp(const float at[3], float shown, int i, flame::Tongue* out) {
    flame::Tongue& g = *out;
    g = flame::Tongue();
    for (int k = 0; k < 3; ++k) g.at[k] = at[k];
    g.at[2] -= 1.0f;
    g.height = kWispHeight * (0.5f + 0.5f * shown);
    g.radius = kWispRadius;
    g.bright = 0.75f * shown;
    g.seed = 0.21f + 0.618034f * static_cast<float>(i);
    g.seed -= std::floor(g.seed);
    g.along = 0.5f;
    g.ember = 0.5f * shown;
}

// A hit's spirit flash at `at`, `since` s after it: four tongues flaring out and gone.
inline int HitFlash(const float at[3], float since, int seed, flame::Tongue* out) {
    if (!(since >= 0.0f) || since >= kSparkS || !std::isfinite(at[0] + at[1] + at[2])) return 0;
    const float k = since / kSparkS, life = 1.0f - k;
    for (int i = 0; i < 4; ++i) {
        const float a = 2.0f * kPi * static_cast<float>(i) / 4.0f + 0.7f * static_cast<float>(seed);
        flame::Tongue& g = out[i];
        g = flame::Tongue();
        g.at[0] = at[0] + (4.0f + 22.0f * k) * std::cos(a);
        g.at[1] = at[1] + (4.0f + 22.0f * k) * std::sin(a);
        g.at[2] = at[2] - 4.0f;
        g.height = 16.0f * life + 4.0f;
        g.radius = 3.0f;
        g.bright = 1.1f * life;
        g.seed = 0.5f + 0.381966f * static_cast<float>(i + seed);
        g.seed -= std::floor(g.seed);
        g.along = 0.5f;
        g.ember = 0.6f * life;
    }
    return 4;
}

// The kunai's ghost tint (GadgetMeshData.h Placed tint: over its shading, up to 4).
inline constexpr float kTint[3] = {0.75f, 1.35f, 2.2f};

// --- The carrier --------------------------------------------------------------------------------
inline constexpr int kAmmoDagger = 18;
inline constexpr int kAmmoDaggerSpirit = 28;

// The spirit kunai when loaded, else the plain one when loaded, else the first not known, else -1.
template <typename Loaded>
int Carrier(Loaded&& loaded) {
    const int spirit = loaded(kAmmoDaggerSpirit), plain = loaded(kAmmoDagger);
    if (spirit > 0) return kAmmoDaggerSpirit;
    if (plain > 0) return kAmmoDagger;
    if (spirit < 0) return kAmmoDaggerSpirit;
    if (plain < 0) return kAmmoDagger;
    return -1;
}

}  // namespace tsv::tsukumo
