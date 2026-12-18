#pragma once

// EnemyAI's React part (docs/ENEMY-REACTIONS.md, 2026-12-18): what an enemy answers to one of the
// player's VR swings, decided ONCE for the swing, so that what he plays and what the blade does
// agree. The owner, 2026-12-18: "Enemy hit reactions need work, I hit enemies and hear them guard
// but reaction is dodge, hurt, or disconnected guard. We also need to add the ability for enemies
// to soft parry you." And: "Dodge needs to move the enemy further away from the player right now
// I can chase and chain attacks down on enemies and they roll dodge but get caught, they should
// want to soft parry out of that situation." And: "Work this in tandem with enemy AI class."
//
// Before this, four deciders answered the same swing on their own (the research doc has the log
// evidence): the game's AI (told the swing by fake_attack.txt, it raises his guard on its own
// clock), EnemyDodge (a sidestep at the swing's start, chance 1 a swing), the guard verdict at
// the blade's contact (RealHit.cpp Meet, EnemyGuard.h DecideAi) and the hit itself (the game's
// hurt). Now:
//   1. At the swing's start (the combat arbiter tells him the tip comes at him) `Plan` gives his
//      ANSWER: Guard (his guard is up: the guard decides, no sidestep), Dodge (a sidestep, and
//      the game is not told the swing, so no guard of its own starts), Parry (his soft parry
//      waits for the blade), or None (he takes what comes).
//   2. At the blade's contact `Decide` gives the swing's one OUTCOME on him, and keeps it: a
//      later image of the same swing gets the same outcome (no "landed, then his guard stops it").
//
// No game or Windows code here (tests/enemy_react_selftest.cpp); the game side is
// EnemyAIReactGame.cpp, which RealHit.cpp and EnemyDodge.cpp ask.

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "game/EnemyAI.h"

namespace tsv::enemyai::react {

// --- The words (enemy_react.txt) ---------------------------------------------------------------

inline constexpr float kParryDefault = 0.15f;   // his soft parry's chance a swing (a melee man)
inline constexpr float kRepeatDefault = 0.15f;  // more for each identical swing in a row
inline constexpr float kMostDefault = 0.7f;     // the chance never above this
inline constexpr int kChaseDefault = 1;         // dodges caught in a chain before he parries
inline constexpr float kDodgeCmDefault = 280.0f;  // how far a sidestep should carry him (cm)
inline constexpr uint64_t kSafeMsDefault = 700;   // a dodge's first ms: the blade misses him

struct Settings {
    bool on = true;
    float parry = kParryDefault;
    float repeat = kRepeatDefault;
    float most = kMostDefault;
    int chase = kChaseDefault;     // 0: never parries out of a chase
    float dodgeCm = kDodgeCmDefault;  // 0: the game's own reach
    uint64_t safeMs = kSafeMsDefault;  // 0: a dodge never makes the blade miss
    bool front = true;             // his guard pose up covers his front (no blade-on-weapon test)
    bool operator==(const Settings& o) const {
        return on == o.on && parry == o.parry && repeat == o.repeat && most == o.most &&
               chase == o.chase && dodgeCm == o.dodgeCm && safeMs == o.safeMs && front == o.front;
    }
};

// "off" (or "no"); "parry <0..1>", "repeat <0..1>", "most <0..1>", "chase <0..5>",
// "dodge_cm <0 or 100..600>", "safe <0..1500>", "front yes|no". Anything else is left alone.
inline Settings Parse(const std::string& text, bool exists) {
    Settings s;
    if (!exists) {
        return s;  // shipped on: no file is the defaults
    }
    std::string words[32];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < 32; ++i) {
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
            if (i == 0 || words[i - 1] != "front") s.on = false;
            continue;
        }
        if (i + 1 >= count) continue;
        float v = 0.0f;
        const std::string& next = words[i + 1];
        if (w == "front") {
            s.front = !(next == "no" || next == "off" || next == "0");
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
        }
    }
    return s;
}

// --- Who parries --------------------------------------------------------------------------------

// His kind's share of the soft parry. Swords, spears and shields parry; archers and grenadiers
// with a sidearm less; brutes never (they take it, stagger and press: BrutePress.h); animals,
// horses, villagers and Jin never. Elites parry half as much again, bosses twice.
inline float ParryShare(const Who& w) {
    float share = 0.0f;
    switch (w.kind) {
        case Kind::Melee: share = 1.0f; break;
        case Kind::Archer:
        case Kind::Grenadier: share = 0.5f; break;
        default: return 0.0f;
    }
    if (w.rank == eliteboss::Rank::Elite) share *= 1.5f;
    if (w.rank == eliteboss::Rank::Boss) share *= 2.0f;
    return share;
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
    Answer plan = Answer::None;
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
    uint32_t swing = 0;
    uint64_t now = 0;
    bool alive = true;
    bool attacking = false;  // his move state is not -1
    bool reacting = false;   // his pair state is not -1
    bool sees = true;        // Jin within his front (EnemySidestep.h Sees)
    bool guardUp = false;    // his guard window open now (the game's guard pose)
    bool bound = false;      // a finisher, a slow beat, Mushin, the air dash: the mod has him
    Shape shape = Shape::Unknown;
    float distanceCm = 1e9f;  // Jin from him, on the flat
    float dodgeChance = 0.0f;  // EnemyDodge's, his kind's share in it; 0: no sidestep
    uint64_t dodgeCooldownMs = 0;
    uint64_t sinceDodgeMs = ~0ull;  // since his last sidestep
    float dodgeRoll = 1.0f;   // [0, 1)
    float parryRoll = 1.0f;   // [0, 1)
};

struct StartOut {
    Answer answer = Answer::None;
    float parryChance = 0.0f;
    bool chased = false;
    char why[200] = "";
};

// His answer, and the memory's shape count and plan updated. Pure but for `m`.
inline StartOut Plan(const Settings& s, Memory& m, const StartIn& in) {
    StartOut out;
    const auto say = [&out](const char* text) { std::snprintf(out.why, sizeof(out.why), "%s", text); };
    // The shape in a row (even when he cannot answer: the player repeats it all the same).
    if (in.shape != Shape::Unknown && in.shape == m.shape && in.now - m.shapeAt <= kRepeatMs) {
        ++m.same;
    } else {
        m.same = 1;
    }
    m.shape = in.shape;
    m.shapeAt = in.now;
    m.planSwing = in.swing;
    m.plan = Answer::None;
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
    if (in.attacking) {
        say("he is attacking: his attack goes on, the blade decides");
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
    const float share = ParryShare(in.who);
    // The chase (the owner: "they roll dodge but get caught, they should want to soft parry out
    // of that situation"): his dodges lately, and the player caught him after the last one (the
    // blade landed after it, or the player stands close again).
    const int dodges = Within(m.dodges, in.now, kChainMs);
    const bool hitSince = m.dodges[0] != 0 && m.hits[0] > m.dodges[0] &&
                          in.now - m.hits[0] <= kChainMs;
    const bool closeAgain = m.dodges[0] != 0 && in.now - m.dodges[0] <= kChainMs &&
                            in.distanceCm < kCloseCm;
    const bool parriedLately = m.parriedAt != 0 && in.now - m.parriedAt < kAfterParryMs;
    if (s.chase > 0 && share > 0.0f && dodges >= s.chase && (hitSince || closeAgain) && !parriedLately) {
        out.answer = Answer::Parry;
        out.chased = true;
        out.parryChance = 1.0f;
        std::snprintf(out.why, sizeof(out.why),
                      "chased: %d dodge(s) in %llu s and %s: he parries out of it", dodges,
                      static_cast<unsigned long long>(kChainMs / 1000),
                      hitSince ? "the blade caught him after his last" : "the player closed in again");
        m.plan = out.answer;
        return out;
    }
    if (in.guardUp) {
        out.answer = Answer::Guard;
        say("his guard is up: his guard answers, no sidestep");
        m.plan = out.answer;
        return out;
    }
    if (m.guardedAt != 0 && in.now - m.guardedAt <= kAfterGuardMs) {
        out.answer = Answer::Guard;
        say("he guarded the last swing: he stays in his guard, no sidestep");
        m.plan = out.answer;
        return out;
    }
    // His soft parry by chance: his class, and identical swings in a row raise it.
    float chance = s.parry * share + (share > 0.0f ? s.repeat * static_cast<float>(m.same - 1) : 0.0f);
    chance = std::fmin(chance, s.most);
    out.parryChance = chance;
    if (!parriedLately && chance > 0.0f && in.parryRoll < chance) {
        out.answer = Answer::Parry;
        std::snprintf(out.why, sizeof(out.why), "by chance %.2f (%s, %d %s in a row)", chance,
                      KindName(in.who.kind), m.same, ShapeName(in.shape));
        m.plan = out.answer;
        return out;
    }
    if (in.dodgeChance > 0.0f && in.sinceDodgeMs >= in.dodgeCooldownMs && in.dodgeRoll < in.dodgeChance) {
        out.answer = Answer::Dodge;
        std::snprintf(out.why, sizeof(out.why), "a sidestep (chance %.2f; his soft parry's %.2f said no)",
                      in.dodgeChance, chance);
        m.plan = out.answer;
        return out;
    }
    std::snprintf(out.why, sizeof(out.why), "%s",
                  in.sinceDodgeMs < in.dodgeCooldownMs ? "his sidestep's cooldown: he takes what comes"
                  : in.dodgeChance > 0.0f             ? "the chances said no: he takes what comes"
                                                      : "no sidestep for his kind: he takes what comes");
    return out;
}

// A sidestep of his started (EnemyDodge played it).
inline void NoteDodge(Memory& m, uint64_t now) { Push(m.dodges, now); }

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
            "caught late in his dodge: his dodge ends, his hurt plays");
        return out;
    }
    if (!in.mayGuard) {
        set(Outcome::Hurt, "he cannot guard now");
        return out;
    }
    const bool planned = m.planSwing == in.swing;
    if (planned && m.plan == Answer::Parry && in.front && !in.cutsThrough && !in.attacking) {
        set(Outcome::Parried, "his soft parry: the blade is turned aside");
        return out;
    }
    if (in.met && in.guardUp) {
        set(in.cutsThrough ? Outcome::CutThrough : Outcome::Guarded,
            in.cutsThrough ? "a firm swing cuts through his raised guard"
                           : "the blade met his raised guard");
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
    int dodgeAsked = 0;
    uint64_t since = 0;
    void Add(Outcome o) { ++outcomes[static_cast<int>(o)]; }
    void Ask(Answer a, bool chase) {
        ++answers[static_cast<int>(a)];
        chased += chase ? 1 : 0;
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
                      "broken %d, cut through %d; answers at the swing's start: guard %d, dodge %d, "
                      "soft parry %d (%d of them chased), none %d",
                      Total(), outcomes[1], outcomes[2], outcomes[3], outcomes[4], outcomes[5],
                      outcomes[6], outcomes[7], answers[1], answers[2], answers[3], chased, answers[0]);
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
