#pragma once

// Jin's buffs against Big Crunch 0.2's strong enemies (jin_buffs.txt, off with no file; the owner,
// 2026-12-06: "how overpowered the enemies are, it will let us really buff Jin"). The pure part:
// the file and the arithmetic, tested on its own (jin_buffs_selftest). The game side is
// JinBuffsGame.cpp. Research: docs/DYNAMIC-EVENTS-RESEARCH.md section 5 (research/dynamic-events).
//
// [static, build v1053.9.1110.1020] Three mid hooks, each for Jin only ([+0x34DBC30]):
//   - the damage step's join +0x854533 (in +0x850CF0, after Jin's Defense and before the lethal
//     checks, so they see the scaled number): r12 the target (a person, from +0x850D52) and r13
//     the same when it is a hero; xmm7 the health damage, xmm9 the block damage (both positive).
//   - the stat getter +0x8EB220 at +0x8EB23E, just after `movss xmm0, [rdi + rbx*4 + 0x43A8]`:
//     rdi the person, rbx the stat, xmm0 its value. Some stats are read without it (0xA7, 0xD9,
//     0x4C) and are not changed.
//   - AddResolve +0x8E28E0 at its join +0x8E2A41 (`movss xmm2, [rbx+0x43A4]`): rbx the hero,
//     xmm6 the change after the game's own gain scaling (a gain when above 0).
// The hooks are installed the first time the file is there (at the start, or later on the
// control thread); its numbers are read live. No file, or "off": every hook passes the game's
// numbers through.
//
// The lines (# starts a comment):
//   damage_taken <f>     Jin's health damage times f (0..4; 0.6 = 40% less)
//   guard_taken <f>      the damage to his guard (block) times f (0..4)
//   resolve_gain <f>     his Resolve gains times f (0..10)
//   stat <id> x|+|= <v>  one of his stats through the getter: times, plus or set to v (|v| <=
//                        100000); <id> is a number (0x55) or a name below (HealingBonusScale)
//   log                  a line for every change (else the first ones, then a count every 10 s)
//   off                  as if there were no file

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "game/GamePieces.h"

namespace tsv::jinbuffs {

inline constexpr int kMostStats = 16;
inline constexpr int kMostStatId = 0x1FF;
inline constexpr float kMostDamageScale = 4.0f, kMostResolveScale = 10.0f, kMostStatValue = 100000.0f;

struct StatRule {
    int id = -1;
    char op = 'x';  // 'x' times, '+' plus, '=' set
    float value = 1.0f;
};

struct Settings {
    bool on = false;
    float damageTaken = 1.0f;
    float guardTaken = 1.0f;
    float resolveGain = 1.0f;
    StatRule stats[kMostStats];
    int statCount = 0;
    bool logAll = false;
    bool Changes() const {
        return on && (damageTaken != 1.0f || guardTaken != 1.0f || resolveGain != 1.0f || statCount);
    }
};

// The stats the research names (the names at +0x17C57A0, read from the exe).
struct StatName {
    int id;
    const char* name;
};
inline constexpr StatName kStatNames[] = {
    {0x1D, "CriticalDefenseDR"},  {0x20, "CriticalHealthThreshold"},
    {0x23, "DamageMeterAmount"},  {0x24, "Defense"},
    {0x25, "DefenseScale"},       {0x55, "HealingBonusScale"},
    {0x56, "HealthRegenScale"},   {0x75, "MaximumHealingScale"},
    {0x76, "MaximumHealth"},      {0x77, "MeleeDamage"},
    {0x83, "MeterHealAmount"},    {0x85, "ParryWindowMod"},
    {0x86, "ParryMeterAmount"},   {0x87, "PerfectParryWindowMod"},
    {0x89, "PerfectParryMeterScale"}, {0x8C, "PerfectDodgeMeterScale"},
    {0x8D, "PerfectDodgeWindowMod"},  {0xCD, "ToolMeterAmount"},
};

inline const char* NameOfStat(int id) {
    for (const StatName& s : kStatNames) {
        if (s.id == id) return s.name;
    }
    return nullptr;
}

namespace detail {
inline bool Space(char c) { return c == ' ' || c == '\t' || c == '\r'; }
inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}
inline bool Float(const std::string& text, float lo, float hi, float* out) {
    if (text.empty()) return false;
    char* end = nullptr;
    const float v = std::strtof(text.c_str(), &end);
    if (end != text.c_str() + text.size() || !std::isfinite(v) || v < lo || v > hi) return false;
    *out = v;
    return true;
}
}  // namespace detail

// A stat by number (decimal or 0x hex) or by a name above (any case); -1 if neither.
inline int StatId(const std::string& word) {
    const std::string w = detail::Lower(word);
    for (const StatName& s : kStatNames) {
        if (detail::Lower(s.name) == w) return s.id;
    }
    if (w.empty()) return -1;
    const bool hex = w.size() > 2 && w[0] == '0' && w[1] == 'x';
    char* end = nullptr;
    const long v = std::strtol(w.c_str(), &end, hex ? 16 : 10);
    if (end != w.c_str() + w.size() || v < 0 || v > kMostStatId) return -1;
    return static_cast<int>(v);
}

// One line; false if it is not understood (it then changes nothing).
inline bool ParseLine(std::string line, Settings* s) {
    const size_t hash = line.find('#');
    if (hash != std::string::npos) line.resize(hash);
    std::string w[4];
    int n = 0;
    size_t at = 0;
    while (at < line.size()) {
        while (at < line.size() && detail::Space(line[at])) ++at;
        if (at >= line.size()) break;
        size_t end = at;
        while (end < line.size() && !detail::Space(line[end])) ++end;
        if (n == 4) return false;
        w[n++] = line.substr(at, end - at);
        at = end;
    }
    if (n == 0) return true;
    const std::string key = detail::Lower(w[0]);
    if (n == 1) {
        if (key == "off") s->on = false;
        else if (key == "log") s->logAll = true;
        else return false;
        return true;
    }
    if (n == 2) {
        if (key == "damage_taken") return detail::Float(w[1], 0.0f, kMostDamageScale, &s->damageTaken);
        if (key == "guard_taken") return detail::Float(w[1], 0.0f, kMostDamageScale, &s->guardTaken);
        if (key == "resolve_gain") return detail::Float(w[1], 0.0f, kMostResolveScale, &s->resolveGain);
        return false;
    }
    if (n != 4 || key != "stat") return false;
    StatRule r;
    r.id = StatId(w[1]);
    const std::string op = detail::Lower(w[2]);
    if (r.id < 0 || op.size() != 1 || (op[0] != 'x' && op[0] != '+' && op[0] != '=') ||
        !detail::Float(w[3], -kMostStatValue, kMostStatValue, &r.value)) {
        return false;
    }
    r.op = op[0];
    for (int i = 0; i < s->statCount; ++i) {
        if (s->stats[i].id == r.id) {
            s->stats[i] = r;  // the last line for a stat wins
            return true;
        }
    }
    if (s->statCount >= kMostStats) return false;
    s->stats[s->statCount++] = r;
    return true;
}

// The whole file. No file: off. `bad` counts the lines not understood.
inline Settings Parse(const std::string& text, bool present, int* bad) {
    Settings s;
    s.on = present;
    int notUnderstood = 0;
    size_t from = 0;
    while (present && from <= text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        if (!ParseLine(text.substr(from, to - from), &s)) ++notUnderstood;
        from = to + 1;
    }
    if (bad) *bad = notUnderstood;
    return s;
}

// --- The arithmetic (each keeps the game's number when it is not a sane one) -----------------

// A damage (positive) times the factor.
inline float ScaleDamage(float damage, float factor) {
    if (!std::isfinite(damage) || damage <= 0.0f || !std::isfinite(factor) || factor < 0.0f) {
        return damage;
    }
    return damage * factor;
}

// A Resolve change: only a gain (above 0) is scaled.
inline float ScaleGain(float delta, float factor) {
    if (!std::isfinite(delta) || delta <= 0.0f || !std::isfinite(factor) || factor < 0.0f) {
        return delta;
    }
    return delta * factor;
}

inline float ApplyStat(const StatRule& r, float value) {
    if (!std::isfinite(value)) return value;
    switch (r.op) {
        case 'x': return value * r.value;
        case '+': return value + r.value;
        case '=': return r.value;
        default: return value;
    }
}

// The rule for a stat, or nullptr.
inline const StatRule* RuleFor(const Settings& s, int id) {
    for (int i = 0; i < s.statCount; ++i) {
        if (s.stats[i].id == id) return &s.stats[i];
    }
    return nullptr;
}

// jin_buffs.txt's settings with another part's (the war table's upgrades and loadout,
// WarUpgrades.h) on top: the scales multiply (kept in range), a stat both name is combined when
// the ops agree (x times x, + plus +), else the file's rule wins; the other part's stats follow
// the file's while there is room. The file's `log` is kept. Either one off: the other alone.
inline Settings Combine(const Settings& file, const Settings& extra) {
    if (!extra.on) return file;
    Settings out = file.on ? file : Settings{};
    out.on = true;
    const auto clamp = [](float v, float hi) { return v < 0.0f ? 0.0f : v > hi ? hi : v; };
    out.damageTaken = clamp(out.damageTaken * extra.damageTaken, kMostDamageScale);
    out.guardTaken = clamp(out.guardTaken * extra.guardTaken, kMostDamageScale);
    out.resolveGain = clamp(out.resolveGain * extra.resolveGain, kMostResolveScale);
    for (int i = 0; i < extra.statCount; ++i) {
        const StatRule& r = extra.stats[i];
        StatRule* same = nullptr;
        for (int k = 0; k < out.statCount; ++k) {
            if (out.stats[k].id == r.id) same = &out.stats[k];
        }
        if (same) {
            if (same->op == 'x' && r.op == 'x') same->value *= r.value;
            if (same->op == '+' && r.op == '+') same->value += r.value;
            continue;
        }
        if (out.statCount < kMostStats) out.stats[out.statCount++] = r;
    }
    return out;
}

inline std::string Describe(const Settings& s) {
    if (!s.on) return "off";
    char b[160];
    std::snprintf(b, sizeof(b), "damage taken x%.2f, guard taken x%.2f, Resolve gains x%.2f",
                  s.damageTaken, s.guardTaken, s.resolveGain);
    std::string out = b;
    for (int i = 0; i < s.statCount; ++i) {
        const StatRule& r = s.stats[i];
        const char* name = NameOfStat(r.id);
        std::snprintf(b, sizeof(b), ", stat 0x%X%s%s%s %c %.3f", r.id, name ? " (" : "",
                      name ? name : "", name ? ")" : "", r.op, r.value);
        out += b;
    }
    if (s.logAll) out += ", every change logged";
    return out;
}

// --- The game's code -----------------------------------------------------------------------------

enum PieceId : int { kDamageTarget, kDamageJoin, kStatGetter, kResolveAdd, kResolveJoin, kPieceCount };

using pieces::Piece;
inline constexpr Piece kPieces[kPieceCount] = {
    {"the damage step's target (r12, r13)", 0x850D20,
     "48 8B 5A 48 45 33 FF 48 89 55 80 4D 8B F0 48 89 4D C8 48 8B F2 48 89 9D F0 00 00 00 48 85 "
     "DB 74 1A 48 8B 03 48 8B CB FF 50 20 83 C0 F2 83 F8 03 77 09 4C 8B E3"},
    {"the damage step's join (after Defense)", 0x854502,
     "BA 25 00 00 00 49 8B CD E8 ?? ?? ?? ?? 41 0F 2F C5 76 19 BA 25 00 00 00 49 8B CD E8 ?? ?? ?? "
     "?? 41 0F 28 CF F3 0F 5C C8 F3 0F 59 F9 F3 41 0F 5F F8 44 38 7C 24 68 0F 85 80 00 00 00 41 0F "
     "2F FD"},
    {"the stat getter", 0x8EB220,
     "48 89 5C 24 08 57 48 83 EC 20 48 63 DA 48 8B F9 E8 ?? ?? ?? ?? F3 0F 10 84 9F A8 43 00 00 48 "
     "8B 5C 24 30 48 83 C4 20 5F C3"},
    {"AddResolve's start", 0x8E28E0,
     "48 8B C4 48 89 58 10 48 89 68 18 56 48 81 EC 80 00 00 00 0F 29 70 E8 41 0F B6 F1 48 89 78 08 "
     "49 8B E8 0F 29 78 D8 0F 28 F1 44 0F 29 40 C8 48 8B D9"},
    {"AddResolve's join", 0x8E2A41,
     "F3 0F 10 93 A4 43 00 00 48 8B BC 24 90 00 00 00 0F 28 CA F3 0F 58 CE"},
};

// The hooks, from the pieces: the damage join is the pattern's `cmp byte [rsp+0x68], r15b`;
// the stat getter's hook follows its read; AddResolve's join must be in AddResolve.
inline constexpr uint32_t kDamageHookFrom = 0x31;        // in kDamageJoin's pattern
inline constexpr uint32_t kStatHookFrom = 0x1E;          // in the getter
inline constexpr uint32_t kResolveJoinFrom = 0x161;      // the join from AddResolve's start
inline constexpr uint32_t kDamageTargetFrom = 0x3813;    // the join from the target's piece
static_assert(0x854502 + kDamageHookFrom == 0x854533);
static_assert(0x8EB220 + kStatHookFrom == 0x8EB23E);
static_assert(0x8E28E0 + kResolveJoinFrom == 0x8E2A41);
static_assert(0x850D20 + kDamageTargetFrom == 0x854533);

// --- What one damage step is ----------------------------------------------------------------------
//
// [static, 2026-12-17, the pinned exe] +0x850CF0(global, request, record) has two callers only:
//   - +0x850A60 (in +0x850940, the hits' queue): a BLOW that lands. Its record goes on to the damage
//     function. The code after the call: mov dword [rbx+0x28], 1 (C7 43 28 01 00 00 00).
//   - +0x8582AD (in +0x8581C0): an ESTIMATE of what a hit would do; the game's parry grade
//     (+0x870B14) asks one every frame from an attack's start, up to a second before it lands. Its
//     record is read and thrown away. After that call: mov rcx, [rdi+0x60].
// [rec] Bout 370, 09:54:25.173 to .769: 20 logged steps of the same 37.5 (the log's own limit) while
// the attack wound up; its one blow landed at 26.095. So what counts hits must ask which it is.
// The request at the join: [rbp - 0x80], where the function keeps it (+0x850D27; it reads it back
// there itself, +0x856F6E); +0x48 the one struck, +0x58 the striker, +0x60 the weapon, +0x80 the
// attack's move. The return address: [rsp + 0x8C8] (7 pushes, 0x890).
inline constexpr uint32_t kStepReturn = 0x8C8;
inline constexpr uint32_t kStepRequest = 0x80;  // under rbp
inline constexpr uint32_t kStepStruck = 0x48, kStepStriker = 0x58, kStepWeapon = 0x60, kStepMove = 0x80;

enum class StepKind : uint8_t { Blow, Estimate, Unknown };

inline const char* StepKindName(StepKind k) {
    return k == StepKind::Blow ? "a blow" : k == StepKind::Estimate ? "an estimate" : "not known";
}

// Which, from the code's 7 bytes at the return address.
inline StepKind StepKindOf(const uint8_t after[7]) {
    constexpr uint8_t kBlow[7] = {0xC7, 0x43, 0x28, 0x01, 0x00, 0x00, 0x00};
    constexpr uint8_t kEstimate[4] = {0x48, 0x8B, 0x4F, 0x60};
    bool blow = true, estimate = true;
    for (int i = 0; i < 7; ++i) blow = blow && after[i] == kBlow[i];
    for (int i = 0; i < 4; ++i) estimate = estimate && after[i] == kEstimate[i];
    return blow ? StepKind::Blow : estimate ? StepKind::Estimate : StepKind::Unknown;
}

struct DamageStep {
    StepKind kind = StepKind::Unknown;
    uintptr_t striker = 0;  // a person, 0 none or not read (a fall, fire)
    uintptr_t weapon = 0;
    uint64_t move = 0;      // the attack's move key
};

// The lethal guards' order (JinBuffsGame.h SetLethalGuard): the slots in use (`used`), each with its
// `order`, into `out` (the slot numbers to call, lower order first; a tie keeps the order they were
// set, the lower slot first). Gofu's ward (-100) before Genjutsu's death swap and the training
// yard's (0). Returns how many.
inline int GuardOrder(const bool* used, const int* order, int n, int* out) {
    int m = 0;
    for (int i = 0; i < n; ++i) {
        if (!used[i]) continue;
        int at = m;
        while (at > 0 && order[out[at - 1]] > order[i]) {
            out[at] = out[at - 1];
            --at;
        }
        out[at] = i;
        ++m;
    }
    return m;
}

}  // namespace tsv::jinbuffs
