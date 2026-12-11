#include "game/HitReactBodyGame.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>

#include "common/Log.h"
#include "game/BlockHit.h"      // GameTimeScale
#include "game/DeathProbe.h"    // the job's and the person's offsets, ModelToWorld
#include "game/HitReactGame.h"  // Current, Demoted, Demote
#include "game/RagdollDrive.h"  // Clock
#include "game/RagdollGame.h"   // Owns
#include "game/RealHit.h"       // Finishing, FinishTarget

namespace tsv::hitreact::body {
namespace {

using deathprobe::kJobCount;
using deathprobe::kPalette;
using deathprobe::kPaletteFirst;

constexpr const char* kName = "hit react body";
constexpr uintptr_t kDef = 0x28;
constexpr uintptr_t kSkeleton = 0x190;  // [def+0x190] -> [+0x18]: count +0x18, hashes +0x20
constexpr int kMostRigJoints = 1024;
constexpr int kSlots = 4;
constexpr float kStall = 0.25f;        // s of wall time with no job: the clock stands (a pause)
constexpr uint64_t kFirstJobMs = 100;  // no job of his this soon after the hit: not taken
constexpr uint64_t kLostJobMs = 1000;  // no job of his for this long: the slot is given up

std::atomic<bool> g_installed{false};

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

Mode Effective(const Settings& s) { return s.mode == Mode::On && Demoted() ? Mode::Probe : s.mode; }

// --- His joints by Jin's names (the game's thread only) ------------------------------------------
//
// The by-name rule is stage 1's head block's kind (a0a8ebef, fix/hit-react-rig): block sizes 90% to
// 125% of Jin's, 85% of Jin's block joints in each, none of Jin's from outside it, his own joints
// allowed (HitReactBody.h MapRig). CheckPose's distances at the first job and ApplyTurns' guard
// stay: only a Rig whose every joint is positively his is ever written.

bool RigOf(uintptr_t person, int32_t* count, uintptr_t* hashes) {
    uintptr_t def = 0, skeleton = 0, rig = 0;
    return ReadValue(person + kDef, &def) && ReadValue(def + kSkeleton, &skeleton) &&
           ReadValue(skeleton + 0x18, &rig) && ReadValue(rig + 0x18, count) && *count > 0 &&
           *count <= kMostRigJoints && ReadValue(rig + 0x20, hashes) && *hashes >= 0x10000;
}

uintptr_t g_jin = 0;
bool g_jinKnown = false;
uint64_t g_jinAll[kJinJoints] = {};  // Jin's hashes in his rig's order

void LearnJin(uintptr_t jin) {
    if (!jin || jin == g_jin) return;
    g_jin = jin;
    g_jinKnown = false;
    int32_t count = 0;
    uintptr_t hashes = 0;
    uint64_t* all = g_jinAll;
    if (!RigOf(jin, &count, &hashes) || count != kJinJoints || !Read(hashes, all, sizeof(g_jinAll))) {
        Log("%s: Jin's rig NOT read (%d joints): no body can be mapped", kName, count);
        return;
    }
    bool named = true;
    for (int k = 0; k < kNames; ++k) named = named && all[kJinIndex[k]] != 0;
    g_jinKnown = named;
    Log("%s: Jin's body by name: spine %016llX, chest %016llX, clavicles %016llX / %016llX (%d joints)%s", kName,
        static_cast<unsigned long long>(all[kJinIndex[kLow]]), static_cast<unsigned long long>(all[kJinIndex[kChest]]),
        static_cast<unsigned long long>(all[kJinIndex[kClavL]]), static_cast<unsigned long long>(all[kJinIndex[kClavR]]),
        kJinRegion, named ? "" : ": NOT all read");
}

struct RigCache {
    uintptr_t hashes = 0;
    int32_t count = 0;
    Rig rig;
};
RigCache g_rigs[16];
int g_rigNext = 0;

// His spine and shoulders by Jin's names (cached by his rig's hash table). False when unreadable.
bool BodyRigOf(uintptr_t person, Rig* out, int32_t* joints) {
    int32_t count = 0;
    uintptr_t hashes = 0;
    if (!RigOf(person, &count, &hashes)) return false;
    *joints = count;
    for (const RigCache& r : g_rigs) {
        if (r.hashes == hashes && r.count == count) {
            *out = r.rig;
            return true;
        }
    }
    static uint64_t all[kMostRigJoints];
    if (!Read(hashes, all, static_cast<size_t>(count) * 8)) return false;
    RigCache& r = g_rigs[g_rigNext];
    g_rigNext = (g_rigNext + 1) % 16;
    r.hashes = hashes;
    r.count = count;
    r.rig = MapRig(all, count, g_jinAll, kJinJoints);
    static constexpr const char* kBlockNames[3] = {"the region", "the left arm", "the right arm"};
    Log("%s: the %d-joint rig (hashes %llX): spine %d/%d/%d, clavicles %d-%d and %d-%d, region %d-%d: at least "
        "%.0f%% of Jin's joints in each block, %d of his own in the region (%.0f%% of its names Jin's): %s%s%s",
        kName, count, static_cast<unsigned long long>(hashes), r.rig.at[kLow], r.rig.at[kMid], r.rig.at[kChest],
        r.rig.at[kClavL], r.rig.at[kClavLLast], r.rig.at[kClavR], r.rig.at[kClavRLast], r.rig.at[kLow],
        r.rig.at[kLowLast], r.rig.covered * 100.0f, r.rig.own, r.rig.shared * 100.0f, RigWhyName(r.rig.why),
        r.rig.failed >= 0 ? ": " : "", r.rig.failed >= 0 ? kBlockNames[r.rig.failed] : "");
    *out = r.rig;
    return true;
}

// --- The slots -------------------------------------------------------------------------------------

enum class State : uint8_t { Free, Running, Over, Released };

struct alignas(64) Slot {
    std::atomic<uintptr_t> output{0};  // his job's output (palette + 0x40), 0 free
    std::atomic<bool> giveBack{false};
    std::mutex lock;  // all below
    State state = State::Free;
    uintptr_t person = 0;
    int32_t count = 0;
    Rig rig;
    Settings s;
    Impulse imp[kMostImpulses];
    uint64_t takeTick = 0;
    // The hook's own.
    ragdoll::Clock clock;
    bool checked = false;
    float game[kMostRegion * 16] = {};
    float buf[kMostRegion * 16] = {};
    // Published to the camera.
    uint32_t jobs = 0, writes = 0, refused = 0;
    uint64_t lastJobTick = 0;
    float age = 0.0f;
    float mostDeg[kLinks] = {};
    float mostCm = 0.0f;
    int struck = -1, side = -1;  // the first impulse's, once aimed
    int tip = -1;                // region index: the arm joint farthest from the low spine
    bool wrote = false;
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

const char* LinkName(int l) {
    static constexpr const char* kLinkNames[kLinks] = {"chest", "mid spine", "low spine", "left shoulder",
                                                   "right shoulder"};
    return l >= 0 && l < kLinks ? kLinkNames[l] : "none";
}

// --- The hook's side -------------------------------------------------------------------------------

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
    const Rig& r = s.rig;
    const int n = r.size();
    const uintptr_t at = joints + static_cast<uintptr_t>(r.first()) * 0x40;
    if (n <= 0 || n > kMostRegion || !Read(at, s.game, static_cast<size_t>(n) * 64)) {
        GiveBack(s, "his upper body could not be read");
        return;
    }
    if (!s.checked) {
        s.checked = true;
        int tip = -1, bad = -1;
        float cm = 0.0f;
        if (!CheckPose(r, s.game, &tip, &bad, &cm)) {
            std::snprintf(s.why, sizeof(s.why), "his body %d-%d fails the pose check (joint %d is %.0f cm off)",
                          r.first(), r.last(), bad, cm);
            s.state = State::Released;
            return;
        }
        s.tip = tip;
    }
    const float dt = s.clock.Next(Seconds(), blockhit::GameTimeScale(), kStall);
    float pivots[kLinks][3], uppers[2][3];
    for (int l = 0; l < kLinks; ++l) std::memcpy(pivots[l], PlaceIn(s.game, r.Pivot(l) - r.first()), sizeof(pivots[l]));
    std::memcpy(uppers[0], PlaceIn(s.game, r.at[kUpperL] - r.first()), sizeof(uppers[0]));
    std::memcpy(uppers[1], PlaceIn(s.game, r.at[kUpperR] - r.first()), sizeof(uppers[1]));
    bool running = false;
    float oldest = 0.0f;
    for (Impulse& m : s.imp) {
        if (!m.used) continue;
        if (!m.aimed) {
            float atModel[3], way[3];
            if (!WorldToModel(world, m.atWorld, atModel) || !WorldToModel(world, m.wayWorld, way, false) ||
                !headfollow::Normalize(way)) {
                m.used = false;
                continue;
            }
            Aim(&m, s.s, atModel, way, pivots, uppers);
            if (s.struck < 0) {
                s.struck = m.struck;
                s.side = m.side;
            }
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
        s.state = State::Over;
        return;
    }
    float delta[kLinks][9], angle[kLinks];
    if (!Turns(s.imp, kMostImpulses, s.s, delta, angle)) return;
    for (int l = 0; l < kLinks; ++l) s.mostDeg[l] = std::fmax(s.mostDeg[l], angle[l] / kDegree);
    std::memcpy(s.buf, s.game, static_cast<size_t>(n) * 64);
    if (!ApplyTurns(s.buf, s.game, r, delta, pivots)) {
        ++s.refused;
        return;
    }
    float most = 0.0f;
    for (int i = 0; i < n; ++i) most = std::fmax(most, Apart(PlaceIn(s.buf, i), PlaceIn(s.game, i)));
    s.mostCm = std::fmax(s.mostCm, most);
    if (s.s.mode != Mode::On || Demoted() || s.giveBack.load(std::memory_order_relaxed)) return;
    if (!Write(at, s.buf, static_cast<size_t>(n) * 64)) {
        GiveBack(s, "his model pose could not be written");
        return;
    }
    ++s.writes;
    s.wrote = true;
    std::memcpy(s.earlierTip, s.writtenTip, sizeof(s.earlierTip));
    deathprobe::ModelToWorld(world, PlaceIn(s.buf, s.tip), s.writtenTip);
    deathprobe::ModelToWorld(world, PlaceIn(s.game, s.tip), s.gameTip);
}

// A blow on his body, from either entry: taken into a slot (or stacked on his) and logged.
void Take(uintptr_t jin, uintptr_t person, Kind kind, const float atCm[3], const float move[3], const float blade[3],
         float power, float height, bool killed, const char* archetype, int rank, const char* via) {
    if (!g_installed.load(std::memory_order_acquire) || !person) return;
    Settings s = Current();
    s.mode = Effective(s);
    if (s.mode == Mode::Off || !Enabled(s)) return;
    const unsigned long long who = person;
    const float speed = std::sqrt(move[0] * move[0] + move[1] * move[1] + move[2] * move[2]);
    const auto notTaken = [&](const char* why) {
        Log("%s: %llX NOT taken: %s (%s, %s at %.0f cm/s, %.0f cm)", kName, who, why, via, KindName(kind), speed,
            height);
    };
    if (killed) return notTaken("the blow killed him");
    const float size = SizeFor(archetype, rank);
    const float amount = AmountOf(s, speed, power, size);
    if (!(amount > 0.0f)) return notTaken("a tap (under the floor)");
    uintptr_t palette = 0;
    if (!ReadValue(person + kPalette, &palette) || palette < 0x10000) return notTaken("his pose cannot be found");
    const uintptr_t output = palette + kPaletteFirst;
    if (ragdoll::Owns(output)) return notTaken("the ragdoll owns him");
    const uintptr_t finishing = realhit::FinishTarget();
    if (realhit::Finishing() && (finishing == 0 || finishing == person)) return notTaken("a finisher holds him");
    LearnJin(jin);
    if (!g_jinKnown) return notTaken("Jin's rig is not read");
    Rig rig;
    int32_t joints = 0;
    if (!BodyRigOf(person, &rig, &joints)) return notTaken("his rig cannot be read");
    if (!rig.ok()) {
        char why[160];
        std::snprintf(why, sizeof(why), "%s (region %d-%d, %.0f%% of Jin's joints, %d of Jin's from outside)",
                      RigWhyName(rig.why), rig.at[kLow], rig.at[kLowLast], rig.covered * 100.0f, rig.foreign);
        return notTaken(why);
    }
    float way[3];
    if (!WayOf(kind, move, blade, way)) return notTaken("the blow's way is not known");
    Impulse imp;
    imp.used = true;
    imp.kind = kind;
    imp.amount = amount;
    std::memcpy(imp.atWorld, atCm, sizeof(imp.atWorld));
    std::memcpy(imp.wayWorld, way, sizeof(imp.wayWorld));
    int si = -1;
    bool stacked = false;
    int onBody = 0;
    for (int i = 0; i < kSlots && si < 0; ++i) {
        Slot& slot = g_slots[i];
        if (slot.output.load(std::memory_order_acquire) != output) continue;
        std::lock_guard guard(slot.lock);
        if (slot.state == State::Over) slot.state = State::Running;
        if (slot.state != State::Running) continue;
        Impulse* into = nullptr;
        for (Impulse& m : slot.imp) {
            if (!m.used) {
                into = &m;
                break;
            }
            if (!into || m.age > into->age) into = &m;
        }
        *into = imp;
        slot.s = s;
        for (const Impulse& m : slot.imp) onBody += m.used ? 1 : 0;
        si = i;
        stacked = true;
    }
    if (si < 0) {
        for (int i = 0; i < kSlots && si < 0; ++i) {
            if (!g_slots[i].output.load(std::memory_order_acquire)) si = i;
        }
        if (si < 0) return notTaken("4 body slots busy");
        Slot& slot = g_slots[si];
        {
            std::lock_guard guard(slot.lock);
            slot.state = State::Running;
            slot.person = person;
            slot.count = joints;
            slot.rig = rig;
            slot.s = s;
            for (Impulse& m : slot.imp) m = Impulse{};
            slot.imp[0] = imp;
            slot.takeTick = GetTickCount64();
            slot.clock = ragdoll::Clock{};
            slot.checked = false;
            slot.jobs = slot.writes = slot.refused = 0;
            slot.lastJobTick = 0;
            slot.age = slot.mostCm = 0.0f;
            for (float& d : slot.mostDeg) d = 0.0f;
            slot.struck = slot.side = -1;
            slot.wrote = false;
            slot.tip = -1;
            for (int k = 0; k < 3; ++k) slot.writtenTip[k] = slot.earlierTip[k] = slot.gameTip[k] = NAN;
            slot.why[0] = '\0';
            slot.giveBack.store(false, std::memory_order_relaxed);
        }
        slot.output.store(output, std::memory_order_release);
        g_active.fetch_add(1, std::memory_order_relaxed);
        onBody = 1;
    }
    char slotWords[48];
    if (stacked) {
        std::snprintf(slotWords, sizeof(slotWords), "slot %d, stacked (%d on his body)", si + 1, onBody);
    } else {
        std::snprintf(slotWords, sizeof(slotWords), "slot %d", si + 1);
    }
    Log("%s: %llX %s by %s at %.0f cm (region %d-%d): %.0f cm/s, power %.2f, along (%.1f,%.1f,%.1f): amount %.2f "
        "(size %.1f): up to %.1f deg at the spine, %.1f at a shoulder: TAKEN %s (%s)",
        kName, who, KindName(kind), via, height, rig.first(), rig.last(), speed, power, way[0], way[1], way[2],
        amount, size, std::fmin(s.torso * amount, s.torsoMost), std::fmin(s.shoulder * amount, s.shoulderMost),
        slotWords, s.mode == Mode::On ? "on: written" : "probe: nothing written");
}

}  // namespace

// --- The game's thread -----------------------------------------------------------------------------

void Install(uintptr_t) { g_installed.store(true, std::memory_order_release); }

void Remove() {
    for (int i = 0; i < kSlots; ++i) {
        g_slots[i].giveBack.store(true, std::memory_order_relaxed);
        Free(i);
    }
    g_installed.store(false, std::memory_order_release);
}

void NoteBlow(const dismember::Blow& b, int rank) {
    if (b.animal || b.horse) return;  // stage 3: animals' rigs share no names with Jin's
    if (b.ally || b.kageKubi) return;
    Take(b.jin, b.target, b.thrust ? Kind::Thrust : Kind::Slice, b.at, b.move, b.blade, b.power, b.height, b.killed,
         b.archetype, rank, b.via ? b.via : "a real hit");
}

void NotePunch(uintptr_t jin, uintptr_t person, const float atCm[3], const float fistCmS[3], float height,
               bool killed, const char* archetype, int rank) {
    const float none[3] = {0.0f, 0.0f, 0.0f};
    Take(jin, person, Kind::Punch, atCm, fistCmS, none, 1.0f, height, killed, archetype, rank, "a punch");
}

void Step(uintptr_t jin) {
    if (!g_installed.load(std::memory_order_acquire)) return;
    static Mode last = Mode::Probe;
    const Settings settings = Current();
    const Mode mode = Enabled(settings) ? Effective(settings) : Mode::Off;
    if (mode != last) {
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
        float age = 0.0f, mostCm = 0.0f, mostDeg[kLinks];
        int struck = -1, side = -1, tip = -1;
        bool wrote = false;
        float written[3], earlier[3], game[3];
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
            mostCm = s.mostCm;
            std::memcpy(mostDeg, s.mostDeg, sizeof(mostDeg));
            struck = s.struck;
            side = s.side;
            wrote = s.wrote;
            s.wrote = false;
            std::memcpy(written, s.writtenTip, sizeof(written));
            std::memcpy(earlier, s.earlierTip, sizeof(earlier));
            std::memcpy(game, s.gameTip, sizeof(game));
            tip = s.tip >= 0 ? s.rig.first() + s.tip : -1;
        }
        const unsigned long long who = person;
        const float spineDeg = std::fmax(mostDeg[kLinkChest], std::fmax(mostDeg[kLinkMid], mostDeg[kLinkLow]));
        const float shoulderDeg = std::fmax(mostDeg[kLinkLeft], mostDeg[kLinkRight]);
        const auto stop = [&](const char* reason) {
            s.giveBack.store(true, std::memory_order_relaxed);
            if (jobs <= 1 && writes == 0) {
                Log("%s: %llX NOT taken: %s", kName, who, reason);
            } else {
                Log("%s: %llX stopped after %.2f s: %s (%u jobs, %u writes, most %.1f deg at the spine)", kName, who,
                    age, reason, jobs, writes, spineDeg);
            }
            Free(i);
        };
        if (state == State::Released) {
            stop(why[0] ? why : "given back");
            continue;
        }
        if (state == State::Over) {
            Log("%s: %llX over after %.2f s: struck at the %s%s%s: %u jobs, %u writes, most %.1f deg at the spine, "
                "%.1f at a shoulder (the body %.1f cm), %u refused writes",
                kName, who, age, LinkName(struck), side >= 0 ? ", pulled the " : "",
                side >= 0 ? LinkName(kLinkLeft + side) : "", jobs, writes, spineDeg, shoulderDeg, mostCm, refused);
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
        // Does the write show? His palette's arm tip (what is drawn) against the written one.
        if (wrote && tip >= 0 && !g_check.Known()) {
            float drawn[3];
            if (Read(output + static_cast<uintptr_t>(tip) * 0x40 + 0x30, drawn, sizeof(drawn))) {
                g_check.Add(std::fmin(Apart(drawn, written), Apart(drawn, earlier)), Apart(drawn, game),
                            Apart(written, game));
            }
            if (g_check.Known() && !g_checkSaid) {
                g_checkSaid = true;
                const bool sticks = g_check.Sticks();
                Log("%s: %llX the write %s (the arm's tip, joint %d: %.1f cm off the game's, %.1f written; %d of %d "
                    "checks)%s",
                    kName, who, sticks ? "STICKS" : "does NOT stick", tip, g_check.drawn(), g_check.written(),
                    g_check.matched(), g_check.checks(),
                    sticks ? "" : ": every body and head goes back to the game, and `on` acts as `probe` until the "
                                  "game restarts");
                if (!sticks) {
                    Demote();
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

void OnPoseJob(uintptr_t job, uintptr_t joints, uintptr_t output) {
    if (g_active.load(std::memory_order_relaxed) == 0 || !joints) return;
    for (Slot& s : g_slots) {
        const uintptr_t o = s.output.load(std::memory_order_acquire);
        if (o && o == output) {
            std::lock_guard guard(s.lock);
            if (s.output.load(std::memory_order_relaxed) == output) RunJob(s, job, joints);
        }
    }
}

}  // namespace tsv::hitreact::body
