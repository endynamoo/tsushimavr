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
#include "game/BambooCutGame.h"
#include "game/BlockHit.h"
#include "game/InfiniteResolve.h"
#include "game/ModSaveGame.h"
#include "game/Occupation.h"
#include "game/OccupationGame.h"
#include "game/SaveBackup.h"
#include "game/StoryStamp.h"
#include "game/TaskGraphGateGame.h"
#include "render/SparkMath.h"
#include "xr/DebugPanelLayer.h"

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
            session ? "BEGAN: the game's minigame runs"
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
RepeatGate g_repeatGate;  // the game's thread; a stand just cut is not offered again till he is back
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
    g_repeatGate.Watch(at);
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
    if (p.index < 0 || !g_repeatGate.Allows(stands[p.index].pos, at)) return;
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
    g_repeatGate.Asked(stands[p.index].pos);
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
        bamboocut::Restore("the stand is offered again (bamboo repeat)", now, 0, g_guard.pos);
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

// --- The stand cut in normal play (Walkup.h section 12) ---
std::mutex g_standLock;
SwingCuts g_swingCuts;        // g_standLock
StandFeed g_standFeed;        // g_standLock: the edges kept until the game's thread took them
uint64_t g_standFeedAt = 0;   // g_standLock
StandCue g_standCues[8];      // g_standLock
int g_standCueCount = 0;
std::atomic<float> g_bladeLeast{SpeedFor(kStalksUsual, kOneStalk, kStalkStep)};
StandRun g_standRun;          // the game's thread

constexpr float kStripYaw = 20.0f, kStripPitch = -26.0f;  // the item banner's strip (Ki.h)

constexpr uint64_t kWholeAgainMs = 3000;  // the stalks whole again after a stand not counted

void Cue(StandCue cue) {
    std::lock_guard lock(g_standLock);
    if (g_standCueCount < 8) g_standCues[g_standCueCount++] = cue;
}

// The asked completion's answer, for the player: done, or the stand may be cut again.
void Answer(bool done) {
    if (!OwnStand(Current())) return;
    if (done) {
        xr::debugpanellayer::ShowBanner("Bamboo strike complete", 3000, kStripYaw, kStripPitch,
                                        bannerart::Kind::Ability);
    } else {
        g_standRun.Failed();
        bamboocut::Restore("the stand was not counted", GetTickCount64(), kWholeAgainMs);
        xr::debugpanellayer::ShowBanner("Not counted: cut the bamboo again", 3000, kStripYaw, kStripPitch,
                                        bannerart::Kind::Ability);
    }
    Cue(done ? StandCue::Complete : StandCue::Failed);
}

struct Completion {
    bool watching = false;
    uint64_t at = 0;
    float before = 0.0f;
    uintptr_t jin = 0;
    float pos[3] = {};
};
Completion g_completion;  // the game's thread

// The game's thread, each image: the asked completion, once the backup is done.
void CompleteStand(const Config& c, bool gameplay, uintptr_t jinHint, uint64_t now) {
    if (g_completion.watching && now - g_completion.at >= 5000) {
        float after = 0.0f;
        const char* reads = "not read";
        std::vector<occupation::Location> locs;
        int bad = 0;
        if (occupation::ReadLocations(&locs, &bad)) {
            const int s = FindStand(locs, g_completion.pos);
            for (int k = 0; s >= 0 && k < 3; ++k) {
                if (locs[s].task[k].state >= 0) reads = occupation::StateName(locs[s].task[k].state);
            }
        }
        const bool read = g_completion.jin == (jinHint ? jinHint : occupation::JinNow()) &&
                          ReadStat(g_completion.jin, &after);
        if (read) {
            Log("%s: bamboo: 5 s after the stand's task was asked Complete: the Resolve stat %.2f -> "
                "%.2f (%s); the stand reads %s", kName, g_completion.before, after,
                after > g_completion.before + 0.001f ? "the reward came"
                : g_guard.on ? "held: bamboo repeat's reward hold"
                             : "no rise: the game raises it only at some counts of stands, or the "
                               "reward did not come by the task",
                reads);
        } else {
            Log("%s: bamboo: 5 s after the stand's task was asked Complete: the Resolve stat did not "
                "read (a load?); the stand reads %s", kName, reads);
        }
        g_completion = Completion{};
    }
    const uint64_t asked = g_completeAsked.load(std::memory_order_relaxed);
    if (!asked || !gameplay) return;
    if (!c.on || !c.complete) {
        g_completeAsked.store(0, std::memory_order_relaxed);
        Log("%s: bamboo: the stand NOT asked Complete (%s)", kName,
            c.on ? "walkup.txt bamboo nocomplete" : "walkup.txt off");
        Answer(false);
        return;
    }
    const int backup = g_backupResult.load(std::memory_order_relaxed);
    if (backup == 0) {
        g_backupAsked.store(true, std::memory_order_relaxed);
        // The backup's own tries take about 10 s. `asked` may be a little after this image's `now`.
        if (now < asked + 30000) return;
    }
    g_completeAsked.store(0, std::memory_order_relaxed);
    if (backup <= 0) {
        Log("%s: bamboo: the stand NOT asked Complete: the save folder could not be backed up%s",
            kName, backup == 0 ? " within 30 s" : "");
        Answer(false);
        return;
    }
    const uintptr_t jin = jinHint ? jinHint : occupation::JinNow();
    float at[3];
    std::vector<occupation::Location> locs;
    int bad = 0;
    if (!jin || !occupation::PlaceOf(jin, at) || !occupation::ReadLocations(&locs, &bad)) {
        Log("%s: bamboo: the stand NOT asked Complete: %s", kName,
            !jin ? "no hero" : "the hero's place or the map's locations did not read");
        Answer(false);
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
        Answer(false);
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
    if (queued) g_repeatGate.Asked(stands[p.index].pos);  // `bamboo repeat`: only once he is back
    Answer(queued);
    if (queued && statRead) {
        g_completion.watching = true;
        g_completion.at = now;
        g_completion.before = before;
        g_completion.jin = jin;
        for (int k = 0; k < 3; ++k) g_completion.pos[k] = stands[p.index].pos[k];
    }
}

// The nearest bamboo stand to `at` within `reach` (level; under 4 m of height), and its task.
struct StandNow {
    bool known = false;
    bool offered = false;
    float pos[3] = {};
    int32_t state = -1;
};
StandNow LookForStand(const float at[3], float reach) {
    StandNow r;
    std::vector<occupation::Location> locs;
    int bad = 0;
    if (!occupation::ReadLocations(&locs, &bad)) return r;
    float best = reach;
    for (const auto& l : locs) {
        if (l.kind != kBambooKind || !l.posRead || std::fabs(l.pos[2] - at[2]) > 400.0f) continue;
        const float d = std::hypot(l.pos[0] - at[0], l.pos[1] - at[1]);
        if (!(d <= best)) continue;
        best = d;
        r.known = true;
        r.offered = false;
        r.state = -1;
        for (int k = 0; k < 3; ++k) {
            r.pos[k] = l.pos[k];
            const int32_t s = l.task[k].state;
            if (s < 0) continue;
            const bool open = s == occupation::kAvailable || s == occupation::kActive;
            if (open || r.state < 0) r.state = s;
            r.offered = r.offered || open;
        }
    }
    return r;
}

// Sparks where the blade went through the stalk.
void CutSparks(const BladeMeet& m) {
    static uint32_t count = 0;
    sparks::Burst burst;
    const float size = std::sqrt(m.move[0] * m.move[0] + m.move[1] * m.move[1] + m.move[2] * m.move[2]);
    for (int k = 0; k < 3; ++k) {
        burst.at[k] = m.at[k];
        burst.away[k] = (size > 0.1f ? m.move[k] / size : 0.0f) + (k == 2 ? 0.5f : 0.0f);
    }
    burst.power = 0.8f;
    burst.size = 0.8f;
    burst.seed = 0x9E3779B9u * ++count;
    blockhit::Contact(&burst, 5, false);  // Bamboo
}

// The game's thread, each image: the one cut at a stand judged, in normal play.
void CutStand(const Config& c, bool gameplay, uintptr_t jinHint, uint64_t now) {
    static StandNow stand;
    static uint64_t lookedAt = 0, otherSaid = 0, missSaid = 0, countedAt = 0;
    static int stalks = 0;               // of the stand at `countedFor`, 0 not counted
    static uintptr_t found[bamboocut::kStalksFound] = {};
    static uintptr_t cutJin = 0;
    static float countedFor[2] = {};
    const int asked = stalks > 0 ? (stalks < kStalksMost ? stalks : kStalksMost) : kStalksUsual;
    const float need = SpeedFor(asked, c.one, c.step);
    g_bladeLeast.store(need, std::memory_order_relaxed);
    if (!OwnStand(c)) return;
    BladeCut cut;
    StandFeed f;
    bool has = false;
    {
        std::lock_guard lock(g_standLock);
        has = g_swingCuts.Take(now, &cut);
        if (now < g_standFeedAt + 500) f = g_standFeed;
        g_standFeed.trigger = g_standFeed.sheathed = g_standFeed.button = false;
    }
    const uintptr_t jin = jinHint ? jinHint : occupation::JinNow();
    float at[3];
    if (!gameplay || !jin || !occupation::PlaceOf(jin, at)) return;
    if (jin != cutJin) {  // a load
        cutJin = jin;
        stalks = 0;
        bamboocut::Forget();
    }
    bamboocut::Step(now);
    const bool running = g_standRun.Now() != StandRun::State::Idle;
    if (has) {  // a stalk of a stand, or some other bamboo
        const StandNow met = LookForStand(cut.meet.at, kStandReach);
        if (met.known) {
            stand = met;
            lookedAt = now;
        }
        if (!met.known || (!met.offered && !running)) {
            if (now - otherSaid >= 5000) {
                otherSaid = now;
                Log("%s: bamboo: the blade met bamboo at (%.0f, %.0f, %.0f) at %.0f cm/s (%s): %s%s", kName,
                    cut.meet.at[0], cut.meet.at[1], cut.meet.at[2], cut.meet.speed, BladeText(cut.verdict),
                    met.known ? "a stand that is not offered now, its task " : "no stand of the map's within 2 m",
                    met.known ? occupation::StateName(met.state) : "");
            }
            has = false;
        }
    } else if ((f.prompt || running) && now - lookedAt >= 2000) {
        lookedAt = now;
        const bool same = running && stand.known;
        const StandNow next = same ? LookForStand(stand.pos, 100.0f) : LookForStand(at, kStandAway);
        if (next.known || !same) stand = next;  // a read that failed ends no count
    }
    // Its stalks, once a stand, before the cut: how fast it must be.
    if (stand.known && std::hypot(stand.pos[0] - countedFor[0], stand.pos[1] - countedFor[1]) > 100.0f) stalks = 0;
    if (stand.known && stalks == 0 && now - countedAt >= 2000 &&
        std::hypot(at[0] - stand.pos[0], at[1] - stand.pos[1]) <= kStandAway) {
        countedAt = now;
        countedFor[0] = stand.pos[0];
        countedFor[1] = stand.pos[1];
        const int seen = bamboocut::FindStalks(stand.pos, at[2], jin, found);
        stalks = seen > 0 ? seen : 0;
        Log("%s: bamboo: the stand at (%.0f, %.0f): %d stalk(s) counted%s: one clean cut at %.1f m/s of the blade",
            kName, stand.pos[0], stand.pos[1], stalks,
            stalks > 0 ? "" : seen < 0 ? " (no ray may be cast here: taken as three)" : " (no whole one seen: taken as three)",
            SpeedFor(stalks > 0 ? stalks : kStalksUsual, c.one, c.step));
    }
    StandIn in;
    in.offered = stand.known && stand.offered;
    in.away = !stand.known || std::hypot(at[0] - stand.pos[0], at[1] - stand.pos[1]) > kStandAway;
    in.trigger = f.trigger;
    in.facing = f.facing;
    in.sheathed = f.sheathed;
    in.button = f.button;
    in.cut = has && cut.verdict == BladeVerdict::Clean;
    in.need = 1;
    const StandOut out = g_standRun.Update(now, in);
    const auto say = [](const std::string& text, uint64_t ms) {
        xr::debugpanellayer::UpdateBanner(text, ms, kStripYaw, kStripPitch);
    };
    if (out.began) {
        if (c.complete) AskBackup();  // the completion waits for it
        Log("%s: bamboo: the stand at (%.0f, %.0f) BEGINS by %s: one clean cut across its %d stalk(s) from %.1f "
            "m/s of the blade, in normal play (the game's minigame is not started); its task %s",
            kName, stand.pos[0], stand.pos[1],
            in.trigger ? "the right trigger" : in.cut ? "the cut itself" : "standing at it", asked, need,
            occupation::StateName(stand.state));
        if (!out.counted) {
            say("Bamboo: one fast, clean cut through " + (asked == 1 ? std::string("the stalk") : "all " + std::to_string(asked)), 4000);
            Cue(StandCue::Begin);
        }
    }
    if (has) {
        const BladeMeet& m = cut.meet;
        const float level = std::hypot(m.move[0], m.move[1]);
        Log("%s: bamboo: swing %u: %s at %.0f cm/s (least %.0f), %.0f cm up the stand, the blade's way %.0f deg "
            "from level: fast enough for %d of %d stalk(s)", kName, m.swing, BladeText(cut.verdict), m.speed, need * 100.0f,
            m.at[2] - stand.pos[2], std::atan2(std::fabs(m.move[2]), level) * 57.29578f,
            StalksThrough(m.speed / 100.0f, c.one, c.step), asked);
    }
    if (out.counted) {
        CutSparks(cut.meet);
        Cue(StandCue::Last);
    } else if (has && !in.cut && g_standRun.Now() == StandRun::State::Open && now - missSaid >= 700) {
        missSaid = now;
        const int through = StalksThrough(cut.meet.speed / 100.0f, c.one, c.step);
        say(cut.verdict == BladeVerdict::TooSlow && through > 0
                ? "Faster: that cuts " + std::to_string(through) + " of " + std::to_string(asked)
                : std::string(MissText(cut.verdict)),
            2200);
        Cue(StandCue::Miss);
    }
    if (out.done) {
        Log("%s: bamboo: THE CUT: %.1f m/s through %d stalk(s): %s", kName, cut.meet.speed / 100.0f, asked,
            c.complete ? "the stand's task is asked Complete" : "its task NOT asked (bamboo nocomplete)");
        bamboocut::Blade blade;
        for (int k = 0; k < 3; ++k) {
            blade.at[k] = cut.meet.at[k];
            blade.move[k] = cut.meet.move[k];
            blade.edge[k] = cut.meet.blade[k];
        }
        blade.speed = cut.meet.speed;
        bamboocut::Fell(stand.pos, found, stalks, blade, c.fall, now);
        if (c.complete) AskComplete();
    }
    if (out.ended != StandEnd::None) {
        Log("%s: bamboo: the stand is LEFT (%s); a cut or the right trigger begins it again", kName,
            StandEndText(out.ended));
    }
    if (out.again) {
        bamboocut::Restore("the stand may be cut again", now);
        stalks = 0;
        Log("%s: bamboo: the stand is still offered %.0f s after its last cut: it may be cut again", kName,
            kStandDoneMs / 1000.0);
    }
}

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "walkup"; }
    std::wstring_view Switch() const override { return L"walkup.txt"; }
    bool Install(const feature::InstallCtx& c) override {
        walkup::Install(c.base);
        bamboocut::Install(c.base);
        return true;
    }
    void Remove() override {
        walkup::Remove();
        bamboocut::Remove();
    }
    void ReadSwitch(const feature::SwitchView& v) override {
        bool exists = false;
        const std::string text = v.Text(&exists);
        const Config next = Parse(exists, text);
        static bool logged = false;
        {
            std::lock_guard lock(g_configLock);
            if (!logged || next != g_config) {
                char words[1100];
                Describe(next, words, sizeof(words));
                Log("%s: %s (%s)", kName, words, exists ? "walkup.txt" : "no walkup.txt: the defaults");
                char falls[600];
                bamboocut::DescribeFall(next.fall, falls, sizeof(falls));
                Log("%s: bamboo: %s", kName, falls);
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
        CutStand(cfg, c.gameplay, c.jin, now);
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

void MetBamboo(const BladeMeet& m) {
    if (m.prop) bamboocut::Met(m.prop);
    const float least = g_bladeLeast.load(std::memory_order_relaxed);
    std::lock_guard lock(g_standLock);
    g_swingCuts.Meet(m, least, GetTickCount64());
}

void FeedStand(const StandFeed& f) {
    std::lock_guard lock(g_standLock);
    g_standFeed.prompt = f.prompt;
    g_standFeed.facing = f.facing;
    g_standFeed.trigger = g_standFeed.trigger || f.trigger;
    g_standFeed.sheathed = g_standFeed.sheathed || f.sheathed;
    g_standFeed.button = g_standFeed.button || f.button;
    g_standFeedAt = GetTickCount64();
}

bool TakeStandCue(StandCue* out) {
    std::lock_guard lock(g_standLock);
    if (g_standCueCount == 0) return false;
    *out = g_standCues[0];
    --g_standCueCount;
    for (int i = 0; i < g_standCueCount; ++i) g_standCues[i] = g_standCues[i + 1];
    return true;
}

bool TakeLapsed(int* btnk) { return g_answers.Lapsed(GetTickCount64(), btnk); }

void LastStrikeReads(uint64_t out[kStrikes + 1]) {
    for (int i = 0; i <= kStrikes; ++i) out[i] = g_lastStrike[i].load(std::memory_order_relaxed);
}

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::walkup
