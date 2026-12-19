#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/ChiHomura.h"
#include "game/HitsToKill.h"

// Urami (怨, "the grudge"), the onryō's blade empowerment (docs/JUTSU-TREE.md 2.3, wave A5 of 6.1;
// the owner, 2026-12-16 11:35: "Let's start building the jutsu skill tree"). It replaces
// Chi-Homura: Chi-Homura's toggle, its sign (and its sword's trigger hold, with `gesture trigger`) and its fire on the blade
// (black with a red heart: the owner's pick of 2026-12-10) are Urami's now; its life steal is not
// (that is Hitodama II, another agent's), nor its aura round the body.
//
//   While lit, every cut that lands marks the enemy it lands on. SPREAD (the default since 2026-12-18; the
//   owner: "If urami is meant to burst when three enemies are marked it doesn't"): once `marks` ENEMIES carry
//   the mark (3; 2 with two hands) the grudge bursts on all of them at once: each takes `burst_strikes` of
//   his hits-to-kill floor (RealHit.h SpellHit), each is stunned, and the burst costs `burst_ki` once.
//   `burst each` keeps the first rule: at `marks` marks on ONE enemy (3; 2 with two
//   hands) the grudge bursts on him: that strike does one strike more (`burst_strikes`), he is
//   stunned (the game's own Stun reaction) and the burst costs `burst_ki` Ki (0.1). And while it
//   is lit every enemy falls one strike sooner (damage.txt's N less `less`: normal 5 -> 4; elites
//   and bosses never under `tough_least`, 4). A burst with no Ki to pay for it does not burst:
//   the grudge goes out. Lighting costs Chi-Homura's cost (1 Ki); the sign (or the hold) again
//   puts it out.
//   II "Tatari" (rank 2): a burst passes one mark to the nearest enemy within `tatari` m (3).
//   III "Onryō-giri" (rank 3): an Iai Flash or a Mushin cut on an enemy one mark from bursting
//   kills him outright (an elite or a boss loses a third of his most health): RealHit.cpp GrudgeCut.
//   The marks are shown as small fires of the same flame on the enemy's chest, one an enemy, bigger
//   with each mark (MarkTongue), and the blade's fire flares at each mark and burst (FlareAt).
//
// urami.txt (shipped empty: Urami; no file: the old Chi-Homura, its fire healing as before). One
// word a line, a number after it where it takes one:
//   off                 the old Chi-Homura (as with no file)
//   marks <n>           marked enemies for a burst (marks on one with `burst each`), 2 to 6 (3)
//   burst spread|each   the burst when that many enemies are marked (spread), or on one enemy (each)
//   burst_ki <x>        Ki a burst, 0 to 2 (0.1)
//   burst_strikes <x>   a burst's strike does this many strikes more, 0 to 3 (1)
//   less <n>            strikes fewer to fall while lit, 0 to 3 (1)
//   tough_least <n>     elites and bosses never under this many, 1 to 20 (4)
//   stun 0|1            a burst stuns (1)
//   mark_life <s>       a mark fades this long after the last cut on him, 1 to 300 (30)
//   aura 0|1            Chi-Homura's fire round the onryō too (0: the blade only)
//   hum 0|1             the blade's hum and whine while lit (1)
//   rank 1|2|3          the upgrades (the skill tree's, later; 1)
//   tatari <m>          II's reach, 0.5 to 10 (3)
//
// Pure: no game or Windows code (tests/urami_selftest.cpp). UramiGame.cpp ties it to the game.
namespace tsv::urami {

inline constexpr const char* kName = "Urami";
inline constexpr const char* kKanji = "\xE6\x80\xA8";  // 怨

// --- urami.txt ----------------------------------------------------------------------------------

inline constexpr int kMarksDefault = 3, kMarksLeast = 2, kMarksMost = 6;
inline constexpr float kBurstKiDefault = 0.1f, kBurstKiMost = 2.0f;
inline constexpr float kBurstStrikesDefault = 1.0f, kBurstStrikesMost = 3.0f;
inline constexpr int kLessDefault = 1, kLessMost = 3;
inline constexpr int kToughLeastDefault = 4;
inline constexpr float kMarkLifeDefaultS = 30.0f, kMarkLifeLeastS = 1.0f, kMarkLifeMostS = 300.0f;
inline constexpr float kTatariDefaultCm = 300.0f, kTatariLeastCm = 50.0f, kTatariMostCm = 1000.0f;

struct Settings {
    bool on = false;  // urami.txt there and no `off`
    int marks = kMarksDefault;
    bool spread = true;  // `burst spread`: the marked enemies burst together (`burst each`: one at a time)
    float burstKi = kBurstKiDefault;
    float burstStrikes = kBurstStrikesDefault;
    int less = kLessDefault;
    int toughLeast = kToughLeastDefault;
    bool stun = true;
    float markLifeS = kMarkLifeDefaultS;
    bool aura = false;
    bool hum = true;
    int rank = 1;
    float tatariCm = kTatariDefaultCm;
    int badLines = 0;
    std::string firstBad;
};

inline bool operator==(const Settings& a, const Settings& b) {
    return a.on == b.on && a.marks == b.marks && a.spread == b.spread && a.burstKi == b.burstKi && a.burstStrikes == b.burstStrikes &&
           a.less == b.less && a.toughLeast == b.toughLeast && a.stun == b.stun && a.markLifeS == b.markLifeS &&
           a.aura == b.aura && a.hum == b.hum && a.rank == b.rank && a.tatariCm == b.tatariCm &&
           a.badLines == b.badLines;
}

namespace detail {
inline bool Number(const char* text, float lo, float hi, float* out) {
    char* end = nullptr;
    const float v = std::strtof(text, &end);
    if (end == text || (*end != '\0' && *end != ' ') || !std::isfinite(v) || v < lo || v > hi) return false;
    *out = v;
    return true;
}
inline bool Whole(const char* text, int lo, int hi, int* out) {
    float v = 0.0f;
    if (!Number(text, static_cast<float>(lo), static_cast<float>(hi), &v) || v != std::floor(v)) return false;
    *out = static_cast<int>(v);
    return true;
}
inline bool Flag(const char* text, bool* out) {
    if (!std::strcmp(text, "1") || !std::strcmp(text, "on") || !std::strcmp(text, "yes")) {
        *out = true;
        return true;
    }
    if (!std::strcmp(text, "0") || !std::strcmp(text, "off") || !std::strcmp(text, "no")) {
        *out = false;
        return true;
    }
    return false;
}
}  // namespace detail

// `exists`: urami.txt is there (an empty file is Urami with its defaults).
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    s.on = exists;
    if (!exists) return s;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find_first_of("#;");
        if (hash != std::string::npos) line.resize(hash);
        for (char& c : line) {
            if (c == '\t' || c == '\r' || c == '=' || c == ':') c = ' ';
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        char word[32] = {}, value[32] = {};
        const int n = std::sscanf(line.c_str(), "%31s %31s", word, value);
        if (n <= 0) continue;
        bool ok = false;
        float v = 0.0f;
        if (n == 1 && !std::strcmp(word, "off")) {
            s.on = false;
            ok = true;
        } else if (n == 1 && !std::strcmp(word, "on")) {
            ok = true;
        } else if (n == 2) {
            if (!std::strcmp(word, "marks")) ok = detail::Whole(value, kMarksLeast, kMarksMost, &s.marks);
            if (!std::strcmp(word, "burst") && (!std::strcmp(value, "spread") || !std::strcmp(value, "each"))) {
                s.spread = !std::strcmp(value, "spread");
                ok = true;
            }
            if (!std::strcmp(word, "burst_ki")) ok = detail::Number(value, 0.0f, kBurstKiMost, &s.burstKi);
            if (!std::strcmp(word, "burst_strikes")) ok = detail::Number(value, 0.0f, kBurstStrikesMost, &s.burstStrikes);
            if (!std::strcmp(word, "less")) ok = detail::Whole(value, 0, kLessMost, &s.less);
            if (!std::strcmp(word, "tough_least")) ok = detail::Whole(value, hitskill::kLeastHits, hitskill::kMostHits, &s.toughLeast);
            if (!std::strcmp(word, "stun")) ok = detail::Flag(value, &s.stun);
            if (!std::strcmp(word, "mark_life")) ok = detail::Number(value, kMarkLifeLeastS, kMarkLifeMostS, &s.markLifeS);
            if (!std::strcmp(word, "aura")) ok = detail::Flag(value, &s.aura);
            if (!std::strcmp(word, "hum")) ok = detail::Flag(value, &s.hum);
            if (!std::strcmp(word, "rank")) ok = detail::Whole(value, 1, 3, &s.rank);
            if (!std::strcmp(word, "tatari") && detail::Number(value, kTatariLeastCm / 100.0f, kTatariMostCm / 100.0f, &v)) {
                s.tatariCm = v * 100.0f;
                ok = true;
            }
        }
        if (!ok && s.badLines++ == 0) s.firstBad = line;
    }
    return s;
}

// --- Chi-Homura's fire as Urami's --------------------------------------------------------------

// Chi-Homura's settings as Urami uses them: no life steal, no drain effects, and no fire round the
// body unless `aura 1`. Off: Chi-Homura's own, unchanged.
inline chihomura::Settings AdjustChi(chihomura::Settings c, const Settings& u) {
    if (!u.on) return c;
    c.steal = 0.0f;
    c.drain = 0;
    c.drainFx = -1;
    if (!u.aura) {
        c.auraFx = -1;
        c.aura.count = 0;
        c.fxAura = 0;
    }
    return c;
}

// --- The marks and the burst --------------------------------------------------------------------

// The marks for a burst: `marks` over the cast's power (Jutsu.h PowerOf: 1.5 with two hands, so 3
// becomes 2), at least 1 and at most `marks`.
inline int BurstAt(int marks, float power) {
    if (marks < 1) marks = 1;
    if (!(power >= 1.0f) || !std::isfinite(power)) power = 1.0f;
    int n = static_cast<int>(std::lround(static_cast<float>(marks) / power));
    return n < 1 ? 1 : n > marks ? marks : n;
}

inline constexpr int kMostMarked = 16;

enum class Cut : uint8_t { None, Marked, Burst };

struct CutOut {
    Cut cut = Cut::None;
    int marks = 0;  // his marks after this cut (0 after a burst: they are spent)
};

// Who carries how many marks. A mark fades `lifeMs` after the last cut on him; with every slot
// taken, the stalest is let go for a new one.
class Marks {
public:
    // A landed cut on `who` at `now`.
    CutOut Land(uintptr_t who, uint64_t now, int burstAt, uint64_t lifeMs) {
        CutOut out;
        if (!who) return out;
        Marked* m = Slot(who, now, lifeMs);
        m->count = Live(*m, now, lifeMs) ? m->count + 1 : 1;
        m->lastMs = now;
        if (m->count >= (burstAt < 1 ? 1 : burstAt)) {
            m->count = 0;
            out.cut = Cut::Burst;
            out.marks = 0;
            return out;
        }
        out.cut = Cut::Marked;
        out.marks = m->count;
        return out;
    }

    // II "Tatari": one mark given to `who` (never a burst: at most burstAt - 1). His marks after.
    int Give(uintptr_t who, uint64_t now, int burstAt, uint64_t lifeMs) {
        if (!who) return 0;
        Marked* m = Slot(who, now, lifeMs);
        const int had = Live(*m, now, lifeMs) ? m->count : 0;
        const int most = burstAt > 1 ? burstAt - 1 : 0;
        m->count = had + 1 > most ? most : had + 1;
        m->lastMs = now;
        return m->count;
    }

    int CountOf(uintptr_t who, uint64_t now, uint64_t lifeMs) const {
        for (const Marked& m : marked_) {
            if (m.who == who && who) return Live(m, now, lifeMs) ? m.count : 0;
        }
        return 0;
    }

    // How many enemies carry a live mark.
    int Carrying(uint64_t now, uint64_t lifeMs) const {
        int n = 0;
        for (const Marked& m : marked_) n += m.who && Live(m, now, lifeMs) && m.count > 0 ? 1 : 0;
        return n;
    }

    // Those who carry a live mark, and how many each (at most `most`). How many.
    int List(uint64_t now, uint64_t lifeMs, uintptr_t* who, int* count, int most) const {
        int n = 0;
        for (const Marked& m : marked_) {
            if (n >= most || !m.who || !Live(m, now, lifeMs)) continue;
            who[n] = m.who;
            count[n++] = m.count;
        }
        return n;
    }

    // `who` is gone (dead): his marks with him, so another person made in his place has none.
    void Forget(uintptr_t who) {
        for (Marked& m : marked_) {
            if (who && m.who == who) m = Marked();
        }
    }

    void Clear() {
        for (Marked& m : marked_) m = Marked();
    }

private:
    struct Marked {
        uintptr_t who = 0;
        int count = 0;
        uint64_t lastMs = 0;
    };

    static bool Live(const Marked& m, uint64_t now, uint64_t lifeMs) {
        return m.count > 0 && now >= m.lastMs && now - m.lastMs <= lifeMs;
    }

    // `who`'s slot (made: a free one, else a faded one, else the stalest).
    Marked* Slot(uintptr_t who, uint64_t now, uint64_t lifeMs) {
        Marked* free = nullptr;
        Marked* stalest = &marked_[0];
        for (Marked& m : marked_) {
            if (m.who == who) return &m;
            if (!free && (!m.who || !Live(m, now, lifeMs))) free = &m;
            if (m.lastMs < stalest->lastMs) stalest = &m;
        }
        Marked* m = free ? free : stalest;
        *m = Marked();
        m->who = who;
        return m;
    }

    Marked marked_[kMostMarked];
};

// What a burst does to the strike's `amount` (the game's: below 0 is damage): `strikes` more of
// the same (1: twice the strike). A heal, nothing, the game's killing blow and nonsense stay.
inline float BurstAmount(float amount, float strikes) {
    if (!std::isfinite(amount) || !(amount < 0.0f) || amount <= hitskill::kKillAmount) return amount;
    if (!(strikes > 0.0f) || !std::isfinite(strikes)) return amount;
    const float more = strikes > kBurstStrikesMost ? kBurstStrikesMost : strikes;
    return amount * (1.0f + more);
}

// Whether the burst goes and what it pays, from Ki as last read: free (ki.txt free, cost 0, or Ki
// not known) bursts and pays nothing; enough Ki bursts and pays; too little does not burst, and the
// grudge goes out.
struct BurstPay {
    bool burst = true;
    bool pay = false;
    bool out = false;
};
inline BurstPay DecideBurst(float have, bool known, bool free, float cost) {
    BurstPay p;
    if (free || !(cost > 0.0f) || !known) return p;
    if (std::isfinite(have) && have + 1e-3f >= cost) {
        p.pay = true;
        return p;
    }
    p.burst = false;
    p.out = true;
    return p;
}

// --- Hits to kill while lit ---------------------------------------------------------------------

// N (HitsToKill.h HitsFor) while Urami burns: `less` fewer, at least 1; an elite or a boss never
// under `toughLeast` (one already under it keeps his own).
inline int HitsWhileLit(int n, hitskill::Kind kind, int less, int toughLeast) {
    if (less <= 0 || n <= 1) return n;
    int out = n - less;
    if (kind == hitskill::Kind::Elite || kind == hitskill::Kind::Boss) {
        const int floor = n < toughLeast ? n : toughLeast;
        if (out < floor) out = floor;
    }
    return out < 1 ? 1 : out;
}

// --- What the player sees and hears ------------------------------------------------------------

// The fire on the blade flares at a burst and a little at each mark (FlameMath.h intensity times
// this, 1 at rest; at most kFlareMost).
inline constexpr float kFlareBurst = 1.5f, kFlareMark = 0.35f, kFlareMost = 2.5f;
inline constexpr float kFlareBurstMs = 350.0f, kFlareMarkMs = 200.0f;
inline float FlareAt(uint64_t now, uint64_t burstAt, uint64_t markAt) {
    float f = 1.0f;
    if (burstAt && now >= burstAt) f += kFlareBurst * std::exp(-static_cast<float>(now - burstAt) / kFlareBurstMs);
    if (markAt && now >= markAt) f += kFlareMark * std::exp(-static_cast<float>(now - markAt) / kFlareMarkMs);
    return f > kFlareMost ? kFlareMost : f;
}

// The fire on a marked enemy's chest: its size by his marks out of `burstAt` (none: nothing), and the
// burst's own, big and gone in kBurstFireMs (`sinceBurst` ms, below 0: no burst). `in` how far from
// 0 to 1. Its radius and height (cm) and its light.
inline constexpr float kMarkRadius = 3.2f, kMarkHeight = 16.0f;    // the first mark's
inline constexpr float kMarkRadiusMore = 2.2f, kMarkHeightMore = 14.0f;  // and the last before a burst
inline constexpr float kBurstRadius = 11.0f, kBurstHeight = 70.0f;
inline constexpr float kBurstFireMs = 450.0f;
inline constexpr float kChestUpCm = 118.0f;     // over his feet
inline constexpr float kChestOutCm = 20.0f;     // in front of him, toward the player
struct MarkFire {
    float radius = 0.0f, height = 0.0f, bright = 0.0f;  // bright 0: not shown
};
inline MarkFire MarkTongue(int marks, int burstAt, float sinceBurst) {
    MarkFire f;
    if (marks > 0) {
        const float k = burstAt > 2 ? static_cast<float>(marks - 1) / static_cast<float>(burstAt - 2) : 1.0f;
        const float full = k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k;
        f.radius = kMarkRadius + kMarkRadiusMore * full;
        f.height = kMarkHeight + kMarkHeightMore * full;
        f.bright = 0.8f + 0.2f * full;
    }
    if (sinceBurst >= 0.0f && sinceBurst < kBurstFireMs) {
        const float left = 1.0f - sinceBurst / kBurstFireMs;
        if (kBurstRadius * left > f.radius) f.radius = kBurstRadius * left;
        if (kBurstHeight * left > f.height) f.height = kBurstHeight * left;
        if (1.4f * left > f.bright) f.bright = 1.4f * left;
    }
    return f;
}

// The blade's hum and whine (JutsuSound.h SetLoop): lit and `hum`, the hum full with a sword in
// the hand, low with it put away; the whine faint at rest and full at a swing of kWhineFullCmS (the
// hand's speed against the body; over kSpeedNotTracked it is not tracked: at rest).
inline constexpr float kHumSheathed = 0.35f;
inline constexpr float kWhineRest = 0.15f;
inline constexpr float kWhineFullCmS = 900.0f;
inline constexpr float kSpeedNotTracked = 5000.0f;
struct Hum {
    float hum = 0.0f;
    float whine = 0.0f;
};
inline Hum HumFor(bool lit, bool hum, bool swordInHand, float handCmS) {
    Hum h;
    if (!lit || !hum) return h;
    if (!swordInHand) {
        h.hum = kHumSheathed;
        return h;
    }
    float k = std::isfinite(handCmS) && handCmS > 0.0f && handCmS < kSpeedNotTracked ? handCmS / kWhineFullCmS : 0.0f;
    k = k > 1.0f ? 1.0f : k;
    k = k * k * (3.0f - 2.0f * k);
    h.hum = 1.0f;
    h.whine = kWhineRest + (1.0f - kWhineRest) * k;
    return h;
}

// --- II and III (the skill tree's upgrades; rank in urami.txt until it hands them out) -----------

// II "Tatari": the nearest of `count` enemies (their places on the flat, cm, any shared origin) to
// `from` within `withinCm`, not `except`; -1 none.
struct Foe {
    uintptr_t who = 0;
    float at[2] = {};
};
inline int Nearest(const float from[2], const Foe* foes, int count, uintptr_t except, float withinCm) {
    int best = -1;
    float bestD = withinCm * withinCm;
    for (int i = 0; i < count; ++i) {
        if (!foes[i].who || foes[i].who == except) continue;
        const float dx = foes[i].at[0] - from[0], dy = foes[i].at[1] - from[1];
        const float d = dx * dx + dy * dy;
        if (std::isfinite(d) && d <= bestD) {
            best = i;
            bestD = d;
        }
    }
    return best;
}

// III "Onryō-giri": an enemy one mark from bursting.
inline bool OnryogiriReady(int marks, int burstAt) { return burstAt > 1 && marks >= burstAt - 1; }
// What the special cut does on him (`most` his most health): an elite or a boss at least a third of
// it, anyone else his death. The game's own killing blow and nonsense stay.
inline float OnryogiriAmount(hitskill::Kind kind, float most, float amount) {
    if (!std::isfinite(most) || !(most > 0.0f) || !std::isfinite(amount) || amount <= hitskill::kKillAmount) return amount;
    const float want = kind == hitskill::Kind::Elite || kind == hitskill::Kind::Boss ? -most / 3.0f : -(most + 1.0f) * 2.0f;
    return amount < want ? amount : want;
}

}  // namespace tsv::urami
