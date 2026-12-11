#include "game/DecapGame.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/BlockHit.h"     // GameTimeScale
#include "game/DeathProbe.h"   // the job's and the person's offsets
#include "game/Dismember.h"    // kHeadJoint
#include "game/GashGame.h"     // NeckSpots
#include "game/GroundRay.h"    // CastSolid
#include "game/RagdollDrive.h" // Clock

// The flying head (Decap.h has the rules; docs/DECAPITATION.md the research).
namespace tsv::decap {
namespace {

using deathprobe::kJobCount;
using deathprobe::kPalette;
using deathprobe::kPaletteFirst;
using deathprobe::kPlace;

constexpr uintptr_t kDef = 0x28;
constexpr uintptr_t kSkeleton = 0x190;  // [def+0x190] -> [+0x18]: count +0x18, hashes +0x20
constexpr int kMostRigJoints = 1024;
constexpr int kJinJoints = 655;
constexpr int kJinLastHead = 493;       // Jin's last head joint (HitReact.h kJinLastHead)
constexpr int kSlots = 8;
constexpr float kStall = 0.25f;         // s of wall time with no job: the clock stands (a pause)
constexpr uint64_t kFirstJobMs = 150;   // no job of his this soon after the cut: not flown
constexpr float kRayAbove = 80.0f;      // cm above the cut, down to kRayBelow under his feet
constexpr float kRayBelow = 300.0f;
constexpr float kGroundBelowFeet = 150.0f, kGroundAboveFeet = 100.0f;  // a ray's ground outside: his feet's
constexpr int kMostHides = 16;
constexpr int kMostBleeds = 8;

uintptr_t g_base = 0;
std::atomic<bool> g_installed{false};
// A write that did not show in his palette: no more flights until the game restarts.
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

bool RigOf(uintptr_t person, int32_t* count, uintptr_t* hashes) {
    uintptr_t def = 0, skeleton = 0, rig = 0;
    return ReadValue(person + kDef, &def) && ReadValue(def + kSkeleton, &skeleton) &&
           ReadValue(skeleton + 0x18, &rig) && ReadValue(rig + 0x18, count) && *count > 0 &&
           *count <= kMostRigJoints && ReadValue(rig + 0x20, hashes) && *hashes >= 0x10000;
}

// His world joint (the palette: joint i is entry i + 1).
bool JointWorld(uintptr_t person, int joint, float out[3]) {
    uintptr_t palette = 0;
    return joint >= 0 && ReadValue(person + kPalette, &palette) &&
           Read(palette + static_cast<uintptr_t>(joint + 1) * 0x40 + 0x30, out, 12) &&
           std::isfinite(out[0] + out[1] + out[2]);
}

// Jin's last head joint's name (his joint 493), the end of the head block on any rig.
uintptr_t g_jin = 0;
uint64_t g_lastHash = 0;
void LearnJin(uintptr_t jin) {
    if (!jin || (jin == g_jin && g_lastHash)) return;
    g_jin = jin;
    g_lastHash = 0;
    int32_t count = 0;
    uintptr_t hashes = 0;
    if (RigOf(jin, &count, &hashes) && count == kJinJoints) {
        ReadValue(hashes + static_cast<uintptr_t>(kJinLastHead) * 8, &g_lastHash);
    }
    Log("%s: Jin's last head joint by name: %016llX (%d joints)%s", kName,
        static_cast<unsigned long long>(g_lastHash), count, g_lastHash ? "" : ": NOT read, no head can fly");
}

int IndexOf(uintptr_t hashes, int32_t count, uint64_t h) {
    static uint64_t all[kMostRigJoints];
    if (!h || count <= 0 || count > kMostRigJoints || !Read(hashes, all, static_cast<size_t>(count) * 8)) return -1;
    for (int i = 0; i < count; ++i) {
        if (all[i] == h) return i;
    }
    return -1;
}

// --- The slots ------------------------------------------------------------------------------------

enum class State : uint8_t { Free, Flying, Released };

struct alignas(64) Slot {
    std::atomic<uintptr_t> output{0};   // his job's output (palette + 0x40), 0 free
    std::atomic<bool> giveBack{false};  // the camera says: stop writing
    std::mutex lock;                    // all below
    // Set when taken (the camera).
    State state = State::Free;
    uintptr_t person = 0;
    int32_t count = 0;
    Block block;
    Flight flight;
    float launchAt[3] = {};
    uint64_t takeTick = 0;
    // The hook's own.
    ragdoll::Clock clock;
    bool started = false;
    float shift[3] = {};  // the skull's place at the first job less the planned start
    float age = 0.0f;
    int headJoints = 0;
    uint8_t head[kMostBlock] = {};
    Rigid rigid[kMostBlock];
    float buf[kMostBlock * 16] = {};
    // Published to the camera.
    uint32_t jobs = 0, writes = 0, refused = 0;
    uint64_t lastJobTick = 0;
    bool wrote = false;
    float writtenSkull[3] = {}, earlierSkull[3] = {}, gameSkull[3] = {};
    char why[160] = "";
    // The camera's own.
    bool landSaid = false, restSaid = false;
};
Slot g_slots[kSlots];
std::atomic<int> g_active{0};

StickCheck g_check;  // the camera's
bool g_checkSaid = false;

struct Hide {
    uintptr_t person = 0;
    char why[160] = "";
};
Hide g_hides[kMostHides];  // the camera's
int g_hideCount = 0;

struct Bleeding {
    uintptr_t person = 0;
    int joint = -1;  // the stump's joint
    uint64_t start = 0;
    int next = 1, pulses = 0, placed = 0;
    char last[96] = "";
};
Bleeding g_bleeds[kMostBleeds];  // the camera's

void QueueHide(uintptr_t person, const char* why) {
    if (!person) return;
    for (int i = 0; i < g_hideCount; ++i) {
        if (g_hides[i].person == person) return;
    }
    if (g_hideCount >= kMostHides) {
        Log("%s: %llX: the hide queue is full: his head stays on his neck (%s)", kName,
            static_cast<unsigned long long>(person), why);
        return;
    }
    Hide& h = g_hides[g_hideCount++];
    h.person = person;
    std::snprintf(h.why, sizeof(h.why), "%s", why);
}

void Free(int i) {
    Slot& s = g_slots[i];
    std::lock_guard guard(s.lock);
    if (s.output.exchange(0, std::memory_order_acq_rel)) g_active.fetch_sub(1, std::memory_order_relaxed);
    s.state = State::Free;
    s.person = 0;
}

// Still the man we took: his palette where it was.
bool StillThere(uintptr_t person, uintptr_t output) {
    uintptr_t palette = 0;
    return ReadValue(person + kPalette, &palette) && palette + kPaletteFirst == output;
}

void GiveBack(Slot& s, const char* why) {
    s.state = State::Released;
    std::snprintf(s.why, sizeof(s.why), "%s", why);
}

// --- The hook's side ------------------------------------------------------------------------------

void RunJob(Slot& s, uintptr_t job, uintptr_t joints) {
    if (s.state != State::Flying) return;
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
    const int n = s.block.size();
    const int skull = s.block.skull - s.block.first;
    const uintptr_t at = joints + static_cast<uintptr_t>(s.block.first) * 0x40;
    if (n <= 0 || n > kMostBlock || !Read(at, s.buf, static_cast<size_t>(n) * 64)) {
        GiveBack(s, "his head block could not be read");
        return;
    }
    float gameSkull[3];
    ModelToWorld(world, s.buf + static_cast<size_t>(skull) * 16 + 12, gameSkull);
    if (!s.started) {
        // The head as it was at the cut, in the world: each joint's rows and its place from the
        // skull's. From here on the body may fall as it will; the head is the flight's.
        s.headJoints = MarkHead(s.buf, n, skull, s.head);
        if (s.headJoints < 0 || s.headJoints < static_cast<int>(kLeastHeadShare * static_cast<float>(n))) {
            std::snprintf(s.why, sizeof(s.why),
                          "the head block %d-%d is not a head (%d of %d joints within %.0f cm of his skull)",
                          s.block.first, s.block.last, s.headJoints, n, kNearSkullCm);
            s.state = State::Released;
            return;
        }
        for (int i = 0; i < n; ++i) {
            if (s.head[i]) ToRigid(world, s.buf + static_cast<size_t>(i) * 16, gameSkull, &s.rigid[i]);
        }
        for (int k = 0; k < 3; ++k) s.shift[k] = gameSkull[k] - s.launchAt[k];
        s.started = true;
        s.clock = ragdoll::Clock{};
        s.clock.Next(Seconds(), blockhit::GameTimeScale(), kStall);
    } else {
        s.age += s.clock.Next(Seconds(), blockhit::GameTimeScale(), kStall);
    }
    float pos[3], angle = 0.0f;
    At(s.flight, s.age, pos, &angle);
    for (int k = 0; k < 3; ++k) pos[k] += s.shift[k];
    for (int i = 0; i < n; ++i) {
        if (!s.head[i]) continue;  // not the head: the game's own, written back as read
        if (!FromRigid(world, s.rigid[i], pos, s.flight.axis, angle, s.buf + static_cast<size_t>(i) * 16)) {
            ++s.refused;
            return;  // nothing written this job
        }
    }
    if (s.giveBack.load(std::memory_order_relaxed)) return;
    if (!Write(at, s.buf, static_cast<size_t>(n) * 64)) {
        GiveBack(s, "his model pose could not be written");
        return;
    }
    ++s.writes;
    s.wrote = true;
    std::memcpy(s.earlierSkull, s.writtenSkull, sizeof(s.earlierSkull));
    std::memcpy(s.writtenSkull, pos, sizeof(pos));
    std::memcpy(s.gameSkull, gameSkull, sizeof(gameSkull));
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

bool CanFly(const Settings& s, char* why, size_t size) {
    const char* no = !g_installed.load(std::memory_order_acquire) ? "the flight's code is not in"
                     : s.fly != Fly::Puppet                       ? "`head_fly hide`"
                     : g_demoted.load(std::memory_order_relaxed)
                         ? "an earlier flight's write did not show (until the game restarts)"
                         : nullptr;
    if (no) std::snprintf(why, size, "%s", no);
    return no == nullptr;
}

bool Take(const Cut& cut, const Settings& s, uintptr_t ignore, char* text, size_t size) {
    const auto refuse = [&](const char* why) {
        std::snprintf(text, size, "%s", why);
        return false;
    };
    if (!CanFly(s, text, size)) return false;
    LearnJin(cut.jin);
    if (!g_lastHash) return refuse("Jin's last head joint is not read");
    int32_t count = 0;
    uintptr_t hashes = 0;
    if (!RigOf(cut.person, &count, &hashes)) return refuse("his rig cannot be read");
    const int skull = cut.skull >= 0 ? cut.skull : IndexOf(hashes, count, dismember::kHeadJoint);
    const int last = IndexOf(hashes, count, g_lastHash);
    const Block block = PickBlock(s.seam, cut.neck, skull, last);
    if (!block.ok()) {
        char why[160];
        std::snprintf(why, sizeof(why), "%s (neck %d, skull %d, last %d of %d joints)", BlockWhyName(block.why),
                      cut.neck, skull, last, count);
        return refuse(why);
    }
    uintptr_t palette = 0;
    if (!ReadValue(cut.person + kPalette, &palette) || palette < 0x10000) return refuse("his pose cannot be found");
    const uintptr_t output = palette + kPaletteFirst;
    // The launch, from his skull now.
    Launch l;
    if (!JointWorld(cut.person, skull, l.at)) return refuse("his skull's place is not read");
    const float speed = LaunchVelocity(s, cut.move, l.vel);
    SpinAxis(l.vel, cut.blade, cut.move, l.axis);
    const float swing = Length(cut.move);
    const float strength = std::clamp(std::isfinite(swing) ? swing / 1000.0f : 0.0f, 0.25f, 1.25f);
    l.spin = s.spin * strength * kDegree;
    l.most = s.flyMost;
    float feet[3] = {};
    const bool feetRead = ReadValue(cut.person + kPlace, &feet) && std::isfinite(feet[2]);
    l.ground = feetRead ? feet[2] : l.at[2] - 160.0f;
    // One ray at the planned landing for the ground there.
    float spot[3];
    Guess(l, spot);
    char ground[96];
    std::snprintf(ground, sizeof(ground), "his feet's %s", feetRead ? "height" : "(guessed)");
    if (groundray::CanCast()) {
        const float from[3] = {spot[0], spot[1], l.at[2] + kRayAbove};
        const float to[3] = {spot[0], spot[1], l.ground - kRayBelow};
        float hit[3], normal[3];
        int surface = -1;
        if (groundray::CastSolid(from, to, ignore, groundray::kGroundFlags, hit, normal, &surface) &&
            std::isfinite(hit[2]) && hit[2] > l.ground - kGroundBelowFeet && hit[2] < l.ground + kGroundAboveFeet) {
            std::snprintf(ground, sizeof(ground), "a ray at the landing, %+.0f cm from his feet", hit[2] - l.ground);
            l.ground = hit[2];
        } else {
            std::snprintf(ground, sizeof(ground), "his feet's (the ray at the landing met no ground near)");
        }
    } else {
        std::snprintf(ground, sizeof(ground), "his feet's (no ray on this thread)");
    }
    const Flight f = Plan(l);
    // A slot: a free one, else the one resting longest (its head is hidden on his body instead).
    int si = -1;
    for (int i = 0; i < kSlots && si < 0; ++i) {
        if (g_slots[i].output.load(std::memory_order_acquire) == output) return refuse("his head flies already");
    }
    for (int i = 0; i < kSlots && si < 0; ++i) {
        if (!g_slots[i].output.load(std::memory_order_acquire)) si = i;
    }
    if (si < 0) {
        uint64_t oldest = ~0ULL;
        for (int i = 0; i < kSlots; ++i) {
            std::lock_guard guard(g_slots[i].lock);
            if (g_slots[i].takeTick < oldest) {
                oldest = g_slots[i].takeTick;
                si = i;
            }
        }
        Slot& old = g_slots[si];
        old.giveBack.store(true, std::memory_order_relaxed);
        uintptr_t who = 0;
        {
            std::lock_guard guard(old.lock);
            who = old.person;
        }
        QueueHide(who, "8 heads fly or lie about: the oldest goes back to being hidden on his body");
        Free(si);
    }
    Slot& slot = g_slots[si];
    {
        std::lock_guard guard(slot.lock);
        slot.state = State::Flying;
        slot.person = cut.person;
        slot.count = count;
        slot.block = block;
        slot.flight = f;
        std::memcpy(slot.launchAt, l.at, sizeof(l.at));
        slot.takeTick = GetTickCount64();
        slot.started = false;
        slot.age = 0.0f;
        slot.headJoints = 0;
        slot.jobs = slot.writes = slot.refused = 0;
        slot.lastJobTick = 0;
        slot.wrote = false;
        for (int k = 0; k < 3; ++k) slot.writtenSkull[k] = slot.earlierSkull[k] = slot.gameSkull[k] = NAN;
        slot.why[0] = '\0';
        slot.landSaid = slot.restSaid = false;
        slot.giveBack.store(false, std::memory_order_relaxed);
    }
    slot.output.store(output, std::memory_order_release);
    g_active.fetch_add(1, std::memory_order_relaxed);
    std::snprintf(text, size,
                  "slot %d, head block %d-%d (skull %d, %d joints, the neck's %s), launched %.0f cm/s "
                  "(%.0f %.0f %.0f), tumble %.0f deg/s; plans to land %.0f cm out after %.0f ms, %d bounce(s), "
                  "rest %.0f cm from the neck after %.0f ms (across the ground x%.2f for `fly_most` %.0f); "
                  "ground %s",
                  si + 1, block.first, block.last, block.skull, block.size(), SeamName(s.seam), speed, l.vel[0],
                  l.vel[1], l.vel[2], l.spin / kDegree,
                  f.landAt >= 0.0f ? std::hypot(f.landed[0] - l.at[0], f.landed[1] - l.at[1]) : 0.0f,
                  f.landAt * 1000.0f, f.bounces, f.reach, f.restAt * 1000.0f, f.scaled, s.flyMost, ground);
    return true;
}

void Bleed(const Cut& cut, const Settings& s, char* text, size_t size) {
    if (!s.bleed) {
        std::snprintf(text, size, "the neck does not bleed (`head_bleed off`)");
        return;
    }
    // At the cut: the neck between its base and the skull (the stump's top and the head's
    // underside, both there now), and the base.
    float skull[3], neck[3], spots[2][3];
    int count = 0;
    const bool skullRead = JointWorld(cut.person, cut.skull, skull);
    const bool neckRead = JointWorld(cut.person, cut.neck, neck);
    if (skullRead && neckRead) {
        for (int k = 0; k < 3; ++k) spots[0][k] = 0.5f * (skull[k] + neck[k]);
        std::memcpy(spots[1], neck, sizeof(neck));
        count = 2;
    } else if (skullRead || neckRead) {
        std::memcpy(spots[0], skullRead ? skull : neck, sizeof(skull));
        spots[0][2] -= skullRead ? 8.0f : 0.0f;
        count = 1;
    }
    char why[96] = "";
    const int placed = count ? gash::NeckSpots(cut.person, spots, count, 9.0f, 1.5f, why, sizeof(why)) : 0;
    const int pulses = Pulses(s.bleedMs);
    if (!placed) {
        std::snprintf(text, size, "the neck's blood NOT placed (%s)", count ? why : "his neck's place is not read");
        return;
    }
    const int stump = neckRead ? cut.neck : cut.skull;
    int bi = -1;
    for (int i = 0; i < kMostBleeds && bi < 0; ++i) {
        if (!g_bleeds[i].person) bi = i;
    }
    if (bi >= 0 && pulses > 1) {
        Bleeding& b = g_bleeds[bi];
        b = Bleeding{};
        b.person = cut.person;
        b.joint = stump;
        b.start = GetTickCount64();
        b.pulses = pulses;
    }
    std::snprintf(text, size, "the neck bleeds: %d spot(s) of the game's blood at the cut, then %d pulse(s) at the "
                  "stump (joint %d) over %d ms%s",
                  placed, pulses > 1 ? pulses - 1 : 0, stump, s.bleedMs,
                  bi < 0 && pulses > 1 ? " NOT queued (8 stumps bleed already)" : "");
}

void Step(uint64_t now) {
    if (!g_installed.load(std::memory_order_acquire)) return;
    // The stumps' pulses.
    for (Bleeding& b : g_bleeds) {
        if (!b.person) continue;
        if (b.next >= b.pulses) {
            Log("%s: %llX the stump bled %d of %d pulse(s)%s%s", kName, static_cast<unsigned long long>(b.person),
                b.placed, b.pulses - 1, b.last[0] ? "; the last refused: " : "", b.last);
            b.person = 0;
            continue;
        }
        if (now < b.start + static_cast<uint64_t>(b.next) * kPulseMs) continue;
        float at[1][3];
        if (JointWorld(b.person, b.joint, at[0])) {
            char why[96] = "";
            if (gash::NeckSpots(b.person, at, 1, 7.0f, PulseAmount(b.next, b.pulses), why, sizeof(why)) > 0) {
                ++b.placed;
            } else {
                std::snprintf(b.last, sizeof(b.last), "%s", why);
            }
        } else {
            std::snprintf(b.last, sizeof(b.last), "his stump's place is not read");
        }
        ++b.next;
    }
    if (g_active.load(std::memory_order_relaxed) == 0) return;
    for (int i = 0; i < kSlots; ++i) {
        Slot& s = g_slots[i];
        const uintptr_t output = s.output.load(std::memory_order_acquire);
        if (!output) continue;
        State state;
        char why[160];
        uintptr_t person = 0;
        uint32_t jobs = 0, writes = 0, refused = 0;
        uint64_t take = 0;
        float age = 0.0f;
        bool wrote = false;
        float written[3], earlier[3], game[3], launch[3];
        int skull = -1, headJoints = 0, size = 0;
        Flight f;
        {
            std::lock_guard guard(s.lock);
            state = s.state;
            std::memcpy(why, s.why, sizeof(why));
            person = s.person;
            jobs = s.jobs;
            writes = s.writes;
            refused = s.refused;
            take = s.takeTick;
            age = s.age;
            wrote = s.wrote;
            s.wrote = false;
            std::memcpy(written, s.writtenSkull, sizeof(written));
            std::memcpy(earlier, s.earlierSkull, sizeof(earlier));
            std::memcpy(game, s.gameSkull, sizeof(game));
            std::memcpy(launch, s.launchAt, sizeof(launch));
            skull = s.block.skull;
            headJoints = s.headJoints;
            size = s.block.size();
            f = s.flight;
        }
        const unsigned long long who = person;
        const bool there = StillThere(person, output);
        const auto stop = [&](const char* reason) {
            s.giveBack.store(true, std::memory_order_relaxed);
            Log("%s: %llX head NOT flown%s: %s (%u job(s), %u write(s), %u refused)%s", kName, who,
                writes ? " any more" : "", reason, jobs, writes, refused,
                there ? ": his head is hidden on his body instead (stage 1)" : "; he is gone");
            if (there) QueueHide(person, reason);
            Free(i);
        };
        if (!there) {
            Log("%s: %llX gone (his palette moved or freed) after %.2f s of flight: the slot freed (%u jobs, %u "
                "writes)",
                kName, who, age, jobs, writes);
            s.giveBack.store(true, std::memory_order_relaxed);
            Free(i);
            continue;
        }
        if (state == State::Released) {
            stop(why[0] ? why : "given back");
            continue;
        }
        if (jobs == 0 && now - take > kFirstJobMs) {
            stop("no pose job of his in 150 ms");
            continue;
        }
        // Does the write show? His palette's skull (what is drawn) against the written one.
        if (wrote && skull >= 0 && !g_check.Known()) {
            float drawn[3];
            if (Read(output + static_cast<uintptr_t>(skull) * 0x40 + 0x30, drawn, sizeof(drawn))) {
                g_check.Add(std::fmin(Apart(drawn, written), Apart(drawn, earlier)), Apart(written, game));
            }
            if (g_check.Known() && !g_checkSaid) {
                g_checkSaid = true;
                const bool sticks = g_check.Sticks();
                Log("%s: %llX the flying head's write %s (his drawn skull against the written one: %d of %d "
                    "checks)%s",
                    kName, who, sticks ? "STICKS" : "does NOT stick", g_check.matched(), g_check.checks(),
                    sticks ? "" : ": no more flights until the game restarts; the flying heads are hidden instead");
                if (!sticks) {
                    g_demoted.store(true, std::memory_order_relaxed);
                    for (int k = 0; k < kSlots; ++k) {
                        Slot& o = g_slots[k];
                        if (!o.output.load(std::memory_order_acquire)) continue;
                        o.giveBack.store(true, std::memory_order_relaxed);
                        uintptr_t p = 0;
                        {
                            std::lock_guard guard(o.lock);
                            p = o.person;
                        }
                        QueueHide(p, "the flying head's write does not show");
                        Free(k);
                    }
                    return;
                }
            }
        }
        if (!s.landSaid && f.landAt >= 0.0f && age >= f.landAt) {
            s.landSaid = true;
            Log("%s: %llX head lands %.0f cm from the neck after %.0f ms (%u jobs, %u writes, %d of %d block "
                "joints moved, %u refused)",
                kName, who, std::hypot(f.landed[0] - launch[0], f.landed[1] - launch[1]), f.landAt * 1000.0f, jobs,
                writes, headJoints, size, refused);
        }
        if (!s.restSaid && age >= f.restAt) {
            s.restSaid = true;
            Log("%s: %llX head rests %.0f cm from the neck after %.0f ms, %d bounce(s); %.0f cm drawn from where "
                "the game has his skull",
                kName, who, f.reach, f.restAt * 1000.0f, f.bounces, Apart(written, game));
        }
    }
}

bool NextHide(uintptr_t* person, char* why, size_t size) {
    if (g_hideCount <= 0) return false;
    const Hide h = g_hides[0];
    for (int i = 1; i < g_hideCount; ++i) g_hides[i - 1] = g_hides[i];
    --g_hideCount;
    *person = h.person;
    std::snprintf(why, size, "%s", h.why);
    return true;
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

}  // namespace tsv::decap
