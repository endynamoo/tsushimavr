#pragma once

// EnemyAI's React part (docs/ENEMY-REACTIONS.md, docs/ENEMY-AI-TRACE.md): what an enemy answers to
// one of the player's VR swings, decided ONCE for the swing, so that what he plays and what the
// blade does agree. The owner, 2026-12-18: "Enemy hit reactions need work, I hit enemies and hear
// them guard but reaction is dodge, hurt, or disconnected guard. We also need to add the ability
// for enemies to soft parry you." Then, the same evening: "Enemy AI class is not correct we need
// to trace the games AI and understand it better look at the footage they just want to get hit or
// dodge like crazy or an archer does an invisible guard."
//
// The trace (docs/ENEMY-AI-TRACE.md) found the three faults in the first version of this file:
//   - "dodge like crazy": every told swing rolled enemy_dodge.txt's chance (0.93 in the owner's
//     folder) for every light kind, archers too, at up to 450 cm (the median dodge was asked at
//     380 cm, 38 of 50 at 300 cm or more: swings that could not reach him);
//   - "just want to get hit": a man not dodging had no defence of his own. The game raises his
//     guard for an incoming attack 1/6 to 1/3 s before its impact (+0xA87F03), the told swing
//     reaches him about 0.1 s after it is told, and his ring entry is closed at the contact: the
//     game's guard came after the hit or never;
//   - "an archer does an invisible guard": the soft parry (and the chase's parry at chance 1) went
//     to archers, whose "Reversed" is a shared blocked-recoil clip, started AT the contact: sparks
//     off a man holding his bow at his side; and the dodge's "safe" 700 ms let the blade pass
//     through a body with nothing happening.
// Now:
//   1. At the swing's start `Plan` gives his ANSWER and its SOURCE: the game's (his guard window is
//      open: his own guard pose answers) or the mod's, mapped from the game's rhythm (his class's
//      data: no standing reaction for swords, spears and shields, a react mode after Jin's attack
//      ends on him). Only within reach. Only what his class can show (Style, CanOf). A guard or a
//      soft parry of the mod's is SHOWN at once (his own Blocked or Reversed reaction, started at
//      the swing's start, EnemyAIReactGame.cpp), and the game is not told the swing beside it.
//   2. At the blade's contact `Decide` gives the swing's one OUTCOME on him, and keeps it. Never a
//      guard or a parry that was not shown before the blade came.
//
// No game or Windows code here (tests/enemy_react_selftest.cpp); the game side is
// EnemyAIReactGame.cpp, which RealHit.cpp and EnemyDodge.cpp ask.

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/EnemyAI.h"

namespace tsv::enemyai::react {

// --- The words (enemy_react.txt) ---------------------------------------------------------------

inline constexpr float kParryDefault = 0.15f;   // his soft parry's chance a swing (a parry style)
inline constexpr float kRepeatDefault = 0.15f;  // more for each identical swing in a row
inline constexpr float kMostDefault = 0.7f;     // the chance never above this
inline constexpr int kChaseDefault = 1;         // dodges caught in a chain before he parries
inline constexpr float kDodgeCmDefault = 280.0f;  // how far a sidestep should carry him (cm)
// 0 (was 700): a blade that touches him in his dodge touches him. The "safe" miss let the blade
// pass through a body with nothing happening (bout 399 15:47:23.192 DODGED, and 150 ms later
// `blade in body: the katana: a press on 2F7AE0B6000's chest`).
inline constexpr uint64_t kSafeMsDefault = 0;
inline constexpr float kReachDefault = 300.0f;      // no dodge or parry for a swing told farther (cm)
inline constexpr uint64_t kAlertMsDefault = 4000;   // his react mode after Jin's attack ends on him
inline constexpr float kDefendDefault = 0.8f;       // an alerted sword, spear or shield man defends
inline constexpr float kArcherDefault = 0.4f;       // an alerted bow or bomb man steps back
inline constexpr uint64_t kDodgeGapDefault = 3000;  // ms between two dodges of his
inline constexpr float kFirstDefault = 0.0f;        // a normal man defends a swing before he is alerted
// The owner, 2026-12-28 (bout 411): "I can spam attacks and the enemy should be able to soft parry me or dodge and
// counter attack me". The log: 49 of about 120 swings were answered "he is attacking: his attack goes on", the most
// common answer by far (47 of them not a hurt read as an attack), 1 soft parry and 1 dodge in all. In a big fight
// almost everybody is in an attack, so a man who is may now break it off while its blade is not yet striking.
inline constexpr float kBreakOffDefault = 0.55f;   // he breaks his attack off to parry or guard
inline constexpr float kCounterDefault = 0.7f;     // after his parry or his dodge he strikes back at once
inline constexpr float kCounterGuardShare = 0.5f;  // of that, after his guard
inline constexpr uint64_t kStrikeBackMs = 1500;    // how long his next attack may start past his turn
// No answer this soon after the blade landed on him: his hurt plays. The tail of the cut that hit
// him (or the other hand's blade) is a new swing number, a contact lets it be told at once, and that
// very contact had made him alerted: bout 405 18:15:06.165 HURT, and 69 ms later "alerted (the blade
// on him 79 ms ago)", his Blocked reaction started over his hurt. Of the 11 guards the mod raised on
// 2026-12-18, 4 came 67, 69, 133 and 152 ms after a hit; the next answer to a real second cut came
// after 308 ms (docs/COMBAT-STATES.md). 0: off.
inline constexpr uint64_t kHurtHoldMsDefault = 250;
// His hurt (HurtReact.h, the owner after bout 401): the way the blow drove him, and its sound.
inline constexpr int kHurtSoundOff = 0, kHurtSoundMissing = 1, kHurtSoundAlways = 2;
inline constexpr float kFlinchMost = 3.0f;           // `flinch`: up to the most power there is

struct Settings {
    bool on = true;
    float parry = kParryDefault;
    float repeat = kRepeatDefault;
    float most = kMostDefault;
    int chase = kChaseDefault;     // 0: never parries out of a chase
    float dodgeCm = kDodgeCmDefault;  // 0: the game's own reach
    uint64_t safeMs = kSafeMsDefault;  // 0: a dodge never makes the blade miss
    bool front = true;             // his guard pose up covers his front (no blade-on-weapon test)
    float reachCm = kReachDefault;    // 0: any told swing may be dodged or parried, at any distance
    uint64_t alertMs = kAlertMsDefault;  // 0: never alerted
    float defend = kDefendDefault;
    float archer = kArcherDefault;
    uint64_t dodgeGapMs = kDodgeGapDefault;
    float first = kFirstDefault;
    uint64_t hurtHoldMs = kHurtHoldMsDefault;  // 0: he may guard the moment after he was hit
    bool hurtWay = true;                  // his Stumble goes the way the blow drove him
    int hurtSound = kHurtSoundMissing;    // the game's flesh cue when none of the game's was heard
    float flinchBelow = 0.0f;             // a blow under this power gets his Flinch (0: never)
    float breakOff = kBreakOffDefault;    // 0: an attack of his always goes on
    float counter = kCounterDefault;      // 0: he waits for his turn after a parry or a dodge
    bool operator==(const Settings& o) const {
        return on == o.on && parry == o.parry && repeat == o.repeat && most == o.most &&
               chase == o.chase && dodgeCm == o.dodgeCm && safeMs == o.safeMs && front == o.front &&
               reachCm == o.reachCm && alertMs == o.alertMs && defend == o.defend &&
               archer == o.archer && dodgeGapMs == o.dodgeGapMs && first == o.first &&
               hurtHoldMs == o.hurtHoldMs &&
               hurtWay == o.hurtWay && hurtSound == o.hurtSound && flinchBelow == o.flinchBelow &&
               breakOff == o.breakOff && counter == o.counter;
    }
};

// "off" (or "no"); "parry <0..1>", "repeat <0..1>", "most <0..1>", "chase <0..5>",
// "dodge_cm <0 or 100..600>", "safe <0..1500>", "front yes|no", "reach <0 or 150..600>",
// "alert <0..15000>", "defend <0..1>", "archer <0..1>", "dodge_gap <0..10000>", "first <0..1>",
// "hurt_hold <0..1000>", "hurt_way yes|no", "hurt_sound yes|no|always", "flinch <0..3>" (HurtReact.h).
// "break_off <0..1>", "counter <0..1>". Anything else is left alone.
inline Settings Parse(const std::string& text, bool exists) {
    Settings s;
    if (!exists) {
        return s;  // shipped on: no file is the defaults
    }
    std::string words[64];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < 64; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (ch == '#') {
            while (i < text.size() && text[i] != '\n') ++i;
        }
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',' || ch == '=' || ch == '#') {
            if (!word.empty()) {
                words[count++] = word;
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    const auto number = [](const std::string& w, float* out) {
        char* end = nullptr;
        const float v = std::strtof(w.c_str(), &end);
        if (!end || *end != '\0' || !std::isfinite(v)) return false;
        *out = v;
        return true;
    };
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        if (w == "off" || w == "no") {
            if (i == 0 || (words[i - 1] != "front" && words[i - 1] != "hurt_way" && words[i - 1] != "hurt_sound")) {
                s.on = false;
            }
            continue;
        }
        if (i + 1 >= count) continue;
        float v = 0.0f;
        const std::string& next = words[i + 1];
        if (w == "front") {
            s.front = !(next == "no" || next == "off" || next == "0");
        } else if (w == "hurt_way") {
            s.hurtWay = !(next == "no" || next == "off" || next == "0");
        } else if (w == "hurt_sound") {
            s.hurtSound = next == "always"                               ? kHurtSoundAlways
                          : (next == "no" || next == "off" || next == "0") ? kHurtSoundOff
                                                                          : kHurtSoundMissing;
        } else if (!number(next, &v)) {
            continue;
        } else if (w == "parry" && v >= 0.0f && v <= 1.0f) {
            s.parry = v;
        } else if (w == "repeat" && v >= 0.0f && v <= 1.0f) {
            s.repeat = v;
        } else if (w == "most" && v >= 0.0f && v <= 1.0f) {
            s.most = v;
        } else if (w == "chase" && v >= 0.0f && v <= 5.0f) {
            s.chase = static_cast<int>(v);
        } else if (w == "dodge_cm" && (v == 0.0f || (v >= 100.0f && v <= 600.0f))) {
            s.dodgeCm = v;
        } else if (w == "safe" && v >= 0.0f && v <= 1500.0f) {
            s.safeMs = static_cast<uint64_t>(v);
        } else if (w == "reach" && (v == 0.0f || (v >= 150.0f && v <= 600.0f))) {
            s.reachCm = v;
        } else if (w == "alert" && v >= 0.0f && v <= 15000.0f) {
            s.alertMs = static_cast<uint64_t>(v);
        } else if (w == "defend" && v >= 0.0f && v <= 1.0f) {
            s.defend = v;
        } else if (w == "archer" && v >= 0.0f && v <= 1.0f) {
            s.archer = v;
        } else if (w == "dodge_gap" && v >= 0.0f && v <= 10000.0f) {
            s.dodgeGapMs = static_cast<uint64_t>(v);
        } else if (w == "first" && v >= 0.0f && v <= 1.0f) {
            s.first = v;
        } else if (w == "hurt_hold" && v >= 0.0f && v <= 1000.0f) {
            s.hurtHoldMs = static_cast<uint64_t>(v);
        } else if (w == "flinch" && v >= 0.0f && v <= kFlinchMost) {
            s.flinchBelow = v;
        } else if (w == "break_off" && v >= 0.0f && v <= 1.0f) {
            s.breakOff = v;
        } else if (w == "counter" && v >= 0.0f && v <= 1.0f) {
            s.counter = v;
        }
    }
    return s;
}

// --- His style: what his class can show (docs/ENEMY-AI-TRACE.md section 4) ----------------------
//
// [live] Each class's own data, logged by the node watcher (`defend: class N (Name): ...`, bouts
// 2xx to 399): every sword, spear and shield class has 6 or 7 react sets and NO standing set
// (nothing to play against a first attack); archers 1 react set, no rules, 1 standing set; heavies
// no react set, 1 standing set. After Jin's attack ends on him with Damage or Blocked, a sword,
// spear or shield man's own response (chance 1.00, after 0 hits) puts him in his react mode (node
// state 6). So the game's rhythm is: the first blow on a man not yet fought lands, then he defends.
// [live, the outcome table +0xB4ED70] An archer has no parry of his own: the Eaglemaster's
// "Reversed (10)" is 3085C082E91FC119, the resource a DualSword and an Archer play as their Blocked
// (9); a DualSword's Reversed is his own, 7249C15E51E08C35. [live] No archer's guard window was
// seen open in bouts 388 to 399 (0 of 33 told swings).

enum class Style : uint8_t { None, Sword, Dual, Spear, Shield, Archer, Grenadier, Heavy };

inline const char* StyleName(Style s) {
    switch (s) {
        case Style::Sword: return "sword";
        case Style::Dual: return "two swords";
        case Style::Spear: return "spear";
        case Style::Shield: return "shield";
        case Style::Archer: return "bow";
        case Style::Grenadier: return "bombs";
        case Style::Heavy: return "heavy";
        case Style::None: break;
    }
    return "none";
}

// His style from his class: the game's role flags (EnemyAI.h Classify), then his class's name for
// the melee ones (AnimalKind.h: "...Shieldman", "Spearman", "Halberdman", "Pikeman", "DualSword...").
inline Style StyleOf(int32_t archetype, const Who& w) {
    switch (w.kind) {
        case Kind::Archer: return Style::Archer;
        case Kind::Grenadier: return Style::Grenadier;
        case Kind::Brute: return Style::Heavy;
        case Kind::Melee: break;
        default: return Style::None;
    }
    const char* name = animal::Name(archetype);
    const auto has = [name](const char* part) { return std::strstr(name, part) != nullptr; };
    if (has("Shieldman")) return Style::Shield;
    if (has("Spearman") || has("Halberdman") || has("Pikeman")) return Style::Spear;
    if (has("DualSword")) return Style::Dual;
    return Style::Sword;
}

// What an alerted man of this style does with a swing he defends: the shares of his guard (his own
// Blocked reaction, raised at the swing's start), his soft parry (his own Reversed) and his sidestep
// (for a bow or bombs: his step back). [guess, tunable through `defend` and `archer`; the game's
// react sets hold the real mix, which only a live read of their rows would show.]
struct Can {
    float guard = 0.0f;
    float parry = 0.0f;
    float dodge = 0.0f;
};
inline Can CanOf(Style s) {
    switch (s) {
        case Style::Sword: return {0.55f, 0.30f, 0.15f};
        case Style::Dual: return {0.30f, 0.35f, 0.35f};
        case Style::Spear: return {0.45f, 0.25f, 0.30f};
        case Style::Shield: return {1.0f, 0.0f, 0.0f};
        case Style::Archer:
        case Style::Grenadier: return {0.0f, 0.0f, 1.0f};
        case Style::Heavy:
        case Style::None: break;
    }
    return {};
}

// His soft parry's share: 0 for a class with no parry of its own (a bow, bombs, a shield, a heavy,
// animals); else 1, an elite 1.5, a boss 2.
inline float ParryShare(Style s, eliteboss::Rank rank) {
    if (CanOf(s).parry <= 0.0f) return 0.0f;
    return rank == eliteboss::Rank::Boss ? 2.0f : rank == eliteboss::Rank::Elite ? 1.5f : 1.0f;
}

// [live] The shared recoil clip the outcome table gives a class with no parry of its own as its
// "Reversed (10)" (the Eaglemaster), and DualSwords and Archers as their Blocked (9).
inline constexpr uint64_t kSharedRecoil = 0x3085C082E91FC119ull;
// Whether his Reversed (10) is a parry of his own: there, not his Blocked (9), not the shared recoil.
inline bool OwnParry(uint64_t reversed, uint64_t blocked) {
    return reversed != 0 && reversed != blocked && reversed != kSharedRecoil;
}

// How likely he defends a swing: alerted, `defend` (a bow or bombs: `archer`), an elite or a boss
// x1.15; not alerted, `first` (a sword, spear or shield elite at least 0.3, a boss 0.5). [guess for
// the ranks]
inline float DefendChance(const Settings& s, Style style, eliteboss::Rank rank, bool alerted) {
    if (style == Style::None || style == Style::Heavy) return 0.0f;
    const bool ranged = style == Style::Archer || style == Style::Grenadier;
    float c = alerted ? (ranged ? s.archer : s.defend) : s.first;
    if (!alerted && !ranged) {
        if (rank == eliteboss::Rank::Elite) c = std::fmax(c, 0.3f);
        if (rank == eliteboss::Rank::Boss) c = std::fmax(c, 0.5f);
    }
    if (alerted && rank != eliteboss::Rank::Normal) c = std::fmin(1.0f, c * 1.15f);
    return c;
}

// --- The swing's shape: "identical swings" -----------------------------------------------------

enum class Shape : uint8_t { Unknown, Thrust, Down, Up, LeftToRight, RightToLeft };

inline const char* ShapeName(Shape s) {
    switch (s) {
        case Shape::Thrust: return "thrust";
        case Shape::Down: return "downward cut";
        case Shape::Up: return "rising cut";
        case Shape::LeftToRight: return "cut from his left";
        case Shape::RightToLeft: return "cut from his right";
        case Shape::Unknown: break;
    }
    return "unknown";
}

// The blade tip's velocity (cm/s, world, z up) seen by him: `toJin` (x, y) from him to Jin.
// A thrust goes at him (against toJin) more than across or up and down; otherwise the larger of
// up/down and across names it. "His left" is counterclockwise of his facing Jin.
inline Shape ShapeOf(const float velocity[3], const float toJin[2]) {
    const float j = std::sqrt(toJin[0] * toJin[0] + toJin[1] * toJin[1]);
    const float speed = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1] +
                                  velocity[2] * velocity[2]);
    if (!(j > 1.0f) || !(speed > 50.0f) || !std::isfinite(j + speed)) {
        return Shape::Unknown;
    }
    const float f[2] = {toJin[0] / j, toJin[1] / j};  // his front (toward Jin)
    const float at = -(velocity[0] * f[0] + velocity[1] * f[1]);  // toward him
    // His left: the front turned counterclockwise.
    const float across = velocity[0] * -f[1] + velocity[1] * f[0];  // + toward his left
    const float vertical = velocity[2];
    if (at > std::fabs(across) && at > std::fabs(vertical)) {
        return Shape::Thrust;
    }
    if (std::fabs(vertical) >= std::fabs(across)) {
        return vertical < 0.0f ? Shape::Down : Shape::Up;
    }
    // Moving toward his left: it came from his right.
    return across > 0.0f ? Shape::RightToLeft : Shape::LeftToRight;
}

// --- His answer at the swing's start, and the swing's outcome ----------------------------------

enum class Answer : uint8_t { None, Guard, Dodge, Parry };

inline const char* AnswerName(Answer a) {
    switch (a) {
        case Answer::Guard: return "guard";
        case Answer::Dodge: return "dodge";
        case Answer::Parry: return "soft parry";
        case Answer::None: break;
    }
    return "none";
}

// Who decided his answer: the game (his own guard pose is up) or the mod (mapped from the game's
// rhythm: shown by his own reaction, or EnemyDodge's sidestep).
enum class Source : uint8_t { None, Game, Mod };

inline const char* SourceName(Source s) {
    return s == Source::Game ? "the game's" : s == Source::Mod ? "the mod's" : "nobody's";
}

// The reaction the game side must start at once for the answer to be seen before the blade comes:
// 9 his Blocked (the mod's guard), 10 his Reversed (his soft parry), -1 none (his own guard pose is
// up already, his sidestep is EnemyDodge's, or he takes what comes).
inline constexpr int kShowBlocked = 9, kShowReversed = 10;
inline int ShowCode(Answer a, Source src) {
    if (a == Answer::Parry) return kShowReversed;
    if (a == Answer::Guard && src == Source::Mod) return kShowBlocked;
    return -1;
}

enum class Outcome : uint8_t { None, Guarded, Parried, Dodged, Hurt, Staggered, Broken, CutThrough };
inline constexpr int kOutcomes = 8;

inline const char* OutcomeName(Outcome o) {
    switch (o) {
        case Outcome::Guarded: return "GUARDED";
        case Outcome::Parried: return "PARRIED";
        case Outcome::Dodged: return "DODGED";
        case Outcome::Hurt: return "HURT";
        case Outcome::Staggered: return "STAGGERED";
        case Outcome::Broken: return "BROKEN";
        case Outcome::CutThrough: return "CUT THROUGH";
        case Outcome::None: break;
    }
    return "none";
}

// Whether the blade did him harm (the outcomes the game shows as his hurt).
inline bool Landed(Outcome o) {
    return o == Outcome::Hurt || o == Outcome::Staggered || o == Outcome::Broken ||
           o == Outcome::CutThrough;
}

// --- His memory ---------------------------------------------------------------------------------

inline constexpr uint64_t kChainMs = 5000;   // a chase: his dodges and hits within this
inline constexpr float kCloseCm = 230.0f;    // the player this near after his dodge: caught up
inline constexpr uint64_t kRepeatMs = 3000;  // an identical swing within this is "in a row"
inline constexpr uint64_t kAfterGuardMs = 800;  // he just guarded: he stays in his guard
inline constexpr uint64_t kAfterParryMs = 1500;  // no second parry so soon (his counter's time)
inline constexpr uint64_t kShownMs = 900;   // a reaction the mod started is his "move" this long
// A swing's answer carries to the next swing number or two this long, when the told one met nobody:
// the swing counter splits a VR swing into its wind-up and its cut (bout 93), and the arbiter tells
// only the first of them (kAnnounceGapMs). Bouts 388-399: 34 of 85 contacts that had an answer near
// came on the swing after the told one, and found "his answer at its start: none".
inline constexpr uint64_t kCarryMs = 800;
inline constexpr uint32_t kCarrySwings = 2;
inline constexpr int kKept = 4;
inline constexpr uint64_t kTooLateMs = 80;  // a dodge this young does not take him out of the blade's way

struct Memory {
    uintptr_t person = 0;
    uint64_t seen = 0;
    uint64_t dodges[kKept] = {};  // when his sidesteps started, newest first
    uint64_t hits[kKept] = {};    // when the blade landed on him, newest first
    uint64_t guardedAt = 0;       // his guard stopped a swing
    uint64_t parriedAt = 0;
    Shape shape = Shape::Unknown;  // the last swing's
    uint64_t shapeAt = 0;
    int same = 0;                 // identical swings in a row (1: this one alone)
    uint32_t planSwing = 0;       // the swing his answer is for
    uint64_t planAt = 0;
    uint32_t planUsed = 0;        // the swing whose contact took his answer (0: none yet)
    Answer plan = Answer::None;
    Source source = Source::None;
    uint32_t shownSwing = 0;      // the swing whose answer the mod showed at its start
    Answer shown = Answer::None;  // Guard (his Blocked) or Parry (his Reversed), started
    uint64_t shownAt = 0;
    uint32_t brokeOff = 0;        // the swing he broke an attack of his off for
    uint32_t swing = 0;           // the swing whose outcome is kept
    Outcome outcome = Outcome::None;
};

inline void Push(uint64_t list[kKept], uint64_t now) {
    for (int i = kKept - 1; i > 0; --i) list[i] = list[i - 1];
    list[0] = now;
}

inline int Within(const uint64_t list[kKept], uint64_t now, uint64_t ms) {
    int n = 0;
    for (int i = 0; i < kKept; ++i) n += list[i] != 0 && now >= list[i] && now - list[i] <= ms;
    return n;
}

// Whether his answer (planned for `m.planSwing`) is the one for a contact of `swing` now: the same
// swing, or one of the next kCarrySwings within kCarryMs when the told one met nobody yet.
inline bool PlanApplies(const Memory& m, uint32_t swing, uint64_t now) {
    if (m.planSwing == 0 && m.planAt == 0) return false;
    if (m.planSwing == swing) return true;
    return m.planAt != 0 && swing > m.planSwing && swing - m.planSwing <= kCarrySwings && now >= m.planAt &&
           now - m.planAt <= kCarryMs && (m.planUsed == 0 || m.planUsed == swing);
}

// What the mod showed for his answer (Guard: his Blocked, Parry: his Reversed), if it applies to
// `swing` now; else None.
inline Answer ShownOf(const Memory& m, uint32_t swing, uint64_t now) {
    return m.shown != Answer::None && m.shownSwing == m.planSwing && PlanApplies(m, swing, now) ? m.shown
                                                                                                 : Answer::None;
}

// When Jin's attack last ended ON him with a contact (the blade landed, or his guard or parry took
// it): what puts a sword, spear or shield man in his react mode in the game. 0: never.
inline uint64_t LastMet(const Memory& m) {
    uint64_t t = m.hits[0];
    if (m.guardedAt > t) t = m.guardedAt;
    if (m.parriedAt > t) t = m.parriedAt;
    return t;
}

// The blade landed on him moments ago: his hurt plays, so he answers no swing now, and RealHit.cpp's
// Aim does not tell the game of one either (its own guard for it would cover his hurt just the same).
inline bool InHurt(const Settings& s, const Memory& m, uint64_t now) {
    return s.on && s.hurtHoldMs > 0 && m.hits[0] != 0 && now >= m.hits[0] && now - m.hits[0] < s.hurtHoldMs;
}

// Every enemy met lately (the oldest goes for a new one).
struct Book {
    static constexpr int kMost = 32;
    Memory entries[kMost];
    Memory* Find(uintptr_t person) {
        if (!person) return nullptr;
        for (Memory& m : entries) {
            if (m.person == person) return &m;
        }
        return nullptr;
    }
    Memory* Of(uintptr_t person, uint64_t now) {
        if (!person) return nullptr;
        if (Memory* m = Find(person)) {
            m->seen = now;
            return m;
        }
        Memory* slot = &entries[0];
        for (Memory& m : entries) {
            if (!m.person) {
                slot = &m;
                break;
            }
            if (m.seen < slot->seen) slot = &m;
        }
        *slot = Memory{};
        slot->person = person;
        slot->seen = now;
        return slot;
    }
};

// --- At the swing's start ----------------------------------------------------------------------

struct StartIn {
    Who who;
    Style style = Style::Sword;
    uint32_t swing = 0;
    uint64_t now = 0;
    bool alive = true;
    bool attacking = false;  // his move state is not -1
    bool striking = false;   // and its hit window is open: the blade is on its way through
    bool reacting = false;   // his pair state is not -1
    bool sees = true;        // Jin within his front (EnemySidestep.h Sees)
    bool guardUp = false;    // his guard window open now (the game's guard pose)
    bool bound = false;      // a finisher, a slow beat, Mushin, the air dash: the mod has him
    bool broken = false;     // his guard is broken (GuardStagger): he is open, nothing to show
    Shape shape = Shape::Unknown;
    float distanceCm = 1e9f;  // Jin from him, on the flat
    float dodgeChance = 0.0f;  // enemy_dodge.txt's for his kind (its shares); 0: no sidestep
    uint64_t dodgeCooldownMs = 0;
    uint64_t sinceDodgeMs = ~0ull;  // since his last sidestep
    float dodgeRoll = 1.0f;   // [0, 1): unused since the evening rework (kept for the callers)
    float parryRoll = 1.0f;   // [0, 1): the soft parry's own chance
    float defendRoll = 1.0f;  // [0, 1): whether he defends
    float pickRoll = 1.0f;    // [0, 1): which defence (guard, parry, sidestep by his style's shares)
    float breakRoll = 1.0f;   // [0, 1): whether he breaks his attack off
};

struct StartOut {
    Answer answer = Answer::None;
    Source source = Source::None;
    float parryChance = 0.0f;
    float defendChance = 0.0f;
    bool alerted = false;
    bool chased = false;
    bool outOfReach = false;
    bool inHurt = false;  // his hurt plays: the game is not told the swing either
    bool brokeOff = false;  // he breaks his attack off for it
    char why[220] = "";
};

// His answer, and the memory's shape count and plan updated. Pure but for `m`.
inline StartOut Plan(const Settings& s, Memory& m, const StartIn& in) {
    StartOut out;
    const auto say = [&out](const char* text) { std::snprintf(out.why, sizeof(out.why), "%s", text); };
    const auto answer = [&out, &m](Answer a, Source src) {
        out.answer = a;
        out.source = src;
        m.plan = a;
        m.source = src;
    };
    // The shape in a row (even when he cannot answer: the player repeats it all the same).
    if (in.shape != Shape::Unknown && in.shape == m.shape && in.now - m.shapeAt <= kRepeatMs) {
        ++m.same;
    } else {
        m.same = 1;
    }
    m.shape = in.shape;
    m.shapeAt = in.now;
    m.planSwing = in.swing;
    m.planAt = in.now;
    m.planUsed = 0;
    m.plan = Answer::None;
    m.source = Source::None;
    if (!s.on) {
        say("enemy_react.txt is off");
        return out;
    }
    if (!in.alive) {
        say("he is dead");
        return out;
    }
    if (in.bound) {
        say("the mod has him (a finisher, a slow beat, the air dash)");
        return out;
    }
    if (in.broken) {
        say("his guard is broken: he is open");
        return out;
    }
    if (InHurt(s, m, in.now)) {
        out.inHurt = true;
        std::snprintf(out.why, sizeof(out.why), "the blade landed on him %llu ms ago: his hurt plays, no "
                      "guard over it", static_cast<unsigned long long>(in.now - m.hits[0]));
        return out;
    }
    // A reaction the mod started for the last swing (his guard, his parry) is his "move" for a
    // moment: that is not an attack of his.
    const bool ownMove = m.shownAt != 0 && in.now >= m.shownAt && in.now - m.shownAt < kShownMs;
    if (in.attacking && !ownMove) {
        // Breaking it off: only from the front, within reach, before its blade strikes (or after it passed), and
        // into a defence his class can show. The same swing again and again makes it surer.
        const float parryShare = ParryShare(in.style, in.who.rank);
        const bool parried = m.parriedAt != 0 && in.now - m.parriedAt < kAfterParryMs;
        const Answer into = parryShare > 0.0f && !parried       ? Answer::Parry
                            : CanOf(in.style).guard > 0.0f      ? Answer::Guard
                                                                : Answer::None;
        if (s.breakOff <= 0.0f || into == Answer::None || in.reacting || !in.sees ||
            (s.reachCm > 0.0f && in.distanceCm > s.reachCm)) {
            say("he is attacking: his attack goes on, the blade decides");
            return out;
        }
        if (in.striking) {
            say("he is attacking and his blade strikes now: his attack goes on, the blade decides");
            return out;
        }
        const float often = s.repeat * static_cast<float>(m.same > 1 ? m.same - 1 : 0);
        const float off = std::fmin(s.breakOff + often, std::fmax(s.breakOff, s.most));
        if (in.breakRoll < off) {
            answer(into, Source::Mod);
            out.brokeOff = true;
            m.brokeOff = in.swing;
            std::snprintf(out.why, sizeof(out.why), "he BREAKS OFF his attack (chance %.2f, %d %s in a row): his %s", off,
                          m.same, ShapeName(in.shape), AnswerName(into));
            return out;
        }
        std::snprintf(out.why, sizeof(out.why), "he is attacking and holds to it (break_off %.2f): the blade decides", off);
        return out;
    }
    if (in.reacting) {
        say("he is in a reaction already");
        return out;
    }
    if (!in.sees) {
        say("the swing comes from behind him");
        return out;
    }
    // 1. Out of reach: the swing cannot reach him, so he neither guards, dodges nor parries it
    //    (bouts 388-399: the median dodge was asked at 380 cm). Before his own guard: bout 405 swing 142,
    //    a slow thrust 406 cm away was answered by his open guard window, told to the game, and the game
    //    resolved it Blocked with no contact (an invisible guard). Such a swing is not told at all.
    if (s.reachCm > 0.0f && in.distanceCm > s.reachCm) {
        out.outOfReach = true;
        std::snprintf(out.why, sizeof(out.why), "out of reach (%.0f cm, reach %.0f): no guard, dodge or "
                      "parry for a swing that cannot reach him, and the game is not told it", in.distanceCm,
                      s.reachCm);
        return out;
    }
    // 2. The game's own guard: his guard window is open (his guard pose, the one the player sees).
    if (in.guardUp) {
        answer(Answer::Guard, Source::Game);
        say("his guard window is open (his own guard pose): his guard answers");
        return out;
    }
    const Can can = CanOf(in.style);
    if (in.style == Style::None || in.style == Style::Heavy) {
        std::snprintf(out.why, sizeof(out.why), "his class (%s) has no defence against a blade of its own: "
                      "he takes what comes", StyleName(in.style));
        return out;
    }
    const float share = ParryShare(in.style, in.who.rank);
    const bool parriedLately = m.parriedAt != 0 && in.now - m.parriedAt < kAfterParryMs;
    const uint64_t gap = in.dodgeCooldownMs > s.dodgeGapMs ? in.dodgeCooldownMs : s.dodgeGapMs;
    const bool dodgeFree = in.dodgeChance > 0.0f && can.dodge > 0.0f && in.sinceDodgeMs >= gap;
    // 3. He guarded the last swing: his guard stays up (shown again).
    if (can.guard > 0.0f && m.guardedAt != 0 && in.now - m.guardedAt <= kAfterGuardMs) {
        answer(Answer::Guard, Source::Mod);
        say("he guarded the last swing: his guard stays up");
        return out;
    }
    // 4. The chase (the owner: "they roll dodge but get caught, they should want to soft parry out
    //    of that situation"): his dodges lately, and the player caught him after the last one. Only
    //    a class with a parry of its own: an archer chased is not given a parry he does not have.
    const int dodges = Within(m.dodges, in.now, kChainMs);
    const bool hitSince = m.dodges[0] != 0 && m.hits[0] > m.dodges[0] && in.now - m.hits[0] <= kChainMs;
    const bool closeAgain = m.dodges[0] != 0 && in.now - m.dodges[0] <= kChainMs && in.distanceCm < kCloseCm;
    if (s.chase > 0 && share > 0.0f && dodges >= s.chase && (hitSince || closeAgain) && !parriedLately) {
        answer(Answer::Parry, Source::Mod);
        out.chased = true;
        out.parryChance = 1.0f;
        std::snprintf(out.why, sizeof(out.why),
                      "chased: %d dodge(s) in %llu s and %s: he parries out of it", dodges,
                      static_cast<unsigned long long>(kChainMs / 1000),
                      hitSince ? "the blade caught him after his last" : "the player closed in again");
        return out;
    }
    // 5. Alerted: Jin's attack ended on him with a contact lately (his react mode, in the game).
    const uint64_t met = LastMet(m);
    const bool alerted = s.alertMs > 0 && met != 0 && in.now >= met && in.now - met <= s.alertMs;
    out.alerted = alerted;
    const float repeats = static_cast<float>(m.same > 1 ? m.same - 1 : 0);
    float chance = share > 0.0f ? s.parry * share + s.repeat * repeats : 0.0f;
    chance = std::fmin(chance, s.most);
    out.parryChance = chance;
    const float defend = DefendChance(s, in.style, in.who.rank, alerted);
    out.defendChance = defend;
    char when[64];
    if (alerted) {
        std::snprintf(when, sizeof(when), "alerted (the blade on him %llu ms ago)",
                      static_cast<unsigned long long>(in.now - met));
    } else {
        std::snprintf(when, sizeof(when), "not alerted (%s)",
                      in.who.rank == eliteboss::Rank::Normal ? "first" : eliteboss::RankName(in.who.rank));
    }
    if (defend > 0.0f && in.defendRoll < defend) {
        const float g = can.guard;
        const float p = share > 0.0f && !parriedLately ? can.parry + s.repeat * repeats : 0.0f;
        const float d = dodgeFree ? can.dodge * std::fmin(1.0f, in.dodgeChance) : 0.0f;
        const float total = g + p + d;
        if (total > 0.0f) {
            const float r = in.pickRoll * total;
            const Answer a = r < g ? Answer::Guard : r < g + p ? Answer::Parry : Answer::Dodge;
            answer(a, Source::Mod);
            std::snprintf(out.why, sizeof(out.why),
                          "%s, he defends (chance %.2f): his %s (a %s man: guard %.2f, parry %.2f, "
                          "sidestep %.2f)",
                          when, defend, a == Answer::Dodge && (in.style == Style::Archer ||
                                                               in.style == Style::Grenadier)
                                            ? "step back"
                                            : AnswerName(a),
                          StyleName(in.style), g, p, d);
            return out;
        }
    }
    // 6. His soft parry by its own chance: identical swings in a row raise it (a parry style).
    if (!parriedLately && chance > 0.0f && in.parryRoll < chance) {
        answer(Answer::Parry, Source::Mod);
        std::snprintf(out.why, sizeof(out.why), "by chance %.2f (%s, %d %s in a row)", chance,
                      StyleName(in.style), m.same, ShapeName(in.shape));
        return out;
    }
    if (!alerted && defend <= 0.0f) {
        std::snprintf(out.why, sizeof(out.why),
                      "%s: the game's %s class has no standing reaction, its first blow lands: he takes "
                      "what comes", when, StyleName(in.style));
    } else if ((in.style == Style::Archer || in.style == Style::Grenadier) && !dodgeFree) {
        std::snprintf(out.why, sizeof(out.why),
                      "%s: a %s man has no guard or parry of his own, and %s: he takes what comes", when,
                      StyleName(in.style),
                      in.dodgeChance <= 0.0f ? "no sidestep" : "his last step back was too lately");
    } else {
        std::snprintf(out.why, sizeof(out.why), "%s: the roll said no (defend %.2f, parry %.2f): he takes "
                      "what comes", when, defend, chance);
    }
    return out;
}

// A sidestep of his started (EnemyDodge played it).
inline void NoteDodge(Memory& m, uint64_t now) { Push(m.dodges, now); }

// The game side started his reaction for the swing's answer (ShowCode), or could not: then his
// answer is none (never a guard or a parry the player did not see coming).
inline void Shown(Memory& m, uint32_t swing, Answer a, uint64_t now) {
    m.shownSwing = swing;
    m.shown = a;
    m.shownAt = now;
}
inline void NotShown(Memory& m, uint32_t swing) {
    if (m.planSwing == swing) {
        m.plan = Answer::None;
        m.source = Source::None;
    }
}

// --- At the blade's contact --------------------------------------------------------------------

struct ContactIn {
    uint32_t swing = 0;
    uint64_t now = 0;
    bool mayGuard = true;   // not an animal, not down, not bound, not in slow motion, guard whole
    bool met = false;       // the blade met his weapon or shield from in front (the rays)
    bool guardUp = false;   // EnemyGuard.h AiUp: his window open, or seen open moments ago
    bool windowNow = false; // his window open this moment (the game's guard pose)
    bool front = false;     // the blade comes from his front
    bool cutsThrough = false;  // the guard cut's say for this swing (a firm one, or Mushin)
    bool dodging = false;   // a sidestep of his runs
    uint64_t dodgeAgeMs = 0;
    bool attacking = false; // his move state is not -1 (his own attack's frames)
    bool board = false;     // the blade's way goes through his shield's board (ShieldStop.h): wood
};

struct ContactOut {
    Outcome outcome = Outcome::None;
    bool kept = false;      // the swing's outcome was decided already
    bool caught = false;    // he was caught in his dodge: let go of it, his hurt plays
    bool byPose = false;    // guarded by his raised guard pose, not by the blade meeting a weapon
    char why[160] = "";
};

// The swing's one outcome on him. Not Staggered or Broken: those are the guard stagger's say after
// Guarded or a landed hit (Refine).
inline ContactOut Decide(const Settings& s, const Memory& m, const ContactIn& in) {
    ContactOut out;
    const auto set = [&out](Outcome o, const char* text) {
        out.outcome = o;
        std::snprintf(out.why, sizeof(out.why), "%s", text);
    };
    if (m.swing == in.swing && m.outcome != Outcome::None) {
        out.outcome = m.outcome;
        out.kept = true;
        set(m.outcome, "this swing's outcome on him is decided already");
        return out;
    }
    if (!s.on) {
        set(in.met && in.guardUp && in.mayGuard ? (in.cutsThrough ? Outcome::CutThrough : Outcome::Guarded)
                                                : Outcome::Hurt,
            "enemy_react.txt is off: the guard verdict alone");
        return out;
    }
    // The blade already at him as his dodge starts (live log 09:36:15.055/.058: the sidestep and
    // the hit 3 ms apart): too late to dodge, he is caught.
    if (in.dodging && s.safeMs > 0 && in.dodgeAgeMs >= kTooLateMs && in.dodgeAgeMs < s.safeMs) {
        set(Outcome::Dodged, "in his dodge: the blade misses him");
        return out;
    }
    if (in.board) {
        out.caught = in.dodging;
        set(Outcome::Guarded, "his shield's wood stops it, whatever his guard");
        return out;
    }
    if (in.dodging) {
        out.caught = true;
        set(in.cutsThrough ? Outcome::CutThrough : Outcome::Hurt,
            "the blade reached him in his dodge: his dodge ends, his hurt plays");
        return out;
    }
    if (!in.mayGuard) {
        set(Outcome::Hurt, "he cannot guard now");
        return out;
    }
    const bool planned = PlanApplies(m, in.swing, in.now);
    const Answer shown = ShownOf(m, in.swing, in.now);
    if (planned && m.plan == Answer::Parry && shown == Answer::Parry && in.front && !in.cutsThrough) {
        set(Outcome::Parried, "his soft parry, started at the swing's start: the blade is turned aside");
        return out;
    }
    if (in.met && in.guardUp) {
        set(in.cutsThrough ? Outcome::CutThrough : Outcome::Guarded,
            in.cutsThrough ? "a firm swing cuts through his raised guard"
                           : "the blade met his raised guard");
        return out;
    }
    if (planned && m.plan == Answer::Guard && shown == Answer::Guard && in.front) {
        out.byPose = true;
        set(in.cutsThrough ? Outcome::CutThrough : Outcome::Guarded,
            in.cutsThrough ? "a firm swing cuts through the guard he raised at the swing's start"
                           : "his guard, raised at the swing's start, takes it");
        return out;
    }
    if (s.front && in.windowNow && in.front && !in.attacking) {
        out.byPose = true;
        set(in.cutsThrough ? Outcome::CutThrough : Outcome::Guarded,
            in.cutsThrough ? "a firm swing cuts through his raised guard pose"
                           : "his guard pose is up and covers his front: his guard takes it");
        return out;
    }
    set(Outcome::Hurt, in.met ? "the blade met his weapon, but his guard is down"
                              : "the blade got past his guard");
    return out;
}

// What the guard stagger made of it (GuardStagger.h Grade: 0 none, 1 light, 2 heavy, 3 break).
inline Outcome Refine(Outcome o, int grade) {
    if (grade == 3 && (o == Outcome::Guarded || Landed(o))) return Outcome::Broken;
    if (grade == 2 && (o == Outcome::Guarded || Landed(o))) return Outcome::Staggered;
    return o;
}

// The swing's outcome kept, and his memory told. The same swing again refines it (a landed hit
// the guard stagger made a stagger): one hit a swing in his memory.
inline void Keep(Memory& m, uint32_t swing, Outcome o, uint64_t now) {
    if (m.planUsed == 0 && PlanApplies(m, swing, now)) m.planUsed = swing;  // his answer is spent
    const bool newSwing = m.swing != swing || m.outcome == Outcome::None;
    const bool wasLanded = !newSwing && Landed(m.outcome);
    m.swing = swing;
    m.outcome = o;
    if (Landed(o) && !wasLanded) Push(m.hits, now);
    if (o == Outcome::Guarded) m.guardedAt = now;
    if (o == Outcome::Parried) m.parriedAt = now;
}

// --- The tally, every 10 s ----------------------------------------------------------------------

inline constexpr uint64_t kTallyMs = 10000;

struct Tally {
    int outcomes[kOutcomes] = {};
    int answers[4] = {};
    int chased = 0;
    int games = 0;      // answers that were the game's own guard
    int unshown = 0;    // a guard or parry of the mod's whose reaction did not start (none instead)
    int outOfReach = 0;
    int dodgeAsked = 0;
    int inHurt = 0;     // swings not told him: his hurt was playing
    uint64_t since = 0;
    void Add(Outcome o) { ++outcomes[static_cast<int>(o)]; }
    void Ask(Answer a, bool chase, Source src = Source::None) {
        ++answers[static_cast<int>(a)];
        chased += chase ? 1 : 0;
        games += src == Source::Game ? 1 : 0;
    }
    int Total() const {
        int n = 0;
        for (int i = 1; i < kOutcomes; ++i) n += outcomes[i];
        return n;
    }
    bool Due(uint64_t now) const { return now - since >= kTallyMs; }
    void Clear(uint64_t now) { *this = Tally{}; since = now; }
    void Format(char* out, size_t size) const {
        std::snprintf(out, size,
                      "%d outcome(s): guarded %d, parried %d, dodged %d, hurt %d, staggered %d, "
                      "broken %d, cut through %d; answers at the swing's start: guard %d (%d of them the "
                      "game's own), dodge %d, soft parry %d (%d of them chased), none %d (%d out of "
                      "reach, %d not shown); not told in his hurt %d",
                      Total(), outcomes[1], outcomes[2], outcomes[3], outcomes[4], outcomes[5],
                      outcomes[6], outcomes[7], answers[1], games, answers[2], answers[3], chased,
                      answers[0], outOfReach, unshown, inHurt);
    }
};

// --- The sidestep's reach (EnemySidestep.h, the game's Aim +0xA2CCB0 -> +0xA2F010) ---------------
//
// [static, build v1053.9.1110.1020] Aim takes the asked world direction into his frame (his matrix
// +0x150..+0x180, rotation only) and multiplies each of its x and y by the action's reach that way:
// the definition (action +0x28) +0xF0 (x, y) for a positive side, minus +0xE0 (x, y) for a
// negative one (+0xA2F19A..+0xA2F21C). It does NOT normalise it: a direction twice as long asks
// twice the reach. Whether the motion that follows honours more than the animation's reach is not
// known (not run in the game): the log says how far he really went.
//
// `local` the asked unit direction in his frame (x, y); `low`, `high` the definition's +0xE0 and
// +0xF0 (x, y). The reach that way, cm (0 when it cannot be read).
inline float ReachCm(const float local[2], const float low[2], const float high[2]) {
    const float sx = local[0] > 0.0f ? high[0] : -low[0];
    const float sy = local[1] > 0.0f ? high[1] : -low[1];
    const float x = local[0] * sx, y = local[1] * sy;
    const float r = std::sqrt(x * x + y * y);
    return std::isfinite(r) && r > 0.0f ? r : 0.0f;
}

// How much longer to ask the direction: `wanted` cm over the reach, at least 1 (never shorter
// than the game's own), at most 3; 1 when the reach is not sensible or nothing is wanted.
inline constexpr float kMostStretch = 3.0f;
inline float Stretch(float wantedCm, float reachCm) {
    if (!(wantedCm > 0.0f) || !(reachCm >= 20.0f) || !std::isfinite(wantedCm + reachCm)) return 1.0f;
    return std::fmin(kMostStretch, std::fmax(1.0f, wantedCm / reachCm));
}

}  // namespace tsv::enemyai::react
