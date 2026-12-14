#pragma once

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/GenjutsuSky.h"

// Jutsu: the hand-sign spells' shared rules (docs/JUTSU.md 2.4, 2026-12-09). The signs are
// HandSigns.h's; this says whether a spell cast by them may go now, what it costs, how long
// until it may be cast again, and why it was refused. It also says when the seal stance's
// feedback buzzes (the hum while held, the tick half way to a sign).
//
// The spells (their effect ids in hand_signs.txt's `as`):
//   ghost_host  Ghost Host's clones (GhostHost.h). Needs 1 Resolve; ghost_host.txt's own cost
//               is spent by the spell itself.
//   chi_homura  Chi-Homura's fire blade from a sign (ChiHomura.h), no pose. Its own cost and
//               gate (chi_homura.txt).
//   kemuri      The game's smoke bomb set off at Jin's feet (SmokeAtPoint.h, the Kage-Kubi way).
//               One of Jin's smoke bombs, or 1 Resolve when he has none.
//   guide       The VR menu. Free.
//   hachiman    Hachiman's Fury (Hachiman.h): a chain of Mushin's dash-cuts through up to 3
//               enemies, or the game's own flurry by its key. 3 Resolve, spent when the chain
//               begins (refunded with no enemy in reach).
//   spirit_dog  The Spirit Dog (SpiritDog.h): one dog made on Jin's side for 20 s. 2 Resolve,
//               spent when it is made.
//   genjutsu    Genjutsu (Genjutsu.h): armed until a hit would kill Jin, then he and his killer
//               swap places and Jin stabs him in the back. 2 Resolve, spent when it is armed; the
//               sign again ends it (a toggle, nothing given back).
//   kanashibari  Shuradō: Kanashibari (Kanashibari.h), the secret jutsu: a toggle that opens the Shura
//               kekkai. Nothing is spent to open it (the gate asks for one kill's Ki); each kill
//               inside costs 1 Ki (Kanashibari.h), and the realm closes when Ki runs out.
// No spell has a cooldown by default (2026-12-11): Ki (or Resolve) is the only limiter; a spell
// that is still running (Ghost Host up, Chi-Homura burning) refuses a recast until it ends.
//
// jutsu.txt (the game folder; the defaults above without it):
//   cost <spell> <Resolve>       0 to 10
//   cooldown <spell> <s>         0 to 600 (default 0: none)
//   key hachiman <hex>           the game's flurry's ability key, asked first when Jin's katana
//                                has it (Hachiman.h; not known yet: 0, the dash-cut chain)
//   off                          no costs and no cooldowns here (each effect's own still apply)
// infinite_resolve.txt makes every Resolve cost free.
//
// Pure: tests/jutsu_selftest.cpp; JutsuGame.cpp asks it.
namespace tsv::jutsu {

enum class Spell : uint8_t {
    GhostHost, ChiHomura, Kemuri, Guide, Hachiman, SpiritDog, Genjutsu, Kanashibari, Count
};
inline constexpr int kSpells = static_cast<int>(Spell::Count);

// The jutsu list as data (2026-12-14): one row a spell, in Spell's order, for the log, the guide
// and the coming jutsu loadout page (docs/VR-INVENTORY-RESEARCH.md). `icon` is shown before the
// name (empty: none); a `secret` spell's sign is never shown, only `says`. The text is the
// player's: gender-neutral ("you", "the onryō"), never he or Jin.
struct SpellInfo {
    Spell spell;
    const char* id;     // hand_signs.txt's effect id
    const char* name;
    const char* kanji;  // "" none
    const char* icon;   // UTF-8, "" none
    bool secret;        // the sign is not shown
    bool twoHandsOnly;  // no one-hand or fist seal form
    const char* says;   // one line for the guide
};

inline constexpr SpellInfo kSpellTable[] = {
    {Spell::GhostHost, "ghost_host", "Ghost Host", "", "", false, false,
     "A toggle: echoes of the onryō fight on your side"},
    {Spell::ChiHomura, "chi_homura", "Chi-Homura", "\xE8\xA1\x80\xE7\x84\x94", "", false, false,
     "A toggle: the blade burns, and your hits heal you"},
    {Spell::Kemuri, "kemuri", "Kemuri", "\xE7\x85\x99", "", false, false, "A smoke bomb at your feet"},
    {Spell::Guide, "guide", "Guide", "", "", false, false, "Opens the VR menu"},
    {Spell::Hachiman, "hachiman", "Hachiman's Fury", "", "", false, false,
     "A chain of dash-cuts through up to 3 enemies"},
    {Spell::SpiritDog, "spirit_dog", "Spirit Dog", "", "", false, false, "A dog fights on your side"},
    {Spell::Genjutsu, "genjutsu", "Genjutsu", "\xE5\xB9\xBB\xE8\xA1\x93", "", false, false,
     "The next blow that would kill you swaps you with your killer"},
    // 修羅道・金縛り, the torii ⛩ (U+26E9): the way into another realm.
    {Spell::Kanashibari, "kanashibari", "Shurad\xC5\x8D: Kanashibari",
     "\xE4\xBF\xAE\xE7\xBE\x85\xE9\x81\x93\xE3\x83\xBB\xE9\x87\x91\xE7\xB8\x9B\xE3\x82\x8A",
     "\xE2\x9B\xA9", true, true,
     "A secret jutsu. The onry\xC5\x8D can take its enemies to the realm they sent it to. Find the sign."},
};
inline constexpr int kSpellTableCount = static_cast<int>(sizeof(kSpellTable) / sizeof(kSpellTable[0]));
static_assert(kSpellTableCount == kSpells, "one row of kSpellTable a spell");

// The row of `s` (nullptr for Count).
inline const SpellInfo* InfoOf(Spell s) {
    const int i = static_cast<int>(s);
    return i >= 0 && i < kSpellTableCount && kSpellTable[i].spell == s ? &kSpellTable[i] : nullptr;
}

inline const char* SpellId(Spell s) {
    const SpellInfo* info = InfoOf(s);
    return info ? info->id : "?";
}

inline const char* SpellName(Spell s) {
    const SpellInfo* info = InfoOf(s);
    return info ? info->name : "?";
}

// The spell of an effect id; false for one the mod does not know.
inline bool SpellOfId(const std::string& id, Spell* out) {
    for (int i = 0; i < kSpells; ++i) {
        if (id == SpellId(static_cast<Spell>(i))) {
            if (out) *out = static_cast<Spell>(i);
            return true;
        }
    }
    return false;
}

// --- The rules ------------------------------------------------------------------------------

struct Rule {
    float cost = 0.0f;        // Resolve needed (refused under it when Resolve is known)
    float cooldownS = 0.0f;   // after a cast, before the next
    bool smokeFirst = false;  // one of Jin's smoke bombs pays instead, when he has one
    bool selfPays = false;    // the effect spends its own Resolve (only checked here)
};

inline Rule DefaultRule(Spell s) {
    switch (s) {
        // No cooldowns (the owner, 2026-12-11: "No more cooldowns. We cool down when we die"):
        // Ki is the only limiter. jutsu.txt's `cooldown <spell> <s>` still sets one.
        case Spell::GhostHost: return Rule{1.0f, 0.0f, false, true};
        case Spell::ChiHomura: return Rule{0.0f, 0.0f, false, true};
        case Spell::Kemuri: return Rule{1.0f, 0.0f, true, false};
        case Spell::Hachiman: return Rule{3.0f, 0.0f, false, false};
        case Spell::SpiritDog: return Rule{2.0f, 0.0f, false, false};
        case Spell::Genjutsu: return Rule{2.0f, 0.0f, false, false};
        // A toggle that costs nothing to open: the gate asks for one kill's Ki (Kanashibari.h
        // spends it per kill), so `selfPays`.
        case Spell::Kanashibari: return Rule{1.0f, 0.0f, false, true};
        default: return Rule{};
    }
}

// --- Empowered casts (2026-12-11) -----------------------------------------------------------
//
// The owner: "if you use two hands, you get a more powerful spell". A spell cast with both hands
// (the clap's seal stance, or the fist seal) is EMPOWERED; the one-hand seal (OneHandSeal.h)
// casts the plain one. Each spell's power is a multiplier on one thing of its own, logged at the
// cast and by the spell:
//   ghost_host  x1.5 ghosts (ghost_host.txt's `most`, 6 -> 9, at most GhostHost.h kMostGhosts)
//   chi_homura  x2 the heal (chi_homura.txt's `steal`, 25% -> 50% of each hit back to Jin)
//   kemuri      x3 smoke: three of the game's smoke bombs, at Jin's feet and kKemuriSpreadCm to
//               either side, a wall of smoke
//   hachiman    x5/3 cuts: a chain through up to 5 enemies instead of 3
//   spirit_dog  x1.5 time: out 30 s instead of 20
//   genjutsu    x2 the health kept: the spared hit leaves Jin half his health, not a quarter
//   guide       x1 (nothing to empower)
// The cost: x kEmpoweredCost (a quarter more) of what is spent here (Kemuri's Resolve when Jin
// has no smoke bomb, Hachiman, the Spirit Dog, Genjutsu) and of the gate's check for Ghost Host
// and Chi-Homura, whose own files' costs are spent by themselves unchanged. Two hands are slower
// to free in a fight, so a little more Ki buys a lot more spell.
inline constexpr float kEmpoweredCost = 1.25f;
inline constexpr float kKemuriSpreadCm = 200.0f;

inline float PowerOf(Spell s, bool empowered) {
    if (!empowered) return 1.0f;
    switch (s) {
        case Spell::GhostHost: return 1.5f;
        case Spell::ChiHomura: return 2.0f;
        case Spell::Kemuri: return 3.0f;
        case Spell::Hachiman: return 5.0f / 3.0f;
        case Spell::SpiritDog: return 1.5f;
        case Spell::Genjutsu: return 2.0f;
        default: return 1.0f;
    }
}

// What the power does to a spell's count `base` (ghosts, cuts, smoke bombs): rounded, 1..most.
inline int Empowered(int base, float power, int most) {
    if (!(power > 0.0f) || !std::isfinite(power)) power = 1.0f;
    int n = static_cast<int>(std::lround(static_cast<float>(base) * power));
    if (n < 1) n = 1;
    if (n > most) n = most;
    return n;
}

// A share (a heal, a kept health) times the power, at most `most`.
inline float EmpoweredShare(float share, float power, float most = 1.0f) {
    if (!(power > 0.0f) || !std::isfinite(power)) power = 1.0f;
    const float v = share * power;
    return v > most ? most : v;
}

// The cast's power for the log: "empowered (two hands) x1.5" or "one hand".
inline const char* PowerWord(bool empowered) { return empowered ? "EMPOWERED (two hands)" : "plain"; }

inline constexpr float kMostCost = 10.0f;
inline constexpr float kMostCooldownS = 600.0f;

struct Config {
    bool on = true;  // "off": no costs, no cooldowns
    Rule rules[kSpells];
    uint64_t flurryKey = 0;  // "key hachiman <hex>": the game's flurry's ability key (0: none)
    genjutsu::Sky sky;       // "genjutsu sky ...": Genjutsu's black sky (GenjutsuSky.h)
    int badLines = 0;
    std::string firstBad;
    Config() {
        for (int i = 0; i < kSpells; ++i) rules[i] = DefaultRule(static_cast<Spell>(i));
    }
    const Rule& rule(Spell s) const { return rules[static_cast<int>(s)]; }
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

// A 64-bit ability key in hex (with or without 0x), not 0.
inline bool Hex(const std::string& word, uint64_t* out) {
    size_t i = word.size() > 2 && word[0] == '0' && (word[1] == 'x' || word[1] == 'X') ? 2 : 0;
    if (word.size() - i == 0 || word.size() - i > 16) return false;
    uint64_t v = 0;
    for (; i < word.size(); ++i) {
        const char ch = word[i];
        int d = -1;
        if (ch >= '0' && ch <= '9') d = ch - '0';
        if (ch >= 'a' && ch <= 'f') d = ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') d = ch - 'A' + 10;
        if (d < 0) return false;
        v = (v << 4) | static_cast<uint64_t>(d);
    }
    if (v == 0) return false;
    *out = v;
    return true;
}

// jutsu.txt's text (an empty text: the defaults).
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
        Spell s = Spell::Count;
        if (w.size() == 1 && w[0] == "off") {
            c.on = false;
            ok = true;
        } else if (!w.empty() && w[0] == "genjutsu") {
            ok = genjutsu::SkyLine(w, &c.sky);
        } else if (w.size() == 3 && SpellOfId(w[1], &s)) {
            Rule& r = c.rules[static_cast<int>(s)];
            if (w[0] == "cost") ok = Number(w[2], 0.0f, kMostCost, &r.cost);
            if (w[0] == "cooldown") ok = Number(w[2], 0.0f, kMostCooldownS, &r.cooldownS);
            if (w[0] == "key" && s == Spell::Hachiman) ok = Hex(w[2], &c.flurryKey);
        }
        if (!ok && c.badLines++ == 0) c.firstBad = line;
    }
    return c;
}

// --- A cast's decision ----------------------------------------------------------------------

struct Situation {
    uint64_t now = 0;           // ms
    bool resolveKnown = false;  // Jin's Resolve was read
    float resolve = 0.0f;
    bool free = false;          // infinite_resolve.txt
    int smokeBombs = -1;        // Jin's smoke bombs, -1 not known
};

enum class Refusal : uint8_t { None, Cooldown, Resolve, EffectOff, Failed, Count };

inline const char* RefusalName(Refusal r) {
    switch (r) {
        case Refusal::None: return "cast";
        case Refusal::Cooldown: return "still cooling down";
        case Refusal::Resolve: return "not enough Resolve";
        case Refusal::EffectOff: return "the spell's own switch is off";
        case Refusal::Failed: return "the game did not take it";
        default: return "?";
    }
}

// What the cast costs.
enum class Pay : uint8_t {
    Nothing,    // no cost (or the rules are off)
    Free,       // infinite_resolve.txt
    NotKnown,   // Resolve not read: free, as the other Resolve spells do
    Effect,     // the effect spends its own Resolve
    SmokeBomb,  // one of Jin's smoke bombs
    Resolve,    // `resolve` Resolve, spent here
};

inline const char* PayName(Pay p) {
    switch (p) {
        case Pay::Nothing: return "free";
        case Pay::Free: return "free (infinite_resolve.txt)";
        case Pay::NotKnown: return "free (Jin's Resolve not known)";
        case Pay::Effect: return "the spell's own Resolve";
        case Pay::SmokeBomb: return "one smoke bomb";
        case Pay::Resolve: return "Resolve";
        default: return "?";
    }
}

struct Decision {
    Refusal refusal = Refusal::None;
    Pay pay = Pay::Nothing;
    float resolve = 0.0f;  // Pay::Resolve: how much
    float leftS = 0.0f;    // Refusal::Cooldown: how long still
    float need = 0.0f;     // Refusal::Resolve: the cost
};

// The spells' cooldowns.
class Book {
public:
    // `empowered`: a two-hand cast, its cost x kEmpoweredCost.
    Decision Decide(Spell s, const Config& c, const Situation& in, bool empowered = false) const {
        Decision d;
        if (s == Spell::Count || !c.on) return d;
        Rule r = c.rule(s);
        if (empowered) r.cost *= kEmpoweredCost;
        const float left = LeftS(s, in.now);
        if (left > 0.0f) {
            d.refusal = Refusal::Cooldown;
            d.leftS = left;
            return d;
        }
        if (r.smokeFirst && in.smokeBombs >= 1) {
            d.pay = Pay::SmokeBomb;
            return d;
        }
        if (!(r.cost > 0.0f)) return d;
        if (in.free) {
            d.pay = Pay::Free;
            return d;
        }
        if (!in.resolveKnown) {
            d.pay = Pay::NotKnown;
            return d;
        }
        if (in.resolve + 0.001f < r.cost) {
            d.refusal = Refusal::Resolve;
            d.need = r.cost;
            return d;
        }
        if (r.selfPays) {
            d.pay = Pay::Effect;
        } else {
            d.pay = Pay::Resolve;
            d.resolve = r.cost;
        }
        return d;
    }

    // A cast went: its cooldown starts.
    void Commit(Spell s, const Config& c, uint64_t now) {
        if (s == Spell::Count) return;
        const float cd = c.on ? c.rule(s).cooldownS : 0.0f;
        readyAt_[static_cast<int>(s)] = cd > 0.0f ? now + static_cast<uint64_t>(cd * 1000.0f + 0.5f) : 0;
    }
    // The effect could not go after all: no cooldown.
    void Refund(Spell s) {
        if (s != Spell::Count) readyAt_[static_cast<int>(s)] = 0;
    }
    float LeftS(Spell s, uint64_t now) const {
        if (s == Spell::Count) return 0.0f;
        const uint64_t at = readyAt_[static_cast<int>(s)];
        return at > now ? static_cast<float>(at - now) / 1000.0f : 0.0f;
    }
    void Clear() {
        for (uint64_t& at : readyAt_) at = 0;
    }

private:
    uint64_t readyAt_[kSpells] = {};
};

// --- The seal stance's feel -----------------------------------------------------------------
//
// So the player knows what to do after the clap (docs/JUTSU.md 1.3: the owner held the stance
// and waited): a soft hum on both hands every kHumEveryS while in the stance, and a faint tick
// on a hand when its turn passes half a step from upright (45 deg with step 90), once each way
// out (it re-arms kHalfBackDeg under it).

inline constexpr float kHumEveryS = 0.5f;
inline constexpr float kHalfBackDeg = 8.0f;

struct FeelIn {
    bool stance = false;
    float dt = 0.0f;
    float turn[2] = {};   // each hand's turn from its baseline, degrees (its biggest axis), 0..180
    float step = 90.0f;   // hand_signs.txt's step
};

struct FeelOut {
    bool hum = false;
    bool half[2] = {false, false};
};

class Feel {
public:
    FeelOut Update(const FeelIn& in) {
        FeelOut out;
        if (!in.stance) {
            *this = Feel();
            return out;
        }
        float dt = in.dt;
        if (!(dt > 0.0f)) dt = 0.0f;
        if (dt > 0.1f) dt = 0.1f;
        sinceHum_ += dt;
        if (sinceHum_ >= kHumEveryS) {
            sinceHum_ -= kHumEveryS;
            if (sinceHum_ >= kHumEveryS) sinceHum_ = 0.0f;
            out.hum = true;
        }
        const float half = 0.5f * in.step;
        for (int side = 0; side < 2; ++side) {
            const float t = std::fabs(in.turn[side]);
            if (!std::isfinite(t)) continue;
            if (armed_[side] && t >= half) {
                armed_[side] = false;
                out.half[side] = true;
            } else if (!armed_[side] && t < half - kHalfBackDeg) {
                armed_[side] = true;
            }
        }
        return out;
    }

private:
    float sinceHum_ = 0.0f;
    bool armed_[2] = {true, true};
};

}  // namespace tsv::jutsu
