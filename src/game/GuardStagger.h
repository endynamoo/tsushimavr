#pragma once

// Guards that wear, react and break (guard_stagger.txt, docs/BRUTE-STAGGER.md). No game or
// Windows code here, so it is tested on its own (guard_stagger_selftest); the game's side is in
// RealHit.cpp ("Guard stagger").
//
// The owner, 2026-12-17 (headset, bout 369): "Brutes guard too much or too unrealistically, ... but
// we apply no stagger damage. We need to re-implement stagger and force animation reacts when we
// hit shields. I tried to do finishers on them as well but didn't work."
//
// What the log showed: a swing that his raised guard stopped wore nothing (guard_break.txt no
// longer ships) and played nothing ("no forced pose"); a firm one cut through the shield as if it
// were not there. So his guard never broke, and the execution (a stab into a broken guard) and the
// stagger that the game's finisher wants never came.
//
// The rules here:
//   - Every meant blade hit on a raised guard wears his guard points (Broken.h) by a share of the
//     most he has: the class's share at power x1 (DamagePower.h), times the power, times `heavy`
//     for Jin's heavy swing. A hit that lands past his guard wears `landed` of that. Punches,
//     bashes and kicks wear as they did (their own code, the same points).
//   - Each solid one is answered by a reaction of the game's, by its grade: light, heavy, or the
//     guard's break. Each grade has a ladder of asks, tried in order until the game takes one.
//   - A broken guard is open for `open` ms: nothing stops a cut, and a swing that meets him at
//     `finish` of his health or less is the finisher. Then his guard is whole again. A guard left
//     alone for `rest` ms recovers `recover` of itself a second.
//   - He guards less: after a heavy reaction his guard stays down for `down` ms; a shield bearer
//     reads `reads` of the swings (the others are not told to him), and none while his guard has
//     been up for `hold` ms; and a shield covers only `arc` degrees around where it is held.
//
// guard_stagger.txt (shipped, empty: these numbers). Words on any line, each with its number:
//   off                 the old rules (guard_break.txt, enemy_guards.txt)
//   brute 0.20          the share a x1 swing wears: brutes; also normal, elite, boss
//   heavy 1.5           times that for a heavy swing
//   landed 0.5          of it for a hit that lands past his guard
//   solid 0.5           the power from which a hit gets a reaction
//   heavy_at 1.3        the power that is a heavy one without Jin's heavy swing
//   gap 500             ms between two reactions of the same grade
//   down 900            ms his guard stays down after a heavy reaction
//   open 3000           ms a broken guard stays open
//   rest 4000           ms left alone before it recovers
//   recover 0.06        of it a second
//   shield_cut 0        the power that cuts through a raised shield; 0: none does
//   arc 80              degrees either side of the shield that it covers
//   reads 0.7           of the swings a shield bearer reads
//   hold 2500           ms of guarding after which he reads none
//   finish 0.35         of his health at which a broken guard is finished
//   light <asks>        his reaction's ladder: blocked flinch stumble breakanim tag none
//   strong <asks>
//   break <asks>

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "game/Broken.h"

namespace tsv::guardstagger {

// --- The words -------------------------------------------------------------------------------

enum class Foe : uint8_t { Normal, Brute, Elite, Boss, Count };
inline constexpr int kFoes = static_cast<int>(Foe::Count);
inline const char* Name(Foe f) {
    switch (f) {
        case Foe::Brute: return "brute";
        case Foe::Elite: return "elite";
        case Foe::Boss: return "boss";
        default: return "normal";
    }
}

// What may be asked of the game for his reaction.
enum class Ask : uint8_t {
    None,
    Blocked,    // his own guard-hit reaction (EnemyReaction.h, code 9), played alone
    Flinch,     // the stun skill's Flinch (KnockDown.h), as each of the game's combo hits gives
    Stumble,    // its Stumble
    BreakAnim,  // his own guard-break reaction (code 1), played alone
    Tag,        // a hit with no damage and the blocked tag (bout 34)
};
inline const char* Name(Ask a) {
    switch (a) {
        case Ask::Blocked: return "blocked";
        case Ask::Flinch: return "flinch";
        case Ask::Stumble: return "stumble";
        case Ask::BreakAnim: return "breakanim";
        case Ask::Tag: return "tag";
        case Ask::None: break;
    }
    return "none";
}
inline constexpr int kRungs = 4;
struct Ladder {
    Ask asks[kRungs] = {};
    bool operator==(const Ladder& o) const {
        for (int i = 0; i < kRungs; ++i) {
            if (asks[i] != o.asks[i]) return false;
        }
        return true;
    }
};

struct Config {
    bool on = true;
    float share[kFoes] = {0.34f, 0.20f, 0.17f, 0.10f};
    float heavy = 1.5f;
    float landed = 0.5f;
    float solid = 0.5f;
    float heavyAt = 1.3f;
    uint32_t gapMs = 500;
    uint32_t downMs = 900;
    uint32_t openMs = 3000;
    uint32_t restMs = 4000;
    float recover = 0.06f;
    float shieldCut = 0.0f;
    float arc = 80.0f;
    float reads = 0.7f;
    uint32_t holdMs = 2500;
    float finish = 0.35f;
    Ladder light{{Ask::Blocked, Ask::Flinch}};
    Ladder strong{{Ask::Stumble, Ask::Blocked, Ask::Tag}};
    Ladder broke{{Ask::BreakAnim, Ask::Stumble, Ask::Tag}};

    bool operator==(const Config& o) const {
        for (int i = 0; i < kFoes; ++i) {
            if (share[i] != o.share[i]) return false;
        }
        return on == o.on && heavy == o.heavy && landed == o.landed && solid == o.solid &&
               heavyAt == o.heavyAt && gapMs == o.gapMs && downMs == o.downMs &&
               openMs == o.openMs && restMs == o.restMs && recover == o.recover &&
               shieldCut == o.shieldCut && arc == o.arc && reads == o.reads &&
               holdMs == o.holdMs && finish == o.finish && light == o.light &&
               strong == o.strong && broke == o.broke;
    }
    bool operator!=(const Config& o) const { return !(*this == o); }
};

// The file's text; `exists` false (no file): off, as before 2026-12-17. A number out of its range
// is left at its default, and a word not known is skipped.
inline Config Parse(const std::string& text, bool exists) {
    Config c;
    c.on = exists;
    constexpr int kMostWords = 128;
    std::string words[kMostWords];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < kMostWords; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',' || ch == '=') {
            if (!word.empty()) {
                words[count++] = word;
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    const auto number = [&](int at, float low, float high, float* out) {
        if (at >= count) return;
        char* end = nullptr;
        const float v = std::strtof(words[at].c_str(), &end);
        if (end && *end == '\0' && std::isfinite(v) && v >= low && v <= high) *out = v;
    };
    const auto ms = [&](int at, float high, uint32_t* out) {
        float v = -1.0f;
        number(at, 0.0f, high, &v);
        if (v >= 0.0f) *out = static_cast<uint32_t>(v);
    };
    const auto ladder = [&](int at, Ladder* out) {
        Ladder l;
        int n = 0;
        bool any = false;
        for (; at < count && n < kRungs; ++at) {
            int found = -1;
            for (int a = 0; a <= static_cast<int>(Ask::Tag); ++a) {
                if (words[at] == Name(static_cast<Ask>(a))) found = a;
            }
            if (found < 0) break;
            any = true;
            if (found == 0) break;  // none
            l.asks[n++] = static_cast<Ask>(found);
        }
        if (any) *out = l;
    };
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        if (w == "off") c.on = false;
        else if (w == "heavy") number(i + 1, 1.0f, 5.0f, &c.heavy);
        else if (w == "landed") number(i + 1, 0.0f, 2.0f, &c.landed);
        else if (w == "solid") number(i + 1, 0.0f, 3.0f, &c.solid);
        else if (w == "heavy_at") number(i + 1, 0.1f, 5.0f, &c.heavyAt);
        else if (w == "gap") ms(i + 1, 5000.0f, &c.gapMs);
        else if (w == "down") ms(i + 1, 5000.0f, &c.downMs);
        else if (w == "open") ms(i + 1, 15000.0f, &c.openMs);
        else if (w == "rest") ms(i + 1, 60000.0f, &c.restMs);
        else if (w == "recover") number(i + 1, 0.0f, 1.0f, &c.recover);
        else if (w == "shield_cut") number(i + 1, 0.0f, 5.0f, &c.shieldCut);
        else if (w == "arc") number(i + 1, 10.0f, 180.0f, &c.arc);
        else if (w == "reads") number(i + 1, 0.0f, 1.0f, &c.reads);
        else if (w == "hold") ms(i + 1, 60000.0f, &c.holdMs);
        else if (w == "finish") number(i + 1, 0.0f, 1.0f, &c.finish);
        else if (w == "light") ladder(i + 1, &c.light);
        else if (w == "strong") ladder(i + 1, &c.strong);
        else if (w == "break") ladder(i + 1, &c.broke);
        else {
            for (int f = 0; f < kFoes; ++f) {
                if (w == Name(static_cast<Foe>(f))) number(i + 1, 0.0f, 1.0f, &c.share[f]);
            }
        }
    }
    return c;
}

// --- The wear --------------------------------------------------------------------------------

// How the blade met him.
enum class Met : uint8_t {
    Guard,    // his raised guard stopped it
    Through,  // it cut through his raised guard
    Landed,   // it landed past his guard
};

// The share of his whole guard that a blade hit of `power` wears.
inline float Share(const Config& c, Foe foe, float power, bool heavy, Met met) {
    if (!c.on || foe >= Foe::Count || !std::isfinite(power) || !(power > 0.0f)) return 0.0f;
    float s = c.share[static_cast<int>(foe)] * power;
    if (heavy) s *= c.heavy;
    if (met == Met::Landed) s *= c.landed;
    return s < 1.0f ? s : 1.0f;
}

enum class Grade : uint8_t { None, Light, Heavy, Break };
inline const char* Name(Grade g) {
    switch (g) {
        case Grade::Light: return "light";
        case Grade::Heavy: return "heavy";
        case Grade::Break: return "BREAK";
        default: return "none";
    }
}

struct Blow {
    float wear = 0.0f;   // points taken (the breaking hit's block damage when it breaks)
    float after = 0.0f;  // what is left of them
    bool breaks = false;
    Grade grade = Grade::None;
};

// What a blade hit does to `guard`. Nothing to one that is broken already, or to a person with no
// guard points. A hit past his guard is answered only by a break or a heavy: the hit itself is the
// game's reaction to the rest.
inline Blow Judge(const Config& c, Foe foe, const broken::Guard& guard, float power, bool heavy,
                  Met met) {
    Blow b;
    b.after = guard.left;
    const bool whole = guard.most > 0.0f && std::isfinite(guard.left) && guard.left > broken::kEmpty;
    if (!c.on || !std::isfinite(power)) return b;
    if (whole) {
        const float wear = guard.most * Share(c, foe, power, heavy, met);
        if (wear > 0.0f) {
            b.breaks = broken::Breaks(guard, wear);
            b.wear = b.breaks ? broken::BreakingBlock(guard, wear) : wear;
            b.after = broken::Left(guard, b.wear);
        }
    }
    if (b.breaks) b.grade = Grade::Break;
    else if (heavy || power >= c.heavyAt) b.grade = Grade::Heavy;
    else if (power >= c.solid && met == Met::Guard) b.grade = Grade::Light;
    return b;
}

inline const Ladder& LadderFor(const Config& c, Grade g) {
    static const Ladder none{};
    return g == Grade::Break ? c.broke : g == Grade::Heavy ? c.strong : g == Grade::Light ? c.light : none;
}
// A boss is never made to stumble (duels are scripted): the asks a boss may get.
inline bool AllowedFor(Foe foe, Ask ask) {
    return foe != Foe::Boss || (ask != Ask::Stumble && ask != Ask::BreakAnim);
}

// --- Each enemy's guard, kept ------------------------------------------------------------------

struct State {
    uintptr_t who = 0;
    uint64_t seenMs = 0;     // last met, told or hit
    uint64_t hitMs = 0;      // his guard points last went down
    float left = -1.0f;      // them at the last step
    uint64_t brokenMs = 0;   // his guard was first seen broken (0: it is not)
    uint64_t downUntil = 0;  // and cannot be raised before this (a heavy reaction)
    uint64_t reactMs = 0;    // his last reaction, and its grade
    Grade reacted = Grade::None;
    uint64_t recoverMs = 0;  // the last recovery step
    uint64_t upSince = 0;    // his guard has been up since (0: it is down)
    uint64_t upSeen = 0;     // and was last seen up
    uint32_t saidSwing = 0;  // the last swing whose reading was said (the log)
};

// A guard up again within this long is the same guarding (a frame or two of a closed tag).
inline constexpr uint64_t kSameUpMs = 400;
inline constexpr uint64_t kRecoverStepMs = 500;
inline constexpr uint64_t kForgetMs = 60000;

class Book {
public:
    static constexpr int kMost = 24;
    State* Find(uintptr_t who) {
        for (State& s : states_) {
            if (who && s.who == who) return &s;
        }
        return nullptr;
    }
    // Him, or a new page (the one seen longest ago is dropped).
    State* Of(uintptr_t who, uint64_t now) {
        if (!who) return nullptr;
        State* s = Find(who);
        if (!s) {
            s = &states_[0];
            for (State& o : states_) {
                if (!o.who) {
                    s = &o;
                    break;
                }
                if (o.seenMs < s->seenMs) s = &o;
            }
            *s = State{};
            s->who = who;
        }
        s->seenMs = now;
        return s;
    }
    void Clear() { *this = Book{}; }
    State* begin() { return states_; }
    State* end() { return states_ + kMost; }

private:
    State states_[kMost];
};

// Whether he cannot raise his guard now.
inline bool Down(const State* s, uint64_t now) {
    return s && (s->brokenMs != 0 || now < s->downUntil);
}

// Whether a reaction of `grade` may be asked now: a stronger one always, else once each gap.
inline bool MayReact(const Config& c, const State& s, Grade grade, uint64_t now) {
    if (grade == Grade::None) return false;
    return s.reactMs == 0 || now - s.reactMs >= c.gapMs || grade > s.reacted;
}
inline void NoteReact(const Config& c, State& s, Grade grade, uint64_t now) {
    s.reactMs = now;
    s.reacted = grade;
    if (grade == Grade::Heavy) s.downUntil = now + c.downMs;
}

// His guard window looked at now.
inline void NoteWindow(State& s, bool up, uint64_t now) {
    if (up) {
        if (s.upSince == 0 || now - s.upSeen > kSameUpMs) s.upSince = now;
        s.upSeen = now;
    } else if (s.upSince != 0 && now - s.upSeen > kSameUpMs) {
        s.upSince = 0;
    }
}
inline uint64_t UpFor(const State& s, uint64_t now) {
    return s.upSince && now >= s.upSince ? now - s.upSince : 0;
}

// What to do with his guard points now.
struct Step {
    bool set = false;        // set them to `to`
    float to = 0.0f;
    bool justBroke = false;  // his guard was found broken (by any of the player's hits)
    bool closes = false;     // it was open long enough: his guard is whole again
};
inline Step Tick(const Config& c, State& s, const broken::Guard& g, uint64_t now) {
    Step out;
    if (!c.on || !(g.most > 0.0f) || !std::isfinite(g.left) || !(g.health > 0.0f)) return out;
    if (s.left < 0.0f || g.left < s.left - 0.01f) s.hitMs = now;  // it was worn, by whatever
    s.left = g.left;
    if (broken::IsBroken(g)) {
        if (s.brokenMs == 0) {
            s.brokenMs = now;
            out.justBroke = true;
        } else if (now - s.brokenMs >= c.openMs) {
            s.brokenMs = 0;
            s.downUntil = 0;
            out.set = out.closes = true;
            out.to = s.left = g.most;
        }
        return out;
    }
    s.brokenMs = 0;  // the game gave it back itself
    if (c.recover > 0.0f && g.left < g.most && now - s.hitMs >= c.restMs &&
        now - s.recoverMs >= kRecoverStepMs) {
        s.recoverMs = now;
        const float to = g.left + g.most * c.recover * (static_cast<float>(kRecoverStepMs) / 1000.0f);
        out.set = true;
        out.to = s.left = to < g.most ? to : g.most;
    }
    return out;
}

// --- Guarding less ------------------------------------------------------------------------------

// Whether a shield bearer reads swing `swing` (and so may raise his guard for it): the same answer
// for the whole swing.
inline bool Reads(const Config& c, const State* s, uintptr_t who, uint32_t swing, uint64_t now) {
    if (!c.on) return true;
    if (Down(s, now)) return false;
    if (c.holdMs > 0 && s && UpFor(*s, now) >= c.holdMs) return false;
    uint64_t h = (static_cast<uint64_t>(who) >> 4) ^ (static_cast<uint64_t>(swing) * 0x9E3779B97F4A7C15ull);
    h ^= h >> 33;
    h *= 0xFF51AFD7ED558CCDull;
    h ^= h >> 33;
    return static_cast<float>(h % 1000) < c.reads * 1000.0f;
}

// Whether the shield at `shield` covers him against a blade from `from`: within `arc` degrees of
// the shield, seen from above around `place` (his feet), or of his front (`forward`) when the
// shield is too near his middle to tell. Unreadable: it does, as before.
inline bool Covers(const float place[3], const float forward[3], const float shield[3],
                   const float from[3], float arc) {
    float sx = shield[0] - place[0], sy = shield[1] - place[1];
    if (!(std::sqrt(sx * sx + sy * sy) >= 10.0f)) {
        sx = forward[0];
        sy = forward[1];
    }
    const float dx = from[0] - place[0], dy = from[1] - place[1];
    const float s = std::sqrt(sx * sx + sy * sy), d = std::sqrt(dx * dx + dy * dy);
    if (!std::isfinite(s + d) || !(s > 0.1f) || !(d > 1.0f)) return true;
    return (sx * dx + sy * dy) / (s * d) >= std::cos(arc * 3.14159265f / 180.0f);
}

// Whether a raised shield stops a blade of `power` (DamagePower.h): unless `shield_cut` says that
// one so strong cuts through.
inline bool ShieldHolds(const Config& c, float power) {
    return c.on && (!(c.shieldCut > 0.0f) || power < c.shieldCut);
}

// A swing of `power` into a broken guard finishes him: he is at `finish` of his most health or
// less. Never a boss.
inline bool Finishes(const Config& c, Foe foe, bool guardBroken, float health, float most, float power) {
    return c.on && guardBroken && foe != Foe::Boss && power >= c.solid && health > 0.0f &&
           std::isfinite(most) && most > 0.0f && health <= c.finish * most;
}

}  // namespace tsv::guardstagger
