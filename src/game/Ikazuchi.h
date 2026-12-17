#pragma once

// 雷 Ikazuchi, thunder: the Elements school's lightning (docs/JUTSU-TREE.md 2.3; it takes Hachiman's
// Fury's place, 5.1). The owner, 2026-12-16: "Let's start building the jutsu skill tree" and
// "Jutsus should always get sounds so it's more immersive."
//
// *"Point. The sky answers."* The eight thunder gods were born of the dead creator goddess in the
// land of the dead [public: Yakusanoikazuchi]: lightning born of death, an onryō's weapon.
//
// How it plays (base, tier 0):
// - The cast (the jutsu's sign; Ki 2, paid when the bolt lands, nothing when it never does): a
//   crackle builds, and for up to `aim` s (2) either hand points. A thin line of light runs from the
//   pointing hand to the enemy it has chosen: the nearest living enemy within `range` (30 m) whose
//   chest is inside `cone` (20 deg) of the hand's pointing ray; once chosen he is kept while he
//   stays inside the cone x kKeepCone (no flicker). With no enemy in either hand's cone, the one
//   the eyes look at (`gaze` deg of the view's forward) is chosen.
// - It falls on a pull of either trigger (pressed after the cast: a trigger still held from the
//   seal does not count; the aim's triggers stay off the game's pad, TriggerKeep), at the end of
//   the aim, or on the sign again. A bolt strikes him: `strikes`
//   (2) of his hits to kill (HitsToKill.h: his most health / N by his class) through his guard, the
//   game's own hit (RealHit's hit request), and the game's Stun reaction (EnemyReaction.h code 3).
//   Every other living enemy within `splash` (2 m) of him is stunned too (a fork of the bolt goes to
//   each). Bosses and duelists are struck but never stunned (EliteBoss.h), nor is one the bolt
//   kills.
// - Where it comes from (`from auto`): the sky, kSkyCm over him; under a roof (a ray up from his
//   head meets something within `roof` m) from the pointing hand instead.
// - Two hands (the clap's or fist's empowered cast, Jutsu.h PowerOf): the damage x `two_hands` (2).
// - No target when it falls: refused, nothing paid (the fizzle and a soft pulse). The Ki is looked at
//   again before the strike (Affords: spent on something else while it aimed, it does not fall) and
//   paid once, only when a hit was made.
// Upgrades (section 4 of the doc; the skill tree sets `rank`, until then ikazuchi.txt does):
// - II "Inazuma" (rank 2): the bolt jumps to up to `jumps` (2) more enemies, each the nearest not yet
//   struck within `jump` (6 m) of the last one (Hachiman.h Plan's order), each jump `falloff` (0.5)
//   of the last one's damage.
// - III "Raikō" (rank 3): the onryō follows the bolt with the old dash-cut chain (RealHit
//   HachimanStep). After the beta: NOT built (logged), the bolt as rank 2.
//
// The look, the mod's own (render/BoltMath.h): a jagged bolt drawn after frame generation in each
// eye, one scene a stereo pair (both eyes the same bolt), held over made frames
// (FgOverlayHold.h). Its flash is in the bolt alone: no full-screen flash, no sky flash (comfort).
// The sounds, synthesized (JutsuSynth.h): the crackle's build-up while aiming, the crack and the
// rolling thunder as it strikes.
//
// ikazuchi.txt (shipped empty: the defaults; no file: the jutsu is refused):
//   range <m>         5 to 60 (30): how far the hand's cone and the gaze reach
//   cone <deg>        5 to 60 (20): the hand's cone round its pointing ray
//   gaze <deg>        5 to 60 (25): the look's cone, when no hand's cone has an enemy
//   aim <s>           0 to 5 (2): how long the hand may aim; 0: it falls at once
//   strikes <n>       0.25 to 10 (2): the bolt's damage in strikes of his hits to kill
//   two_hands <x>     1 to 4 (2): the empowered cast's damage times
//   splash <m>        0 to 6 (2): enemies this near the struck are stunned too
//   stun no           no Stun reaction (the damage only)
//   rank <n>          1 to 3 (1): the upgrades (II jumps, III the dash: not built); the skill
//                     tree's own goes before it
//   jumps <n>         0 to 6 (2): II's jumps
//   jump <m>          1 to 15 (6): II's reach from one struck to the next
//   falloff <x>       0.1 to 1 (0.5): each jump's share of the last one's damage
//   from auto|sky|hand  where the bolt comes from (auto: the sky, the hand under a roof)
//   roof <m>          2 to 60 (25): a roof this near over him makes `auto` the hand's
//   cooldown <s>      0 to 60 (0): after a strike, before the next cast (none by default, the
//                     owner 2026-12-11: "No more cooldowns")
//   off               the jutsu does nothing (its sign is refused)
//
// Pure: no game or Windows code (tests/ikazuchi_selftest.cpp).

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace tsv::ikazuchi {

inline constexpr const char* kName = "ikazuchi";
inline constexpr float kDegree = 0.017453292519943295f;
inline constexpr float kKeepCone = 1.4f;       // the chosen enemy is kept within this x the cone
inline constexpr float kChestCm = 130.0f;      // a person's chest over his feet
inline constexpr float kSkyCm = 3000.0f;       // the sky bolt's top over him
inline constexpr uint64_t kAnswerMs = 1500;    // the camera update's answer, at most
inline constexpr uint64_t kAskFreshMs = 1000;  // an ask older than this is stale there
inline constexpr int kMostFoes = 32;
inline constexpr int kMostStruck = 1 + 6;      // the first and II's jumps
inline constexpr int kMostSplash = 4;          // stunned (and forked to) round each strike, at most

// --- ikazuchi.txt -------------------------------------------------------------------------------

enum class From : uint8_t { Auto, Sky, Hand };

inline const char* FromName(From f) {
    return f == From::Sky ? "sky" : f == From::Hand ? "hand" : "auto";
}

struct Config {
    bool enabled = true;
    float rangeCm = 3000.0f;
    float coneDeg = 20.0f;
    float gazeDeg = 25.0f;
    float aimS = 2.0f;
    float strikes = 2.0f;
    float twoHands = 2.0f;
    float splashCm = 200.0f;
    bool stun = true;
    int rank = 1;
    int jumps = 2;
    float jumpCm = 600.0f;
    float falloff = 0.5f;
    From from = From::Auto;
    float roofCm = 2500.0f;
    float cooldownS = 0.0f;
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
    if (end == word.c_str() || *end != '\0' || !std::isfinite(v) || v < lo || v > hi) return false;
    *out = v;
    return true;
}

// ikazuchi.txt's text (empty: the defaults). A word not understood is counted and its first line kept.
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
        if (w.empty()) continue;
        bool ok = false;
        float v = 0.0f;
        if (w.size() == 1 && w[0] == "off") {
            c.enabled = false;
            ok = true;
        } else if (w.size() == 2) {
            const std::string& k = w[0];
            if (k == "range" && Number(w[1], 5.0f, 60.0f, &v)) {
                c.rangeCm = v * 100.0f;
                ok = true;
            } else if (k == "cone") {
                ok = Number(w[1], 5.0f, 60.0f, &c.coneDeg);
            } else if (k == "gaze") {
                ok = Number(w[1], 5.0f, 60.0f, &c.gazeDeg);
            } else if (k == "aim") {
                ok = Number(w[1], 0.0f, 5.0f, &c.aimS);
            } else if (k == "strikes") {
                ok = Number(w[1], 0.25f, 10.0f, &c.strikes);
            } else if (k == "two_hands") {
                ok = Number(w[1], 1.0f, 4.0f, &c.twoHands);
            } else if (k == "splash" && Number(w[1], 0.0f, 6.0f, &v)) {
                c.splashCm = v * 100.0f;
                ok = true;
            } else if (k == "stun" && (w[1] == "no" || w[1] == "yes")) {
                c.stun = w[1] == "yes";
                ok = true;
            } else if (k == "rank" && Number(w[1], 1.0f, 3.0f, &v)) {
                c.rank = static_cast<int>(std::lround(v));
                ok = true;
            } else if (k == "jumps" && Number(w[1], 0.0f, 6.0f, &v)) {
                c.jumps = static_cast<int>(std::lround(v));
                ok = true;
            } else if (k == "jump" && Number(w[1], 1.0f, 15.0f, &v)) {
                c.jumpCm = v * 100.0f;
                ok = true;
            } else if (k == "falloff") {
                ok = Number(w[1], 0.1f, 1.0f, &c.falloff);
            } else if (k == "from") {
                ok = true;
                if (w[1] == "auto") c.from = From::Auto;
                else if (w[1] == "sky") c.from = From::Sky;
                else if (w[1] == "hand") c.from = From::Hand;
                else ok = false;
            } else if (k == "roof" && Number(w[1], 2.0f, 60.0f, &v)) {
                c.roofCm = v * 100.0f;
                ok = true;
            } else if (k == "cooldown") {
                ok = Number(w[1], 0.0f, 60.0f, &c.cooldownS);
            }
        }
        if (!ok && c.badLines++ == 0) c.firstBad = line;
    }
    return c;
}

// One line for the log.
inline std::string Describe(const Config& c) {
    char text[384];
    std::snprintf(text, sizeof(text),
                  "%s; range %.0f m, cone %.0f deg (gaze %.0f), aim %.1f s, %.2f strikes (two hands x%.1f), "
                  "splash %.1f m, stun %s, rank %d (jumps %d within %.1f m, falloff %.2f), from %s (roof %.0f m), "
                  "cooldown %.0f s",
                  c.enabled ? "ready" : "OFF (its sign is refused)", c.rangeCm / 100.0f, c.coneDeg, c.gazeDeg,
                  c.aimS, c.strikes, c.twoHands, c.splashCm / 100.0f, c.stun ? "yes" : "no", c.rank, c.jumps,
                  c.jumpCm / 100.0f, c.falloff, FromName(c.from), c.roofCm / 100.0f, c.cooldownS);
    return text;
}

// --- Vectors ------------------------------------------------------------------------------------

inline float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline float Len(const float a[3]) { return std::sqrt(Dot(a, a)); }
inline float Dist(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return Len(d);
}
inline bool Unit(const float in[3], float out[3]) {
    const float l = Len(in);
    if (!(l > 1.0e-5f) || !std::isfinite(l)) return false;
    for (int k = 0; k < 3; ++k) out[k] = in[k] / l;
    return true;
}

// A unit quaternion (x, y, z, w) turning `v`.
inline void Rotate(const float q[4], const float v[3], float out[3]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    // t = 2 * cross(q.xyz, v); out = v + w * t + cross(q.xyz, t)
    const float t[3] = {2.0f * (y * v[2] - z * v[1]), 2.0f * (z * v[0] - x * v[2]), 2.0f * (x * v[1] - y * v[0])};
    out[0] = v[0] + w * t[0] + (y * t[2] - z * t[1]);
    out[1] = v[1] + w * t[1] + (z * t[0] - x * t[2]);
    out[2] = v[2] + w * t[2] + (x * t[1] - y * t[0]);
}

// --- The target ---------------------------------------------------------------------------------

// A living hostile near the onryō, as the game side lists them (world cm, Z up).
struct Foe {
    float chest[3] = {};
    bool ok = false;  // alive, hostile and strikable now
    bool boss = false;  // a boss or duelist (EliteBoss.h): struck, never stunned (the strike's list only)
};

struct Pick {
    int index = -1;       // of the foe chosen, -1 none
    float cm = 0.0f;      // to him
    float offDeg = 0.0f;  // from the line
    int inRange = 0;      // ok foes within range (for the log)
    int inCone = 0;       // and of them inside the cone
    bool kept = false;    // the one chosen before, still inside the wider cone
};

// From `from` along `dir` (any length): the nearest ok foe within `rangeCm` whose chest is inside
// `coneDeg` of the line. `keep` (an index, -1 none): the one chosen before is kept while he is ok,
// in range and inside kKeepCone x the cone, so the line does not flick between two.
inline Pick PickTarget(const float from[3], const float dir[3], const Foe* foes, int n, float rangeCm, float coneDeg,
                       int keep = -1) {
    Pick pick;
    float line[3];
    if (!foes || n <= 0 || !Unit(dir, line)) return pick;
    if (n > kMostFoes) n = kMostFoes;
    const float cosCone = std::cos(coneDeg * kDegree);
    const float cosKeep = std::cos(std::fmin(89.0f, coneDeg * kKeepCone) * kDegree);
    for (int i = 0; i < n; ++i) {
        if (!foes[i].ok) continue;
        const float d[3] = {foes[i].chest[0] - from[0], foes[i].chest[1] - from[1], foes[i].chest[2] - from[2]};
        const float cm = Len(d);
        if (!std::isfinite(cm) || cm > rangeCm || cm < 1.0f) continue;
        ++pick.inRange;
        const float c = Dot(d, line) / cm;
        if (i == keep && c >= cosKeep - 1.0e-6f) {
            pick.index = i;
            pick.cm = cm;
            pick.offDeg = std::acos(c > 1.0f ? 1.0f : c) / kDegree;
            pick.kept = true;
            if (c >= cosCone - 1.0e-6f) ++pick.inCone;
            continue;
        }
        if (c < cosCone - 1.0e-6f) continue;
        ++pick.inCone;
        if (pick.kept) continue;
        if (pick.index < 0 || cm < pick.cm) {
            pick.index = i;
            pick.cm = cm;
            pick.offDeg = std::acos(c > 1.0f ? 1.0f : c) / kDegree;
        }
    }
    return pick;
}

// Which chooses: the hand whose cone has an enemy (both: the one nearer its own line; the hand
// that keeps the one chosen before first), else the gaze's. `hand` 0 the left, 1 the right, 2 the
// gaze, -1 none.
struct Choice {
    int index = -1;
    int hand = -1;
    float cm = 0.0f;
    float offDeg = 0.0f;
};

inline Choice Choose(const Pick hands[2], const bool handKnown[2], const Pick& gaze) {
    Choice c;
    int best = -1;
    for (int side = 0; side < 2; ++side) {
        if (!handKnown[side] || hands[side].index < 0) continue;
        if (best < 0) {
            best = side;
            continue;
        }
        const Pick& a = hands[side];
        const Pick& b = hands[best];
        if ((a.kept && !b.kept) || (a.kept == b.kept && a.offDeg < b.offDeg)) best = side;
    }
    if (best >= 0) {
        c.index = hands[best].index;
        c.hand = best;
        c.cm = hands[best].cm;
        c.offDeg = hands[best].offDeg;
    } else if (gaze.index >= 0) {
        c.index = gaze.index;
        c.hand = 2;
        c.cm = gaze.cm;
        c.offDeg = gaze.offDeg;
    }
    return c;
}

// --- II: the jumps, and the falloff -------------------------------------------------------------

// From the first struck (`first`), up to `jumps` more, each the nearest ok foe not yet struck within
// `jumpCm` of the last one struck (in the world, 3D). `order` gets the struck, the first at 0, at
// most `most` (and kMostStruck). Returns how many (0 when `first` is not an ok foe).
inline int Chain(const Foe* foes, int n, int first, int jumps, float jumpCm, int* order, int most = kMostStruck) {
    if (!foes || first < 0 || first >= n || !foes[first].ok || most < 1) return 0;
    if (n > kMostFoes) n = kMostFoes;
    if (most > kMostStruck) most = kMostStruck;
    bool used[kMostFoes] = {};
    int count = 0;
    order[count++] = first;
    used[first] = true;
    int last = first;
    for (int j = 0; j < jumps && count < most; ++j) {
        int best = -1;
        float bestCm = jumpCm;
        for (int i = 0; i < n; ++i) {
            if (used[i] || !foes[i].ok) continue;
            const float cm = Dist(foes[i].chest, foes[last].chest);
            if (!std::isfinite(cm)) continue;
            if (cm < bestCm || (best < 0 && cm <= bestCm)) {  // ties: the first
                bestCm = cm;
                best = i;
            }
        }
        if (best < 0) break;
        used[best] = true;
        order[count++] = best;
        last = best;
    }
    return count;
}

// The strikes of hop `hop` (0 the first struck, 1 the first jump ...): `strikes` x `power` x
// `falloff` to the hop's power. Never below 0.
inline float StrikesAt(int hop, float strikes, float power, float falloff) {
    if (!(strikes > 0.0f) || !std::isfinite(strikes)) return 0.0f;
    if (!(power > 0.0f) || !std::isfinite(power)) power = 1.0f;
    if (!(falloff > 0.0f) || !std::isfinite(falloff)) falloff = 0.0f;
    if (falloff > 1.0f) falloff = 1.0f;
    float v = strikes * power;
    for (int i = 0; i < hop; ++i) v *= falloff;
    return v;
}

// The power of a cast: two hands (empowered) x `two_hands`, else 1.
inline float PowerOf(const Config& c, bool empowered) { return empowered ? c.twoHands : 1.0f; }

// How many the bolt may strike: 1 at rank 1; II's (and III's) jumps.
inline int MostStruck(const Config& c) {
    const int jumps = c.rank >= 2 ? c.jumps : 0;
    const int most = 1 + jumps;
    return most > kMostStruck ? kMostStruck : most;
}

// --- The splash: stunned round the struck -------------------------------------------------------

// The ok foes within `radiusCm` of any of the struck (and not struck themselves), nearest to a
// struck first, at most `most`; never a boss or a duelist (no stun, so no fork to one). `out` gets
// their indices; returns how many.
inline int Splash(const Foe* foes, int n, const int* struck, int nStruck, float radiusCm, int* out, int most) {
    if (!foes || !struck || nStruck <= 0 || !(radiusCm > 0.0f) || most <= 0) return 0;
    if (n > kMostFoes) n = kMostFoes;
    float closest[kMostFoes];
    bool in[kMostFoes] = {};
    for (int i = 0; i < n; ++i) {
        closest[i] = radiusCm + 1.0f;
        bool isStruck = false;
        for (int s = 0; s < nStruck; ++s) isStruck = isStruck || struck[s] == i;
        if (isStruck || !foes[i].ok || foes[i].boss) continue;
        for (int s = 0; s < nStruck; ++s) {
            if (struck[s] < 0 || struck[s] >= n) continue;
            const float cm = Dist(foes[i].chest, foes[struck[s]].chest);
            if (std::isfinite(cm) && cm < closest[i]) closest[i] = cm;
        }
        in[i] = closest[i] <= radiusCm;
    }
    int count = 0;
    while (count < most) {
        int best = -1;
        for (int i = 0; i < n; ++i) {
            if (in[i] && (best < 0 || closest[i] < closest[best])) best = i;
        }
        if (best < 0) break;
        in[best] = false;
        out[count++] = best;
    }
    return count;
}

// The game's Stun on one struck or splashed: never with `stun no`, never on a boss or a duelist,
// never on one the bolt killed.
inline bool Stuns(bool stun, bool boss, bool killed) { return stun && !boss && !killed; }

// --- Where it comes from ------------------------------------------------------------------------

// `roof`: a ray up from his head met something within `roof` m (false when it could not be cast).
inline From Origin(From wanted, bool handKnown, bool roof) {
    if (wanted == From::Hand) return handKnown ? From::Hand : From::Sky;
    if (wanted == From::Sky) return From::Sky;
    return roof && handKnown ? From::Hand : From::Sky;
}

// The sky bolt's top over `chest`: kSkyCm up and a little to one side (by `seed`), so it is not a
// plumb line.
inline void SkyPoint(const float chest[3], uint32_t seed, float out[3]) {
    const float a = static_cast<float>(seed % 3600u) * 0.1f * kDegree;
    const float side = 300.0f + static_cast<float>((seed >> 12) % 500u);
    out[0] = chest[0] + side * std::cos(a);
    out[1] = chest[1] + side * std::sin(a);
    out[2] = chest[2] + kSkyCm;
}

// --- The cost -----------------------------------------------------------------------------------

// Whether the strike can be paid now (before it is made). `known`: what there is was read; not
// known, the cast's own check stands.
inline bool Affords(bool spend, bool known, float have, float cost) {
    return !spend || !known || have + 1.0e-3f >= cost;
}

// What a strike costs once it is over: the cast's whole cost when at least one hit was made, else
// nothing.
inline float Due(bool spend, float cost, int struck) {
    return spend && struck > 0 && cost > 0.0f && std::isfinite(cost) ? cost : 0.0f;
}

// --- The cast's life (the XR thread's) ----------------------------------------------------------

enum class Phase : uint8_t { Idle, Aiming, Striking, Cooling };

inline const char* PhaseName(Phase p) {
    switch (p) {
        case Phase::Aiming: return "aiming";
        case Phase::Striking: return "striking";
        case Phase::Cooling: return "cooling down";
        default: return "idle";
    }
}

// A cast's answer.
enum class Gate : uint8_t {
    Go,       // aiming now
    FallNow,  // the sign again while aiming: it falls now (nothing more paid)
    Busy,     // a bolt is still on its way (the camera update has not answered)
    Cooling,  // `cooldown` still running
    Off,      // ikazuchi.txt `off` (or no file)
};

inline const char* GateName(Gate g) {
    switch (g) {
        case Gate::Go: return "aiming";
        case Gate::FallNow: return "the sign again: it falls now";
        case Gate::Busy: return "a bolt is still on its way";
        case Gate::Cooling: return "still cooling down";
        case Gate::Off: return "ikazuchi.txt says off (or is not there)";
        default: return "?";
    }
}

// What the aim does this image.
enum class Act : uint8_t {
    Wait,     // aiming (or nothing)
    Release,  // it falls now (`why` says by what)
    Cancel,   // the onryō is down or the game paused: refunded
    Lost,     // the camera update never answered: refunded
};

enum class Why : uint8_t { None, Trigger, Time, Sign };

inline const char* WhyName(Why w) {
    switch (w) {
        case Why::Trigger: return "the trigger";
        case Why::Time: return "the aim's time";
        case Why::Sign: return "the sign again";
        default: return "-";
    }
}

struct AimIn {
    uint64_t now = 0;
    bool trigger[2] = {};  // each hand's trigger pulled now
    bool stop = false;     // the onryō is down, or the game paused, a menu or a cutscene
};

class Life {
public:
    // The jutsu's Start (a cast that passed its cost): aim now, fall now, or refused.
    Gate Begin(uint64_t now, const Config& c, float* leftS = nullptr) {
        if (leftS) *leftS = 0.0f;
        if (!c.enabled) return Gate::Off;
        Settle(now);
        if (FallNow()) return Gate::FallNow;
        if (phase_ == Phase::Striking) return Gate::Busy;
        if (phase_ == Phase::Cooling) {
            if (leftS) *leftS = static_cast<float>(readyAt_ - now) / 1000.0f;
            return Gate::Cooling;
        }
        phase_ = Phase::Aiming;
        since_ = now;
        aimMs_ = static_cast<uint64_t>(std::fmax(0.0f, c.aimS) * 1000.0f + 0.5f);
        armed_[0] = armed_[1] = false;
        fallNow_ = false;
        why_ = Why::None;
        return Gate::Go;
    }

    // The sign again while aiming: it falls on the next Step. False when nothing is aimed.
    bool FallNow() {
        if (phase_ != Phase::Aiming) return false;
        fallNow_ = true;
        return true;
    }

    // Each image while aiming (or striking): fall, cancel, or wait.
    Act Step(const AimIn& in) {
        Settle(in.now);
        if (phase_ == Phase::Striking) {
            if (in.now >= askedAt_ && in.now - askedAt_ > kAnswerMs) {
                phase_ = Phase::Idle;
                return Act::Lost;
            }
            return Act::Wait;
        }
        if (phase_ != Phase::Aiming) return Act::Wait;
        if (in.stop) {
            phase_ = Phase::Idle;
            return Act::Cancel;
        }
        Why why = Why::None;
        for (int side = 0; side < 2; ++side) {
            if (!in.trigger[side]) {
                armed_[side] = true;  // let go after the cast: the next pull counts
            } else if (armed_[side]) {
                why = Why::Trigger;
            }
        }
        if (fallNow_) why = Why::Sign;
        if (why == Why::None && in.now >= since_ && in.now - since_ >= aimMs_) why = Why::Time;
        if (why == Why::None) return Act::Wait;
        why_ = why;
        phase_ = Phase::Striking;
        askedAt_ = in.now;
        return Act::Release;
    }

    // The camera update answered: a bolt struck (`made`), or nothing could be (refunded).
    void Answered(uint64_t now, bool made, const Config& c) {
        if (phase_ != Phase::Striking) return;
        if (made && c.cooldownS > 0.0f) {
            phase_ = Phase::Cooling;
            readyAt_ = now + static_cast<uint64_t>(c.cooldownS * 1000.0f + 0.5f);
        } else {
            phase_ = Phase::Idle;
        }
    }

    // Released with no enemy chosen: nothing struck, nothing paid.
    void Missed() {
        if (phase_ == Phase::Striking) phase_ = Phase::Idle;
    }

    Phase phase() const { return phase_; }
    Why why() const { return why_; }
    uint64_t since() const { return since_; }
    float LeftS(uint64_t now) const {
        return phase_ == Phase::Cooling && readyAt_ > now ? static_cast<float>(readyAt_ - now) / 1000.0f : 0.0f;
    }

private:
    void Settle(uint64_t now) {
        if (phase_ == Phase::Cooling && now >= readyAt_) phase_ = Phase::Idle;
    }

    Phase phase_ = Phase::Idle;
    uint64_t since_ = 0;
    uint64_t aimMs_ = 2000;
    uint64_t askedAt_ = 0;
    uint64_t readyAt_ = 0;
    bool armed_[2] = {};
    bool fallNow_ = false;
    Why why_ = Why::None;
};

// The triggers while a hand aims are the bolt's: kept off the game's pad, and after it fell until
// each is let go (a pull that calls the bolt swings nothing and aims no bow).
class TriggerKeep {
public:
    bool Keep(int side, bool aiming, bool pulled) {
        if (side < 0 || side > 1) return false;
        keep_[side] = aiming || (keep_[side] && pulled);
        return keep_[side];
    }

private:
    bool keep_[2] = {};
};

// --- Feel and sound -----------------------------------------------------------------------------

// The crack's loudness from what its distance leaves (ArtHelp.h PanGain's gain, 0 .. 1): thunder
// carries, so never under kLeastCrack.
inline constexpr float kLeastCrack = 0.6f;
inline float CrackGain(float gain) {
    if (!(gain > 0.0f)) gain = 0.0f;
    return kLeastCrack + (1.0f - kLeastCrack) * (gain > 1.0f ? 1.0f : gain);
}

// The strike's pulse in the pointing hand: harder for more struck, at most 1.
inline float StrikePulse(int struck) {
    const float p = 0.8f + 0.1f * static_cast<float>(struck > 0 ? struck - 1 : 0);
    return p > 1.0f ? 1.0f : p;
}

}  // namespace tsv::ikazuchi
