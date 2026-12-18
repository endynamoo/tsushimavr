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
#include "game/RagdollDrive.h"  // Clock, the roles and their blocks by name
#include "game/RagdollGame.h"   // Owns
#include "game/RealHit.h"       // Finishing, FinishTarget, InGameMoveNow
#include "game/RigMapGame.h"    // HisNamesFor: his names while the heroine's model is worn
#include "game/WeaponTypes.h"   // IsShield

namespace tsv::hitreact::body {
namespace {

using bonegive::Impulse;
using bonegive::Kind;
using bonegive::Said;
using deathprobe::kJobCount;
using deathprobe::kPalette;
using deathprobe::kPaletteFirst;

constexpr const char* kName = "hit react body";
constexpr uintptr_t kDef = 0x28;
constexpr uintptr_t kSkeleton = 0x190;  // [def+0x190] -> [+0x18]: count +0x18, hashes +0x20
constexpr int kMostJoints = 1024;
constexpr int kSlots = 4;
constexpr float kStall = 0.25f;        // s of wall time with no job: the clock stands (a pause)
constexpr uint64_t kFirstJobMs = 100;  // no job of his this soon after the hit: not taken
constexpr float kHeadStart = 0.012f;   // s: his jobs run 27 times a second, so the first one shows it
constexpr uint64_t kPressMs = 120;     // no Press for this long: the blade is gone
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

// --- His bones by Jin's names (the game's thread only) ---------------------------------------------

struct RigAt {
    int32_t count = 0;
    uintptr_t hashes = 0;
};
bool RigOf(uintptr_t person, RigAt* out) {
    uintptr_t def = 0, skeleton = 0, rig = 0;
    return ReadValue(person + kDef, &def) && ReadValue(def + kSkeleton, &skeleton) &&
           ReadValue(skeleton + 0x18, &rig) && ReadValue(rig + 0x18, &out->count) && out->count > 0 &&
           out->count <= kMostJoints && ReadValue(rig + 0x20, &out->hashes) && out->hashes >= 0x10000;
}

uintptr_t g_jin = 0;
bool g_jinKnown = false;
uint64_t g_jinAll[kJinJoints] = {};        // Jin's hashes in his rig's order
uint64_t g_jinRole[ragdoll::kRoles] = {};  // and at the roles' joints

void LearnJin(uintptr_t jin) {
    if (!jin || jin == g_jin) return;
    g_jin = jin;
    g_jinKnown = false;
    RigAt rig;
    const bool read = RigOf(jin, &rig);
    if (read && rigmap::HisNamesFor(&rig.count, &rig.hashes)) {
        Log("%s: the player wears the heroine's rig: the hero's own names (read earlier) used", kName);
    }
    if (!read || rig.count != kJinJoints || !Read(rig.hashes, g_jinAll, sizeof(g_jinAll))) {
        Log("%s: the samurai's rig NOT read (%d joints): no enemy's bones can be named", kName, rig.count);
        return;
    }
    g_jinKnown = true;
    for (int r = 0; r < ragdoll::kRoles; ++r) {
        g_jinRole[r] = g_jinAll[ragdoll::kJinRig.role[r]];
        g_jinKnown = g_jinKnown && g_jinRole[r] != 0;
    }
    Log("%s: the samurai's 17 bones by name: %s", kName, g_jinKnown ? "read" : "NOT all read");
}

// A rig's bones: the roles' joints, who owns each joint (by the blocks of Jin's names; `named` false:
// by their order and their places, at the first pose), and the joints that no name of his places.
struct Bones {
    uintptr_t hashes = 0;
    int32_t count = 0;
    bool ok = false;
    bool named = false;
    ragdoll::RigMap rig{};
    int8_t owner[kMostJoints] = {};
    uint8_t stray[kMostJoints] = {};
};
Bones g_bones[12];
int g_bonesNext = 0;

const Bones* BonesOf(uintptr_t person) {
    RigAt at;
    if (!RigOf(person, &at)) return nullptr;
    for (const Bones& b : g_bones) {
        if (b.hashes == at.hashes && b.count == at.count) return &b;
    }
    static uint64_t his[kMostJoints];
    if (!Read(at.hashes, his, static_cast<size_t>(at.count) * 8)) return nullptr;
    Bones& b = g_bones[g_bonesNext];
    g_bonesNext = (g_bonesNext + 1) % static_cast<int>(std::size(g_bones));
    b = Bones{};
    b.hashes = at.hashes;
    b.count = at.count;
    const uint32_t count = static_cast<uint32_t>(at.count);
    b.ok = ragdoll::MapByHash(his, count, g_jinRole, "by name", &b.rig);
    for (int r = 0; r < ragdoll::kRoles; ++r) b.ok = b.ok && b.rig.role[r] > 0;
    if (!b.ok) {
        char missing[200] = "";
        size_t used = 0;
        for (int r = 0; r < ragdoll::kRoles; ++r) {
            if (b.rig.role[r] > 0 || used + 24 >= sizeof(missing)) continue;
            used += static_cast<size_t>(std::snprintf(missing + used, sizeof(missing) - used, "%s%s", used ? ", " : "",
                                                      ragdoll::kRoleNames[r]));
        }
        Log("%s: the %d-joint rig: NOT a body this can move: no joint of his is named as the samurai's %s", kName,
            at.count, missing);
        return &b;
    }
    const ragdoll::Blocks blocks =
        ragdoll::BlocksByName(his, count, b.rig, g_jinAll, kJinJoints, ragdoll::kJinRig, ragdoll::kJinRoleLast);
    static int32_t parents[ragdoll::kMostRigJoints];
    b.named = ragdoll::TreeFromBlocks(blocks, b.rig, count, parents) &&
              ragdoll::Owners(parents, count, b.rig, b.owner);
    const std::vector<int16_t> jins = ragdoll::JinIndexOf(his, count, g_jinAll, kJinJoints);
    int strays = 0;
    for (uint32_t j = 0; j < count; ++j) {
        b.stray[j] = jins[j] < 0 || blocks.rootLevel[j] ? 1 : 0;
        strays += b.stray[j];
    }
    Log("%s: the %d-joint rig: 17 bones by name (chest %d, head %d, hands %d and %d, feet %d and %d), his other joints "
        "by %s; %d joints of his own",
        kName, at.count, b.rig.role[ragdoll::kChest], b.rig.role[ragdoll::kHead], b.rig.role[ragdoll::kHandL],
        b.rig.role[ragdoll::kHandR], b.rig.role[ragdoll::kFootL], b.rig.role[ragdoll::kFootR],
        b.named ? "the blocks of the samurai's names" : "their order and places (the blocks do not fit)", strays);
    return &b;
}

// The joints his things hang on now (a sword, a shield), and his shield.
constexpr int kMostCarried = 6;
struct Carried {
    int joint[kMostCarried] = {};
    int count = 0;
    uintptr_t shield = 0;
    int shieldJoint = -1;
};
Carried CarriedOf(uintptr_t person) {
    Carried c;
    uintptr_t holder = 0, items = 0;
    int32_t count = 0;
    if (!ReadValue(person + deathprobe::kHolder, &holder) || !ReadValue(holder + deathprobe::kItems, &items) ||
        !ReadValue(holder + deathprobe::kItemCount, &count) || count <= 0 || count > 64) {
        return c;
    }
    for (int32_t i = 0; i < count && c.count < kMostCarried; ++i) {
        uintptr_t thing = 0, parent = 0, def = 0;
        int32_t joint = -1, type = 0;
        if (!ReadValue(items + static_cast<uintptr_t>(i) * 8, &thing) || !ReadValue(thing + 0x38, &parent) ||
            parent != person || !ReadValue(thing + 0xF0, &joint) || joint <= 0 || joint >= kMostJoints ||
            !ReadValue(thing + 0x28, &def) || !ReadValue(def + 0x330, &type)) {
            continue;
        }
        const bool shield = weapontypes::IsShield(type);
        if (!shield && !weapontypes::Guards(type)) continue;
        c.joint[c.count++] = joint;
        if (shield) {
            c.shield = thing;
            c.shieldJoint = joint;
        }
    }
    return c;
}

// --- The slots -------------------------------------------------------------------------------------

enum class State : uint8_t { Free, Running, Over, Released };

struct alignas(64) Slot {
    std::atomic<uintptr_t> output{0};  // his job's output (palette + 0x40), 0 free
    std::atomic<bool> giveBack{false};
    std::mutex lock;  // all below
    State state = State::Free;
    uintptr_t person = 0;
    Bones bones;
    Carried carried;
    Settings s;
    Impulse imp[bonegive::kMostImpulses + 1];  // the blows, then the blade that rests on him (Press)
    uint64_t pressTick = 0;                   // when that was last asked
    uint64_t takeTick = 0;
    // The hook's own.
    ragdoll::Clock clock;
    bool checked = false;
    float game[kMostJoints * 16] = {};
    float buf[kMostJoints * 16] = {};
    // Published to the camera.
    uint32_t jobs = 0, writes = 0, refused = 0;
    uint64_t lastJobTick = 0;
    float age = 0.0f;
    Said said;
    float mostCm = 0.0f, shieldCm = 0.0f;
    double seconds = 0.0;
    int struck = -1;  // the first impulse's, once aimed
    bonegive::Zone zone = bonegive::Zone::Chest;
    int sockets = 0;
    int tip = -1;  // the joint that moved the most at the first write: the write check's
    bool wrote = false;
    float writtenTip[3] = {}, earlierTip[3] = {}, gameTip[3] = {};
    float writtenShield[3] = {}, gameShield[3] = {};
    char why[160] = "";
};
Slot g_slots[kSlots];
std::atomic<int> g_active{0};

WriteCheck g_check;  // the camera's
bool g_checkSaid = false;
bool g_shieldSaid = false;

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

const char* RoleName(int r) { return r >= 0 && r < ragdoll::kRoles ? ragdoll::kRoleNames[r] : "none"; }

float Apart(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

// --- The hook's side -------------------------------------------------------------------------------

void RunJob(Slot& s, uintptr_t job, uintptr_t joints) {
    if (s.state != State::Running) return;
    const double began = Seconds();
    ++s.jobs;
    s.lastJobTick = GetTickCount64();
    uint64_t countField = 0;
    float world[16];
    if (!ReadValue(job + kJobCount, &countField) || !Read(job, world, sizeof(world))) {
        return GiveBack(s, "his job could not be read");
    }
    Bones& b = s.bones;
    if (static_cast<int32_t>(countField) != b.count) return GiveBack(s, "his job's joint count is not his rig's");
    const uint32_t n = static_cast<uint32_t>(b.count);
    const size_t bytes = static_cast<size_t>(n) * 64;
    if (!Read(joints, s.game, bytes)) return GiveBack(s, "his pose could not be read");
    ragdoll::Vec3 pose[ragdoll::kRoles];
    for (int r = 0; r < ragdoll::kRoles; ++r) pose[r] = bonegive::PlaceOf(s.game, b.rig.role[r]);
    if (!s.checked) {
        s.checked = true;
        int bad = -1;
        float cm = 0.0f;
        if (!bonegive::CheckPose(pose, &bad, &cm)) {
            std::snprintf(s.why, sizeof(s.why), "his bones are not where a body's are (his %s: %.0f cm)", RoleName(bad),
                          cm);
            s.state = State::Released;
            return;
        }
        if (b.named) ragdoll::ReownImplausible(s.game, n, b.rig, nullptr, b.owner);
        else bonegive::OwnersByPlace(s.game, n, b.rig, b.owner);
        s.sockets = bonegive::OwnSockets(s.game, n, b.rig, b.stray, s.carried.joint, s.carried.count, b.owner);
    }
    const float dt = s.clock.Next(Seconds(), blockhit::GameTimeScale(), kStall);
    const float upWorld[3] = {0.0f, 0.0f, 1.0f};
    float up[3];
    if (!WorldToModel(world, upWorld, up, false) || !headfollow::Normalize(up)) {
        return GiveBack(s, "his place could not be read");
    }
    const ragdoll::Vec3 upV = ragdoll::V3(up[0], up[1], up[2]);
    bool running = false;
    float oldest = 0.0f;
    for (Impulse& m : s.imp) {
        if (!m.used) continue;
        const bool rests = &m == &s.imp[bonegive::kMostImpulses];
        if (rests) {
            m.held = bonegive::HeldStep(m.held, GetTickCount64() - s.pressTick <= kPressMs, dt);
            m.aimed = false;  // the blade moves on him: aimed afresh each job
            if (!(m.held > 0.0f) && GetTickCount64() - s.pressTick > kPressMs) {
                m.used = false;
                continue;
            }
        }
        if (!m.aimed) {
            float at[3], way[3];
            if (!WorldToModel(world, m.atWorld, at) || !WorldToModel(world, m.wayWorld, way, false) ||
                !headfollow::Normalize(way)) {
                m.used = false;
                continue;
            }
            bonegive::Aim(&m, pose, ragdoll::V3(at[0], at[1], at[2]), ragdoll::V3(way[0], way[1], way[2]), upV);
            m.age = rests ? m.age + dt : kHeadStart;
            if (s.struck < 0) {
                s.struck = m.struck;
                s.zone = m.zone;
            }
        } else {
            m.age += dt;
        }
        if (bonegive::Over(m, s.s)) {
            m.used = false;
            continue;
        }
        running = true;
        oldest = std::fmax(oldest, m.age);
    }
    if (!running) {
        s.state = State::Over;  // nothing written this job: the game's own pose
        return;
    }
    s.age = oldest;
    bonegive::Move moves[ragdoll::kRoles];
    if (!bonegive::MovesOf(s.imp, bonegive::kMostImpulses + 1, s.s, pose, upV, moves, &s.said)) return;
    std::memcpy(s.buf, s.game, bytes);
    float most = 0.0f;
    int which = -1;
    if (!bonegive::Apply(s.buf, n, b.owner, moves, &most, &which)) {
        ++s.refused;
        return;
    }
    s.mostCm = std::fmax(s.mostCm, most);
    const auto placeOf = [&](const float* from, int j) { return from + static_cast<size_t>(j) * 16 + 12; };
    const int sj = s.carried.shieldJoint;
    const bool shield = sj > 0 && sj < b.count;
    if (shield) s.shieldCm = std::fmax(s.shieldCm, Apart(placeOf(s.buf, sj), placeOf(s.game, sj)));
    if (s.s.mode == Mode::On && !Demoted() && !s.giveBack.load(std::memory_order_relaxed)) {
        if (!Write(joints, s.buf, bytes)) return GiveBack(s, "his pose could not be written");
        ++s.writes;
        if (s.tip < 0 && most >= WriteCheck::kMinOffCm) s.tip = which;
        if (s.tip >= 0) {
            s.wrote = true;
            std::memcpy(s.earlierTip, s.writtenTip, sizeof(s.earlierTip));
            deathprobe::ModelToWorld(world, placeOf(s.buf, s.tip), s.writtenTip);
            deathprobe::ModelToWorld(world, placeOf(s.game, s.tip), s.gameTip);
        }
        if (shield) {
            deathprobe::ModelToWorld(world, placeOf(s.buf, sj), s.writtenShield);
            deathprobe::ModelToWorld(world, placeOf(s.game, sj), s.gameShield);
        }
    }
    s.seconds += Seconds() - began;
}

// Into his slot (stacked), or a free one. `rests`: the blade that rests on him, one a body. Returns the slot, -1
// when all are busy; `onBody` how many pushes are on him.
int Put(uintptr_t person, uintptr_t output, const Bones& bones, const Settings& s, Impulse imp, bool rests,
        int* onBody) {
    imp.held = rests ? 0.0f : -1.0f;
    int si = -1;
    *onBody = 1;
    for (int i = 0; i < kSlots && si < 0; ++i) {
        Slot& slot = g_slots[i];
        if (slot.output.load(std::memory_order_acquire) != output) continue;
        std::lock_guard guard(slot.lock);
        if (slot.state == State::Over) slot.state = State::Running;
        if (slot.state != State::Running) continue;
        Impulse* into = nullptr;
        for (int k = 0; k < bonegive::kMostImpulses; ++k) {
            Impulse& m = slot.imp[k];
            if (!m.used) {
                into = &m;
                break;
            }
            if (!into || m.age > into->age) into = &m;
        }
        if (rests) {
            into = &slot.imp[bonegive::kMostImpulses];
            imp.held = into->used ? into->held : 0.0f;
            imp.age = into->used ? into->age : 0.0f;
            slot.pressTick = GetTickCount64();
        }
        *into = imp;
        slot.s = s;
        *onBody = 0;
        for (const Impulse& m : slot.imp) *onBody += m.used ? 1 : 0;
        si = i;
    }
    if (si < 0) {
        for (int i = 0; i < kSlots && si < 0; ++i) {
            if (!g_slots[i].output.load(std::memory_order_acquire)) si = i;
        }
        if (si < 0) return -1;
        Slot& slot = g_slots[si];
        const Carried carried = CarriedOf(person);
        {
            std::lock_guard guard(slot.lock);
            slot.state = State::Running;
            slot.person = person;
            slot.bones = bones;
            slot.carried = carried;
            slot.s = s;
            for (Impulse& m : slot.imp) m = Impulse{};
            slot.imp[rests ? bonegive::kMostImpulses : 0] = imp;
            slot.pressTick = rests ? GetTickCount64() : 0;
            slot.takeTick = GetTickCount64();
            slot.clock = ragdoll::Clock{};
            slot.checked = false;
            slot.jobs = slot.writes = slot.refused = 0;
            slot.lastJobTick = 0;
            slot.age = slot.mostCm = slot.shieldCm = 0.0f;
            slot.said = Said{};
            slot.seconds = 0.0;
            slot.struck = slot.tip = -1;
            slot.sockets = 0;
            slot.wrote = false;
            for (int k = 0; k < 3; ++k) {
                slot.writtenTip[k] = slot.earlierTip[k] = slot.gameTip[k] = NAN;
                slot.writtenShield[k] = slot.gameShield[k] = NAN;
            }
            slot.why[0] = '\0';
            slot.giveBack.store(false, std::memory_order_relaxed);
        }
        slot.output.store(output, std::memory_order_release);
        g_active.fetch_add(1, std::memory_order_relaxed);
    }
    return si;
}

// A blow on him: taken into a slot (or stacked on his) and logged.
bool Take(uintptr_t jin, uintptr_t person, Kind kind, const float atCm[3], const float move[3], const float blade[3],
          float power, float height, bool killed, const char* archetype, int rank, const char* via) {
    if (!g_installed.load(std::memory_order_acquire) || !person || person == jin) return false;
    Settings s = Current();
    s.mode = Effective(s);
    if (s.mode == Mode::Off || !(s.push > 0.0f)) return false;
    const unsigned long long who = person;
    const float speed = std::sqrt(move[0] * move[0] + move[1] * move[1] + move[2] * move[2]);
    const auto notTaken = [&](const char* why) {
        Log("%s: %llX NOT taken: %s (%s, %s at %.0f cm/s, %.0f cm)", kName, who, why, via, bonegive::KindName(kind),
            speed, height);
        return false;
    };
    if (killed) return notTaken("the blow killed him");
    const float weight = SizeFor(archetype, rank, s.brute);
    const float cm = bonegive::PushOf(s, speed, power, weight, kind == Kind::Guard);
    if (!(cm > 0.0f)) return notTaken("a tap (under the floor)");
    uintptr_t palette = 0;
    if (!ReadValue(person + kPalette, &palette) || palette < 0x10000) return notTaken("his pose cannot be found");
    const uintptr_t output = palette + kPaletteFirst;
    if (ragdoll::Owns(output)) return notTaken("the ragdoll owns him");
    const uintptr_t finishing = realhit::FinishTarget();
    if (realhit::Finishing() && (finishing == 0 || finishing == person)) return notTaken("a finisher holds him");
    if (realhit::InGameMoveNow(person)) return notTaken("he is in a pair");
    LearnJin(jin);
    if (!g_jinKnown) return notTaken("the samurai's rig is not read");
    const Bones* bones = BonesOf(person);
    if (!bones) return notTaken("his rig cannot be read");
    if (!bones->ok) return notTaken("his rig has not the 17 bones by name");
    float way[3];
    if (!bonegive::WayOf(kind, move, blade, way)) return notTaken("the blow's way is not known");
    Impulse imp;
    imp.used = true;
    imp.kind = kind;
    imp.cm = cm;
    std::memcpy(imp.atWorld, atCm, sizeof(imp.atWorld));
    std::memcpy(imp.wayWorld, way, sizeof(imp.wayWorld));
    int onBody = 1;
    const int si = Put(person, output, *bones, s, imp, false, &onBody);
    if (si < 0) return notTaken("4 body slots busy");
    Log("%s: %llX (%s) %s by %s at %.0f cm: %.0f cm/s, power %.2f, weight x%.1f, along (%.1f,%.1f,%.1f): pushed %.1f cm, "
        "back in %.2f s: TAKEN slot %d, %d on his body (%s)",
        kName, who, archetype ? archetype : "unknown", bonegive::KindName(kind), via, height, speed, power, weight, way[0],
        way[1], way[2], cm, s.back, si + 1, onBody, s.mode == Mode::On ? "on: written" : "probe: nothing written");
    return true;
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

bool NoteBlow(const dismember::Blow& b, int rank) {
    if (b.animal || b.horse) return false;  // their rigs share no names with Jin's
    if (b.ally || b.kageKubi) return false;
    return Take(b.jin, b.target, b.thrust ? Kind::Thrust : Kind::Slice, b.at, b.move, b.blade, b.power, b.height,
                b.killed, b.archetype, rank, b.via ? b.via : "a real hit");
}

bool NotePunch(uintptr_t jin, uintptr_t person, const float atCm[3], const float cmS[3], float height, bool killed,
               const char* archetype, int rank, const char* via) {
    const float none[3] = {0.0f, 0.0f, 0.0f};
    return Take(jin, person, Kind::Punch, atCm, cmS, none, 1.0f, height, killed, archetype, rank, via);
}

bool NoteGuarded(uintptr_t jin, uintptr_t person, const float atCm[3], const float cmS[3], float power,
                 const char* archetype, int rank, bool shield) {
    const float none[3] = {0.0f, 0.0f, 0.0f};
    float feet[3] = {};
    const float height = ReadValue(person + deathprobe::kPlace, &feet) ? atCm[2] - feet[2] : NAN;
    return Take(jin, person, Kind::Guard, atCm, cmS, none, power, height, false, archetype, rank,
                shield ? "his shield stopped it" : "his weapon stopped it");
}

bool RolesOf(uintptr_t jin, uintptr_t person, int joints[ragdoll::kRoles]) {
    LearnJin(jin);
    const Bones* bones = g_jinKnown && person ? BonesOf(person) : nullptr;
    if (!bones || !bones->ok) return false;
    for (int r = 0; r < ragdoll::kRoles; ++r) joints[r] = bones->rig.role[r];
    return true;
}

bool Press(uintptr_t jin, uintptr_t person, const float at[3], const float way[3], float cm, const char* archetype,
           int rank) {
    if (!g_installed.load(std::memory_order_acquire) || !person || person == jin) return false;
    Settings s = Current();
    s.mode = Effective(s);
    cm /= SizeFor(archetype, rank, s.brute);
    if (s.mode == Mode::Off || !(cm > 0.2f)) return false;
    uintptr_t palette = 0;
    if (!ReadValue(person + kPalette, &palette) || palette < 0x10000) return false;
    const uintptr_t output = palette + kPaletteFirst, finishing = realhit::FinishTarget();
    if (ragdoll::Owns(output) || (realhit::Finishing() && (finishing == 0 || finishing == person)) ||
        realhit::InGameMoveNow(person)) {
        return false;
    }
    LearnJin(jin);
    const Bones* bones = g_jinKnown ? BonesOf(person) : nullptr;
    if (!bones || !bones->ok) return false;
    Impulse imp;
    imp.used = true;
    imp.kind = Kind::Punch;
    imp.cm = (std::min)(cm, s.pushMost);
    std::memcpy(imp.atWorld, at, sizeof(imp.atWorld));
    std::memcpy(imp.wayWorld, way, sizeof(imp.wayWorld));
    int onBody = 0;
    return Put(person, output, *bones, s, imp, true, &onBody) >= 0;
}

void Step(uintptr_t jin) {
    if (!g_installed.load(std::memory_order_acquire)) return;
    static Mode last = Mode::Probe;
    const Settings settings = Current();
    const Mode mode = settings.push > 0.0f ? Effective(settings) : Mode::Off;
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
        // A copy of what the hook publishes, without the big arrays.
        State state;
        char why[160];
        uintptr_t person = 0, shield = 0;
        uint32_t jobs = 0, writes = 0, refused = 0;
        uint64_t take = 0, lastJob = 0;
        float age = 0.0f, mostCm = 0.0f, shieldCm = 0.0f;
        double seconds = 0.0;
        Said said;
        int struck = -1, tip = -1, sockets = 0, shieldJoint = -1;
        bonegive::Zone zone;
        bool wrote = false;
        float written[3], earlier[3], game[3], writtenShield[3], gameShield[3];
        {
            std::lock_guard guard(s.lock);
            state = s.state;
            std::memcpy(why, s.why, sizeof(why));
            person = s.person;
            shield = s.carried.shield;
            shieldJoint = s.carried.shieldJoint;
            jobs = s.jobs;
            writes = s.writes;
            refused = s.refused;
            take = s.takeTick;
            lastJob = s.lastJobTick;
            age = s.age;
            mostCm = s.mostCm;
            shieldCm = s.shieldCm;
            seconds = s.seconds;
            said = s.said;
            struck = s.struck;
            zone = s.zone;
            sockets = s.sockets;
            wrote = s.wrote;
            s.wrote = false;
            std::memcpy(written, s.writtenTip, sizeof(written));
            std::memcpy(earlier, s.earlierTip, sizeof(earlier));
            std::memcpy(game, s.gameTip, sizeof(game));
            std::memcpy(writtenShield, s.writtenShield, sizeof(writtenShield));
            std::memcpy(gameShield, s.gameShield, sizeof(gameShield));
            tip = s.tip;
        }
        const unsigned long long who = person;
        const auto stop = [&](const char* reason) {
            s.giveBack.store(true, std::memory_order_relaxed);
            if (jobs <= 1 && writes == 0) {
                Log("%s: %llX NOT taken: %s", kName, who, reason);
            } else {
                Log("%s: %llX stopped after %.2f s: %s (%u jobs, %u writes, most %.1f cm)", kName, who, age, reason,
                    jobs, writes, mostCm);
            }
            Free(i);
        };
        if (state == State::Released) {
            stop(why[0] ? why : "given back");
            continue;
        }
        if (state == State::Over) {
            char turned[160] = "";
            size_t used = 0;
            for (int r = 0; r < ragdoll::kRoles; ++r) {
                if (said.deg[r] < 0.5f || used + 32 >= sizeof(turned)) continue;
                used += static_cast<size_t>(std::snprintf(turned + used, sizeof(turned) - used, "%s%s %.0f",
                                                          used ? ", " : "", RoleName(r), said.deg[r]));
            }
            Log("%s: %llX over after %.2f s: struck on the %s (his %s): turned (deg) %s; hand pushed %.1f cm, hips down %.1f; most %.1f "
                "cm, his shield %.1f; %u jobs, %u writes, %u refused, %.0f us a job; %d sockets with his hands or body",
                kName, who, age, bonegive::ZoneName(zone), RoleName(struck), turned[0] ? turned : "nothing", said.reach, said.drop,
                mostCm, shieldCm, jobs, writes, refused, jobs ? seconds * 1e6 / jobs : 0.0, sockets);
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
        if (realhit::InGameMoveNow(person)) {
            stop("a finisher or a pair has him");
            continue;
        }
        uintptr_t palette = 0;
        if (!ReadValue(person + kPalette, &palette) || palette + kPaletteFirst != output) {
            stop("his palette is gone or moved");
            continue;
        }
        // Does his shield go with the arm? Where the game draws it against its joint, written and not.
        if (wrote && shield && !g_shieldSaid && Apart(writtenShield, gameShield) >= 3.0f) {
            float place[3];
            if (Read(shield + 0x180, place, sizeof(place))) {
                g_shieldSaid = true;
                Log("%s: %llX his shield hangs on joint %d, pushed %.1f cm: the shield is %.1f cm from the pushed joint "
                    "and %.1f from the game's: it %s",
                    kName, who, shieldJoint, Apart(writtenShield, gameShield), Apart(place, writtenShield),
                    Apart(place, gameShield),
                    Apart(place, writtenShield) < Apart(place, gameShield) ? "goes with the arm" : "does NOT go with it");
            }
        }
        // Does the write show? His palette's joint (what is drawn) against the written one.
        if (wrote && tip >= 0 && !g_check.Known()) {
            float drawn[3];
            if (Read(output + static_cast<uintptr_t>(tip) * 0x40 + 0x30, drawn, sizeof(drawn))) {
                g_check.Add(std::fmin(Apart(drawn, written), Apart(drawn, earlier)), Apart(drawn, game),
                            Apart(written, game));
            }
            if (g_check.Known() && !g_checkSaid) {
                g_checkSaid = true;
                const bool sticks = g_check.Sticks();
                Log("%s: %llX the write %s (joint %d: %.1f cm off the game's, %.1f written; %d of %d checks)%s", kName,
                    who, sticks ? "STICKS" : "does NOT stick", tip, g_check.drawn(), g_check.written(),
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
