#include "game/ShieldStopGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "debug/DebugTools.h"  // AllFoesNear
#include "game/EnemyWeaponProbe.h"
#include "game/FakeAttack.h"  // GuardWindow
#include "game/RealHit.h"  // ShieldStands
#include "game/WeaponTypes.h"

namespace tsv::shieldstop {
namespace {

constexpr float kReach = 350.0f;        // cm from the samurai to a bearer
constexpr float kNearShield = 160.0f;   // cm from the weapon's middle to a shield's: worth a look
constexpr uint64_t kScanMs = 100;
constexpr uint64_t kFreshMs = 250;      // a list older than this: none (a pause, a load)
constexpr int kMostShields = 6;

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
template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

struct Shield {
    uintptr_t thing = 0, bearer = 0;
    int32_t type = 0;
    bool stands = false;
    bool up = false;  // his guard window is open
    weaponcollide::Plate plate;
};

std::mutex g_lock;  // all below
Config g_config;
bool g_said = false;
Shield g_shields[kMostShields];
int g_count = 0;
uint64_t g_tick = 0;

struct Weapon {
    weaponcollide::Pair pair;
    uintptr_t thing = 0;  // the shield it is at
    LARGE_INTEGER last{};
    float tip[3] = {};    // the blade's tip at the last image, the samurai's space
    bool tipKnown = false;
    bool known = false;   // `fix` is this image's
    bladetouch::Correction fix;
    float pivot[3] = {};
    uint64_t tick = 0;
    // The log.
    uint64_t since = 0;
    float most = 0.0f;
};
Weapon g_weapons[kSlots];
struct Tally {
    unsigned touches = 0, clashes = 0, through = 0;
    float most = 0.0f;
    uint64_t said = 0;
};
Tally g_tally;

std::atomic<bool> g_on{false};
std::atomic<bool> g_low{false};

// The game's frame of it, its axes 1 long. False: not one.
bool FrameOf(uintptr_t thing, float out[16]) {
    if (!Read(thing + enemyweapons::kMatrix, out, 16 * sizeof(float))) return false;
    for (int row = 0; row < 3; ++row) {
        float* r = out + row * 4;
        const float l = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
        if (!(l > 0.5f && l < 2.0f)) return false;
        for (int k = 0; k < 3; ++k) r[k] /= l;
        r[3] = 0.0f;
    }
    out[15] = 1.0f;
    return std::isfinite(out[12] + out[13] + out[14]);
}

void Say(const Shield& s, const float low[3], const float high[3]) {
    static int32_t said[8] = {};
    for (int32_t& t : said) {
        if (t == s.type) return;
        if (t == 0) {
            t = s.type;
            Log("shield stop: type %d: its box x %.1f..%.1f, y %.1f..%.1f, z %.1f..%.1f cm; its board %.0f by %.0f cm "
                "(%s), at y %.1f, %.1f thick (`face`, `thick`, `grow`)",
                s.type, low[0], high[0], low[1], high[1], low[2], high[2], 2.0f * s.plate.halfX, 2.0f * s.plate.halfZ,
                s.plate.round ? "round" : "long", s.plate.y, 2.0f * s.plate.half);
            return;
        }
    }
}

int Scan(const Config& c, Shield* out) {
    debugtools::NearFoe foes[16];
    const int n = debugtools::AllFoesNear(foes, 16, kReach, nullptr);
    int count = 0;
    for (int i = 0; i < n && count < kMostShields; ++i) {
        uintptr_t holder = 0, owner = 0, items = 0;
        int32_t things = 0;
        const uintptr_t who = foes[i].who;
        if (!ReadValue(who + deathprobe::kHolder, &holder) ||
            !ReadValue(holder + deathprobe::kHolderOwner, &owner) || owner != who ||
            !ReadValue(holder + deathprobe::kItems, &items) || !ReadValue(holder + deathprobe::kItemCount, &things) ||
            things <= 0 || things > enemyweapons::kMostThings) {
            continue;
        }
        for (int32_t k = 0; k < things && count < kMostShields; ++k) {
            uintptr_t thing = 0, def = 0, its = 0;
            int32_t type = 0;
            float box[8];
            if (!ReadValue(items + static_cast<uintptr_t>(k) * 8, &thing) || !ReadValue(thing + enemyweapons::kDef, &def) ||
                !ReadValue(def + enemyweapons::kDefType, &type) || !weapontypes::IsShield(type) ||
                !ReadValue(thing + enemyweapons::kHolderOf, &its) || its != holder ||
                !Read(def + enemyweapons::kDefBox, box, sizeof(box))) {
                continue;
            }
            Shield s;
            s.thing = thing;
            s.bearer = who;
            s.type = type;
            if (!PlateOf(box, box + 4, c, &s.plate)) continue;
            Say(s, box, box + 4);
            out[count++] = s;
        }
    }
    return count;
}

}  // namespace

void SetFile(bool exists, const std::string& text) {
    const Config next = Parse(exists, text);
    std::lock_guard guard(g_lock);
    if (g_said && Same(next, g_config)) return;
    g_said = true;
    g_config = next;
    g_tick = 0;
    g_on.store(next.on, std::memory_order_relaxed);
    g_low.store(next.low, std::memory_order_relaxed);
    if (next.on) {
        Log("shield stop: ON: an enemy's shield stops the drawn blade at any speed, up to %.0f cm past it; "
            "his guard down, a swing that crosses it %s (shield_stop.txt)",
            next.most, next.low ? "is stopped by the wood" : "lands");
    } else {
        Log("shield stop: off%s", exists ? "" : " (no shield_stop.txt)");
    }
}

bool LowStops() { return g_on.load(std::memory_order_relaxed) && g_low.load(std::memory_order_relaxed); }

void Step(uintptr_t jin) {
    static uint64_t scanned = 0;
    static Shield shields[kMostShields];
    static int count = 0;
    if (!jin || !g_on.load(std::memory_order_relaxed)) {
        count = 0;
        return;
    }
    const uint64_t now = GetTickCount64();
    if (now - scanned >= kScanMs) {
        scanned = now;
        Config c;
        {
            std::lock_guard guard(g_lock);
            c = g_config;
        }
        count = Scan(c, shields);
    }
    for (int i = 0; i < count; ++i) {
        shields[i].stands = realhit::ShieldStands(shields[i].bearer);
        shields[i].up = fakeattack::GuardWindow(shields[i].bearer) == 1;
    }
    Tally said;
    {
        std::lock_guard guard(g_lock);
        std::memcpy(g_shields, shields, sizeof(shields));
        g_count = count;
        g_tick = now;
        if ((g_tally.touches || g_tally.clashes) && now - g_tally.said >= 10000) {
            said = g_tally;
            g_tally = Tally{};
            g_tally.said = now;
        }
    }
    if (said.touches || said.clashes) {
        Log("shield stop: the last 10 s: %u slow touches and %u fast ones held at an enemy's shield, at most %.1f cm "
            "from the hand; let through %u",
            said.touches, said.clashes, said.most, said.through);
    }
}

bool Stop(int slot, const float world[16], const float frame[16], const weaponcollide::Shape& shape, float hands,
          bool active, float turnLength, bladetouch::Correction* fix, float pivot[3], float* push) {
    *push = 0.0f;
    if (slot < 0 || slot >= kSlots) return false;
    std::lock_guard guard(g_lock);
    Weapon& w = g_weapons[slot];
    w.known = false;
    const uint64_t now = GetTickCount64();
    const bool fresh = g_config.on && g_tick != 0 && now - g_tick <= kFreshMs;
    // The shield it is at, while it is held there or glides back; else the nearest one.
    float middle[3], board[16] = {};
    bladetouch::ToWorld(shape.local[2], frame, middle);
    const Shield* at = nullptr;
    float least = kNearShield;
    for (int i = 0; fresh && i < g_count; ++i) {
        const Shield& s = g_shields[i];
        float there[16], model[16];
        if (!FrameOf(s.thing, there)) continue;
        // Into his model space (`world`: the samurai's root, its rows 1 long).
        for (int row = 0; row < 3; ++row) {
            for (int k = 0; k < 3; ++k) {
                model[row * 4 + k] = there[row * 4] * world[k * 4] + there[row * 4 + 1] * world[k * 4 + 1] +
                                     there[row * 4 + 2] * world[k * 4 + 2];
            }
            model[row * 4 + 3] = 0.0f;
        }
        weaponcollide::LocalIn(there + 12, world, model + 12);
        model[15] = 1.0f;
        const float apart = bladetouch::Distance(middle, model + 12);
        const bool same = s.thing == w.thing && w.pair.touching();
        if (!(same || apart < least)) continue;
        at = &s;
        least = apart;
        std::memcpy(board, model, sizeof(board));
        if (same) break;
    }
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - w.last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    w.last = time;
    float tip[3];
    bladetouch::ToWorld(shape.local[weaponcollide::kPoints - 1], frame, tip);
    const float speed = w.tipKnown && dt > 0.0f && dt < 0.2f ? bladetouch::Distance(tip, w.tip) / dt : 0.0f;
    std::memcpy(w.tip, tip, sizeof(tip));
    w.tipKnown = true;
    if (!at) {
        w.pair.Reset();
        w.thing = 0;
        return false;
    }
    if (at->thing != w.thing) {
        w.pair.Reset();
        w.thing = at->thing;
    }
    const weaponcollide::Result r = w.pair.Update(frame, shape, hands, board, ShapeOf(at->plate), 1.0f,
                                                  active && at->stands && Holds(g_config, at->up, w.pair.touching(), speed), dt, turnLength);
    const bool moved = r.push > 0.05f;
    if (r.event == weaponcollide::Event::Clash) ++g_tally.clashes;
    if (r.event == weaponcollide::Event::Touch) ++g_tally.touches;
    if (r.event == weaponcollide::Event::Through) {
        ++g_tally.through;
        Log("shield stop: let through the shield of %llX: the hand has the blade more than %.0f cm past it, or turned "
            "more than 100 deg from the stopped one (`most`)",
            static_cast<unsigned long long>(at->bearer), at->plate.most);
    } else if (r.event != weaponcollide::Event::None && now - w.since >= 500) {
        w.since = now;
        Log("shield stop: %s at the shield of %llX (type %d), %.0f cm along the blade, %.0f cm/s: held %.1f cm from "
            "the hand",
            r.event == weaponcollide::Event::Clash ? "a fast blade" : "a slow blade",
            static_cast<unsigned long long>(at->bearer), at->type, r.along, r.speed, r.push);
    }
    if (r.touching) g_tally.most = std::fmax(g_tally.most, r.push);
    if (!moved) return false;
    w.known = true;
    w.tick = now;
    w.fix = *fix = r.fix[0];
    std::memcpy(w.pivot, r.pivot[0], sizeof(w.pivot));
    std::memcpy(pivot, r.pivot[0], sizeof(w.pivot));
    *push = r.touching ? r.push : 0.0f;
    return true;
}

void Unstop(int slot, float point[3]) {
    if (slot < 0 || slot >= kSlots) return;
    std::lock_guard guard(g_lock);
    const Weapon& w = g_weapons[slot];
    if (!w.known || GetTickCount64() - w.tick > 100) return;
    float out[3];
    Unstopped(w.fix, w.pivot, point, out);
    std::memcpy(point, out, sizeof(out));
}

}  // namespace tsv::shieldstop
