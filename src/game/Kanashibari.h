#pragma once

// 修羅道・金縛り Shuradō: Kanashibari, the secret jutsu (a beta preview, 2026-12-14). The design was
// agreed with the owner on 2026-12-12 (build/housekeeping/captures/JUTSU-SHURADO-KANASHIBARI.md;
// docs/JUTSU.md 2.8).
//
// The lore: the onryō has already cast this life away, and Buddhism sends the wrathful to
// Shuradō, the Asura realm of endless battle: where the invaders sent the onryō. The jutsu opens a
// kekkai (結界, a sacred boundary) and drags the onryō's enemies into that realm, where they suffer
// kanashibari (金縛り), the golden binding: they cannot move, and only their eyes follow the
// ghost. The in-game words are "opens the Shura kekkai" (never "Domain Expansion").
//
// The sign (two hands only; HandSigns.h kBetaTable): L+90R-90, out, in (2026-12-15: L-90R+90 dropped). It is
// secret: the guide shows the jutsu under its torii ⛩ and not the sign.
//
// How it plays:
// - A toggle: nothing is spent to open it (the jutsu gate asks for one kill's Ki: Jutsu.h); the
//   sign again closes it.
// - The pull (2026-12-16): every enemy in the fight with the onryō within kana_radius (40 m), the
//   nearest `most` (16) (kana_targets near: every living enemy within `reach`, 15 m),
//   slides over `pull` (1 s) to a ring `ring` (3 m) round the spot where the sign was made, each
//   keeping its side (PlanRing spreads them out), facing the middle.
// - Bound: each plays the game's own Blocked reaction (the parry pose), and `pose` ms (350) later
//   his whole pose is taken and written back every pose job (KanashibariGame.cpp): a statue. He is
//   pinned to his spot on the ring every camera update, and his hits on the onryō do nothing. The
//   game's own head turn comes after the mod's pose write, so his head and eyes still follow
//   whoever he looks at (to check in the headset).
// - The parry: a blade from in front of a bound enemy (within kParryHalfDeg of the way he faces)
//   is parried, always (not cut through, not worn down): circle behind him to kill.
// - Ki per kill: each bound enemy killed costs Ki (ki.txt `cost kanashibari`, 1). When Ki reaches
//   0 the realm closes (5 kills from a full bar, a few more with the kills' own Ki gains); the
//   living are let go with a stagger (the game's Stun reaction). Ibuki inside refills Ki: it stays
//   open longer.
// - It also closes: the sign again, every bound enemy dead or gone, the onryō down, a cutscene, a
//   menu or a load, or the onryō `leave` (30 m) from the ring's middle. And (2026-12-15) when the
//   camera update stops (Stale, PoseFresh): no enemy stays a statue through a load or a pause.
// - The look: the sky deep red, the haze thick and red (the wall of fog round the ring), drained
//   colours, weather particles ash grey (ShuraLook, written into the game's blended environment as
//   legends_world's red is, after it and after Genjutsu's black sky).
//
// kanashibari.txt (shipped empty: the defaults; no file: the jutsu does nothing):
//   reach <m>            3 to 40 (15): how far the pull reaches with kana_targets near
//   ring <m>             1.5 to 10 (3): the ring's radius
//   pull <s>             0 to 5 (1): the slide's time
//   most <n>             1 to 16 (16): enemies bound at most
//   leave <m>            5 to 100 (30): the realm closes this far from its middle
//   pose <s>             0 to 2 (0.35): the parry pose is taken this long after the bind
//   freeze no            no statue: pinned and harmless, but the game animates them (and no
//                        frozen time)
//   kana_frozen_time <x> 0.001 to 1 (0.01): the bound's own time once the parry pose is taken
//                        (the game's time dilation per character; 1: not slowed)
//   parry yes            the old frontal parry (2026-12-16 12:20: none by default; the owner:
//                        "don't let enemies block it ... just make it a one-hit kill")
//   sky none             no red sky; sky strength <0..1> (1)
//   off                  the jutsu does nothing (its sign fizzles with a refusal)
//
// Who it takes and the realm's look (the owner, 2026-12-16, headset: "the range should encompass
// ALL enemies attacking you, to balance the risk and reward, and the entire world should go BLACK
// except the enemies stay RED"; then red crows, red leaves and red smoke):
//   kana_targets engaged|near   engaged (the default): every enemy in the fight with the onryō
//                        (the census: the wave directors' members, the ring of incoming attacks,
//                        the target and partner; archers of a wave too) within kana_radius, seen
//                        or not; the unaware are left. near: every living enemy within `reach`.
//   kana_radius <m>      5 to 60 (40): how far `engaged` reaches
//   kana_realm on|off    the realm's look: the world in black ink, the bound in red (render/RealmMath.h)
//   kana_realm_dark <0.3..1>   how dark the world goes toward red-black (0.55; 11:45 the owner:
//                        "too black", was 0.92); the sun goes black instead (an eclipse)
//   kana_enemy_red <r> <g> <b> the bound enemies' red, 0..1 each (1 0.08 0.05)
//   kana_crows <n>       0 to 32 (24): red crows circling 5 to 15 m (times the scale) out
//   kana_leaves <n>      0 to 96 (64): red leaves falling through the realm
//   kana_smoke on|off    red smoke at the bound enemies' feet and high in the sky
//   kana_radius_scale <x>  1 to 30 (10): the sprites' realm this many times the first one's
//                        (16:00, the owner: "the small dome should be like 10 times bigger"); the
//                        fog wall of the look thinned as much (its scattering's add / x)
//   kana_sky_height <m>  5 to 200 (30): the leaves fall from here, the high smoke drifts here
//   kana_crow_height <m> 5 to 200 (40): the crows circle round here (0.62 to 1.5 of it)
//
// Pure: no game or Windows code (tests/kanashibari_selftest.cpp).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/LegendsWorld.h"

namespace tsv::kanashibari {

inline constexpr const char* kName = "kanashibari";
inline constexpr float kPi = 3.14159265f;
inline constexpr int kMostBound = 16;  // realm::kMostBodies
inline constexpr float kParryHalfDeg = 80.0f;  // a blade within this of his front is parried
inline constexpr float kMinGapDeg = 40.0f;     // the ring's spacing, when there is room
inline constexpr float kSlack = 1e-3f;
inline constexpr uint64_t kAttackerFreshMs = 400;  // an attacker noted this recently struck the hit
inline constexpr uint64_t kStatusEveryMs = 10000;

// --- Settings ---------------------------------------------------------------------------------

struct Settings {
    bool on = false;          // the file is there and not `off`
    float reachCm = 1500.0f;
    float ringCm = 300.0f;
    uint32_t pullMs = 1000;
    int most = kMostBound;    // all of them (2026-12-16: was 8)
    float leaveCm = 3000.0f;
    uint32_t poseMs = 350;
    bool freeze = true;
    bool parry = false;       // `parry yes`: the bound parry from the front (12:20: none)
    bool sky = true;
    float skyStrength = 1.0f;
    uint32_t easeMs = 1000;   // the red in
    uint32_t backMs = 1500;   // and out
    bool engaged = true;      // kana_targets: engaged (true) or near
    float radiusCm = 4000.0f; // kana_radius: engaged's reach
    bool realm = true;        // kana_realm
    float realmDark = 0.55f;  // kana_realm_dark
    float enemyRed[3] = {1.0f, 0.08f, 0.05f};  // kana_enemy_red
    int crows = 24;           // kana_crows
    int leaves = 64;          // kana_leaves
    float radiusScale = 10.0f;  // kana_radius_scale
    float skyCm = 3000.0f;      // kana_sky_height
    float crowCm = 4000.0f;     // kana_crow_height
    bool smoke = true;        // kana_smoke
    float frozenTime = 0.01f; // kana_frozen_time: the bound's own time (12:48: "not frozen in time")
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
    if (end == word.c_str() || *end != '\0' || !(v >= lo) || !(v <= hi)) return false;
    *out = v;
    return true;
}

inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    s.on = exists;
    size_t at = 0;
    while (exists && at <= text.size()) {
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
            s.on = false;
            ok = true;
        } else if (w.size() == 2 && w[0] == "reach" && Number(w[1], 3.0f, 40.0f, &v)) {
            s.reachCm = v * 100.0f;
            ok = true;
        } else if (w.size() == 2 && w[0] == "ring" && Number(w[1], 1.5f, 10.0f, &v)) {
            s.ringCm = v * 100.0f;
            ok = true;
        } else if (w.size() == 2 && w[0] == "pull" && Number(w[1], 0.0f, 5.0f, &v)) {
            s.pullMs = static_cast<uint32_t>(v * 1000.0f + 0.5f);
            ok = true;
        } else if (w.size() == 2 && w[0] == "most" && Number(w[1], 1.0f, static_cast<float>(kMostBound), &v) &&
                   v == std::floor(v)) {
            s.most = static_cast<int>(v);
            ok = true;
        } else if (w.size() == 2 && w[0] == "leave" && Number(w[1], 5.0f, 100.0f, &v)) {
            s.leaveCm = v * 100.0f;
            ok = true;
        } else if (w.size() == 2 && w[0] == "pose" && Number(w[1], 0.0f, 2.0f, &v)) {
            s.poseMs = static_cast<uint32_t>(v * 1000.0f + 0.5f);
            ok = true;
        } else if (w.size() == 2 && w[0] == "freeze" && (w[1] == "no" || w[1] == "yes")) {
            s.freeze = w[1] == "yes";
            ok = true;
        } else if (w.size() == 2 && w[0] == "parry" && (w[1] == "no" || w[1] == "yes")) {
            s.parry = w[1] == "yes";
            ok = true;
        } else if (w.size() == 2 && w[0] == "sky" && (w[1] == "none" || w[1] == "red")) {
            s.sky = w[1] == "red";
            ok = true;
        } else if (w.size() == 3 && w[0] == "sky" && w[1] == "strength" && Number(w[2], 0.0f, 1.0f, &v)) {
            s.skyStrength = v;
            ok = true;
        } else if (w.size() == 2 && w[0] == "kana_targets" && (w[1] == "engaged" || w[1] == "near")) {
            s.engaged = w[1] == "engaged";
            ok = true;
        } else if (w.size() == 2 && w[0] == "kana_radius" && Number(w[1], 5.0f, 60.0f, &v)) {
            s.radiusCm = v * 100.0f;
            ok = true;
        } else if (w.size() == 2 && w[0] == "kana_realm" && (w[1] == "on" || w[1] == "off")) {
            s.realm = w[1] == "on";
            ok = true;
        } else if (w.size() == 2 && w[0] == "kana_realm_dark" && Number(w[1], 0.3f, 1.0f, &v)) {
            s.realmDark = v;
            ok = true;
        } else if (w.size() == 4 && w[0] == "kana_enemy_red") {
            float rgb[3];
            ok = Number(w[1], 0.0f, 1.0f, &rgb[0]) && Number(w[2], 0.0f, 1.0f, &rgb[1]) &&
                 Number(w[3], 0.0f, 1.0f, &rgb[2]);
            if (ok) std::copy(rgb, rgb + 3, s.enemyRed);
        } else if (w.size() == 2 && w[0] == "kana_crows" && Number(w[1], 0.0f, 32.0f, &v) && v == std::floor(v)) {
            s.crows = static_cast<int>(v);
            ok = true;
        } else if (w.size() == 2 && w[0] == "kana_leaves" && Number(w[1], 0.0f, 96.0f, &v) && v == std::floor(v)) {
            s.leaves = static_cast<int>(v);
            ok = true;
        } else if (w.size() == 2 && w[0] == "kana_radius_scale" && Number(w[1], 1.0f, 30.0f, &v)) {
            s.radiusScale = v;
            ok = true;
        } else if (w.size() == 2 && w[0] == "kana_sky_height" && Number(w[1], 5.0f, 200.0f, &v)) {
            s.skyCm = v * 100.0f;
            ok = true;
        } else if (w.size() == 2 && w[0] == "kana_crow_height" && Number(w[1], 5.0f, 200.0f, &v)) {
            s.crowCm = v * 100.0f;
            ok = true;
        } else if (w.size() == 2 && w[0] == "kana_frozen_time" && Number(w[1], 0.001f, 1.0f, &v)) {
            s.frozenTime = v;
            ok = true;
        } else if (w.size() == 2 && w[0] == "kana_smoke" && (w[1] == "on" || w[1] == "off")) {
            s.smoke = w[1] == "on";
            ok = true;
        }
        if (!ok && s.badLines++ == 0) s.firstBad = line;
    }
    return s;
}

// --- Who it takes (2026-12-16) -----------------------------------------------------------------
//
// The candidates are the world's list of hostile people round the onryō (debugtools AllFoesNear:
// the census's first, `aware`: in the fight with the onryō; then the others the game has in its
// world). Nearest first, each is taken or left for one reason, logged.

enum class Skip : uint8_t { Taken, NotRead, Down, TooFar, NotEngaged, OverCap, Count };

inline const char* SkipName(Skip s) {
    switch (s) {
        case Skip::Taken: return "taken";
        case Skip::NotRead: return "not read (gone)";
        case Skip::Down: return "down or dead";
        case Skip::TooFar: return "too far";
        case Skip::NotEngaged: return "not in the fight (unaware)";
        case Skip::OverCap: return "over the cap (most)";
        default: return "?";
    }
}

struct Candidate {
    uintptr_t who = 0;
    float flatCm = 0.0f;  // from the onryō on the flat
    bool aware = false;   // in the fight (the census)
    bool alive = false;
    bool read = false;
};

// The reach for `s`: kana_radius when engaged, `reach` when near.
inline float TargetReachCm(const Settings& s) { return s.engaged ? s.radiusCm : s.reachCm; }

// Each candidate's fate into `why` (n of them), and the taken ones' indices into `taken`, nearest
// first; how many were taken (at most `most`).
inline int SelectTargets(const Candidate* c, int n, bool engaged, float reachCm, int most, Skip* why, int* taken) {
    if (n <= 0) return 0;
    std::vector<int> order(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) order[static_cast<size_t>(i)] = i;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        const float da = std::isfinite(c[a].flatCm) ? c[a].flatCm : 1.0e9f;
        const float db = std::isfinite(c[b].flatCm) ? c[b].flatCm : 1.0e9f;
        return da < db;
    });
    int count = 0;
    for (const int i : order) {
        const Candidate& k = c[i];
        Skip s = Skip::Taken;
        if (!k.who || !k.read) {
            s = Skip::NotRead;
        } else if (!k.alive) {
            s = Skip::Down;
        } else if (!(k.flatCm <= reachCm)) {
            s = Skip::TooFar;
        } else if (engaged && !k.aware) {
            s = Skip::NotEngaged;
        } else if (count >= most) {
            s = Skip::OverCap;
        }
        why[i] = s;
        if (s == Skip::Taken) taken[count++] = i;
    }
    return count;
}

// --- One strike (2026-12-16 12:20) --------------------------------------------------------------
//
// The owner: "don't let enemies block it - it reads as confusing. Just make it a one-hit kill, since
// it's supposed to be a powerful jutsu." A bound enemy never guards or dodges (RealHit, EnemyDodge)
// and any damaging hit of the onryō's (blade, tanto, kunai, arrow, bash) kills him; a boss takes two
// (the first halves him: a boss stays a boss). Done in the game's damage function (HitLog.cpp), so
// every weapon's hit is the same.

inline constexpr float kKillMargin = 50.0f;  // past his health
inline constexpr int kBossStrikes = 2;

// The hit's amount (below 0 is damage) made the realm's: `health` his now, `boss` and how many of
// the onryō's strikes this boss took in the realm before. A hit doing no damage is left.
inline float StrikeAmount(float amount, float health, bool boss, int bossStrikesBefore) {
    if (!(amount < 0.0f) || !(health > 0.0f)) return amount;
    if (boss && bossStrikesBefore + 1 < kBossStrikes) {
        const float half = -(health * 0.5f);
        return half < amount ? half : amount;
    }
    return -(health + kKillMargin);
}

// Whether `at` (a person's feet, world cm) is within `withinCm` on the flat of one of `n` arrow
// launches: he shot at the onryō (arrows::RecentLaunches).
inline constexpr float kLaunchNearCm = 300.0f;
inline bool NearLaunch(const float at[3], const float (*launches)[3], int n, float withinCm = kLaunchNearCm) {
    for (int i = 0; i < n; ++i) {
        const float dx = launches[i][0] - at[0], dy = launches[i][1] - at[1];
        if (dx * dx + dy * dy <= withinCm * withinCm) return true;
    }
    return false;
}

// --- Frozen in time (2026-12-16 12:48) -------------------------------------------------------------
//
// The owner: "archers can still attack - they're not frozen in time." The statue's pose write keeps
// how a bound enemy looks, not what he does: his own clock still ran (an archer drew and loosed). So
// once the parry pose is taken (`pose` s after the bind: his Blocked reaction has cut whatever attack
// he was in, an archer's draw too) the game's own time dilation per character (the one its hit-stop
// uses, MushinGame.h HoldTime) puts his own time at kana_frozen_time (0.01: a second of his is 100 of
// ours): his animation, his moves and his attacks all but stop. Each dilation lapses by itself after
// kTimeHoldS, so it is held again every kTimeRenewMs (the new one first, then the old taken away);
// it is taken away when he is let go or killed (his death plays at his own speed).

inline constexpr float kTimeHoldS = 2.0f;
inline constexpr uint64_t kTimeRenewMs = 1000;

struct TimePlan {
    bool hold = false;     // put a new one on him
    bool release = false;  // take the old one away (after the new one is on)
};

// `want`: he should be frozen now; `id` his dilation (-1 none), `present` still on him, `heldAt` when.
inline TimePlan PlanTime(bool want, int id, bool present, uint64_t heldAt, uint64_t now) {
    TimePlan p;
    if (!want) {
        p.release = id >= 0;
        return p;
    }
    if (id < 0 || !present) {
        p.hold = true;
        p.release = id >= 0;
        return p;
    }
    if (now >= heldAt + kTimeRenewMs) {
        p.hold = true;
        p.release = true;
    }
    return p;
}

// --- The ring ---------------------------------------------------------------------------------

struct Spot {
    float at[3] = {};
    float yaw = 0.0f;  // degrees about +Z: facing the ring's middle
};

inline float Wrap360(float deg) {
    float d = std::fmod(deg, 360.0f);
    if (d < 0.0f) d += 360.0f;
    return d;
}

// The spacing for `n` on the ring: kMinGapDeg, or less when they would not fit.
inline float GapFor(int n) {
    if (n <= 1) return 0.0f;
    const float even = 360.0f / static_cast<float>(n);
    return even < kMinGapDeg ? even : kMinGapDeg;
}

// Each one's bearing (degrees, from `center` on the flat) spread so no two are closer than
// GapFor(n), each moved as little as it can be, out in the same order. The circle is cut at its
// widest empty gap, the bearings laid out in a line from there, and the least moves that keep
// them `gap` apart found by pooling neighbours (pool adjacent violators on b[i] - i * gap).
inline void SpreadBearings(float* bearings, int n) {
    if (n <= 1) return;
    const float gap = GapFor(n);
    std::vector<int> order(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        order[static_cast<size_t>(i)] = i;
        bearings[i] = Wrap360(bearings[i]);
    }
    std::sort(order.begin(), order.end(), [&](int a, int b) { return bearings[a] < bearings[b]; });
    // The widest gap: the line starts after it.
    int first = 0;
    float widest = -1.0f;
    for (int k = 0; k < n; ++k) {
        const float a = bearings[order[static_cast<size_t>(k)]];
        const float b = bearings[order[static_cast<size_t>((k + 1) % n)]] + (k == n - 1 ? 360.0f : 0.0f);
        if (b - a > widest) {
            widest = b - a;
            first = (k + 1) % n;
        }
    }
    std::vector<float> y(static_cast<size_t>(n));
    float base = bearings[order[static_cast<size_t>(first)]];
    for (int k = 0; k < n; ++k) {
        float b = bearings[order[static_cast<size_t>((first + k) % n)]];
        if (b < base) b += 360.0f;
        y[static_cast<size_t>(k)] = b - static_cast<float>(k) * gap;
    }
    // Pool adjacent violators: y made nondecreasing with the least squared moves.
    std::vector<float> sum, count;
    for (int k = 0; k < n; ++k) {
        sum.push_back(y[static_cast<size_t>(k)]);
        count.push_back(1.0f);
        while (sum.size() > 1 && sum[sum.size() - 2] / count[count.size() - 2] > sum.back() / count.back()) {
            sum[sum.size() - 2] += sum.back();
            count[count.size() - 2] += count.back();
            sum.pop_back();
            count.pop_back();
        }
    }
    int k = 0;
    for (size_t block = 0; block < sum.size(); ++block) {
        const float mean = sum[block] / count[block];
        for (int c = 0; c < static_cast<int>(count[block] + 0.5f); ++c, ++k) {
            bearings[order[static_cast<size_t>((first + k) % n)]] = Wrap360(mean + static_cast<float>(k) * gap);
        }
    }
}

// The ring round `center` (world cm) for the enemies at `places` (n of them): each on its side
// of the middle, spread out, `ringCm` from it at its own height, facing the middle.
inline void PlanRing(const float center[3], const float (*places)[3], int n, float ringCm, Spot* out) {
    std::vector<float> b(static_cast<size_t>(n > 0 ? n : 1));
    for (int i = 0; i < n; ++i) {
        const float dx = places[i][0] - center[0], dy = places[i][1] - center[1];
        b[static_cast<size_t>(i)] = std::fabs(dx) + std::fabs(dy) > 1.0f ? std::atan2(dy, dx) * 180.0f / kPi
                                                                          : 360.0f * static_cast<float>(i) / static_cast<float>(n);
    }
    SpreadBearings(b.data(), n);
    for (int i = 0; i < n; ++i) {
        const float r = b[static_cast<size_t>(i)] * kPi / 180.0f;
        out[i].at[0] = center[0] + ringCm * std::cos(r);
        out[i].at[1] = center[1] + ringCm * std::sin(r);
        out[i].at[2] = places[i][2];
        out[i].yaw = Wrap360(b[static_cast<size_t>(i)] + 180.0f);
    }
}

// Where the slide is at `t` (0..1 of the pull, smoothed): from `from` to `to`.
inline void Slide(const float from[3], const float to[3], float t, float out[3]) {
    if (!(t > 0.0f)) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    const float s = t * t * (3.0f - 2.0f * t);
    for (int k = 0; k < 3; ++k) out[k] = from[k] + (to[k] - from[k]) * s;
}

// The slide's share done `sinceMs` into a pull of `pullMs` (a pull of 0: done).
inline float PullShare(uint64_t sinceMs, uint32_t pullMs) {
    if (pullMs == 0) return 1.0f;
    const float t = static_cast<float>(sinceMs) / static_cast<float>(pullMs);
    return t > 1.0f ? 1.0f : t;
}

// --- The parry --------------------------------------------------------------------------------

// A blade from `from` meets a bound enemy at `place` facing `yawDeg`: parried when it comes from
// within kParryHalfDeg of his front (on the flat). One right on him (under 1 cm away) is his front.
inline bool FromFront(float yawDeg, const float place[3], const float from[3], float halfDeg = kParryHalfDeg) {
    const float dx = from[0] - place[0], dy = from[1] - place[1];
    const float d = std::sqrt(dx * dx + dy * dy);
    if (!std::isfinite(d) || !std::isfinite(yawDeg)) return false;
    if (d < 1.0f) return true;
    const float r = yawDeg * kPi / 180.0f;
    const float cosine = (std::cos(r) * dx + std::sin(r) * dy) / d;
    return cosine >= std::cos(halfDeg * kPi / 180.0f);
}

// --- Ki ---------------------------------------------------------------------------------------

struct KillCost {
    float pay = 0.0f;   // Ki to take now
    bool close = false; // Ki is out: the realm closes
};

// A bound enemy killed: `cost` (ki.txt's) taken from `have` (as much as there is); the realm closes
// when nothing is left. `free`: ki.txt `free` (or infinite Resolve): nothing taken, never closes.
inline KillCost OnKill(float have, float cost, bool free) {
    KillCost k;
    if (free || !(cost > 0.0f)) return k;
    if (!(have > 0.0f)) have = 0.0f;
    k.pay = have < cost ? have : cost;
    k.close = have - k.pay <= kSlack;
    return k;
}

// Ki run out between kills (another ability's spend): the realm closes.
inline bool KiOut(float have, bool known, bool free) { return !free && known && have <= kSlack; }

// --- Why it closes ----------------------------------------------------------------------------

enum class Close : uint8_t { None, Sign, KiOut, Empty, Down, Cutscene, Load, Left, Off, Lost, Count };

inline const char* CloseName(Close c) {
    switch (c) {
        case Close::None: return "-";
        case Close::Sign: return "the sign again";
        case Close::KiOut: return "Ki ran out";
        case Close::Empty: return "no bound enemy is left";
        case Close::Down: return "the onryo is down";
        case Close::Cutscene: return "a cutscene or a menu";
        case Close::Load: return "a load";
        case Close::Left: return "the onryo left the realm";
        case Close::Off: return "kanashibari.txt";
        case Close::Lost: return "the onryo or the updates were lost (a load or a pause)";
        default: return "?";
    }
}

// What closes it now, in order (the first that holds). `apartCm` the onryō from the middle (NAN: not read).
struct Watch {
    bool sign = false;
    bool down = false;
    bool cutscene = false;  // or a menu
    bool load = false;      // a new Jin
    bool lost = false;      // no Jin, or no camera update for kStaleMs (Stale)
    bool off = false;
    float apartCm = NAN;
    float leaveCm = 3000.0f;
    int bound = 0;          // still bound
    bool kiOut = false;
};

inline Close WhyClose(const Watch& w) {
    if (w.off) return Close::Off;
    if (w.load) return Close::Load;
    if (w.lost) return Close::Lost;
    if (w.cutscene) return Close::Cutscene;
    if (w.down) return Close::Down;
    if (w.sign) return Close::Sign;
    if (w.kiOut) return Close::KiOut;
    if (w.bound <= 0) return Close::Empty;
    if (std::isfinite(w.apartCm) && w.apartCm > w.leaveCm) return Close::Left;
    return Close::None;
}

// The hard ends take the red at once; the others ease it back.
inline bool HardClose(Close c) {
    return c == Close::Cutscene || c == Close::Load || c == Close::Off || c == Close::Lost;
}

// --- Never stuck (2026-12-15) -----------------------------------------------------------------
//
// The statue's pose is written on the pose job's thread and the pins on the camera update's. If the
// camera update stops (a load screen, a pause, the onryo not found) the realm's own closing never
// runs: the pose writes stop by themselves once the update is kPoseFreshMs old (PoseFresh), and the
// first update after kStaleMs closes the realm (Stale: Close::Lost) and lets everyone go.

inline constexpr uint64_t kStaleMs = 2000;
inline constexpr uint64_t kPoseFreshMs = 500;

// The camera update last ran at `lastStep` (0: never): it stopped for longer than kStaleMs.
inline bool Stale(uint64_t lastStep, uint64_t now) { return lastStep && now > lastStep && now - lastStep > kStaleMs; }

// The pose may still be written: the camera update ran within kPoseFreshMs.
inline bool PoseFresh(uint64_t lastStep, uint64_t now) {
    return lastStep != 0 && (now <= lastStep || now - lastStep <= kPoseFreshMs);
}

// --- The look ---------------------------------------------------------------------------------
//
// The Shura realm's look, written into the game's blended environment at a weight (the same set
// and the same writer as legends_world's red: LegendsWorld.h ApplyOne; every name checked against
// the exe's table first). Deeper than Legends' red: a dark red sky and sun, red haze thickened (the
// wall of fog that closes the ring in), the colours drained, and the weather's particles ash grey.

inline constexpr legendsworld::Red kShuraLook[] = {
    {283, legendsworld::Op::To, legendsworld::kRgb, {1.0f, 0.42f, 0.32f}},     // WHITE_BALANCE: deep red light
    {44, legendsworld::Op::To, legendsworld::kRgb, {0.45f, 0.02f, 0.02f}},     // OVERLAY_COLOR: blood red wash
    {45, legendsworld::Op::AtLeast, legendsworld::kFloat, {0.28f}},            // OVERLAY_OPACITY
    {37, legendsworld::Op::AtLeast, legendsworld::kFloat, {0.45f}},            // DESATURATION
    {41, legendsworld::Op::Times, legendsworld::kFloat, {1.15f}},              // CONTRAST_LOW
    {8, legendsworld::Op::Times, legendsworld::kFloat, {0.35f}},               // SKY_BRIGHTNESS: a dark sky
    {157, legendsworld::Op::Times, legendsworld::kFloat, {0.45f}},             // CLOUD_BRIGHTNESS
    {244, legendsworld::Op::AtLeast, legendsworld::kFloat, {0.55f}},           // CLOUD_DENSITY: heavy
    {200, legendsworld::Op::Times, legendsworld::kRgb, {1.0f, 0.28f, 0.18f}},  // SUN_COLOR: a red sun
    {21, legendsworld::Op::To, legendsworld::kRgb, {1.0f, 0.22f, 0.12f}},      // VOLFOG_RAYLEIGH_COLOR
    {9, legendsworld::Op::Add, legendsworld::kFloat, {4.0f}},                  // VOLFOG_SCATTERING: the fog wall
    {14, legendsworld::Op::Times, legendsworld::kRgb, {1.0f, 0.40f, 0.30f}},   // VOLFOG_ALBEDO: the haze red
    {293, legendsworld::Op::To, legendsworld::kRgb, {0.24f, 0.22f, 0.21f}},    // PARTICLE_WEATHER_COLOR: ash
};
inline constexpr int kShuraLookCount = static_cast<int>(sizeof(kShuraLook) / sizeof(kShuraLook[0]));

// The whole look at weight `w`; how many entries were written. `radiusScale` (kana_radius_scale):
// the fog wall (VOLFOG_SCATTERING's add) thinned as many times, so the realm is not a small dome.
inline constexpr int kFogWallId = 9;
inline legendsworld::Red Scaled(const legendsworld::Red& r, float radiusScale) {
    legendsworld::Red out = r;
    if (r.id == kFogWallId && radiusScale > 1.0f) out.v[0] = r.v[0] / radiusScale;
    return out;
}
inline int ApplyLook(uint8_t* set, float w, float radiusScale = 1.0f) {
    int wrote = 0;
    for (const legendsworld::Red& r : kShuraLook) wrote += legendsworld::ApplyOne(set, Scaled(r, radiusScale), w) ? 1 : 0;
    return wrote;
}

// The look's weight, eased: in over `easeMs` while open, out over `backMs` after, at once on a
// hard close (`cut`). Steps of more than 250 ms count as one frame's (a hitch, a load).
class Ease {
public:
    float Step(bool open, bool cut, uint64_t now, uint32_t easeMs, uint32_t backMs) {
        uint64_t dt = at_ && now > at_ ? now - at_ : 0;
        if (dt > 250) dt = 16;
        at_ = now;
        if (cut) {
            w_ = 0.0f;
            return w_;
        }
        if (open) {
            w_ += easeMs ? static_cast<float>(dt) / static_cast<float>(easeMs) : 1.0f;
            if (w_ > 1.0f) w_ = 1.0f;
        } else {
            w_ -= backMs ? static_cast<float>(dt) / static_cast<float>(backMs) : 1.0f;
            if (w_ < 0.0f) w_ = 0.0f;
        }
        return w_;
    }
    float w() const { return w_; }

private:
    float w_ = 0.0f;
    uint64_t at_ = 0;
};

}  // namespace tsv::kanashibari
