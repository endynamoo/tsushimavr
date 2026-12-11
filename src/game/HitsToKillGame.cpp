#include "game/HitsToKillGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "feature/Feature.h"

namespace tsv::hitskill {
namespace {

// [static, build v1053.9.1110.1020] The difficulty: +0x51F3A0(settings) returns 0 easy, 1
// normal, 2 hard, 3 lethal (its callers index four-entry tables with it: the windup leads 1.0,
// 0.8, 0.6, 0.5 s at +0x1209830; the revive's Resolve 1, 2, 3, 3 at +0x1214E10). Its callers
// pass the settings at +0x1CF52B0 (+0x8E6E6E: lea rcx, [rip + 0x140E43B]); it reads +0x34 of
// them, or a mode's own 1 to 3.
constexpr uintptr_t kDifficulty = 0x51F3A0;
constexpr uintptr_t kSettings = 0x1CF52B0;
constexpr uint8_t kDifficultyBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
                                        0xD9, 0x48, 0x8D, 0x0D, 0x20, 0x2C, 0x9B, 0x01};
constexpr uintptr_t kCaller = 0x8E6E6E;
constexpr uint8_t kCallerBytes[] = {0x48, 0x8D, 0x0D, 0x3B, 0xE4, 0x40, 0x01};
using DifficultyFn = int (*)(uintptr_t settings);

constexpr uintptr_t kHitAmount = 0x94;  // the damage function's hit: below 0 is damage
constexpr uintptr_t kHitFlags = 0x90;   // its flags; 0x10000000: the mod's own hit
constexpr uint32_t kModHitFlag = 0x10000000;
constexpr uint64_t kNoteMs = 1000;  // a noted strike is looked for this long

uintptr_t g_base = 0;
std::atomic<bool> g_difficultyKnown{false};
std::mutex g_lock;
Config g_config;  // g_lock
bool g_said = false;

struct Note {
    uintptr_t target = 0;
    float least = 0.0f;
    uint64_t tick = 0;
};
Note g_notes[8];  // g_lock
int g_next = 0;

bool CallDifficulty(int* out) {
    __try {
        *out = reinterpret_cast<DifficultyFn>(g_base + kDifficulty)(g_base + kSettings);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadHit(uintptr_t hit, uint32_t* flags, float* amount) {
    if (hit < 0x10000) return false;
    __try {
        std::memcpy(flags, reinterpret_cast<const void*>(hit + kHitFlags), sizeof(*flags));
        std::memcpy(amount, reinterpret_cast<const void*>(hit + kHitAmount), sizeof(*amount));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteAmount(uintptr_t hit, float amount) {
    __try {
        std::memcpy(reinterpret_cast<void*>(hit + kHitAmount), &amount, sizeof(amount));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

const char* DifficultyName(int d) {
    switch (d) {
        case 0: return "easy";
        case 1: return "normal";
        case 2: return "hard";
        case 3: return "lethal";
        default: return "not known";
    }
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    const bool getter = std::memcmp(reinterpret_cast<const void*>(base + kDifficulty),
                                    kDifficultyBytes, sizeof(kDifficultyBytes)) == 0;
    const bool caller = std::memcmp(reinterpret_cast<const void*>(base + kCaller), kCallerBytes,
                                    sizeof(kCallerBytes)) == 0;
    g_difficultyKnown.store(getter && caller, std::memory_order_relaxed);
    Log("hits to kill: the game's difficulty getter +0x%llX is %s (its settings +0x%llX%s)",
        static_cast<unsigned long long>(kDifficulty), getter ? "as expected" : "NOT as expected",
        static_cast<unsigned long long>(kSettings), caller ? "" : ", NOT confirmed by a caller");
}

void SetFile(bool exists, const std::string& text) {
    const Config next = exists ? Parse(text) : Config{};
    std::lock_guard guard(g_lock);
    if (g_said && next == g_config) return;
    g_said = true;
    g_config = next;
    if (!next.on) {
        Log("hits to kill: off (damage.txt says off): strikes do what the damage chain makes");
        return;
    }
    Log("hits to kill: ON%s: a landed strike does at least most health / N: normal %d, brute "
        "%d, oni %d, oni_brute %d, elite %d, boss %d; stronger ones up to x%.2f of that; "
        "difficulty %s",
        exists ? " (damage.txt)" : "", next.hits[0], next.hits[1], next.hits[2], next.hits[3],
        next.hits[4], next.hits[5], next.bonus,
        next.difficulty == Difficulty::On    ? "on (easy -1, hard and lethal +1)"
        : next.difficulty == Difficulty::Off ? "off"
                                             : "easier (easy -1 only)");
}

Config Current() {
    std::lock_guard guard(g_lock);
    return g_config;
}

int GameDifficulty() {
    if (!g_difficultyKnown.load(std::memory_order_relaxed) || !g_base) return -1;
    int d = -1;
    if (!CallDifficulty(&d) || d < 0 || d > 3) {
        static bool told = false;
        if (!told) {
            told = true;
            Log("hits to kill: the game's difficulty could not be read (%d): not used", d);
        }
        return -1;
    }
    static int was = -2;
    if (d != was) {
        was = d;
        Log("hits to kill: the game's difficulty is %d (%s)", d, DifficultyName(d));
    }
    return d;
}

void NoteLeast(uintptr_t target, float least) {
    if (!target || !(least > 0.0f)) return;
    std::lock_guard guard(g_lock);
    g_notes[g_next] = {target, least, GetTickCount64()};
    g_next = (g_next + 1) % 8;
}

float Floored(uintptr_t target, bool mod, float amount) {
    if (!mod || !target) return amount;
    float least = 0.0f;
    {
        std::lock_guard guard(g_lock);
        const uint64_t now = GetTickCount64();
        for (Note& n : g_notes) {
            if (n.target == target && n.least > 0.0f && now - n.tick <= kNoteMs) {
                least = n.least;
                n = Note{};
                break;
            }
        }
    }
    const float out = AtLeast(amount, least);
    if (out != amount) {
        Log("hits to kill: %llX: the game would land %.1f of the strike: %.1f instead",
            static_cast<unsigned long long>(target), -amount, -out);
    }
    return out;
}

void OnDamage(uintptr_t target, uintptr_t hit) {
    uint32_t flags = 0;
    float amount = 0.0f;
    if (!ReadHit(hit, &flags, &amount)) return;
    const float out = Floored(target, (flags & kModHitFlag) != 0, amount);
    if (out != amount) WriteAmount(hit, out);
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "hitskill"; }
    // damage.txt: the game's difficulty for hits to kill.
    bool Install(const feature::InstallCtx& c) override {
        hitskill::Install(c.base);
        return true;
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // damage.txt: on without it, `hits off` in it turns it off, and its words set how many
        // strikes kill each class (HitsToKill.h).
        {
            switches::Stream file(v.Dir(), L"damage.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            hitskill::SetFile(exists, text);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::hitskill
