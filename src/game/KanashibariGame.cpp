#include "game/KanashibariGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/CutsceneSkipGame.h"
#include "game/DeathProbe.h"
#include "game/EnemyReaction.h"
#include "game/EnemyReactionGame.h"
#include "game/GameMove.h"
#include "game/IntroHorde.h"
#include "game/JinBuffsGame.h"
#include "game/JutsuGame.h"
#include "game/KiGame.h"
#include "game/PlaceJinGame.h"
#include "game/SteadyRender.h"
#include "xr/DebugPanelLayer.h"
#include "xr/HeadTracking.h"

namespace tsv::kanashibari {
namespace {

constexpr uintptr_t kHealth = 0x1974;  // RealHit.cpp kHealth
constexpr uintptr_t kPlace = 0x180;    // a person's feet, the world (cm)
constexpr uint32_t kJobCount = 0xF8;   // CameraProbe.cpp kJobCount: the job's joints
constexpr int kMostJoints = 1024;      // a rig with more is left alone
constexpr int kStun = 3;               // EnemyReaction.h: the game's Stun outcome
constexpr int kMostPlaceFailures = 45; // half a second of failed pins: he is let go
constexpr uint64_t kBannerMs = 2500;

std::mutex g_settingsLock;
Settings g_settings;
std::atomic<bool> g_enabled{false};

// The asks, from the XR thread to the camera update.
std::atomic<bool> g_askOpen{false};
std::atomic<bool> g_askClose{false};
std::atomic<bool> g_open{false};  // open, or its opening asked
std::atomic<uint64_t> g_stepAt{0};  // the camera update's last run while the realm is open (PoseFresh)
uint64_t g_lastStep = 0;            // the camera update's last run (Stale)
uint64_t g_jinSeenAt = 0;           // the onryo last found by the camera update

// The realm (the camera update's; g_lock for the readers on other threads).
struct Bound {
    uintptr_t person = 0;
    float from[3] = {};
    Spot spot;
    int failures = 0;
    bool placed = false;  // the first pin went
};
std::mutex g_lock;
Bound g_bound[kMostBound];
int g_count = 0;
bool g_realm = false;     // open (the camera update's own)
float g_center[3] = {};
uint64_t g_openedAt = 0;
uintptr_t g_jinAt = 0;    // the Jin it was opened on
int g_kills = 0;
float g_kiPaid = 0.0f;
uint64_t g_lastStatus = 0;
Settings g_now;           // the settings it was opened with

// The pose: one slot a bound enemy, keyed by his job's output (palette + 0x40).
struct PoseSlot {
    std::atomic<uintptr_t> output{0};
    std::atomic<uint64_t> snapAfter{0};
    std::atomic<int> taken{0};      // joints taken (0: not yet)
    std::atomic<uint32_t> writes{0};
    std::atomic<bool> tooBig{false};
    std::mutex lock;
    float buf[kMostJoints * 16];
};
PoseSlot g_pose[kMostBound];
std::atomic<int> g_posing{0};  // slots in use (the pose hook's quick look)

// The last attacker of the onryō (the harm guard).
std::atomic<uintptr_t> g_attacker{0};
std::atomic<uint64_t> g_attackerAt{0};
std::atomic<uint32_t> g_spared{0};

// The look (the blend's own, the game's thread).
Ease g_ease;
std::atomic<bool> g_cut{false};  // a hard close: the red goes at once
int g_names = 0;                 // 0 not checked, 1 every name matches the exe's table, -1 not
bool g_writing = false;

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CopyIn(void* to, uintptr_t from, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CopyOut(uintptr_t to, const void* from, size_t bytes) {
    if (to < 0x10000) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(to), from, bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t OutputOf(uintptr_t person) {
    uintptr_t palette = 0;
    return ReadValue(person + deathprobe::kPalette, &palette) && palette >= 0x10000
               ? palette + deathprobe::kPaletteFirst
               : 0;
}

// Alive (health over 0 and life state 0); `read` false when he can not be read (gone).
bool Alive(uintptr_t person, bool* read) {
    float health = 0.0f;
    int32_t life = -1;
    *read = ReadValue(person + kHealth, &health) && ReadValue(person + gamemove::kLifeState, &life);
    return *read && health > 0.0f && life == 0;
}

void Banner(const char* text) {
    xr::debugpanellayer::ShowBanner(text, kBannerMs, ki::kYawDeg, ki::kPitchDeg);
}

// The pose slot of `person` taken (the freeze from `snapAfter`), or none with `freeze no`.
void Freeze(int i, uintptr_t person, uint64_t snapAfter) {
    PoseSlot& s = g_pose[i];
    std::lock_guard guard(s.lock);
    s.taken.store(0, std::memory_order_relaxed);
    s.writes.store(0, std::memory_order_relaxed);
    s.tooBig.store(false, std::memory_order_relaxed);
    s.snapAfter.store(snapAfter, std::memory_order_relaxed);
    const uintptr_t output = OutputOf(person);
    s.output.store(output, std::memory_order_release);
    if (output) g_posing.fetch_add(1, std::memory_order_relaxed);
}

void Unfreeze(int i) {
    PoseSlot& s = g_pose[i];
    std::lock_guard guard(s.lock);
    if (s.output.exchange(0, std::memory_order_acq_rel)) g_posing.fetch_sub(1, std::memory_order_relaxed);
    s.taken.store(0, std::memory_order_relaxed);
}

// Bound `i` taken out of the realm (killed, gone, let go): the last one moved into its place.
void Drop(int i) {
    std::lock_guard lock(g_lock);
    Unfreeze(i);
    const int last = g_count - 1;
    if (i != last) {
        g_bound[i] = g_bound[last];
        // The pose slot follows its person.
        PoseSlot& from = g_pose[last];
        PoseSlot& to = g_pose[i];
        std::scoped_lock both(from.lock, to.lock);
        const uintptr_t output = from.output.exchange(0, std::memory_order_acq_rel);
        const int taken = from.taken.load(std::memory_order_relaxed);
        if (taken > 0) std::memcpy(to.buf, from.buf, static_cast<size_t>(taken) * 64);
        to.taken.store(taken, std::memory_order_relaxed);
        to.writes.store(from.writes.load(std::memory_order_relaxed), std::memory_order_relaxed);
        to.tooBig.store(from.tooBig.load(std::memory_order_relaxed), std::memory_order_relaxed);
        to.snapAfter.store(from.snapAfter.load(std::memory_order_relaxed), std::memory_order_relaxed);
        to.output.store(output, std::memory_order_release);
        from.taken.store(0, std::memory_order_relaxed);
    }
    g_bound[last] = Bound();
    g_count = last;
}

void CloseRealm(uintptr_t jin, Close why, uint64_t now) {
    if (!g_realm) return;
    int released = 0, staggered = 0;
    while (g_count > 0) {
        const uintptr_t person = g_bound[g_count - 1].person;
        bool read = false;
        if (Alive(person, &read)) {
            ++released;
            if (enemyreaction::OnKicked(person, jin, kStun)) ++staggered;
        }
        Drop(g_count - 1);
    }
    g_realm = false;
    g_open.store(false, std::memory_order_relaxed);
    if (HardClose(why)) g_cut.store(true, std::memory_order_relaxed);
    float have = 0.0f;
    const bool known = ki::Read(jutsu::Base(), &have);
    xr::CuePulse(0.5f, 250);
    Banner("Shurado: the Shura kekkai closes");
    Log("%s: CLOSED (%s) after %.1f s: %d kill(s), %.1f %s paid, %.2f left%s; %d let go, %d of them staggered",
        kName, CloseName(why), g_openedAt ? (now - g_openedAt) / 1000.0 : 0.0, g_kills, g_kiPaid, ki::Unit(),
        known ? have : -1.0f, known ? "" : " (not known)", released, staggered);
}

void OpenRealm(uintptr_t jin, bool dead, uint64_t now) {
    if (g_realm) return;
    const char* refuse = nullptr;
    float me[3] = {};
    if (!jin || dead) {
        refuse = !jin ? "the onryo is not found" : "the onryo is down";
    } else if (!ReadValue(jin + kPlace, &me) || !std::isfinite(me[0] + me[1] + me[2])) {
        refuse = "the onryo's place is not read";
    }
    debugtools::NearFoe foes[32];
    debugtools::FoeCount count;
    int n = 0;
    if (!refuse) {
        n = debugtools::AllFoesNear(foes, 32, g_now.reachCm, &count);
        // Nearest first.
        for (int a = 1; a < n; ++a) {
            for (int b = a; b > 0; --b) {
                const float da = foes[b].dx * foes[b].dx + foes[b].dy * foes[b].dy;
                const float db = foes[b - 1].dx * foes[b - 1].dx + foes[b - 1].dy * foes[b - 1].dy;
                if (da >= db) break;
                std::swap(foes[b], foes[b - 1]);
            }
        }
    }
    uintptr_t who[kMostBound] = {};
    float places[kMostBound][3] = {};
    int take = 0, skipped = 0;
    for (int i = 0; i < n && take < g_now.most; ++i) {
        bool read = false;
        if (!foes[i].who || !Alive(foes[i].who, &read) || !ReadValue(foes[i].who + kPlace, &places[take])) {
            ++skipped;
            continue;
        }
        who[take++] = foes[i].who;
    }
    if (!refuse && take == 0) refuse = "no living enemy within reach";
    if (refuse) {
        g_open.store(false, std::memory_order_relaxed);
        Log("%s: NOT opened: %s (%.0f m; %d listed, %d passed over)", kName, refuse, g_now.reachCm / 100.0f, n,
            skipped);
        jutsu::Refund(jutsu::Spell::Kanashibari, refuse);
        xr::CuePulse(0.2f, 40);
        Banner("Shurado: no enemy to take");
        return;
    }
    Spot spots[kMostBound];
    PlanRing(me, places, take, g_now.ringCm, spots);
    int parried = 0;
    {
        std::lock_guard lock(g_lock);
        g_count = 0;
        for (int i = 0; i < take; ++i) {
            Bound& b = g_bound[g_count];
            b = Bound();
            b.person = who[i];
            std::memcpy(b.from, places[i], sizeof(b.from));
            b.spot = spots[i];
            ++g_count;
        }
    }
    for (int i = 0; i < take; ++i) {
        // The parry pose: his own Blocked reaction, then his pose taken a moment later.
        if (enemyreaction::OnKicked(who[i], jin, enemyreaction::kBlocked)) ++parried;
        if (g_now.freeze) Freeze(i, who[i], now + g_now.poseMs);
    }
    std::memcpy(g_center, me, sizeof(g_center));
    g_realm = true;
    g_openedAt = now;
    g_lastStatus = now;
    g_jinAt = jin;
    g_jinSeenAt = now;
    g_kills = 0;
    g_kiPaid = 0.0f;
    g_cut.store(false, std::memory_order_relaxed);
    xr::CuePulse(1.0f, 400);
    Banner("Shurado: the Shura kekkai opens");
    float have = 0.0f;
    const bool known = ki::Read(jutsu::Base(), &have);
    Log("%s: OPENED: the Shura kekkai at (%.0f, %.0f, %.0f): %d enemy(ies) within %.0f m bound (%d listed, %d "
        "passed over, at most %d), pulled to a %.1f m ring over %.2f s; %d play the parry pose; %s; %.2f %s, %.1f a "
        "kill",
        kName, me[0], me[1], me[2], take, g_now.reachCm / 100.0f, n, skipped, g_now.most, g_now.ringCm / 100.0f,
        g_now.pullMs / 1000.0, parried, g_now.freeze ? "frozen as statues" : "not frozen (freeze no)",
        known ? have : -1.0f, ki::Unit(), ki::Cost(ki::Ability::Kanashibari, 1.0f));
    for (int i = 0; i < take; ++i) {
        Log("%s: bound %llX: from (%.0f, %.0f) to (%.0f, %.0f), facing %.0f deg", kName,
            static_cast<unsigned long long>(who[i]), places[i][0], places[i][1], spots[i].at[0], spots[i].at[1],
            spots[i].yaw);
    }
}

// One bound enemy this update: killed (true: paid, taken out), or pinned on his slide or spot.
bool StepBound(int i, uintptr_t jin, uint64_t now, Close* why) {
    Bound& b = g_bound[i];
    bool read = false;
    const bool alive = Alive(b.person, &read);
    if (!read) {
        Log("%s: %llX is gone (not read): let go", kName, static_cast<unsigned long long>(b.person));
        Drop(i);
        return true;
    }
    if (!alive) {
        const uintptr_t base = jutsu::Base();
        float have = 0.0f;
        const bool known = ki::Read(base, &have);
        const KillCost k = OnKill(have, ki::Cost(ki::Ability::Kanashibari, 1.0f), ki::Free() || !known);
        const bool paid = k.pay > 0.0f && ki::Pay(base, ki::Ability::Kanashibari, k.pay);
        if (paid) g_kiPaid += k.pay;
        ++g_kills;
        Log("%s: KILL %d in the realm: %llX; %.2f %s %s (%.2f before)%s", kName, g_kills,
            static_cast<unsigned long long>(b.person), k.pay, ki::Unit(),
            k.pay > 0.0f ? (paid ? "paid" : "NOT paid (the spend failed)") : "(free)", known ? have : -1.0f,
            k.close ? ": Ki is out" : "");
        xr::CuePulse(0.6f, 120);
        Drop(i);
        if (k.close) *why = Close::KiOut;
        return true;
    }
    float at[3];
    Slide(b.from, b.spot.at, PullShare(now - g_openedAt, g_now.pullMs), at);
    char said[160] = "";
    if (placejin::PlaceNow(b.person, at, b.spot.yaw, said, sizeof(said))) {
        b.failures = 0;
        if (!b.placed) b.placed = true;
    } else if (++b.failures >= kMostPlaceFailures) {
        Log("%s: %llX could not be pinned (%s): let go", kName, static_cast<unsigned long long>(b.person), said);
        enemyreaction::OnKicked(b.person, jin, kStun);
        Drop(i);
        return true;
    }
    return false;
}

void Status(uint64_t now) {
    if (now - g_lastStatus < kStatusEveryMs) return;
    g_lastStatus = now;
    int frozen = 0, joints = 0;
    uint32_t writes = 0;
    for (int i = 0; i < g_count; ++i) {
        const int t = g_pose[i].taken.load(std::memory_order_relaxed);
        if (t > 0) {
            ++frozen;
            joints = t;
        }
        writes += g_pose[i].writes.exchange(0, std::memory_order_relaxed);
    }
    float have = 0.0f;
    const bool known = ki::Read(jutsu::Base(), &have);
    Log("%s: open %.0f s: %d bound (%d frozen, %d joints, %u pose writes in 10 s), %d kill(s), %.2f %s%s, "
        "%u hit(s) of the bound on the onryo spared",
        kName, (now - g_openedAt) / 1000.0, g_count, frozen, joints, writes, g_kills, known ? have : -1.0f, ki::Unit(),
        known ? "" : " (not known)", g_spared.exchange(0, std::memory_order_relaxed));
}

// The damage step (JinBuffsGame.h SetHarmGuard, the game's thread): a hit of a bound enemy does
// nothing.
float HarmGuard(uintptr_t jin, float damage) {
    (void)jin;
    if (!g_open.load(std::memory_order_relaxed)) return damage;
    const uint64_t now = GetTickCount64();
    const uintptr_t attacker = g_attacker.load(std::memory_order_relaxed);
    if (!attacker || now - g_attackerAt.load(std::memory_order_relaxed) > kAttackerFreshMs) return damage;
    if (!IsBound(attacker)) return damage;
    const uint32_t n = g_spared.fetch_add(1, std::memory_order_relaxed) + 1;
    if (n <= 4) {
        Log("%s: a hit of %.1f by the bound %llX on the onryo does nothing (kanashibari)", kName, damage,
            static_cast<unsigned long long>(attacker));
    }
    return 0.0f;
}

bool NamesMatch() {
    __try {
        const auto* table = reinterpret_cast<const char* const*>(
            reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + steady::kNamesTable);
        for (const legendsworld::Red& r : kShuraLook) {
            const char* want = legendsworld::NameOf(r.id);
            const char* got = table[r.id];
            if (!*want || !got || std::strcmp(got, want) != 0) {
                Log("%s: sky: parameter %d is not %s in this exe: the red stays away", kName, r.id, want);
                return false;
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("%s: sky: the exe's name table could not be read: the red stays away", kName);
        return false;
    }
}

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    {
        std::lock_guard lock(g_settingsLock);
        g_settings = s;
    }
    g_enabled.store(s.on, std::memory_order_relaxed);
    if (!s.on) {
        Log("%s: %s: the secret jutsu does nothing (its sign is refused)", kName,
            exists ? "kanashibari.txt says off" : "no kanashibari.txt");
        if (g_open.load(std::memory_order_relaxed)) g_askClose.store(true, std::memory_order_relaxed);
    } else {
        Log("%s: kanashibari.txt: reach %.0f m, ring %.1f m, pull %.2f s, at most %d, leave %.0f m, pose after %.2f s, "
            "freeze %s, frontal parry %s, sky %s (strength %.2f)",
            kName, s.reachCm / 100.0f, s.ringCm / 100.0f, s.pullMs / 1000.0, s.most, s.leaveCm / 100.0f,
            s.poseMs / 1000.0, s.freeze ? "yes" : "no", s.parry ? "yes" : "no", s.sky ? "red" : "none",
            s.skyStrength);
    }
    if (s.badLines > 0) {
        Log("%s: %d line(s) of kanashibari.txt not understood, the first: \"%s\"", kName, s.badLines,
            s.firstBad.c_str());
    }
}

bool Enabled() { return g_enabled.load(std::memory_order_relaxed); }

bool Open() { return g_open.load(std::memory_order_relaxed); }

bool AskOpen() {
    if (!Enabled()) return false;
    if (!jinbuffs::SetHarmGuard(&HarmGuard)) {
        Log("%s: the damage step could not be hooked (safe mode, or its code not found): the bound may still "
            "hurt the onryo",
            kName);
    }
    g_open.store(true, std::memory_order_relaxed);
    g_askClose.store(false, std::memory_order_relaxed);
    g_askOpen.store(true, std::memory_order_release);
    Log("%s: the sign is made: the Shura kekkai opens on the next update", kName);
    return true;
}

void AskClose() {
    g_askClose.store(true, std::memory_order_release);
    Log("%s: the sign again: the Shura kekkai closes on the next update", kName);
}

void GameStep(uintptr_t jin, bool dead, uint64_t now) {
    const bool stale = Stale(g_lastStep, now);
    const uint64_t gap = g_lastStep && now > g_lastStep ? now - g_lastStep : 0;
    g_lastStep = now;
    if (g_askOpen.exchange(false, std::memory_order_acquire)) {
        if (!g_realm) {
            Settings s;
            {
                std::lock_guard lock(g_settingsLock);
                s = g_settings;
            }
            {
                std::lock_guard lock(g_lock);
                g_now = s;
            }
            OpenRealm(jin, dead, now);
        }
    }
    if (!g_realm) {
        g_askClose.store(false, std::memory_order_relaxed);
        g_stepAt.store(0, std::memory_order_relaxed);
        return;
    }
    g_stepAt.store(now, std::memory_order_relaxed);
    Watch w;
    // The onryo not found for kPoseFreshMs (one frame's miss is not a load), or no update for kStaleMs.
    if (jin) g_jinSeenAt = now;
    const bool noJin = !jin && g_jinSeenAt && now - g_jinSeenAt > kPoseFreshMs;
    w.lost = noJin || stale;
    if (w.lost) {
        Log("%s: %s while the realm is open (%llu ms since the last update)", kName,
            noJin ? "the onryo is not found" : "the camera update stopped", static_cast<unsigned long long>(gap));
    }
    w.sign = g_askClose.exchange(false, std::memory_order_acquire);
    w.off = !Enabled();
    w.down = dead;
    w.cutscene = clockslot::CutsceneNow(now) || clockslot::MenuNow(now);
    w.load = jin && g_jinAt && jin != g_jinAt;
    w.leaveCm = g_now.leaveCm;
    float me[3] = {};
    if (jin && ReadValue(jin + kPlace, &me)) {
        w.apartCm = std::sqrt((me[0] - g_center[0]) * (me[0] - g_center[0]) +
                              (me[1] - g_center[1]) * (me[1] - g_center[1]));
    }
    float have = 0.0f;
    const bool known = ki::Read(jutsu::Base(), &have);
    w.kiOut = KiOut(have, known, ki::Free());
    w.bound = g_count;
    Close why = WhyClose(w);
    if (why == Close::None) {
        for (int i = g_count - 1; i >= 0; --i) {
            Close kill = Close::None;
            StepBound(i, jin, now, &kill);
            if (kill != Close::None) {
                why = kill;
                break;
            }
        }
        if (why == Close::None && g_count <= 0) why = Close::Empty;
    }
    if (why != Close::None) {
        CloseRealm(jin, why, now);
        return;
    }
    Status(now);
}

void OnBlend(uint8_t* set, bool cutscene) {
    Settings s;
    {
        std::lock_guard lock(g_settingsLock);
        s = g_settings;
    }
    const bool cut = cutscene || g_cut.exchange(false, std::memory_order_relaxed) || !s.sky;
    const float w = g_ease.Step(g_open.load(std::memory_order_relaxed) && s.sky, cut, GetTickCount64(), s.easeMs,
                                s.backMs) *
                    s.skyStrength;
    if (!set || !(w > 0.0f)) {
        if (g_writing) Log("%s: sky: the game's own again", kName);
        g_writing = false;
        return;
    }
    if (g_names == 0) g_names = NamesMatch() ? 1 : -1;
    if (g_names < 0 || !steady::LooksLikeSet(set)) return;
    const int wrote = ApplyLook(set, w);
    if (!g_writing) {
        g_writing = true;
        Log("%s: sky: the Shura realm's red, %d of %d parameters of the blended set", kName, wrote, kShuraLookCount);
    }
}

void OnPoseJob(uintptr_t job, uintptr_t joints, uintptr_t output) {
    if (g_posing.load(std::memory_order_relaxed) <= 0 || !joints || !output) return;
    // The camera update stopped (a load, a pause): no statue is kept (PoseFresh).
    if (!PoseFresh(g_stepAt.load(std::memory_order_relaxed), GetTickCount64())) return;
    for (PoseSlot& s : g_pose) {
        if (s.output.load(std::memory_order_acquire) != output) continue;
        std::lock_guard guard(s.lock);
        if (s.output.load(std::memory_order_relaxed) != output) return;
        const int taken = s.taken.load(std::memory_order_relaxed);
        if (taken == 0) {
            if (GetTickCount64() < s.snapAfter.load(std::memory_order_relaxed) || s.tooBig.load()) return;
            uint64_t countField = 0;
            if (!ReadValue(job + kJobCount, &countField)) return;
            const int count = static_cast<int>(static_cast<uint32_t>(countField));
            if (count <= 0 || count > kMostJoints) {
                s.tooBig.store(true, std::memory_order_relaxed);
                return;
            }
            if (CopyIn(s.buf, joints, static_cast<size_t>(count) * 64)) {
                s.taken.store(count, std::memory_order_relaxed);
            }
            return;
        }
        uint64_t countField = 0;
        if (!ReadValue(job + kJobCount, &countField) || static_cast<int>(static_cast<uint32_t>(countField)) != taken) {
            return;  // another rig's job on his palette: left alone
        }
        if (CopyOut(joints, s.buf, static_cast<size_t>(taken) * 64)) s.writes.fetch_add(1, std::memory_order_relaxed);
        return;
    }
}

bool Parries(uintptr_t target, const float from[3]) {
    if (!target || !g_open.load(std::memory_order_relaxed)) return false;
    std::lock_guard lock(g_lock);
    if (!g_now.parry) return false;
    for (int i = 0; i < g_count; ++i) {
        if (g_bound[i].person != target) continue;
        float place[3] = {};
        if (!ReadValue(target + kPlace, &place)) std::memcpy(place, g_bound[i].spot.at, sizeof(place));
        return FromFront(g_bound[i].spot.yaw, place, from);
    }
    return false;
}

bool IsBound(uintptr_t person) {
    if (!person || !g_open.load(std::memory_order_relaxed)) return false;
    std::lock_guard lock(g_lock);
    for (int i = 0; i < g_count; ++i) {
        if (g_bound[i].person == person) return true;
    }
    return false;
}

void NoteAttacker(uintptr_t attacker) {
    if (!attacker) return;
    g_attacker.store(attacker, std::memory_order_relaxed);
    g_attackerAt.store(GetTickCount64(), std::memory_order_relaxed);
}

}  // namespace tsv::kanashibari
