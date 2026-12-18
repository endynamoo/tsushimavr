#pragma once

// More enemies attack at once (more_attackers.txt). The game's encounter director lets a
// few melee enemies attack at a time, by a budget, and a few archers, by a count. This
// raises both, lets more of a melee wave's attackers swing at the same time, and keeps
// archers out of the melee attack slots. See "Enemies who attack" and "Attackers at once"
// in docs/RE-NOTES.md. No game or Windows code here, so the logic can be tested on its own
// (more_attackers_selftest).

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::attackers {

// .rdata, floats. Each has only the users named, so a change affects nothing else.
// The melee budget against the player, by how many are in the fight (0 to 10). Used at
// +0xAE9212 and +0xAEC06A (the cost of a group of attackers is compared with it).
inline constexpr uintptr_t kMeleeBudget = 0x12348B0;
inline constexpr int kBudgets = 11;
inline constexpr float kGameBudget[kBudgets] = {5, 5, 5, 5, 6, 6, 7, 7, 8, 8, 9};
// The most archers that shoot at once, by difficulty (0 to 3); the second table when
// +0x51F120 is true. Read at +0xAE9E22 and +0xAE9E3C only. The count is the smaller of
// this and the archers' distance weights (1 near, 0 at 60 m), rounded at random.
inline constexpr uintptr_t kArchers = 0x1234A10;  // and +0x10 for the second table
inline constexpr int kArcherCounts = 8;
inline constexpr float kGameArchers[kArcherCounts] = {1.5f, 1.75f, 2.5f, 4.0f,
                                                       2.5f, 2.75f, 3.5f, 5.0f};
// `test al,al; je +0x13` at +0xAE9EB6: with a settings byte (+0xA0) on, only one archer
// may shoot at the player. The je becomes a jmp, so that rule is skipped.
inline constexpr uintptr_t kOneArcher = 0xAE9EB8;
inline constexpr uint8_t kJe = 0x74, kJmp = 0xEB;

// Archers not counted. The melee chooser (+0xAE8FB0) scores each group by a rule that
// depends on the kind of wave now running: a byte per kind at +0xAE9568 (0 to 17), read
// at +0xAE904C, picks it. 0 (a melee wave runs) prefers groups of 4 and new faces; 1 (an arrow wave and most
// others) prefers one attacker, and may give the last wave's attackers again (+0xAE9396).
// So while archers shoot, the next melee wave is one enemy: an archer takes the slots.
// The byte of the arrow wave (kind 2) becomes 0, the melee wave's rule.
inline constexpr uintptr_t kWaveRules = 0xAE9568;
inline constexpr int kWaveKinds = 18;
inline constexpr uint8_t kGameWaveRules[kWaveKinds] = {0, 2, 1, 2, 1, 1, 2, 1, 1,
                                                       1, 2, 1, 2, 1, 2, 2, 2, 0};
inline constexpr int kArrowWave = 2;
inline constexpr uintptr_t kArrowRule = kWaveRules + kArrowWave;
inline constexpr uint8_t kMeleeRule = 0, kOtherRule = 1;

// Crowds. A melee wave's attackers are a list that the script (SET_MELEE_ATTACK_WAVE) or
// the game gives SetMeleeWave (+0xAF2FF0): the list gets role 0 (attack), every other
// member role 2 (wait, circling). The game's chooser makes groups of 1 to 4 (+0xAECA2D),
// and the script's waves in bouts 17 to 19 had one attacker. The mod adds the nearest
// melee members that the game's own candidate search (+0xAEA2A0 MeleeCandidates, the chooser's first
// step: melee kinds only, within about 10 m of the nearest) gives, up to this many.
inline constexpr int kDefaultCrowd = 6;
inline constexpr int kMostCrowd = 16;

// A melee wave ends when its attackers have made this many attacks (+0xCC75C6, wave
// +0x6F8 against +0x730), or 10 s after the first, 5 s after the last, 4 s with none
// (+0x1234358). The most is a table by difficulty (8 of 3 records, +0x181D1B0, 0x70
// apart; each 0x24 bytes, the int at +4), through the pointers at +0x181DCD0 (read only at
// +0xAF30B4), and the wave reads it again every update (+0xCD3610), between the records
// by a number from +0xAE7720 (their keys are 2, 3 and 5; what it counts is not known). With one attacker the
// wave ended after 3 to 6 attacks, about every 3 s, and every enemy waited while the
// script chose the next. More attackers would end it sooner: the most is multiplied.
inline constexpr uintptr_t kMostAttacks = 0x181D1B0;
inline constexpr uintptr_t kMostAttacksPointers = 0x181DCD0;
inline constexpr int kDifficulties = 8, kAttackRecords = 3;
inline constexpr uintptr_t kDifficultyStride = 0x70, kRecordStride = 0x24, kRecordMost = 4;
inline constexpr int32_t kGameMostAttacks[kDifficulties][kAttackRecords] = {
    {3, 4, 6}, {3, 6, 9}, {4, 6, 9}, {5, 7, 9}, {3, 4, 6}, {3, 6, 9}, {6, 8, 10}, {7, 9, 12}};
inline constexpr float kDefaultAttacks = 2.0f;
inline constexpr float kMostTimes = 5.0f;
inline constexpr int32_t kMostAttacksEver = 99;

inline constexpr uintptr_t MostAttacksAt(int difficulty, int record) {
    return kMostAttacks + difficulty * kDifficultyStride + record * kRecordStride + kRecordMost;
}

// At once (2026-12-03, static on build v1053.9.1110.1020; old build in brackets). Every
// update the melee wave (+0xCD09A0 [+0xCD04B0], its slot +0x48) sorts its members, those
// attacking first (holder +0x50 == 4, the holder is [member+8]), then by when each is ready
// (+0xA85B60), and tells each one what to do with +0xA84280 SetInstruction(holder, n)
// [+0xA83D90]: 3 attack now, 2 close in, 1 hold back, 0 not an attacker (role 2). A role-0
// member gets 3 only while fewer than [wave+0x708] are attacking or were just told to
// (`cmp r12d,[r15+0x708]; jge` at +0xCCD40D [+0xCCCF1D]) and [wave+0x710] seconds passed
// since the wave's last attack; the next ones get 2 while attackers and closers are fewer
// than [wave+0x70C] (+0xCCD4AF [+0xCCCFBF]), the rest 1. +0x6F8..+0x717 are copied every
// update (+0xCD3695 [+0xCD31A5]) from the records above: +0x14 the most attacking at once,
// +0x18 the most attacking or closing in, +0x1C the wave's gap (seconds). The game has 1
// and 3 in all 24 records: one melee attacker at a time on every difficulty, which is what
// bouts 80 to 82 show (never two enemies in a move at once).
inline constexpr uintptr_t kRecordAtOnce = 0x14, kRecordEngaged = 0x18, kRecordGap = 0x1C;
inline constexpr int32_t kGameAtOnce = 1, kGameEngaged = 3;
inline constexpr float kGameWaveGap[kDifficulties][kAttackRecords] = {
    {1.75f, 0.75f, 0.5f}, {0.6f, 0.15f, 0.0f}, {0.15f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f},
    {1.25f, 0.6f, 0.4f},  {0.4f, 0.1f, 0.0f},  {0.0f, 0.0f, 0.0f},  {0.0f, 0.0f, 0.0f}};
inline constexpr int kDefaultAtOnce = 3;
inline constexpr int kMostAtOnce = 8;
inline constexpr int32_t kEngagedMore = 2;  // closing in besides the attackers

inline constexpr uintptr_t RecordAt(int difficulty, int record, uintptr_t field) {
    return kMostAttacks + difficulty * kDifficultyStride + record * kRecordStride + field;
}

// Each enemy's own wait between attacks, by the kind of his next attack (0 to 6) and
// difficulty (0 to 3): .rdata floats at +0x122D2A0 [+0x121AFF0], index kind * 4 +
// difficulty, read only at +0xA79B0C, +0xA79C16 (the attack's start, +0xA79A30) and
// +0xA85EA0, +0xA85F6C (when he is ready, +0xA85BC0). Difficulty 1: 0.5 to 2 s.
inline constexpr uintptr_t kAttackGaps = 0x122D2A0;
inline constexpr int kAttackGapCount = 28;
inline constexpr float kGameAttackGaps[kAttackGapCount] = {
    1.5f, 0.5f,  0.25f, 0.15f, 1.75f, 0.75f, 0.5f, 0.25f, 2.0f, 1.0f,  0.75f, 0.5f, 2.5f, 1.5f,
    1.0f, 0.75f, 2.0f,  1.0f,  0.75f, 0.5f,  2.5f, 1.5f,  1.0f, 0.5f,  3.0f,  2.0f, 1.5f, 1.0f};
inline constexpr float kDefaultOften = 1.0f;  // the game's waits
inline constexpr float kMostOften = 4.0f;

// The most attacking or closing in: the game's, or the attackers and two more.
inline int32_t Engaged(int32_t game, int atOnce) {
    const int32_t want = static_cast<int32_t>(atOnce) + kEngagedMore;
    return want > game ? want : game;
}

// A wait `often` times as often: shorter, never negative; none (0 or less) stays none.
inline float Gap(float game, float often) {
    if (!(game > 0.0f) || !std::isfinite(often) || often <= 1.0f) {
        return game;
    }
    return game / often;
}

// Archers with melee do not work as hoped: an arrow wave's update (+0xCD0BF0 -> +0xCCE540
// [+0xCCE050]) gives every member whose role is not the shooting one ([wave+0x6D4], 3)
// instruction 0 (`cmp [rsi],eax; jne` +0xCCE884 [+0xCCE394] -> `xor edx,edx` +0xCCE8F9), so
// the melee list of a mixed wave never attacks. Bouts 79 and 81: no melee attack at all
// while the mixed waves ran. So <together> is off unless the file asks for it.

// Archers one after another (2026-12-03, static on build v1053.9.1110.1020; old build in
// brackets). Bout 90: "the archers attack at the same time". An arrow wave has no cap and
// no gap: every update its update (+0xCCE540 [+0xCCE050]) tells each archer of the shooting
// role ([wave+0x6D4], 3) who has not shot in this wave (the list +0x750, filled by the
// wave's slot +0x88 +0xCC96C0 [+0xCC91D0] when he reports his shot) to shoot, with
// SetInstruction(holder, 3) (+0xCCE8EC), as soon as +0xAF4050 [+0xAF3B60] allows him: the
// later of his brain's cooldown and the wave's "not before" slot +0x60 for him
// (`call [rax+0x60]` +0xAF40C8). The arrow wave's vtable (+0x12A78D0 [+0x12952B0]) has the
// game's "no limit" there (+0x999890 [+0x9993B0]: -14400). So all of them are told in the
// same update, draw together (instruction 4, about 2.5 s in a wave trace of 2026-12-03,
// then 5 until the wave ends) and loose a volley; each shoots once, and the wave ends 0.5 s
// after the last shot or 5 s after it began (+0xCC78C0, wave +0x6EC/+0x6E8 from .data
// +0x181DDD0 [+0x1808D60]). The melee wave has the same slot (+0xCCFE30, its delay), and
// a wave's end sets instructions 3 to 5 back to 0 (+0xAE9FF0 [+0xAE9B00]). The mod puts its
// own function in the arrow wave's slot: an archer not yet told waits while another archer
// of the wave was told and has not begun to draw (instruction 3, for at most kWaitingMost),
// and until `gap` seconds after the last one was told or began to draw (holder +0x54, the
// clock when its instruction changed: +0xA84297, and +0xA873FF [+0xA86F0F] for 4). An archer
// who was told keeps it: his brain asks the same slot before it draws (+0xA79A89
// [+0xA79599]). While others draw, no new one is told in the wave's last kLastTold (its
// start +0x30 and longest time +0x6E8, 5 s): the end's 0 would drop his draw (+0xA842D0
// case 0 clears the brain's attack), and the next arrow wave has him first.
inline constexpr uintptr_t kArrowWaveVtable = 0x12A78D0;
inline constexpr uintptr_t kNotBeforeSlot = 0x60;
inline constexpr uintptr_t kNoWaveLimit = 0x999890;  // the function the slot holds
inline constexpr int32_t kTicks = 1440;              // the game's clock counts 1440 a second
inline constexpr int32_t kNoLimit = -14400;          // what +0x999890 gives (0xFFFFC7C0)
inline constexpr int32_t kWaitingMost = 3 * kTicks;  // told and not drawing: stuck after this
inline constexpr int32_t kLastTold = 2 * kTicks;     // none told this close to the wave's end
inline constexpr int32_t kTold = 3, kDrawing = 4, kShot = 5, kOther = 6;  // instructions
inline constexpr float kDefaultArcherGap = 0.75f;   // seconds between archers
inline constexpr float kMostArcherGap = 5.0f;       // the wave ends after 5 s anyway
inline constexpr uintptr_t kWaveStart = 0x30, kWaveLongest = 0x6E8;  // int clock, float s

// Another archer of the same arrow wave: his instruction (holder +0x50) and the clock when
// it changed (holder +0x54).
struct Archer {
    int32_t instruction;
    int32_t since;
};

// When the mod's slot lets an archer be told to shoot.
struct Turn {
    int32_t notBefore;  // the clock; the game tells him only when the clock is not less
    bool waiting;       // another one was told and has not begun to draw
    int drawing;        // others told or drawing
    int32_t last;       // the last of them told or begun (INT32_MIN for none)
    bool late;          // too near the wave's end for a new one
};

inline int32_t Clamp32(int64_t value) {
    return value > INT32_MAX ? INT32_MAX
                             : (value < INT32_MIN ? INT32_MIN : static_cast<int32_t>(value));
}

// `mine` is the archer's own instruction, `others` the other archers of his wave, `now` the
// clock, `gap` the seconds between archers in ticks (0 or less: the game's volleys) and
// `ends` the clock when the wave ends at the latest. One who was told, draws or has shot is
// left to the game, so an order is never taken back; so is the first of a wave.
inline Turn ArcherTurn(int32_t mine, const Archer* others, int count, int32_t now, int32_t gap,
                       int32_t ends = INT32_MAX) {
    Turn turn{kNoLimit, false, 0, INT32_MIN, false};
    if (gap <= 0 || mine == kTold || mine == kDrawing || mine == kShot || mine == kOther) {
        return turn;
    }
    for (int i = 0; i < count; ++i) {
        const int32_t in = others[i].instruction;
        if (in != kTold && in != kDrawing && in != kOther) {
            continue;
        }
        ++turn.drawing;
        turn.last = others[i].since > turn.last ? others[i].since : turn.last;
        const int64_t waited = static_cast<int64_t>(now) - others[i].since;
        if (in == kTold && waited < kWaitingMost) {
            turn.waiting = true;
        }
    }
    if (turn.waiting) {
        turn.notBefore = Clamp32(static_cast<int64_t>(now) + 1);
    } else if (turn.drawing > 0) {
        const int32_t after = Clamp32(static_cast<int64_t>(turn.last) + gap);
        turn.notBefore = after > kNoLimit ? after : kNoLimit;
        if (static_cast<int64_t>(now) > static_cast<int64_t>(ends) - kLastTold) {
            turn.late = true;
            const int64_t later = static_cast<int64_t>(now) + 1;
            turn.notBefore = Clamp32(later > ends ? later : static_cast<int64_t>(ends));
        }
    }
    return turn;
}

// The clock when an arrow wave ends at the latest: its start and longest time (+0xCC78C0).
// INT32_MAX when the time is not a sensible number.
inline int32_t WaveEnds(int32_t start, float longest) {
    if (!std::isfinite(longest) || longest <= 0.0f || longest > 600.0f) {
        return INT32_MAX;
    }
    return Clamp32(static_cast<int64_t>(start) +
                   static_cast<int64_t>(longest * static_cast<float>(kTicks) + 0.5f));
}

// The gap in clock ticks, as the slot uses it (0: the game's volleys).
inline int32_t GapTicks(float seconds) {
    if (!std::isfinite(seconds) || seconds <= 0.0f) {
        return 0;
    }
    const float most = seconds > kMostArcherGap ? kMostArcherGap : seconds;
    return static_cast<int32_t>(most * static_cast<float>(kTicks) + 0.5f);
}

// Melee in ranged waves (2026-12-03, bout 124 + static on build v1053.9.1110.1020). The
// ranged waves share one update (+0xCD0BF0 -> +0xCCE540): the arrow wave (vtable +0x12A78D0,
// shooting role 3) and a second kind (vtable +0x12A7990, the same update, end, slot +0x60 and
// shot report; shooting role 4: a FlashGrenadier in bout 124). Its loop walks the wave's list
// (entries of 0x20: actor, holder, role, ...; rsi at the role) and gives every member whose
// role is not the shooting one instruction 0 (`mov eax,[r15+0x6D4]` +0xCCE87B, `cmp [rsi],eax;
// jne` +0xCCE882 -> `xor edx,edx; mov rcx,r14; call SetInstruction` +0xCCE8F9; the next
// member at +0xCCE903). So the melee attackers (role 0) of every ranged wave stand: bout 124
// had 6-8 s lulls (22:33:33-40, 22:33:59-34:03) with only the grenadier or an archer in an
// attack. The mod hooks +0xCCE87B: a role-0 member is told here as a melee wave would (3
// while fewer than <at once> are told or in an attack and +0xAF4050 lets him, else 2, close
// in), and the game's 0 is skipped. Members in an attack (4, 6) never reach it (+0xCCE871).
inline constexpr uintptr_t kRangedRoleAt = 0xCCE87B;  // mov eax,[r15+0x6D4] (7 bytes)
inline constexpr uintptr_t kRangedNext = 0xCCE903;    // the next member
inline constexpr uintptr_t kSpecialWaveVtable = 0x12A7990;
inline constexpr int32_t kCloseIn = 2;

// What a ranged wave's melee attacker is told: -1 to leave him as he is. `told` is his
// instruction, `busy` the other role-0 members told to attack or in an attack, `ready`
// whether +0xAF4050 lets him attack now.
inline int32_t RangedOrder(int32_t told, int busy, int atOnce, bool ready) {
    if (told == kTold || told == kDrawing || told == kOther) {
        return -1;
    }
    if (busy < (atOnce > 1 ? atOnce : 1) && ready) {
        return kTold;
    }
    return told == kCloseIn ? -1 : kCloseIn;
}

// What more_attackers.txt asks for: "<melee> <archers> <together> <free archers> <crowd>
// <attacks> <at once> <often> <archer gap> <melee in ranged waves>", all optional.
// Lines that start with a `rescue` word are the rescue's (Rescue.h), those with a `press` word the
// brutes' press's (BrutePress.h), and their numbers are not these.
//
// Archers join (2026-12-18, docs/ENEMY-AI.md section 3). The owner: "since we excluded them from
// the attack slots there has been some wierd behavior but their AI is correct, perhaps now is the
// time to include them again". <together> put the archers in every script melee wave until
// 2026-12-03, when it went off because a mixed wave's melee never attacked; the fix for that
// (<melee in ranged waves>, bout 124) came the same day and <together> stayed off. Since then an
// archer shoots only in arrow waves: in bouts 376 and 378, 147 of 161 and 739 of 896 census rows
// of archers were waiting (role 2), some 2 to 5 m from Jin. The word `archers join` turns
// <together> on (each script melee wave: the archers the game chooses shoot, one after another,
// while its melee attack), `archers apart` off (as 2026-12-03 to 2026-12-17); with neither the
// third number decides, as before.
inline constexpr float kDefaultMelee = 3.0f;    // added to each budget
inline constexpr float kDefaultArchers = 2.0f;  // added to each archer count
inline constexpr float kMostMelee = 20.0f;      // 20 or more lets any group of 4 attack
inline constexpr float kMostArchers = 6.0f;
inline constexpr float kMostBudget = 99.0f;
inline constexpr float kMostCount = 10.0f;

struct Settings {
    float melee = kDefaultMelee;
    float archers = kDefaultArchers;
    bool together = false;  // archers shoot instead (a mixed wave holds the melee back)
    bool free = true;       // archers are not counted in the melee attack slots
    int crowd = kDefaultCrowd;        // a melee wave gets up to this many attackers (0, 1: off)
    float attacks = kDefaultAttacks;  // times as many attacks before a melee wave ends
    int atOnce = kDefaultAtOnce;      // melee attackers that swing at once (1: the game's)
    float often = kDefaultOften;      // each enemy waits 1/often as long between attacks
    float archerGap = kDefaultArcherGap;  // seconds between archers of an arrow wave (0: volleys)
    bool ranged = true;  // melee attackers keep attacking while a ranged wave runs (RangedOrder)
    int archersWord = -1;  // `archers join` 1, `archers apart` 0, none -1 (then <together> as read)
};

// "archers join|apart" anywhere in `text` (the word on its own): 1, 0, or -1 when not there. The
// last one counts. Neither has a digit, so Parse's numbers pass over them as over any word
// ("archers 1" stays the second number, as before).
inline int ArchersWord(const char* text) {
    int found = -1;
    if (!text) return found;
    for (const char* p = text; *p; ++p) {
        if (std::strncmp(p, "archers", 7) != 0) continue;
        if (p > text && (std::isalnum(static_cast<unsigned char>(p[-1])) || p[-1] == '_')) continue;
        const char* q = p + 7;
        if (*q != ' ' && *q != '\t' && *q != '=' && *q != ':') continue;
        while (*q == ' ' || *q == '\t' || *q == '=' || *q == ':') ++q;
        auto is = [&](const char* w, size_t n) {
            return std::strncmp(q, w, n) == 0 && !(std::isalnum(static_cast<unsigned char>(q[n])) || q[n] == '_');
        };
        if (is("join", 4)) found = 1;
        if (is("apart", 5)) found = 0;
    }
    return found;
}

// A number from the file, or the default when there is none or it is not a number. Out of
// range is held to the range.
inline float Valid(float value, float fallback, float most) {
    if (!std::isfinite(value)) {
        return fallback;
    }
    return value < 0.0f ? 0.0f : (value > most ? most : value);
}

// The file's text, which may be empty. Numbers are separated by spaces or new lines.
inline Settings Parse(const char* text) {
    Settings s;
    if (!text) {
        return s;
    }
    const char* at = text;
    float read[10] = {};
    int n = 0;
    while (n < 10 && *at) {
        if (std::strncmp(at, "rescue", 6) == 0 || std::strncmp(at, "press", 5) == 0) {
            while (*at && *at != '\n') ++at;  // the rescue's and the press's words and their numbers
            continue;
        }
        char* end = nullptr;
        const float value = std::strtof(at, &end);
        if (end == at) {
            ++at;  // not a number here: a separator, or a word
            continue;
        }
        read[n++] = value;
        at = end;
    }
    if (n > 0) s.melee = Valid(read[0], kDefaultMelee, kMostMelee);
    if (n > 1) s.archers = Valid(read[1], kDefaultArchers, kMostArchers);
    if (n > 2) s.together = read[2] != 0.0f;
    if (n > 3) s.free = read[3] != 0.0f;
    if (n > 4) s.crowd = static_cast<int>(Valid(read[4], kDefaultCrowd, kMostCrowd));
    if (n > 5) s.attacks = std::fmax(Valid(read[5], kDefaultAttacks, kMostTimes), 1.0f);
    if (n > 6) {
        s.atOnce = static_cast<int>(std::fmax(Valid(read[6], kDefaultAtOnce, kMostAtOnce), 1.0f));
    }
    if (n > 7) s.often = std::fmax(Valid(read[7], kDefaultOften, kMostOften), 1.0f);
    if (n > 8) s.archerGap = Valid(read[8], kDefaultArcherGap, kMostArcherGap);
    if (n > 9) s.ranged = read[9] != 0.0f;
    s.archersWord = ArchersWord(text);
    if (s.archersWord >= 0) s.together = s.archersWord == 1;
    return s;
}

// The melee chooser's score of a group, lower is better [static, +0xAEBA90], without the
// distance and the two smaller terms: how far its cost is from the budget (0 within 2,
// up to 3 at 5 or more away, curve .data +0x181E138) and its size (+0x1234860 under the
// "other" rule, +0x1234890 under the melee rule). Only for the tests: it shows why a big
// budget alone gives one attacker while an arrow wave runs, and groups of 4 after the fix.
inline float GroupScore(float budget, float cost, int size, uint8_t rule) {
    const float gap = std::fabs(budget - cost);
    const float off = gap <= 2.0f ? 0.0f : (gap >= 5.0f ? 3.0f : gap - 2.0f);
    static constexpr float kOther[4] = {0.0f, 0.5f, 1.0f, 1.5f};
    static constexpr float kMelee[4] = {0.0f, -0.5f, -1.0f, -2.0f};
    const int i = size < 0 ? 0 : (size > 3 ? 3 : size);
    return off + (rule == kMeleeRule ? kMelee[i] : (rule == kOtherRule ? kOther[i] : 0.0f));
}

// The tables to write. `game` is what the game has (kGameBudget, kGameArchers).
inline void Budgets(const float* game, float add, float* out) {
    for (int i = 0; i < kBudgets; ++i) {
        out[i] = std::fmin(game[i] + add, kMostBudget);
    }
}

inline void ArcherCounts(const float* game, float add, float* out) {
    for (int i = 0; i < kArcherCounts; ++i) {
        out[i] = std::fmin(game[i] + add, kMostCount);
    }
}

// Takes out of `list` every actor that is also in `other` (a melee attacker may not shoot in
// the same wave: the game refuses the wave then), and nulls. Keeps the order. Returns how
// many are left.
inline int RemoveShared(uintptr_t* list, int count, const uintptr_t* other, int others) {
    int kept = 0;
    for (int i = 0; i < count; ++i) {
        bool shared = list[i] == 0;
        for (int j = 0; j < others && !shared; ++j) {
            shared = other[j] == list[i];
        }
        if (!shared) {
            list[kept++] = list[i];
        }
    }
    return kept;
}

// Adds to `list` (count long, room for `room`) the actors of `more` that are not in it
// yet, in their order (nearest first), until it holds `want`. Nulls are skipped. Returns
// the new count.
inline int TopUp(uintptr_t* list, int count, int room, const uintptr_t* more, int n, int want) {
    const int most = want < room ? want : room;
    for (int i = 0; i < n && count < most; ++i) {
        bool there = more[i] == 0;
        for (int j = 0; j < count && !there; ++j) {
            there = list[j] == more[i];
        }
        if (!there) {
            list[count++] = more[i];
        }
    }
    return count;
}

// The most attacks of a melee wave, `times` the game's, rounded up, never fewer than the
// game's and never more than 99.
inline int32_t MostAttacks(int32_t game, float times) {
    if (!std::isfinite(times) || times <= 1.0f || game <= 0) {
        return game;
    }
    const double most = std::ceil(static_cast<double>(game) * times - 1e-6);
    return most >= kMostAttacksEver ? (game > kMostAttacksEver ? game : kMostAttacksEver)
                                     : static_cast<int32_t>(most);
}

// A fight's script may ask for a melee wave again when it finds an arrow wave instead.
// Then the second ask, soon after, gets the melee wave it asked for, so that it never
// goes round and round.
inline constexpr uint64_t kAgainMs = 2000;

class Gate {
public:
    bool May(uintptr_t director, uint64_t now) const {
        return director != last_ || now - when_ >= kAgainMs;
    }
    void Mixed(uintptr_t director, uint64_t now) {
        last_ = director;
        when_ = now;
    }

private:
    uintptr_t last_ = 0;
    uint64_t when_ = 0;
};

// The melee wave a new one replaces (docs/AI-PACING-FINDINGS.md). The release has no
// wave_trace.txt or enemy_census.txt, so a player's log could not say why enemies waited
// (2026-12-03, rc_final_log.txt). Each new wave against Jin now logs how the one before it
// stood: [static] its done check (slot +0x50, +0xCC73C0 on build v1053.9.1110.1020) ends it
// 4 s (+0x6D8) after its start (+0x30) with no attack, 10 s (+0x6DC) after its first attack
// (+0x738), 5 s (+0x6E0) after its last (+0x73C), at its most attacks (+0x730 against +0x6F8,
// +0xCC75C6), or (+0xCC75D3) while +0x734 is above 0 and Jin's health share
// ([target+0x1974] / [+0x1970]) is under the mercy share +0x6FC[min(+0x734, 2)]: 0.6 and 1.0
// on difficulty 0, 0.3 on 1, none above (the records' +8..+0x10; the mercy check also asks a
// function first, +0xCC75DE, not read). It looks not done while a member is in his attack
// (`cmp r8d,4; je` on [holder+0x50], +0xCC740C). None of it is changed: logging only.
inline constexpr uintptr_t kMeleeWaveVtable = 0x12A75C0;
inline constexpr uintptr_t kWaveTimes = 0x6D8;  // 3 floats: no attack, after the first, after the last
inline constexpr uintptr_t kWaveMost = 0x6F8, kWaveMercy = 0x6FC;  // int; 3 floats
inline constexpr uintptr_t kWaveAttacks = 0x730, kWaveMercyIndex = 0x734;
inline constexpr uintptr_t kWaveFirst = 0x738, kWaveLast = 0x73C;  // clock, kNoLimit for none
inline constexpr uintptr_t kHealth = 0x1974, kMostHealth = 0x1970;

struct WaveState {
    int32_t now = 0, start = 0, first = kNoLimit, last = kNoLimit;  // the clock (kTicks a second)
    int32_t attacks = 0, most = 0, mercyIndex = 0;
    float times[3] = {};   // no attack, after the first, after the last (seconds)
    float mercy[3] = {};   // the mercy shares
    float health = -1.0f;  // Jin's share of his health, 0..1 (below 0: not known)
};

// Why the wave would be done by now: a set of these (0: still running, so the new wave
// replaced it).
enum WaveEnd : unsigned {
    kStillRunning = 0,
    kEndMostAttacks = 1,
    kEndNoAttack = 2,
    kEndAfterFirst = 4,
    kEndAfterLast = 8,
    kEndMercy = 16,
};

inline double Seconds(int32_t from, int32_t to) {
    return (static_cast<double>(to) - static_cast<double>(from)) / kTicks;
}

inline unsigned WhyEnded(const WaveState& w) {
    unsigned why = kStillRunning;
    if (w.most > 0 && w.attacks >= w.most) {
        why |= kEndMostAttacks;
    }
    if (w.first == kNoLimit) {
        if (w.times[0] > 0.0f && Seconds(w.start, w.now) >= w.times[0]) {
            why |= kEndNoAttack;
        }
    } else if (w.times[1] > 0.0f && Seconds(w.first, w.now) >= w.times[1]) {
        why |= kEndAfterFirst;
    }
    if (w.last != kNoLimit && w.times[2] > 0.0f && Seconds(w.last, w.now) >= w.times[2]) {
        why |= kEndAfterLast;
    }
    if (w.mercyIndex > 0 && w.health >= 0.0f) {
        const int i = w.mercyIndex < 2 ? w.mercyIndex : 2;
        if (w.health < w.mercy[i]) {
            why |= kEndMercy;
        }
    }
    return why;
}

// The reasons as words, "; " between them, into `out` (always ended with a 0).
inline void EndText(unsigned why, char* out, size_t size) {
    if (!out || size == 0) {
        return;
    }
    out[0] = 0;
    if (why == kStillRunning) {
        std::snprintf(out, size, "was still running (the new wave replaced it)");
        return;
    }
    static constexpr struct {
        unsigned bit;
        const char* text;
    } kTexts[] = {{kEndMostAttacks, "had its most attacks"},
                  {kEndNoAttack, "had no attack in its first seconds"},
                  {kEndAfterFirst, "was long past its first attack"},
                  {kEndAfterLast, "had no attack for a while"},
                  {kEndMercy, "spared Jin (his health under its mercy share)"}};
    size_t used = 0;
    for (const auto& t : kTexts) {
        if (!(why & t.bit) || used + 1 >= size) {
            continue;
        }
        const int n = std::snprintf(out + used, size - used, "%s%s", used ? "; " : "", t.text);
        if (n < 0) {
            break;
        }
        used += static_cast<size_t>(n) < size - used ? static_cast<size_t>(n) : size - used - 1;
    }
}

// In the mod (MoreAttackers.cpp). base: the game's image. If any of the game's code or
// tables is not as expected, the part that needs it is never changed.
void Install(uintptr_t base);
void Remove();  // gives the game its own tables back
// From the control thread: whether more_attackers.txt is there, and what it asks for.
void Set(bool on, const Settings& settings);

// The rescue (RescueGame.cpp; the AI thread, in a director's update, where the game sets melee
// waves itself): a melee wave on `director` with these attackers, through the same path as the
// game's own SetMeleeWave (crowds, the wave lines). False when the wave hook is not in.
bool RescueWave(uintptr_t director, const uintptr_t* actors, int count);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::attackers
