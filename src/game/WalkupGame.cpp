#include "game/WalkupGame.h"

#include <windows.h>

#include <intrin.h>

#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/InfiniteResolve.h"
#include "game/ModSaveGame.h"
#include "game/Occupation.h"
#include "game/OccupationGame.h"
#include "game/SaveBackup.h"
#include "game/StoryStamp.h"
#include "game/TaskGraphGateGame.h"

namespace tsv::walkup {
namespace {

uintptr_t g_base = 0;
safetyhook::InlineHook g_hooks[kNativeCount];
std::atomic<bool> g_hooked{false};

std::mutex g_configLock;
Config g_config;  // g_configLock
std::atomic<bool> g_on{true};
std::atomic<bool> g_pad{false};

Answers g_answers;

// The probe's counters: each native's reads of each btnk 89..105, and the yes answers.
std::atomic<uint32_t> g_reads[kNativeCount][kProbeCount];
std::atomic<uint32_t> g_yes[kProbeCount];
std::atomic<uintptr_t> g_caller[kProbeCount];
std::atomic<uint64_t> g_lastStrike[kStrikes + 1];

bool ReadBytes(uintptr_t at, void* out, size_t size) {
    if (at < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(at), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteFloat(uintptr_t at, float v) {
    if (at < 0x10000) return false;
    __try {
        *reinterpret_cast<volatile float*>(at) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's read through native `index` (any game thread): counted, and answered when the mod
// pressed it.
void Note(int index, int btnk, uint8_t* args, uintptr_t caller) {
    const int k = btnk - kProbeFirst;
    const uint64_t now = GetTickCount64();
    g_reads[index][k].fetch_add(1, std::memory_order_relaxed);
    g_caller[k].store(caller, std::memory_order_relaxed);
    if (btnk >= kStrikeFirst && btnk <= kStrikeExit) {
        g_lastStrike[btnk - kStrikeFirst].store(now, std::memory_order_relaxed);
    }
    const Native& n = kNatives[index];
    if (g_answers.Read(btnk, n.kind, n.clears, now)) {
        args[0] = 1;
        g_yes[k].fetch_add(1, std::memory_order_relaxed);
    }
}

template <int I>
void __fastcall OnNative(uintptr_t ctx, uint8_t* args, uintptr_t flags, uintptr_t extra) {
    const int btnk = args ? *reinterpret_cast<const int*>(args + 4) : -1;
    g_hooks[I].unsafe_call<void>(ctx, args, flags, extra);
    if (btnk >= kProbeFirst && btnk <= kProbeLast && g_on.load(std::memory_order_relaxed)) {
        Note(I, btnk, args, reinterpret_cast<uintptr_t>(_ReturnAddress()));
    }
}

using HookFn = void(__fastcall*)(uintptr_t, uint8_t*, uintptr_t, uintptr_t);
template <int... Is>
constexpr std::array<HookFn, sizeof...(Is)> MakeHooks(std::integer_sequence<int, Is...>) {
    return {&OnNative<Is>...};
}
constexpr auto kHookFns = MakeHooks(std::make_integer_sequence<int, kNativeCount>{});

void Install(uintptr_t base) {
    g_base = base;
    int matched = 0;
    for (int i = 0; i < kNativeCount; ++i) {
        uint8_t code[0x24] = {};
        if (base && ReadBytes(base + kNatives[i].rva, code, kNatives[i].callAt + 5) &&
            NativeMatches(kNatives[i], code)) {
            ++matched;
        } else {
            Log("%s: the btnk native +0x%X (%s) NOT as expected: no native is hooked (the bamboo "
                "strike's cuts press the pad; no btnk probe)",
                kName, kNatives[i].rva, kNatives[i].name);
        }
    }
    if (matched == kNativeCount) {
        for (int i = 0; i < kNativeCount; ++i) {
            g_hooks[i] = safetyhook::create_inline(reinterpret_cast<void*>(base + kNatives[i].rva),
                                                   reinterpret_cast<void*>(kHookFns[i]));
        }
        bool all = true;
        for (const auto& h : g_hooks) all = all && static_cast<bool>(h);
        if (!all) {
            for (auto& h : g_hooks) h = {};
        }
        g_hooked.store(all, std::memory_order_release);
    }
    Log("%s: the script's btnk natives: %d of %d as expected; %s", kName, matched, kNativeCount,
        g_hooked.load() ? "hooked: the bamboo strike's cuts answer the game's own reads (no pad), "
                          "and the reads of btnks 89..105 are counted"
                        : "NOT hooked: the cuts press the pad buttons");
}

void Remove() {
    g_hooked.store(false, std::memory_order_release);
    for (auto& h : g_hooks) h = {};
}

// --- The probe's lines (control thread) ---------------------------------------------------------

void ProbeLines(bool probe) {
    static uint64_t last = 0;
    static bool sessionWas = false;
    const uint64_t now = GetTickCount64();
    uint64_t strikes[kStrikes + 1];
    LastStrikeReads(strikes);
    const bool session = SessionOn(strikes, now);
    if (session != sessionWas) {
        Log("%s: the bamboo strike's reads %s", kName,
            session ? "BEGAN: the minigame runs (clean cuts complete the stand; sheathing the drawn katana leaves it)"
                    : "ENDED: the minigame is over");
        sessionWas = session;
    }
    if (now - last < 1000) return;
    last = now;
    std::string line;
    for (int k = 0; k < kProbeCount; ++k) {
        uint32_t total = 0;
        std::string by;
        for (int i = 0; i < kNativeCount; ++i) {
            const uint32_t n = g_reads[i][k].exchange(0, std::memory_order_relaxed);
            if (!n) continue;
            total += n;
            char part[64];
            std::snprintf(part, sizeof(part), "%s%s %u", by.empty() ? "" : ", ", kNatives[i].name, n);
            by += part;
        }
        const uint32_t yes = g_yes[k].exchange(0, std::memory_order_relaxed);
        if (!total) continue;
        const uintptr_t caller = g_caller[k].load(std::memory_order_relaxed);
        char head[200];
        std::snprintf(head, sizeof(head), "%s%s (%d) %u: ", line.empty() ? "" : "; ",
                      BtnkName(kProbeFirst + k), kProbeFirst + k, total);
        char tail[96];
        std::snprintf(tail, sizeof(tail), "; %u answered yes; caller +0x%llX", yes,
                      static_cast<unsigned long long>(caller >= g_base ? caller - g_base : caller));
        line += head + by + tail;
    }
    if (probe && !line.empty()) {
        const Strike want = Expected(strikes, now);
        Log("%s: btnk reads in 1 s: %s (the strike read alone: %s)", kName, line.c_str(),
            want == Strike::None ? "none or several" : PadName(want));
    }
}

// --- bamboo repeat (dev) -------------------------------------------------------------------------

std::atomic<bool> g_backupAsked{false};
std::atomic<int> g_backupResult{0};  // 0 not yet, 1 done, -1 failed

// The backup runs on its own thread (src/game/SaveBackup.h: every share flag, 5 attempts over
// about 10 s); after all of them failed it is tried again every 60 s while still asked.
savebackup::Job g_backupJob;

void Backup() {
    if (!g_backupAsked.load(std::memory_order_relaxed)) return;
    const int before = g_backupResult.load(std::memory_order_relaxed);
    const std::wstring player = modsave::PlayerFolder();
    const int r = g_backupJob.Step(true, modsave::SavesBase(), player, GetTickCount64(), kName,
                                   [](const std::string& line) { Log("%s", line.c_str()); });
    if (r == 0) {
        if (before == -1) g_backupResult.store(0, std::memory_order_relaxed);  // tried again
        return;
    }
    if (before == r) return;
    const std::wstring folder = g_backupJob.Folder();
    Log("%s: bamboo: the save folder %ls %s %ls", kName, player.c_str(),
        r > 0 ? "backed up to" : "could NOT be backed up to (no repeat or completion is asked; tried again in 60 s)",
        folder.empty() ? L"(no folder: the player's folder is not under the saves)" : folder.c_str());
    g_backupResult.store(r, std::memory_order_relaxed);
}

struct Guard {
    bool on = false;
    float before = 0.0f;
    float pos[3] = {};
    uint64_t completeAt = 0;
    bool putBack = false;  // asked Complete again after he walked off
    uint32_t held = 0;
};
Guard g_guard;  // the game's thread
uintptr_t g_guardJin = 0;

bool ReadStat(uintptr_t jin, float* out) {
    return jin && ReadBytes(jin + infiniteresolve::kMoreAt, out, sizeof(float)) && std::isfinite(*out);
}

// The reward guard, each image: the Resolve stat never above what it was before the repeat.
void HoldReward(uintptr_t jin) {
    if (!g_guard.on || !jin) return;
    if (jin != g_guardJin) {  // a load: a new hero, the stat is the save's
        Log("%s: bamboo repeat: a new hero (a load): the reward guard ends", kName);
        g_guard = Guard{};
        return;
    }
    float now = 0.0f;
    if (!ReadStat(jin, &now) || !GuardWrites(g_guard.before, now)) return;
    if (WriteFloat(jin + infiniteresolve::kMoreAt, g_guard.before)) {
        ++g_guard.held;
        Log("%s: bamboo repeat: the reward was held back: Resolve stat %.2f -> %.2f (a repeat never "
            "adds Resolve)", kName, now, g_guard.before);
    }
}

int FindStand(const std::vector<occupation::Location>& locs, const float pos[3]) {
    for (int i = 0; i < static_cast<int>(locs.size()); ++i) {
        const auto& l = locs[i];
        if (l.kind == kBambooKind && l.posRead &&
            std::hypot(l.pos[0] - pos[0], l.pos[1] - pos[1]) < 100.0f) {
            return i;
        }
    }
    return -1;
}

void Repeat(const Config& c, bool gameplay, uintptr_t jinHint, uint64_t now) {
    static uint64_t last = 0;
    static RepeatGate gate;
    static bool refusedSaid = false;
    if (!c.on || (!c.repeat && !g_guard.on)) return;
    const uintptr_t jin = jinHint ? jinHint : occupation::JinNow();
    HoldReward(jin);
    if (!gameplay || now - last < 2000) return;
    last = now;
    float at[3];
    if (!jin || !occupation::PlaceOf(jin, at)) return;
    std::vector<occupation::Location> locs;
    int bad = 0;
    if (!occupation::ReadLocations(&locs, &bad)) return;
    gate.Watch(at);
    // The guard: ends 10 s after the stand reads Complete again; the mission is put back to
    // Complete if he walks off without playing it.
    if (g_guard.on) {
        const int s = FindStand(locs, g_guard.pos);
        bool complete = false;
        if (s >= 0) {
            for (const auto& t : locs[s].task) complete = complete || t.state == kRawComplete;
        }
        if (complete && g_guard.completeAt == 0) {
            g_guard.completeAt = now;
            Log("%s: bamboo repeat: the stand reads Complete again: the reward guard holds %.0f s more",
                kName, kRepeatGuardMs / 1000.0);
        }
        if (g_guard.completeAt != 0 && now - g_guard.completeAt >= kRepeatGuardMs) {
            Log("%s: bamboo repeat: the reward guard ends (%u time(s) held back)", kName, g_guard.held);
            g_guard = Guard{};
        } else if (!complete && !g_guard.putBack && s >= 0 &&
                   std::hypot(at[0] - g_guard.pos[0], at[1] - g_guard.pos[1]) >= kRepeatAway) {
            g_guard.putBack = true;
            for (const auto& t : locs[s].task) {
                if (t.state < 0 || t.state == kRawComplete) continue;
                const uintptr_t task = occupation::GraphTask(t);
                if (task && taskgate::RequestState(taskgate::Writer::Walkup, task, 2)) {
                    taskgate::RunRequests(taskgate::Writer::Walkup);
                    Log("%s: bamboo repeat: walked off a repeated stand unplayed: its mission %016llX "
                        "asked Complete again", kName, static_cast<unsigned long long>(t.id));
                    break;
                }
            }
        }
        return;
    }
    if (!c.repeat) return;
    std::vector<Stand> stands(locs.size());
    for (size_t i = 0; i < locs.size(); ++i) {
        stands[i].kind = locs[i].kind;
        stands[i].placed = locs[i].posRead;
        for (int k = 0; k < 3; ++k) {
            stands[i].pos[k] = locs[i].pos[k];
            stands[i].state[k] = locs[i].task[k].state;
        }
    }
    const Pick p = PickRepeat(stands.data(), static_cast<int>(stands.size()), at);
    if (p.index < 0 || !gate.Allows(stands[p.index].pos, at)) return;
    const int backup = g_backupResult.load(std::memory_order_relaxed);
    if (backup == 0) {
        if (!g_backupAsked.load(std::memory_order_relaxed)) {
            g_backupAsked.store(true, std::memory_order_relaxed);
            Log("%s: bamboo repeat: a completed bamboo stand %.0f m away: backing up the save first",
                kName, p.distance / 100.0f);
        }
        return;
    }
    if (backup < 0) {
        if (!refusedSaid) {
            refusedSaid = true;
            Log("%s: bamboo repeat: NOT asked: the save folder could not be backed up", kName);
        }
        return;
    }
    const occupation::Task& t = locs[p.index].task[p.slot];
    const uintptr_t task = occupation::GraphTask(t);
    float before = 0.0f;
    gate.Asked(stands[p.index].pos);
    if (!task || !ReadStat(jin, &before)) {
        Log("%s: bamboo repeat: NOT asked: %s", kName,
            task ? "the Resolve stat did not read (no guard, no repeat)" : "its graph task was not found");
        return;
    }
    const bool queued =
        taskgate::RequestState(taskgate::Writer::Walkup, task, occupation::kRequestAvailable);
    const bool ran = queued && taskgate::RunRequests(taskgate::Writer::Walkup);
    if (queued) {
        g_guard = Guard{};
        g_guard.on = true;
        g_guard.before = before;
        for (int k = 0; k < 3; ++k) g_guard.pos[k] = stands[p.index].pos[k];
        g_guardJin = jin;
    }
    Log("%s: bamboo repeat: RESTART: the stand %.0f m away (%.0f, %.0f), its mission %016llX (slot "
        "%d) Complete -> asked Available%s; the Resolve stat %.2f is held until the stand is Complete "
        "again and %.0f s pass",
        kName, p.distance / 100.0f, stands[p.index].pos[0], stands[p.index].pos[1],
        static_cast<unsigned long long>(t.id), p.slot,
        queued ? (ran ? ", the queue ran" : ", the queue did NOT run")
               : " but NOT queued (the gate or the graph)",
        before, kRepeatGuardMs / 1000.0);
}

// --- A stand completed by real cuts (section 10) -------------------------------------------------

std::atomic<uint64_t> g_completeAsked{0};  // GetTickCount64 of the ask (0 none)

struct Completion {
    bool watching = false;
    uint64_t at = 0;
    float before = 0.0f;
    uintptr_t jin = 0;
};
Completion g_completion;  // the game's thread

// The game's thread, each image: the asked completion, once the backup is done.
void CompleteStand(const Config& c, bool gameplay, uintptr_t jinHint, uint64_t now) {
    if (g_completion.watching && now - g_completion.at >= 5000) {
        float after = 0.0f;
        const bool read = g_completion.jin == (jinHint ? jinHint : occupation::JinNow()) &&
                          ReadStat(g_completion.jin, &after);
        if (read) {
            Log("%s: bamboo: 5 s after the stand's task was asked Complete: the Resolve stat %.2f -> "
                "%.2f (%s)", kName, g_completion.before, after,
                after > g_completion.before + 0.001f ? "the reward came"
                : g_guard.on ? "held: bamboo repeat's reward hold"
                             : "NO rise: the reward did not come by the task");
        } else {
            Log("%s: bamboo: 5 s after the stand's task was asked Complete: the Resolve stat did not "
                "read (a load?)", kName);
        }
        g_completion = Completion{};
    }
    const uint64_t asked = g_completeAsked.load(std::memory_order_relaxed);
    if (!asked || !gameplay) return;
    if (!c.on || !c.complete) {
        g_completeAsked.store(0, std::memory_order_relaxed);
        Log("%s: bamboo: the stand NOT asked Complete (%s)", kName,
            c.on ? "walkup.txt bamboo nocomplete" : "walkup.txt off");
        return;
    }
    const int backup = g_backupResult.load(std::memory_order_relaxed);
    if (backup == 0) {
        g_backupAsked.store(true, std::memory_order_relaxed);
        if (now - asked < 30000) return;  // the backup's own tries take about 10 s
    }
    g_completeAsked.store(0, std::memory_order_relaxed);
    if (backup <= 0) {
        Log("%s: bamboo: the stand NOT asked Complete: the save folder could not be backed up%s",
            kName, backup == 0 ? " within 30 s" : "");
        return;
    }
    const uintptr_t jin = jinHint ? jinHint : occupation::JinNow();
    float at[3];
    std::vector<occupation::Location> locs;
    int bad = 0;
    if (!jin || !occupation::PlaceOf(jin, at) || !occupation::ReadLocations(&locs, &bad)) {
        Log("%s: bamboo: the stand NOT asked Complete: %s", kName,
            !jin ? "no hero" : "the hero's place or the map's locations did not read");
        return;
    }
    std::vector<Stand> stands(locs.size());
    for (size_t i = 0; i < locs.size(); ++i) {
        stands[i].kind = locs[i].kind;
        stands[i].placed = locs[i].posRead;
        for (int k = 0; k < 3; ++k) {
            stands[i].pos[k] = locs[i].pos[k];
            stands[i].state[k] = locs[i].task[k].state;
        }
    }
    const Pick p = PickComplete(stands.data(), static_cast<int>(stands.size()), at);
    if (p.index < 0) {
        Log("%s: bamboo: the stand NOT asked Complete: no bamboo stand within %.0f m with a task "
            "Available or Active (already Complete?)", kName, kRepeatNear / 100.0f);
        return;
    }
    const occupation::Task& t = locs[p.index].task[p.slot];
    const uintptr_t task = occupation::GraphTask(t);
    float before = 0.0f;
    const bool statRead = ReadStat(jin, &before);
    const bool queued = task && taskgate::RequestState(taskgate::Writer::Walkup, task, 2);
    const bool ran = queued && taskgate::RunRequests(taskgate::Writer::Walkup);
    Log("%s: bamboo: COMPLETE: the stand %.0f m away (%.0f, %.0f), its task %016llX (slot %d, %s) "
        "asked Complete%s; the Resolve stat %.2f%s",
        kName, p.distance / 100.0f, stands[p.index].pos[0], stands[p.index].pos[1],
        static_cast<unsigned long long>(t.id), p.slot, occupation::StateName(t.state),
        !task ? " but its graph task was NOT found"
        : !queued ? " but NOT queued (the gate or the graph)"
        : ran ? ", the queue ran" : ", the queue did NOT run",
        before, statRead ? " before" : " (did not read)");
    if (queued && statRead) {
        g_completion.watching = true;
        g_completion.at = now;
        g_completion.before = before;
        g_completion.jin = jin;
    }
}

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "walkup"; }
    std::wstring_view Switch() const override { return L"walkup.txt"; }
    bool Install(const feature::InstallCtx& c) override {
        walkup::Install(c.base);
        return true;
    }
    void Remove() override { walkup::Remove(); }
    void ReadSwitch(const feature::SwitchView& v) override {
        bool exists = false;
        const std::string text = v.Text(&exists);
        const Config next = Parse(exists, text);
        static bool logged = false;
        {
            std::lock_guard lock(g_configLock);
            if (!logged || next != g_config) {
                char words[900];
                Describe(next, words, sizeof(words));
                Log("%s: %s (%s)", kName, words, exists ? "walkup.txt" : "no walkup.txt: the defaults");
                logged = true;
            }
            g_config = next;
        }
        g_on.store(next.on, std::memory_order_relaxed);
        g_pad.store(next.pad, std::memory_order_relaxed);
        Backup();
        if (g_hooked.load(std::memory_order_acquire)) ProbeLines(next.on && next.probe);
    }
    void OnImage(const feature::ImageCtx& c) override {
        const Config cfg = Current();
        const uint64_t now = c.nowMs ? c.nowMs : GetTickCount64();
        Repeat(cfg, c.gameplay, c.jin, now);
        CompleteStand(cfg, c.gameplay, c.jin, now);
    }
};
TableRowFeature g_tableRow;

}  // namespace

bool Hooked() { return g_hooked.load(std::memory_order_acquire); }

Config Current() {
    std::lock_guard lock(g_configLock);
    return g_config;
}

bool Press(int btnk) {
    if (!Hooked() || g_pad.load(std::memory_order_relaxed) || !g_on.load(std::memory_order_relaxed)) {
        return false;
    }
    return g_answers.Press(btnk, GetTickCount64());
}

bool Answered(int btnk) { return g_answers.Answered(btnk); }

void AskBackup() { g_backupAsked.store(true, std::memory_order_relaxed); }

void AskComplete() {
    g_backupAsked.store(true, std::memory_order_relaxed);
    g_completeAsked.store(GetTickCount64(), std::memory_order_relaxed);
}

bool TakeLapsed(int* btnk) { return g_answers.Lapsed(GetTickCount64(), btnk); }

void LastStrikeReads(uint64_t out[kStrikes + 1]) {
    for (int i = 0; i <= kStrikes; ++i) out[i] = g_lastStrike[i].load(std::memory_order_relaxed);
}

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::walkup
