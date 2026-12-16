#pragma once

// The onryō's own arts built in wave A3 of the jutsu tree (docs/JUTSU-TREE.md 2.3 and 6.1; the owner,
// 2026-12-16: "Let's start building the jutsu skill tree", "ghost kunai that auto attack"): Onibi
// (鬼火, the fireball; game/Onibi.h) and Tsukumo (付喪, the ghost kunai; game/Tsukumo.h).
//
// Their rows for the new spell table: ids, names, schools and signs as the doc names them. The
// spell table and its registration are feat/jutsu-signs' (wave A, agent 1). Until that is merged,
// JutsuGame.cpp's Ask hands an effect id this header owns to JutsuArtsGame.cpp with ONE isolated
// call, and the gate below decides the cost (Ki, two hands x1.25) as Jutsu.h Book::Decide would.
// The coordinator then gives each a row of kSpellTable and a case of JutsuGame.cpp Start that calls
// onibi::Cast / tsukumo::Cast (OnibiGame.h, TsukumoGame.h) and drops the call.
//
// The player's text is gender-neutral ("you", "the onryō") and never names the base game.
//
// Pure: no game or Windows code (tests/onibi_selftest.cpp checks the rows and the gate).

#include <cmath>
#include <cstdint>
#include <cstring>

namespace tsv::jutsuarts {

// One art's row (docs/JUTSU-TREE.md 0 and 2.1).
struct ArtRow {
    const char* id;        // hand_signs.txt's effect id
    const char* name;      // the player's (one word: the menu's OneWord)
    const char* kanji;     // UTF-8
    const char* school;    // the first sign's school
    const char* twoHands;  // the two-hand chain, as hand_signs.txt writes it
    const char* oneHand;   // the one-hand seal's tips
    const char* says;      // one line for the guide and the page
    float ki;              // its cost in Ki keys (one hand; two hands x kEmpoweredCost)
};

// 鬼火 (U+9B3C U+706B) and 付喪 (U+4ED8 U+55AA).
inline constexpr ArtRow kOnibi = {"onibi", "Onibi", "\xE9\xAC\xBC\xE7\x81\xAB", "Elements", "L+90 R+90",
                                  "in, forward", "A ball of ghost fire burns in your hand. Throw it.", 1.0f};
inline constexpr ArtRow kTsukumo = {"tsukumo", "Tsukumo", "\xE4\xBB\x98\xE5\x96\xAA", "Spirit", "R-90 R+90",
                                    "back, forward",
                                    "Spirit kunai circle the onry\xC5\x8D and strike nearby enemies on their own.", 2.0f};
inline constexpr ArtRow kRows[] = {kOnibi, kTsukumo};
inline constexpr int kRowCount = static_cast<int>(sizeof(kRows) / sizeof(kRows[0]));

enum class Art : uint8_t { Onibi, Tsukumo, Count };

inline const ArtRow& RowOf(Art a) { return kRows[a == Art::Tsukumo ? 1 : 0]; }

// The art of an effect id; false for one this header does not own.
inline bool ArtOfId(const char* id, Art* out) {
    if (!id) return false;
    for (int i = 0; i < kRowCount; ++i) {
        if (std::strcmp(id, kRows[i].id) == 0) {
            if (out) *out = static_cast<Art>(i);
            return true;
        }
    }
    return false;
}

// The upgrades of section 4.3 (the tree, wave B, sets them; the art's file's `rank` until then).
inline constexpr int kMostRank = 3;
inline int ClampRank(int r) { return r < 1 ? 1 : r > kMostRank ? kMostRank : r; }
inline const char* RankName(int r) { return r >= 3 ? "III" : r == 2 ? "II" : "I"; }

// --- The stub's gate (Jutsu.h Book::Decide's rules for these two) -----------------------------

inline constexpr float kEmpoweredCost = 1.25f;  // Jutsu.h kEmpoweredCost: two hands cost a quarter more

struct GateIn {
    float cost = 0.0f;      // the art's file's `cost` (one hand)
    bool empowered = false; // a two-hand cast
    bool free = false;      // ki.txt free (or infinite_resolve.txt with Ki off)
    bool known = false;     // what there is to spend was read
    float have = 0.0f;
    bool off = false;       // the art's own file says off
};

enum class Gate : uint8_t { Go, Off, NotEnough };

struct GateOut {
    Gate gate = Gate::Go;
    float pay = 0.0f;   // Ki to spend when it goes (0: free)
    float need = 0.0f;  // NotEnough: what it costs
};

inline GateOut Decide(const GateIn& in) {
    GateOut out;
    if (in.off) {
        out.gate = Gate::Off;
        return out;
    }
    float cost = std::isfinite(in.cost) && in.cost > 0.0f ? in.cost : 0.0f;
    if (in.empowered) cost *= kEmpoweredCost;
    if (!(cost > 0.0f) || in.free || !in.known) return out;  // free (or not known: free, as Jutsu.h)
    if (in.have + 0.001f < cost) {
        out.gate = Gate::NotEnough;
        out.need = cost;
        return out;
    }
    out.pay = cost;
    return out;
}

inline const char* GateName(Gate g) {
    switch (g) {
        case Gate::Go: return "cast";
        case Gate::Off: return "its own file says off";
        case Gate::NotEnough: return "not enough Ki";
        default: return "?";
    }
}

// The hand a cast came from (HeadTracking.cpp: 0 the left, 1 the right, 2 both): the hand the art
// lives in. Both hands: the right (docs/JUTSU-TREE.md, Onibi: "the right with two hands"), unless
// the right is busy and the left free.
inline int HandFor(int castHand, bool rightFree, bool leftFree) {
    if (castHand == 0 || castHand == 1) return castHand;
    if (!rightFree && leftFree) return 0;
    return 1;
}

// --- Small pure helpers both arts use -------------------------------------------------------

// A sound's pan for a world point (cm) seen from the eye: its share along the eye's right, at most
// kMostPan (the jutsu's sounds stay round the head), and its gain by distance (full within
// kNearCm, kLeastGain past kFarCm).
inline constexpr float kMostPan = 0.8f;
inline constexpr float kNearCm = 300.0f;
inline constexpr float kFarCm = 2800.0f;
inline constexpr float kLeastGain = 0.25f;

inline void PanGain(const float eye[3], const float right[3], const float at[3], float* pan, float* gain) {
    const float d[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]};
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    float p = 0.0f, g = 1.0f;
    if (len > 1.0f && std::isfinite(len)) {
        p = (d[0] * right[0] + d[1] * right[1] + d[2] * right[2]) / len;
        p = p < -1.0f ? -1.0f : p > 1.0f ? 1.0f : p;
        p *= kMostPan;
        if (len > kNearCm) {
            const float k = (len - kNearCm) / (kFarCm - kNearCm);
            g = 1.0f - (1.0f - kLeastGain) * (k > 1.0f ? 1.0f : k);
        }
    }
    if (pan) *pan = std::isfinite(p) ? p : 0.0f;
    if (gain) *gain = g;
}

}  // namespace tsv::jutsuarts
