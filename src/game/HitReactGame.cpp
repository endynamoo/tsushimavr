#include "game/HitReactGame.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/BlockHit.h"     // GameTimeScale
#include "game/DeathProbe.h"   // the job's and the person's offsets, ModelToWorld
#include "game/HitReactBodyGame.h"  // stage 2: the body's slots
#include "game/RagdollDrive.h"  // Clock
#include "game/RagdollGame.h"  // Owns
#include "game/RealHit.h"      // Finishing, FinishTarget
#include "game/RigMapGame.h"   // HisNamesFor: his names while the heroine's model is worn

namespace tsv::hitreact {
namespace {

using deathprobe::kJobCount;
using deathprobe::kPalette;
using deathprobe::kPaletteFirst;

constexpr uintptr_t kDef = 0x28;
constexpr uintptr_t kSkeleton = 0x190;  // [def+0x190] -> [+0x18]: count +0x18, hashes +0x20
constexpr int kMostRigJoints = 1024;
constexpr int kSlots = 4;
constexpr float kStall = 0.25f;          // s of wall time with no job: the clock stands (a pause)
constexpr uint64_t kFirstJobMs = 100;    // no job of his this soon after the punch: not taken
constexpr uint64_t kLostJobMs = 1000;    // no job of his for this long: the slot is given up

uintptr_t g_base = 0;
std::atomic<bool> g_installed{false};
std::mutex g_lock;
Settings g_settings;  // g_lock
bool g_said = false;
// A write that did not show in his palette: `on` acts as `probe` until the game restarts.
std::atomic<bool> g_demoted{false};

// No C++ objects here: they must not need unwinding.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool Write(uintptr_t address, const void* in, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(address), in, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

double Seconds() {
    static const double period = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return 1.0 / static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * period;
}

float Apart(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

Mode Effective(const Settings& s) {
    return s.mode == Mode::On && g_demoted.load(std::memory_order_relaxed) ? Mode::Probe : s.mode;
}

// --- Rigs (the game's thread only) ----------------------------------------------------------------

bool RigOf(uintptr_t person, int32_t* count, uintptr_t* hashes) {
    uintptr_t def = 0, skeleton = 0, rig = 0;
    return ReadValue(person + kDef, &def) && ReadValue(def + kSkeleton, &skeleton) &&
           ReadValue(skeleton + 0x18, &rig) && ReadValue(rig + 0x18, count) && *count > 0 &&
           *count <= kMostRigJoints && ReadValue(rig + 0x20, hashes) && *hashes >= 0x10000;
}

// Jin's head block by name: his hashes 12..493, sorted, and the three that bound it; and his body
// (every other hash, sorted): no enemy's head block may hold one of those.
uintptr_t g_jin = 0;
bool g_jinKnown = false;
uint64_t g_jinBlock[kJinBlock] = {};
uint64_t g_jinBody[kJinBody] = {};
uint64_t g_neckHash = 0, g_skullHash = 0, g_lastHash = 0;

void LearnJin(uintptr_t jin) {
    if (!jin || jin == g_jin) return;
    g_jin = jin;
    g_jinKnown = false;
    int32_t count = 0;
    uintptr_t hashes = 0;
    const bool read = RigOf(jin, &count, &hashes);
    if (read && rigmap::HisNamesFor(&count, &hashes)) {
        Log("%s: the player wears the heroine's rig: the hero's own names (read earlier) used", kSwitchName);
    }
    if (!read || count != kJinJoints ||
        !Read(hashes + static_cast<uintptr_t>(kJinNeck) * 8, g_jinBlock, sizeof(g_jinBlock)) ||
        !Read(hashes, g_jinBody, static_cast<size_t>(kJinNeck) * 8) ||
        !Read(hashes + static_cast<uintptr_t>(kJinLastHead + 1) * 8, g_jinBody + kJinNeck,
              static_cast<size_t>(kJinJoints - kJinLastHead - 1) * 8)) {
        Log("%s: Jin's rig NOT read (%d joints): no head can be mapped", kSwitchName, count);
        return;
    }
    g_neckHash = g_jinBlock[0];
    g_skullHash = g_jinBlock[kJinSkull - kJinNeck];
    g_lastHash = g_jinBlock[kJinBlock - 1];
    std::sort(std::begin(g_jinBlock), std::end(g_jinBlock));
    std::sort(std::begin(g_jinBody), std::end(g_jinBody));
    g_jinKnown = g_neckHash && g_skullHash && g_lastHash;
    Log("%s: Jin's head block by name: neck %016llX, skull %016llX, last %016llX (%d joints)%s", kSwitchName,
        static_cast<unsigned long long>(g_neckHash), static_cast<unsigned long long>(g_skullHash),
        static_cast<unsigned long long>(g_lastHash), kJinBlock, g_jinKnown ? "" : ": NOT all read");
}

struct RigBlock {
    uintptr_t hashes = 0;
    int32_t count = 0;
    Block block;
};
RigBlock g_rigs[16];
int g_rigNext = 0;

// His rig's head block, checked by name (cached by the rig's hash table). False when unreadable.
bool BlockOf(uintptr_t person, Block* out, int32_t* joints) {
    int32_t count = 0;
    uintptr_t hashes = 0;
    if (!RigOf(person, &count, &hashes)) return false;
    *joints = count;
    for (const RigBlock& r : g_rigs) {
        if (r.hashes == hashes && r.count == count) {
            *out = r.block;
            return true;
        }
    }
    static uint64_t all[kMostRigJoints];
    if (!Read(hashes, all, static_cast<size_t>(count) * 8)) return false;
    RigBlock& r = g_rigs[g_rigNext];
    g_rigNext = (g_rigNext + 1) % 16;
    r.hashes = hashes;
    r.count = count;
    r.block = CheckBlock(all, count, g_jinBlock, kJinBlock, g_jinBody, kJinBody, g_neckHash, g_skullHash, g_lastHash);
    Log("%s: the %d-joint rig (hashes %llX): head block %d-%d (skull %d), %d joints: %.0f%% of Jin's head joints "
        "in it, %d of his own, %d of Jin's body (%.0f%% of its names Jin's head's): %s",
        kSwitchName, count, static_cast<unsigned long long>(hashes), r.block.first, r.block.last, r.block.skull,
        r.block.size, r.block.covered * 100.0f, r.block.own, r.block.body, r.block.shared * 100.0f,
        BlockWhyName(r.block.why));
    *out = r.block;
    return true;
}

// --- The slots ------------------------------------------------------------------------------------

enum class State : uint8_t { Free, Running, Over, Released };

struct alignas(64) Slot {
    std::atomic<uintptr_t> output{0};  // his job's output (palette + 0x40), 0 free
    std::atomic<bool> giveBack{false};  // the camera says: stop writing
    std::mutex lock;  // all below
    // Set when taken (the camera).
    State state = State::Free;
    uintptr_t person = 0;
    int32_t count = 0;  // his rig's joints
    Block block;
    Settings s;
    Impulse imp[kMostImpulses];
    uint64_t takeTick = 0;
    // The hook's own.
    ragdoll::Clock clock;
    bool checked = false;
    float game[kMostBlock * 16] = {};
    float buf[kMostBlock * 16] = {};
    // Published to the camera.
    uint32_t jobs = 0, writes = 0, refused = 0;
    uint64_t lastJobTick = 0;
    float age = 0.0f;       // the oldest impulse's world seconds
    float mostDeg = 0.0f;   // the most the skull turned
    float mostCm = 0.0f;    // the most a joint of the head moved
    float farthest = 0.0f;  // the block's farthest joint from his skull (the first job)
    int tip = -1;           // that joint (in the block): the write check's, it moves the most
    bool wrote = false;
    // World, the last write and the one before it: the camera may read his palette from either
    // (the palette is filled after the hook returns, outside the slot's lock).
    float writtenTip[3] = {}, earlierTip[3] = {}, gameTip[3] = {};
    char why[160] = "";
};
Slot g_slots[kSlots];
std::atomic<int> g_active{0};

WriteCheck g_check;  // the camera's
bool g_checkSaid = false;

void Free(int i) {
    Slot& s = g_slots[i];
    std::lock_guard guard(s.lock);
    if (s.output.exchange(0, std::memory_order_acq_rel)) g_active.fetch_sub(1, std::memory_order_relaxed);
    s.state = State::Free;
    s.person = 0;
}

void GiveBack(Slot& s, const char* why) {
    s.state = State::Released;
    std::snprintf(s.why, sizeof(s.why), "%s", why);
}

// --- The hook's side ------------------------------------------------------------------------------

void RunJob(Slot& s, uintptr_t job, uintptr_t joints) {
    if (s.state != State::Running) return;
    ++s.jobs;
    s.lastJobTick = GetTickCount64();
    uint64_t countField = 0;
    float world[16];
    if (!ReadValue(job + kJobCount, &countField) || !Read(job, world, sizeof(world))) {
        GiveBack(s, "his job could not be read");
        return;
    }
    if (static_cast<int32_t>(countField) != s.count) {
        GiveBack(s, "his job's joint count is not his rig's");
        return;
    }
    const int n = s.block.size;
    const int skull = s.block.skull - s.block.first;
    const uintptr_t at = joints + static_cast<uintptr_t>(s.block.first) * 0x40;
    if (n <= 0 || n > kMostBlock || !Read(at, s.game, static_cast<size_t>(n) * 64)) {
        GiveBack(s, "his head block could not be read");
        return;
    }
    if (!s.checked) {
        s.checked = true;
        int which = -1;
        const float farCm = FarthestFromSkull(s.game, n, skull, &which);
        s.farthest = farCm;
        s.tip = which;
        if (!(farCm <= kNearSkullCm) || which < 0) {
            std::snprintf(s.why, sizeof(s.why), "head block %d-%d fails the check (joint %d is %.0f cm from his skull)",
                          s.block.first, s.block.last, s.block.first + which, farCm);
            s.state = State::Released;
            return;
        }
    }
    const float dt = s.clock.Next(Seconds(), blockhit::GameTimeScale(), kStall);
    float pivots[kLinks][3];
    std::memcpy(pivots[0], s.game + static_cast<size_t>(skull) * 16 + 12, sizeof(pivots[0]));
    std::memcpy(pivots[1], s.game + 12, sizeof(pivots[1]));
    bool running = false;
    float oldest = 0.0f;
    for (Impulse& m : s.imp) {
        if (!m.used) continue;
        if (!m.aimed) {
            // Into his model space once, at its first job: it stays with his body from then on.
            float atModel[3], way[3];
            if (!WorldToModel(world, m.atWorld, atModel) || !WorldToModel(world, m.wayWorld, way, false) ||
                !headfollow::Normalize(way)) {
                m.used = false;
                continue;
            }
            Aim(&m, atModel, way, pivots);
        } else {
            m.age += dt;
        }
        if (Over(m, s.s)) {
            m.used = false;
            continue;
        }
        running = true;
        oldest = std::fmax(oldest, m.age);
    }
    if (running) s.age = oldest;
    if (!running) {
        s.state = State::Over;  // nothing written this job: the game's own pose
        return;
    }
    float delta[kLinks][9], angle[kLinks];
    if (!Turns(s.imp, kMostImpulses, s.s, delta, angle)) return;
    s.mostDeg = std::fmax(s.mostDeg, angle[0] / kDegree);
    std::memcpy(s.buf, s.game, static_cast<size_t>(n) * 64);
    if (!ApplyTurns(s.buf, s.game, n, skull, delta, pivots)) {
        ++s.refused;
        return;
    }
    float most = 0.0f;
    for (int i = 0; i < n; ++i) {
        most = std::fmax(most, Apart(s.buf + static_cast<size_t>(i) * 16 + 12, s.game + static_cast<size_t>(i) * 16 + 12));
    }
    s.mostCm = std::fmax(s.mostCm, most);
    if (s.s.mode != Mode::On || g_demoted.load(std::memory_order_relaxed) ||
        s.giveBack.load(std::memory_order_relaxed)) {
        return;
    }
    if (!Write(at, s.buf, static_cast<size_t>(n) * 64)) {
        GiveBack(s, "his model pose could not be written");
        return;
    }
    ++s.writes;
    s.wrote = true;
    std::memcpy(s.earlierTip, s.writtenTip, sizeof(s.earlierTip));
    deathprobe::ModelToWorld(world, s.buf + static_cast<size_t>(s.tip) * 16 + 12, s.writtenTip);
    deathprobe::ModelToWorld(world, s.game + static_cast<size_t>(s.tip) * 16 + 12, s.gameTip);
}

}  // namespace

// --- The game's thread ----------------------------------------------------------------------------

void Install(uintptr_t base) {
    g_base = base;
    g_installed.store(true, std::memory_order_release);
}

void Remove() {
    for (int i = 0; i < kSlots; ++i) {
        g_slots[i].giveBack.store(true, std::memory_order_relaxed);
        Free(i);
    }
    g_installed.store(false, std::memory_order_release);
}

void SetFile(bool exists, const std::string& text) {
    const Settings next = Parse(exists, text);
    std::lock_guard guard(g_lock);
    if (g_said && next == g_settings) return;
    g_said = true;
    g_settings = next;
    char words[512];
    Describe(next, words, sizeof(words));
    Log("%s: %s%s%s", kSwitchName, words, exists ? " (hit_react.txt)" : " (no hit_react.txt)",
        next.mode == Mode::On && g_demoted.load(std::memory_order_relaxed)
            ? "; still probe: the write did not show earlier (until the game restarts)"
            : "");
}

Settings Current() {
    std::lock_guard guard(g_lock);
    return g_settings;
}

void NotePunch(uintptr_t jin, uintptr_t person, const float atCm[3], const float fistCmS[3], float height,
               bool killed, const char* archetype, int rank) {
    if (!g_installed.load(std::memory_order_acquire) || !person) return;
    Settings s = Current();
    s.mode = Effective(s);
    if (s.mode == Mode::Off) return;
    const unsigned long long who = person;
    const float speed = std::sqrt(fistCmS[0] * fistCmS[0] + fistCmS[1] * fistCmS[1] + fistCmS[2] * fistCmS[2]);
    const auto notTaken = [&](const char* why) {
        Log("%s: %llX NOT taken: %s (fist %.0f cm/s at %.0f cm)", kSwitchName, who, why, speed, height);
    };
    if (killed) return notTaken("the punch killed him");
    const float strength = Strength(speed, s.floor, s.knee);
    if (!(strength > 0.0f)) return notTaken("a tap (under the floor)");
    uintptr_t palette = 0;
    if (!ReadValue(person + kPalette, &palette) || palette < 0x10000) return notTaken("his pose cannot be found");
    const uintptr_t output = palette + kPaletteFirst;
    if (ragdoll::Owns(output)) return notTaken("the ragdoll owns him");
    const uintptr_t finishing = realhit::FinishTarget();
    if (realhit::Finishing() && (finishing == 0 || finishing == person)) return notTaken("a finisher holds him");
    LearnJin(jin);
    if (!g_jinKnown) return notTaken("Jin's rig is not read");
    Block block;
    int32_t joints = 0;
    if (!BlockOf(person, &block, &joints)) return notTaken("his rig cannot be read");
    if (!block.ok()) {
        char why[160];
        if (block.why == BlockWhy::Size || block.why == BlockWhy::Names || block.why == BlockWhy::Body) {
            std::snprintf(why, sizeof(why),
                          "head block %d-%d fails the check (%s: %.0f%% of Jin's head joints, %d body joints, %d joints)",
                          block.first, block.last, BlockWhyName(block.why), block.covered * 100.0f, block.body,
                          block.size);
        } else {
            std::snprintf(why, sizeof(why), "%s", BlockWhyName(block.why));
        }
        return notTaken(why);
    }
    float way[3] = {fistCmS[0], fistCmS[1], fistCmS[2]};
    if (!headfollow::Normalize(way)) return notTaken("the fist's way is not known");
    const float size = SizeFor(archetype, rank);
    Impulse imp;
    imp.used = true;
    std::memcpy(imp.atWorld, atCm, sizeof(imp.atWorld));
    std::memcpy(imp.wayWorld, way, sizeof(imp.wayWorld));
    for (int l = 0; l < kLinks; ++l) imp.peak[l] = PeakAt(s, strength, size, l);
    // His slot already (a second punch while the first plays): stacked on it.
    int si = -1;
    bool stacked = false;
    int onHead = 0;
    for (int i = 0; i < kSlots && si < 0; ++i) {
        Slot& slot = g_slots[i];
        if (slot.output.load(std::memory_order_acquire) != output) continue;
        std::lock_guard guard(slot.lock);
        if (slot.state == State::Over) slot.state = State::Running;  // it ended this frame: on again
        if (slot.state != State::Running) continue;
        Impulse* into = nullptr;
        for (Impulse& m : slot.imp) {
            if (!m.used) {
                into = &m;
                break;
            }
            if (!into || m.age > into->age) into = &m;  // all three busy: the oldest makes room
        }
        *into = imp;
        slot.s = s;
        for (const Impulse& m : slot.imp) onHead += m.used ? 1 : 0;
        si = i;
        stacked = true;
    }
    if (si < 0) {
        for (int i = 0; i < kSlots && si < 0; ++i) {
            if (!g_slots[i].output.load(std::memory_order_acquire)) si = i;
        }
        if (si < 0) return notTaken("4 slots busy");
        Slot& slot = g_slots[si];
        {
            std::lock_guard guard(slot.lock);
            slot.state = State::Running;
            slot.person = person;
            slot.count = joints;
            slot.block = block;
            slot.s = s;
            for (Impulse& m : slot.imp) m = Impulse{};
            slot.imp[0] = imp;
            slot.takeTick = GetTickCount64();
            slot.clock = ragdoll::Clock{};
            slot.checked = false;
            slot.jobs = slot.writes = slot.refused = 0;
            slot.lastJobTick = 0;
            slot.age = slot.mostDeg = slot.mostCm = slot.farthest = 0.0f;
            slot.wrote = false;
            slot.tip = -1;
            for (int k = 0; k < 3; ++k) slot.writtenTip[k] = slot.earlierTip[k] = slot.gameTip[k] = NAN;
            slot.why[0] = '\0';
            slot.giveBack.store(false, std::memory_order_relaxed);
        }
        slot.output.store(output, std::memory_order_release);
        g_active.fetch_add(1, std::memory_order_relaxed);
        onHead = 1;
    }
    char slotWords[48];
    if (stacked) {
        std::snprintf(slotWords, sizeof(slotWords), "slot %d, stacked (%d on his head)", si + 1, onHead);
    } else {
        std::snprintf(slotWords, sizeof(slotWords), "slot %d", si + 1);
    }
    Log("%s: %llX punched at %.0f cm (head; skull joint %d by name, head block %d-%d, %d joints): fist %.0f cm/s "
        "along (%.1f,%.1f,%.1f): strength %.2f x size %.1f: peak %.1f deg at the skull, %.1f at the neck, %.1f Hz: "
        "TAKEN %s (%s)",
        kSwitchName, who, height, block.skull, block.first, block.last, block.size, speed, way[0], way[1], way[2],
        strength, size, imp.peak[0] / kDegree, imp.peak[1] / kDegree, s.hz, slotWords,
        s.mode == Mode::On ? "on: written" : "probe: nothing written");
}

void Step(uintptr_t jin) {
    if (!g_installed.load(std::memory_order_acquire)) return;
    static Mode last = Mode::Probe;
    Settings settings = Current();
    const Mode mode = Effective(settings);
    if (mode != last) {
        // Any change: the heads go back to the game.
        for (int i = 0; i < kSlots; ++i) {
            if (g_slots[i].output.load()) {
                g_slots[i].giveBack.store(true, std::memory_order_relaxed);
                Free(i);
            }
        }
        last = mode;
    }
    if (mode == Mode::Off) return;
    LearnJin(jin);
    const uint64_t now = GetTickCount64();
    for (int i = 0; i < kSlots; ++i) {
        Slot& s = g_slots[i];
        const uintptr_t output = s.output.load(std::memory_order_acquire);
        if (!output) continue;
        State state;
        char why[160];
        uintptr_t person = 0;
        uint32_t jobs = 0, writes = 0, refused = 0;
        uint64_t take = 0, lastJob = 0;
        float age = 0.0f, mostDeg = 0.0f, mostCm = 0.0f, farthest = 0.0f;
        bool wrote = false;
        float written[3], earlier[3], game[3];
        int tip = -1;
        {
            std::lock_guard guard(s.lock);
            state = s.state;
            std::memcpy(why, s.why, sizeof(why));
            person = s.person;
            jobs = s.jobs;
            writes = s.writes;
            refused = s.refused;
            take = s.takeTick;
            lastJob = s.lastJobTick;
            age = s.age;
            mostDeg = s.mostDeg;
            mostCm = s.mostCm;
            farthest = s.farthest;
            wrote = s.wrote;
            s.wrote = false;
            std::memcpy(written, s.writtenTip, sizeof(written));
            std::memcpy(earlier, s.earlierTip, sizeof(earlier));
            std::memcpy(game, s.gameTip, sizeof(game));
            tip = s.tip >= 0 ? s.block.first + s.tip : -1;
        }
        const unsigned long long who = person;
        const auto stop = [&](const char* reason) {
            s.giveBack.store(true, std::memory_order_relaxed);
            if (jobs <= 1 && writes == 0) {
                Log("%s: %llX NOT taken: %s", kSwitchName, who, reason);
            } else {
                Log("%s: %llX stopped after %.2f s: %s (%u jobs, %u writes, most %.1f deg)", kSwitchName, who, age,
                    reason, jobs, writes, mostDeg);
            }
            Free(i);
        };
        if (state == State::Released) {
            stop(why[0] ? why : "given back");
            continue;
        }
        if (state == State::Over) {
            Log("%s: %llX over after %.2f s: %u jobs, %u writes, most %.1f deg (the head %.1f cm), %u refused writes; "
                "the head block's farthest joint %.0f cm from his skull",
                kSwitchName, who, age, jobs, writes, mostDeg, mostCm, refused, farthest);
            Free(i);
            continue;
        }
        if (jobs == 0 && now - take > kFirstJobMs) {
            stop("no job of his in 100 ms");
            continue;
        }
        if (jobs > 0 && now - lastJob > kLostJobMs) {
            stop("no job of his for 1 s");
            continue;
        }
        if (ragdoll::Owns(output)) {
            stop("the ragdoll owns him");
            continue;
        }
        uintptr_t palette = 0;
        if (!ReadValue(person + kPalette, &palette) || palette + kPaletteFirst != output) {
            stop("his palette is gone or moved");
            continue;
        }
        // Does the write show? His palette's head tip (what is drawn) against the written one.
        if (wrote && tip >= 0 && !g_check.Known()) {
            float drawn[3];
            if (Read(output + static_cast<uintptr_t>(tip) * 0x40 + 0x30, drawn, sizeof(drawn))) {
                g_check.Add(std::fmin(Apart(drawn, written), Apart(drawn, earlier)), Apart(drawn, game),
                            Apart(written, game));
            }
            if (g_check.Known() && !g_checkSaid) {
                g_checkSaid = true;
                const bool sticks = g_check.Sticks();
                Log("%s: %llX the write %s (the head's tip, joint %d: %.1f cm off the game's, %.1f written; %d of "
                    "%d checks)%s",
                    kSwitchName, who, sticks ? "STICKS" : "does NOT stick", tip, g_check.drawn(), g_check.written(),
                    g_check.matched(), g_check.checks(),
                    sticks ? "" : ": every head goes back to the game, and `on` acts as `probe` until the game restarts");
                if (!sticks) {
                    g_demoted.store(true, std::memory_order_relaxed);
                    for (int k = 0; k < kSlots; ++k) {
                        g_slots[k].giveBack.store(true, std::memory_order_relaxed);
                        Free(k);
                    }
                    last = Mode::Probe;
                    return;
                }
            }
        }
    }
}

bool Demoted() { return g_demoted.load(std::memory_order_relaxed); }
void Demote() { g_demoted.store(true, std::memory_order_relaxed); }

void OnPoseJob(uintptr_t job, uintptr_t joints, uintptr_t output) {
    // Stage 2 first: the body's turn, then the head's on top of it (a child's after its parent's).
    body::OnPoseJob(job, joints, output);
    if (g_active.load(std::memory_order_relaxed) == 0 || !joints) return;
    for (Slot& s : g_slots) {
        const uintptr_t o = s.output.load(std::memory_order_acquire);
        if (o && o == output) {
            // No return: a slot given back (not yet freed by the camera) may share his output
            // with the one just taken; RunJob skips any not running.
            std::lock_guard guard(s.lock);
            if (s.output.load(std::memory_order_relaxed) == output) RunJob(s, job, joints);
        }
    }
}

// The feature table's row (docs/FEATURE-BASE.md P3).
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "hitreact"; }
    // hit_react.txt.
    bool Install(const feature::InstallCtx& c) override {
        hitreact::Install(c.base);
        body::Install(c.base);
        return true;
    }
    void Remove() override {
        body::Remove();
        hitreact::Remove();
    }
    // The image's body block (P5): the punched heads' write check, finished ones, the log.
    void OnBody(const feature::BodyCtx& c) override {
        hitreact::Step(c.jin);
        body::Step(c.jin);
    }
    // The control thread's read of hit_react.txt (probe without it; off or on).
    void ReadSwitch(const feature::SwitchView& v) override {
        {
            switches::Stream file(v.Dir(), L"hit_react.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            hitreact::SetFile(exists, text);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::hitreact
