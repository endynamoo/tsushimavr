// ridge_draw.txt: the sword on a roof's ridge, the game side (RidgeDraw.h has the rules and the
// research; static RE on build v1053.9.1110.1020, 2026-12-18).
//
// - +0x692400 HasKey(person, key): `add rcx, 0x1678` (the person's state keys), +0xACAC30 (the
//   merged lists, rebuilt when dirty by +0xACBBC0), then a linear search of the list at +0x30
//   ({keys, count}) for the key. 45 callers. The hero's weapon update asks it with
//   0x711675E5039B1A39 at +0x9012DC (put away) and +0x9013A1 (drawn: a yes asks the put-away
//   ability at once, +0x90143A).
// - Hooked here (inline, its first 16 bytes checked): only that key asked of Jin is ever answered
//   by the mod, and only while CameraProbe's sword says the player wants the katana out (Publish).
//   Everything else goes to the game's own code.
// - Jin's keys are read here, not asked (no call into the game, guarded reads), for the stay's
//   lines and NativeDraw's keepOut: the list at person +0x1678 +0x30 as the game last merged it
//   (its weapon update asks every image, so it is at most an image old).

#include "game/RidgeDrawGame.h"

#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SwitchFiles.h"

namespace tsv::ridgedraw {
namespace {

constexpr uintptr_t kHasKey = 0x692400;
constexpr uint8_t kHasKeyCode[16] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x81,
                                     0xC1, 0x78, 0x16, 0x00, 0x00, 0x48, 0x8B, 0xDA};
constexpr uintptr_t kKeys = 0x1678;       // person: his state keys
constexpr uintptr_t kMerged = 0x30;       // the keys: the merged list HasKey searches {ptr, count}
constexpr int kMostKeys = 64;
constexpr uint64_t kAnswerMs = 400;       // a published answer lasts this long without the next

std::atomic<bool> g_begun{false};
std::atomic<bool> g_hookIn{false};
safetyhook::InlineHook g_hasKeyHook;

std::mutex g_settingsMutex;
Settings g_settings;  // under g_settingsMutex

std::atomic<uintptr_t> g_jin{0};
std::atomic<uint64_t> g_answerUntil{0};
std::atomic<uint64_t> g_answers{0};
std::atomic<uint64_t> g_answersAt10{0};

// The stay (the image's thread only: Tagged and NoteDraw are both called from DriveDraw).
Steady g_steady;
Tracker g_tracker;
uint64_t g_lastKeysHash = 0;
uint64_t g_lastKeysLog = 0;
int g_keysLines = 0;
uint64_t g_keysMinute = 0;

bool ReadU64(uintptr_t at, uint64_t* out) {
    if (at < 0x10000) return false;
    __try {
        *out = *reinterpret_cast<const volatile uint64_t*>(at);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadI32(uintptr_t at, int32_t* out) {
    if (at < 0x10000) return false;
    __try {
        *out = *reinterpret_cast<const volatile int32_t*>(at);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Jin's merged state keys; -1 when they cannot be read.
int ReadKeys(uintptr_t jin, uint64_t* keys, int most) {
    uint64_t list = 0;
    int32_t count = 0;
    const uintptr_t at = jin + kKeys + kMerged;
    if (!jin || !ReadU64(at, &list) || !ReadI32(at + 8, &count) || count < 0 || count > 4096) {
        return -1;
    }
    if (count > 0 && !list) return -1;
    const int n = count < most ? count : most;
    for (int i = 0; i < n; ++i) {
        if (!ReadU64(static_cast<uintptr_t>(list) + static_cast<uintptr_t>(i) * 8, &keys[i])) return -1;
    }
    return count;
}

// The hook: only the no-weapon key asked of Jin while the sword is wanted out is the mod's.
bool OnHasKey(uintptr_t person, uint64_t key) {
    if (key == kNoWeaponKey && person != 0 && person == g_jin.load(std::memory_order_relaxed)) {
        const uint64_t until = g_answerUntil.load(std::memory_order_relaxed);
        if (until != 0 && GetTickCount64() <= until) {
            g_answers.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
    }
    return g_hasKeyHook.unsafe_call<bool>(person, key);
}

void InstallHook(uintptr_t base) {
    if (std::memcmp(reinterpret_cast<const void*>(base + kHasKey), kHasKeyCode, sizeof(kHasKeyCode)) != 0) {
        Log("ridge: the game's state-key ask +0x%X is NOT as expected (another game build?): no answers; "
            "the mod's own hold still works on the key it reads",
            static_cast<unsigned>(kHasKey));
        return;
    }
    g_hasKeyHook =
        safetyhook::create_inline(reinterpret_cast<void*>(base + kHasKey), reinterpret_cast<void*>(&OnHasKey));
    const bool ok = static_cast<bool>(g_hasKeyHook);
    g_hookIn.store(ok, std::memory_order_release);
    Log("ridge: the game's state-key ask +0x%X hook %s", static_cast<unsigned>(kHasKey),
        ok ? "in: its no-weapon key (711675E5039B1A39) asked of Jin can be answered no while the katana "
             "is in a hand or drawn by hand"
           : "FAILED: no answers; the mod's own hold still works on the key it reads");
}

Settings ReadSettings(const std::wstring& dir) {
    if (switches::Override(dir, L"ridge_draw.txt") == runoverride::Say::Off) {
        Settings off;
        off.on = false;
        return off;
    }
    bool there = false;
    const std::string text = switches::ReadFile(dir + L"ridge_draw.txt", &there);
    return Parse(there, text.size() > 4096 ? text.substr(0, 4096) : text);
}

bool Same(const Settings& a, const Settings& b) {
    return a.on == b.on && a.answer == b.answer && a.hold == b.hold &&
           a.anyRefusal == b.anyRefusal && a.probe == b.probe;
}

void Run(uintptr_t base, std::wstring dir) {
    InstallHook(base);
    bool first = true;
    Settings said;
    uint64_t lastLine = GetTickCount64();
    for (;;) {
        const Settings s = ReadSettings(dir);
        {
            std::lock_guard lock(g_settingsMutex);
            g_settings = s;
        }
        if (first || !Same(s, said)) {
            char text[320];
            Describe(s, text, sizeof(text));
            Log("ridge: ridge_draw.txt %s", text);
            said = s;
            first = false;
        }
        const uint64_t now = GetTickCount64();
        if (now - lastLine >= 10000) {
            lastLine = now;
            const uint64_t all = g_answers.load(std::memory_order_relaxed);
            const uint64_t before = g_answersAt10.exchange(all, std::memory_order_relaxed);
            if (all != before) {
                Log("ridge: in 10 s the game's no-weapon key asked of Jin was answered NO %llu times (the "
                    "katana in a hand or drawn by hand; %llu in all)",
                    static_cast<unsigned long long>(all - before), static_cast<unsigned long long>(all));
            }
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
}

}  // namespace

void Begin(uintptr_t base, const std::wstring& dir) {
    if (!base || g_begun.exchange(true)) return;
    {
        std::lock_guard lock(g_settingsMutex);
        g_settings = ReadSettings(dir);
    }
    std::thread([base, dir] { Run(base, dir); }).detach();
}

Settings Now() {
    std::lock_guard lock(g_settingsMutex);
    return g_settings;
}

bool Tagged(uintptr_t jin, uint64_t now, bool probe, int ctlMode, bool thatch) {
    uint64_t keys[kMostKeys];
    const int count = ReadKeys(jin, keys, kMostKeys);
    const int shown = count < kMostKeys ? count : kMostKeys;
    const bool tagged = count > 0 && HasKey(keys, shown, kNoWeaponKey);
    // A list that cannot be read keeps the last steady value (a rebuild under way).
    if (count >= 0) {
        g_steady.Update(tagged);
    }
    const bool steady = g_steady.value();
    const Tracker::Event event = g_tracker.Update(now, steady);
    // The probe: Jin's keys as they change (at most one line a second and 20 a minute), so a test
    // can tell which key the ridge sets if it is another. The text only for a line.
    if (now - g_keysMinute >= 60000) {
        g_keysMinute = now;
        g_keysLines = 0;
    }
    bool probeLine = false;
    if (probe && count >= 0 && g_keysLines < 20) {
        const uint64_t hash = KeysHash(keys, shown);
        if (hash != g_lastKeysHash && (now - g_lastKeysLog >= 1000 || event != Tracker::Event::None)) {
            g_lastKeysHash = hash;
            g_lastKeysLog = now;
            ++g_keysLines;
            probeLine = true;
        }
    }
    char list[1400];
    list[0] = 0;
    if (event != Tracker::Event::None || probeLine) {
        KeysText(keys, shown, 24, list, sizeof(list));
    }
    if (event == Tracker::Event::Enter) {
        Log("ridge: Jin ENTERS the game's no-weapon state (its key 711675E5039B1A39 on him: the ridge, a beam "
            "or a rope, as far as the mod knows); controller mode %d, thatch %d; his %d state key(s): %s",
            ctlMode, thatch ? 1 : 0, count, list);
    } else if (event == Tracker::Event::Leave) {
        const Stay& s = g_tracker.last();
        Log("ridge: Jin LEAVES the game's no-weapon state after %.1f s: %d hand draw(s) there (the game drew %d, "
            "the mod held %d, refused %d); kept in the hand %d, back in the hand %d; the game's key answered "
            "no %llu times; controller mode %d now",
            static_cast<double>(g_tracker.lastMs()) / 1000.0, s.asked, s.gameDrew, s.modHeld, s.refused, s.kept,
            s.restored, static_cast<unsigned long long>(g_answers.load(std::memory_order_relaxed) - s.answers),
            ctlMode);
    }
    if (event == Tracker::Event::Enter) {
        g_tracker.stay().answers = g_answers.load(std::memory_order_relaxed);
    }
    if (probeLine) {
        Log("ridge probe: Jin's state keys now (%d): %s; controller mode %d, thatch %d%s", count, list, ctlMode,
            thatch ? 1 : 0, g_keysLines == 20 ? " (the last such line this minute)" : "");
    }
    return steady;
}

void Publish(uintptr_t jin, bool answerNo, uint64_t now) {
    g_jin.store(jin, std::memory_order_relaxed);
    g_answerUntil.store(answerNo && jin ? now + kAnswerMs : 0, std::memory_order_relaxed);
}

void NoteDraw(DrawOutcome outcome) {
    if (!g_tracker.in()) return;
    Stay& s = g_tracker.stay();
    switch (outcome) {
        case DrawOutcome::Asked: ++s.asked; break;
        case DrawOutcome::GameDrew: ++s.gameDrew; break;
        case DrawOutcome::ModHeld: ++s.modHeld; break;
        case DrawOutcome::Refused: ++s.refused; break;
        case DrawOutcome::Kept: ++s.kept; break;
        case DrawOutcome::Restored: ++s.restored; break;
    }
}

uint64_t Answers() { return g_answers.load(std::memory_order_relaxed); }

bool HookIn() { return g_hookIn.load(std::memory_order_acquire); }

}  // namespace tsv::ridgedraw
