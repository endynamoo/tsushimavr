#pragma once

// The stab's own animation (2026-12-11). The owner, after bout 293 (12:27:15, a Kage-Kubi blink
// to a Halberdman, a front tanto thrust into his throat in the slowdown): "can you look at how I
// try to stab that guy in the neck? I wanted it to play an animation from that kind of stab."
//
// The log: `lethal tanto: ... a thrust at 767 cm/s into the NECK; Jin 178 deg from the middle of
// his back; the blade 11 cm from his neck (his joint 10) ...; the right trigger not held: LETHAL:
// the mod's killing hit, no animation`. The lethal tanto (Backstab.h Choose) asks the game's
// assassination for a neck or head stab only with the trigger held, so the stab killed him with
// no animation, and Kage-Kubi's cut saw only that he died.
//
// What the game offers [logs on disk, RE-NOTES "How a reason picks the move", TANTO.md]:
//   - its stealth kills, the family 0F2E52D4 on Jin's hidden tanto (the carried thing of type 5):
//     0F2E52D49C0F3A98 (every logged yes, 25 of 30 in bouts 213 to 219) and 0F2E52D4830016D5
//     (5 of 30). Each is ONE ability key: the same key played from the front (the live tune of
//     2026-12-10 14:30, `backstab cone 180`) and from behind, with the same clip, so the paired
//     animation for the side is the game's own pick inside the ability; the mod cannot name a
//     front or back clip, only which key it asks first;
//   - the end of suffering 7C81438F87D68CB5 on the same thing: Jin's stab down into a DOWNED
//     enemy (DirectAsk.h EndSuffering);
//   - the katana's finisher and execution (keys learned from the game's own plan for the mod's
//     X, DirectAsk.h): the katana's killing stab already goes there (RealHit's finisher path).
// So each kind of stab is classified (Classify: where on him, from which side, which way the
// blade went), and a kill-eligible stab (Reason) asks the game's move for it (RequestOf), its
// key order per kind settable in tanto.txt (`anim <kind> <hex> ...`, for when the probe of the
// hidden tanto's rows, `stab anim: probe`, shows more stealth-kill keys). The mod's own killing
// hit stays the fallback when the game refuses. Every decision is logged (`stab anim:` lines).
//
// tanto.txt words (on with tanto.txt; no word: the defaults):
//   anim on|off            the stab's animation (on)
//   anim lethal on|off     a lethal neck or head stab with no other reason asks the animation too
//                          (on: the owner, 2026-12-11); off: 2026-12-10's trade-off (no trigger,
//                          no animation: the instant kill)
//   anim suffering on|off  a tanto stab into a downed enemy ends his suffering (on)
//   anim <kind> <hex> [<hex> ...]  the stealth-kill keys asked for that kind, in order (up to 4;
//                          kinds: throat nape head heart back belly above)
//
// No game or Windows code here (stab_anim_selftest).

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "game/Backstab.h"

namespace tsv::stabanim {

// --- Where the stab went ------------------------------------------------------------------------
enum class Kind : uint8_t {
    None,    // not a lethal spot (Backstab.h PartOf found none)
    Throat,  // the neck, from his front half
    Nape,    // the neck, from his back half
    Head,    // the head
    Heart,   // the chest from the front: the neck down to kHeartDrop below it
    Back,    // the back, from behind (Backstab.h Part::Back)
    Belly,   // the body from the front, below the chest
    Above,   // straight down (the blade going down steeply) into his neck, shoulders or chest
};
inline constexpr int kKinds = 8;

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::None: return "none";
        case Kind::Throat: return "THROAT (the neck from the front)";
        case Kind::Nape: return "NAPE (the neck from behind)";
        case Kind::Head: return "HEAD";
        case Kind::Heart: return "HEART (the chest from the front)";
        case Kind::Back: return "BACK (from behind)";
        case Kind::Belly: return "BELLY (the body from the front)";
        case Kind::Above: return "ABOVE (straight down)";
    }
    return "?";
}
// tanto.txt's word for each kind.
inline const char* KindWord(Kind k) {
    switch (k) {
        case Kind::None: return "none";
        case Kind::Throat: return "throat";
        case Kind::Nape: return "nape";
        case Kind::Head: return "head";
        case Kind::Heart: return "heart";
        case Kind::Back: return "back";
        case Kind::Belly: return "belly";
        case Kind::Above: return "above";
    }
    return "?";
}
inline bool KindOfWord(const std::string& w, Kind* out) {
    for (int i = 1; i < kKinds; ++i) {
        const Kind k = static_cast<Kind>(i);
        if (w == KindWord(k)) {
            *out = k;
            return true;
        }
    }
    return false;
}

inline constexpr float kFrontAngle = 90.0f;   // BackAngle above this: from his front half
inline constexpr float kHeartDrop = 40.0f;    // cm below his neck: still the chest
inline constexpr float kDownSteep = 0.7f;     // the blade's way at least this far down (45 deg)
inline constexpr float kAboveRise = 15.0f;    // "above": at most this far over his neck
inline constexpr float kAboveDrop = 45.0f;    // ... and at most this far under it

struct Stab {
    backstab::Part part = backstab::Part::None;  // Backstab.h PartOf
    float backAngle = NAN;  // Backstab.h BackAngle (0 behind him, 180 in front)
    float underNeck = NAN;  // cm the meeting point is under his neck (negative: over it)
    float move[3] = {NAN, NAN, NAN};  // the blade's way where it met him (any length)
};

// The blade's way down, -1 (straight down) to 1 (straight up); NaN if it has none.
inline float DownOf(const float move[3]) {
    const float n = std::sqrt(move[0] * move[0] + move[1] * move[1] + move[2] * move[2]);
    if (!std::isfinite(n) || n < 1e-4f) return NAN;
    return move[2] / n;
}

inline bool FromFront(float backAngle) { return std::isfinite(backAngle) && backAngle > kFrontAngle; }

inline Kind Classify(const Stab& s) {
    if (s.part == backstab::Part::None) return Kind::None;
    // Straight down into the neck, the shoulders or the chest: from above, any side.
    const float down = DownOf(s.move);
    if (std::isfinite(down) && down <= -kDownSteep && std::isfinite(s.underNeck) &&
        s.underNeck >= -kAboveRise && s.underNeck <= kAboveDrop &&
        s.part != backstab::Part::Head) {
        return Kind::Above;
    }
    switch (s.part) {
        case backstab::Part::Neck:
            // An unknown side is the throat: the game's own pick decides the side anyway.
            return std::isfinite(s.backAngle) && !FromFront(s.backAngle) ? Kind::Nape
                                                                          : Kind::Throat;
        case backstab::Part::Head: return Kind::Head;
        case backstab::Part::Back: return Kind::Back;
        case backstab::Part::Body:
            if (!FromFront(s.backAngle)) return Kind::Back;  // a body stab from behind
            return std::isfinite(s.underNeck) && s.underNeck <= kHeartDrop ? Kind::Heart
                                                                           : Kind::Belly;
        default: return Kind::None;
    }
}

// --- Whether it is a kill the game's move may play -------------------------------------------
enum class Reason : uint8_t {
    None,       // none: the lethal tanto's own rules (Backstab.h Choose)
    KageCut,    // Kage-Kubi's cut: the stab on its target in its window
    Downed,     // he is down, suffering
    Unaware,    // he is not fighting Jin (a stealth kill)
    Staggered,  // his guard is broken (finisher-eligible)
    Killing,    // the stab kills him (the lethal neck or head stab, or its own damage)
};

inline const char* ReasonName(Reason r) {
    switch (r) {
        case Reason::None: return "no kill reason";
        case Reason::KageCut: return "Kage-Kubi's cut";
        case Reason::Downed: return "he is DOWN";
        case Reason::Unaware: return "he is UNAWARE";
        case Reason::Staggered: return "his guard is BROKEN";
        case Reason::Killing: return "the stab KILLS";
    }
    return "?";
}

struct Target {
    bool kageCut = false;
    bool downed = false;
    bool unaware = false;
    bool staggered = false;
    bool kills = false;  // the stab's own hit kills, or the lethal tanto makes it a kill
};

// The strongest reason first.
inline Reason ReasonOf(const Target& t) {
    if (t.kageCut) return Reason::KageCut;
    if (t.downed) return Reason::Downed;
    if (t.unaware) return Reason::Unaware;
    if (t.staggered) return Reason::Staggered;
    if (t.kills) return Reason::Killing;
    return Reason::None;
}

// --- What is asked of the game ------------------------------------------------------------------
enum class Request : uint8_t {
    None,          // nothing: the mod's rules as before
    Assassination, // the hidden tanto's stealth kill, by key (RealHit.cpp AskBackstab)
    EndSuffering,  // the hidden tanto's end of suffering (DirectAsk.h EndSuffering)
    Finisher,      // the katana's finisher (RealHit's finisher path, as before)
    Execution,     // the katana's execution into a broken guard (as before)
};

inline const char* RequestName(Request r) {
    switch (r) {
        case Request::None: return "nothing (the mod's own rules)";
        case Request::Assassination: return "the game's ASSASSINATION (its paired kill)";
        case Request::EndSuffering: return "the game's END OF SUFFERING";
        case Request::Finisher: return "the game's FINISHER";
        case Request::Execution: return "the game's EXECUTION";
    }
    return "?";
}

inline constexpr uint64_t kStealthA = 0x0F2E52D49C0F3A98ull;  // 25 of 30 (bouts 213 to 219)
inline constexpr uint64_t kStealthB = 0x0F2E52D4830016D5ull;  // 5 of 30
inline constexpr uint64_t kEndSuffering = 0x7C81438F87D68CB5ull;
inline constexpr int kMostKeys = 4;

struct Config {
    bool on = true;
    bool lethal = true;     // `anim lethal`: a lethal stab with no other reason asks it too
    bool suffering = true;  // `anim suffering`: the tanto ends a downed enemy's suffering
    // `anim <kind> <hex> ...`: the keys asked per kind (index Kind), 0 ends; none given: the
    // defaults (KeysFor).
    uint64_t keys[kKinds][kMostKeys] = {};
};

// The stealth-kill keys asked for `k`, in order; their count. The defaults: the logged yes first.
inline int KeysFor(const Config& c, Kind k, uint64_t out[kMostKeys]) {
    const int i = static_cast<int>(k);
    int n = 0;
    if (i > 0 && i < kKinds) {
        for (int j = 0; j < kMostKeys && c.keys[i][j]; ++j) out[n++] = c.keys[i][j];
    }
    if (n == 0) {
        out[n++] = kStealthA;
        out[n++] = kStealthB;
    }
    return n;
}

// The move for this stab: the tanto's (`tanto`) or the katana's. The tanto: a downed enemy's
// end of suffering (with `anim suffering`), else the assassination for any reason. The katana:
// what its finisher path asks (the end of suffering, the execution into a broken guard, the
// finisher of a killing stab); never an assassination (the tanto's alone, Tanto.h).
inline Request RequestOf(const Config& c, Kind k, Reason r, bool tanto) {
    if (!c.on || k == Kind::None || r == Reason::None) return Request::None;
    if (r == Reason::Downed) {
        return !tanto || c.suffering ? Request::EndSuffering : Request::None;
    }
    if (tanto) {
        if (r == Reason::Killing && !c.lethal) return Request::None;
        return Request::Assassination;
    }
    if (r == Reason::Staggered) return Request::Execution;
    if (r == Reason::Killing || r == Reason::KageCut) return Request::Finisher;
    return Request::None;  // the katana on an unaware enemy: no assassination
}

// The lethal tanto's act (Backstab.h Choose's `base`) with the stab's animation: an eligible
// stab asks the game's assassination; the rest is as Choose said.
inline backstab::Act Upgrade(backstab::Act base, Request req) {
    if (req == Request::Assassination) return backstab::Act::AskGame;
    return base;
}

// The words, from tanto.txt's word list (Tanto.h Parse): at words[i] == "anim". Returns how many
// words after it were used.
inline int ParseWords(const std::string* words, int count, int i, Config* c) {
    if (i + 1 >= count) return 0;
    const std::string& w = words[i + 1];
    if (w == "on" || w == "off") {
        c->on = w == "on";
        return 1;
    }
    if ((w == "lethal" || w == "suffering") && i + 2 < count &&
        (words[i + 2] == "on" || words[i + 2] == "off")) {
        (w == "lethal" ? c->lethal : c->suffering) = words[i + 2] == "on";
        return 2;
    }
    Kind k = Kind::None;
    if (!KindOfWord(w, &k)) return 0;
    const int at = static_cast<int>(k);
    int n = 0, used = 1;
    for (int j = i + 2; j < count && n < kMostKeys; ++j) {
        std::string s = words[j];
        if (s.size() > 2 && s[0] == '0' && s[1] == 'x') s = s.substr(2);
        if (s.empty() || s.size() > 16) break;
        bool hex = true;
        for (char ch : s) hex = hex && std::isxdigit(static_cast<unsigned char>(ch));
        if (!hex) break;
        const uint64_t key = std::strtoull(s.c_str(), nullptr, 16);
        if (!key) break;
        c->keys[at][n++] = key;
        ++used;
    }
    for (int j = n; j < kMostKeys; ++j) c->keys[at][j] = 0;
    return used;
}

// Whether a key is one of the stealth kills' family (Tanto.h kAssassinationFamily).
inline bool StealthFamily(uint64_t key) {
    return key != 0 && static_cast<uint32_t>(key >> 32) == 0x0F2E52D4u;
}

}  // namespace tsv::stabanim
