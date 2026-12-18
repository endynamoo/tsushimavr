#pragma once

// The target of a thrown or shot thing, by EnemyAI's rules (docs/ENEMY-AI.md section 4). No game
// or Windows code here: tested in tests/enemy_ai_selftest.cpp. The game side is CameraProbe.cpp
// (the kunai's throw, the arrows' aim) with EnemyAIGame.cpp's list.
//
// Why: bout 378, 13:33:30.892 to 13:33:40.640, four kunai bent 64 to 86 degrees off the throw
// into a shieldman and a halberdman 14 to 21 m away while the player threw at archers: the old
// pick took the NEAREST enemy anywhere in the 90 degree cone (KunaiArc.h PickTarget). Now, by
// default, the one nearest the throw's line: degrees off it, plus kDegPerMetre for each metre
// away, so a near enemy almost in line still wins over a far one, and a far one the throw points
// at wins over a near one far off it. `kunai_pick nearest` (torso_gadgets.txt) is the old rule.
// Wildlife (Tier::Last) is taken only when no enemy is in the cone; within a volley each kunai
// takes one not taken yet where there is one (as MultiHold.h PickUntaken did).

#include <cstring>
#include <initializer_list>

#include "game/EnemyAI.h"
#include "game/KunaiArc.h"

namespace tsv::enemyai {

enum class PickRule : uint8_t { Aim, Nearest };

inline const char* PickRuleName(PickRule r) { return r == PickRule::Aim ? "aim" : "nearest"; }

inline constexpr float kDegPerMetre = 1.0f;

// Lower is better: degrees off the throw's line and a degree a metre.
inline float AimScore(float offDeg, float cm) { return offDeg + kDegPerMetre * cm / 100.0f; }

struct Picked {
    kunai::Pick pick;          // index -1 none; cm, offDeg; inRange, inCone (of those it may take)
    Tier tier = Tier::Never;   // of the one taken
    bool shared = false;       // every one in its tier and cone was taken by its volley
};

// `from` the hand, `dir` the throw's line (any length), `chests` the aim points (cm, the game's
// space), `tiers` each one's (null: all First), `taken` those an earlier kunai of its volley took
// (null: none). Never-tier points are not counted.
inline Picked PickThrown(const float from[3], const float dir[3], const float (*chests)[3],
                         const Tier* tiers, int count, float rangeCm, float coneDeg,
                         const bool* taken, PickRule rule) {
    Picked out;
    float line[3];
    if (!kunai::Unit(dir, line) || !chests || count <= 0) return out;
    const float cosCone = std::cos(coneDeg * kunai::kDegree);
    auto tierOf = [&](int i) { return tiers ? tiers[i] : Tier::First; };
    for (int i = 0; i < count; ++i) {
        float cm = 0.0f, c = 0.0f;
        if (tierOf(i) == Tier::Never || !kunai::Toward(from, line, chests[i], &cm, &c) || cm > rangeCm) continue;
        ++out.pick.inRange;
        if (c >= cosCone - 1.0e-6f) ++out.pick.inCone;
    }
    for (const Tier tier : {Tier::First, Tier::Last}) {
        for (int pass = 0; pass < (taken ? 2 : 1); ++pass) {
            int best = -1;
            float bestKey = 0.0f, bestCm = 0.0f, bestCos = 0.0f;
            for (int i = 0; i < count; ++i) {
                if (tierOf(i) != tier || (pass == 0 && taken && taken[i])) continue;
                float cm = 0.0f, c = 0.0f;
                if (!kunai::Toward(from, line, chests[i], &cm, &c) || cm > rangeCm || c < cosCone - 1.0e-6f) {
                    continue;
                }
                const float key = rule == PickRule::Aim ? AimScore(kunai::DegreesOf(c), cm) : cm;
                if (best < 0 || key < bestKey) {
                    best = i;
                    bestKey = key;
                    bestCm = cm;
                    bestCos = c;
                }
            }
            if (best >= 0) {
                out.pick.index = best;
                out.pick.cm = bestCm;
                out.pick.offDeg = kunai::DegreesOf(bestCos);
                out.tier = tier;
                out.shared = pass == 1;
                return out;
            }
        }
    }
    return out;
}

// --- Words (torso_gadgets.txt for the kunai, vr_bow.txt for the arrows) -----------------------

struct ThrownConfig {
    PickRule rule = PickRule::Aim;  // kunai_pick aim|nearest
    bool animals = true;            // kunai_animals yes|no
};

inline ThrownConfig ParseKunai(const char* text) {
    ThrownConfig c;
    if (kunai::WordIs(text, "kunai_pick", "nearest")) c.rule = PickRule::Nearest;
    if (kunai::WordIs(text, "kunai_animals", "no") || kunai::WordIs(text, "kunai_animals", "off")) {
        c.animals = false;
    }
    return c;
}

// arrow_aim_animals yes|no: whether an arrow's aim takes animals too.
inline bool ParseArrowAnimals(const char* text) {
    return !(kunai::WordIs(text, "arrow_aim_animals", "no") || kunai::WordIs(text, "arrow_aim_animals", "off"));
}

}  // namespace tsv::enemyai
