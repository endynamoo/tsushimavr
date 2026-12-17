#include "game/BladeBodyGame.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "core/PerfMeter.h"
#include "debug/DebugTools.h"  // AllFoesNear
#include "game/AnimalKind.h"   // Name
#include "game/DeathProbe.h"
#include "game/HitReactBodyGame.h"  // RolesOf, Press
#include "game/RealHit.h"           // InGameMoveNow, RankNow
#include "game/ShieldStop.h"        // Unstopped
#include "game/TouchBuzz.h"
#include "xr/HeadTracking.h"  // TickPulse

namespace tsv::bladebody {
namespace {

constexpr float kReach = 300.0f;      // cm from the samurai to an enemy
constexpr float kNearChest = 190.0f;  // cm from the weapon's middle to his chest: worth a look
constexpr uint64_t kScanMs = 100;
constexpr uint64_t kFreshMs = 250;    // a list older than this: none (a pause, a load)
constexpr uint64_t kPoseMs = 100;     // a stop older than this: none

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

struct Foe {
    uintptr_t person = 0, palette = 0;
    int joints[ragdoll::kRoles] = {};
    float grow = 1.0f;
    const char* kind = "";
    int rank = 0;
    bool open = false;  // he may be met now
    bool weak = false;
};

struct Give {
    uintptr_t person = 0;
    uint64_t tick = 0;
    float at[3] = {}, way[3] = {};  // the world
    float cm = 0.0f;
};

struct Weapon {
    Contact contact;
    LARGE_INTEGER last{};
    bool known = false;  // `fix` is this image's
    Correction fix;
    float pivot[3] = {};
    uint64_t tick = 0;
    Give give;
};

struct Tally {
    unsigned kinds[4] = {}, ends[static_cast<int>(End::Count)] = {};
    unsigned brushes = 0, passed = 0, unread = 0, images = 0;
    double us = 0.0, worst = 0.0;
    int people = 0;
};

std::mutex g_lock;  // all below
Config g_config;
bool g_said = false;
Foe g_foes[kMostBodies];
int g_count = 0;
uint64_t g_tick = 0;
const char* g_pass = nullptr;
Weapon g_weapons[kSlots];
Tally g_tally;

// What the last blow that landed on each took (the guess of a kill).
struct Took {
    uintptr_t person = 0;
    float amount = 0.0f;
};
Took g_took[16];
int g_tookNext = 0;

std::atomic<bool> g_on{false};

int Scan(uintptr_t jin, const Config& c, Foe* out) {
    debugtools::NearFoe foes[24];
    const int n = debugtools::AllFoesNear(foes, 24, kReach, nullptr);
    const auto far2 = [](const debugtools::NearFoe& f) { return f.dx * f.dx + f.dy * f.dy; };
    std::sort(foes, foes + n, [&](const auto& a, const auto& b) { return far2(a) < far2(b); });
    int count = 0;
    for (int i = 0; i < n && count < kMostBodies; ++i) {
        Foe f;
        f.person = foes[i].who;
        if (!ReadValue(f.person + deathprobe::kPalette, &f.palette) || f.palette < 0x10000 ||
            !hitreact::body::RolesOf(jin, f.person, f.joints)) {
            continue;
        }
        f.kind = animal::Name(foes[i].archetype);
        f.rank = realhit::RankNow(f.person);
        const bool heavy = hitreact::SizeFor(f.kind, 0, 9.0f) == 9.0f;  // a brute, a heavy shield bearer
        f.grow = c.grow * (heavy ? c.brute : 1.0f);
        out[count++] = f;
    }
    return count;
}

// His bones now, in the samurai's model space. False: too far from `middle`, or not read.
bool BodyNow(const Foe& f, const float world[16], const float middle[3], Body* out, bool* unread) {
    uintptr_t palette = 0;
    if (!ReadValue(f.person + deathprobe::kPalette, &palette) || palette != f.palette) return false;
    const uintptr_t first = palette + deathprobe::kPaletteFirst;
    float chest[3], there[3];
    if (!Read(first + static_cast<uintptr_t>(f.joints[ragdoll::kChest]) * 0x40 + 0x30, chest, sizeof(chest))) {
        return false;
    }
    weaponcollide::LocalIn(chest, world, there);
    if (!(bladetouch::Distance(there, middle) <= kNearChest)) return false;
    float bones[ragdoll::kRoles][16];
    for (int r = 0; r < ragdoll::kRoles; ++r) {
        float m[16];
        if (!Read(first + static_cast<uintptr_t>(f.joints[r]) * 0x40, m, sizeof(m))) {
            *unread = true;
            return false;
        }
        for (int row = 0; row < 3; ++row) {
            for (int k = 0; k < 3; ++k) bones[r][row * 4 + k] = Dot(m + row * 4, world + k * 4);
            bones[r][row * 4 + 3] = 0.0f;
        }
        weaponcollide::LocalIn(m + 12, world, bones[r] + 12);
        bones[r][15] = 1.0f;
    }
    // Torn, or written while it was read: the next image has it whole.
    if (!BodyOf(bones, f.grow, out)) {
        *unread = true;
        return false;
    }
    out->id = f.person;
    out->weak = f.weak;
    return true;
}

void Say(const char* name, const Story& s) {
    char power[32] = "no blow";
    if (s.guarded) std::snprintf(power, sizeof(power), "his guard took it");
    else if (std::isfinite(s.power)) std::snprintf(power, sizeof(power), "power %.2f", s.power);
    Log("blade in body: %s: %s on %llX's %s%s at %.0f cm along: %.0f cm/s, %s, %.1f cm deep; held %.2f s, the hand up "
        "to %.1f cm back, the blade %.1f cm and %.0f deg; let go: %s",
        name, KindName(s.kind), static_cast<unsigned long long>(s.id),
        s.role >= 0 && s.role < ragdoll::kRoles ? ragdoll::kRoleNames[s.role] : "body",
        s.his ? " (he came to the blade)" : "", s.along, s.speed, power, s.depth, s.held, s.hand, s.blade,
        s.turn / hitreact::kDegree, EndName(s.end));
}

}  // namespace

void SetFile(bool exists, const std::string& text) {
    const Config next = Parse(exists, text);
    std::lock_guard guard(g_lock);
    if (g_said && next == g_config) return;
    g_said = true;
    g_config = next;
    g_tick = 0;
    g_on.store(next.on, std::memory_order_relaxed);
    if (!next.on) {
        Log("blade in body: off%s", exists ? "" : " (no blade_body.txt)");
        return;
    }
    Log("blade in body: ON: the drawn blade stops in an enemy's body: the hand at most %.0f cm and the blade %.0f deg from "
        "the player's, %.2f s; a cut %.0f to %.0f cm deep (%.0f to %.0f cm/s), lag x%.2f; a stab %.0f cm, stiff x%.2f, out at "
        "%.0f cm/s; his bone gives %.0f cm; his shapes x%.2f, a brute's x%.2f more; buzz x%.2f (blade_body.txt)",
        next.most, next.turn, next.hold, next.shallow, next.deep, next.slow, next.full, next.drag, next.stab, next.stiff,
        next.draw, next.give, next.grow, next.brute, next.buzz);
}

void Step(uintptr_t jin, const char* pass) {
    static uint64_t scanned = 0, saidAt = 0;
    static Foe foes[kMostBodies];
    static int count = 0;
    if (!jin || !g_on.load(std::memory_order_relaxed)) {
        count = 0;
        return;
    }
    TSV_PERF("blade in body: who is near");
    const uint64_t now = GetTickCount64();
    if (now - scanned >= kScanMs) {
        scanned = now;
        Config c;
        {
            std::lock_guard guard(g_lock);
            c = g_config;
        }
        count = Scan(jin, c, foes);
    }
    for (int i = 0; i < count; ++i) {
        float health = 0.0f;
        foes[i].open = ReadValue(foes[i].person + deathprobe::kHealth, &health) && health > 0.0f &&
                       !realhit::InGameMoveNow(foes[i].person);
        foes[i].weak = false;
        for (const Took& t : g_took) {  // written by this thread only
            if (t.person == foes[i].person) foes[i].weak = health <= 0.9f * t.amount;
        }
    }
    Give gives[kSlots];
    Tally said;
    {
        std::lock_guard guard(g_lock);
        std::copy(foes, foes + kMostBodies, g_foes);
        g_count = count;
        g_tick = now;
        g_pass = pass;
        g_tally.people = (std::max)(g_tally.people, count);
        for (int i = 0; i < kSlots; ++i) gives[i] = g_weapons[i].give;
        if (now - saidAt >= 10000) {
            saidAt = now;
            said = g_tally;
            g_tally = Tally{};
        }
    }
    for (const Give& g : gives) {
        if (!g.person || now - g.tick > kPoseMs) continue;
        for (int i = 0; i < count; ++i) {
            if (foes[i].person != g.person || !foes[i].open) continue;
            hitreact::body::Press(jin, g.person, g.at, g.way, g.cm, foes[i].kind, foes[i].rank);
        }
    }
    if (said.people > 0) {
        char ends[300] = "";
        size_t used = 0;
        for (int e = 1; e < static_cast<int>(End::Count); ++e) {
            if (!said.ends[e] || used + 48 >= sizeof(ends)) continue;
            used += static_cast<size_t>(std::snprintf(ends + used, sizeof(ends) - used, "%s%u %s", used ? ", " : "",
                                                      said.ends[e], EndName(static_cast<End>(e))));
        }
        Log("blade in body: the last 10 s: %d people near; %u slashes, %u stabs, %u presses (%u a mere brush); let go: %s; "
            "%u poses not read; %.0f us an image, %.0f at most (%u)",
            said.people, said.kinds[1], said.kinds[2], said.kinds[3], said.brushes, ends[0] ? ends : "none", said.unread,
            said.images ? said.us / said.images : 0.0, said.worst, said.images);
    }
}

bool Stop(int slot, const float world[16], const float frame[16], const weaponcollide::Shape& shape, float hands,
          const char* why, float turnLength, const char* name, bladetouch::Correction* fix, float pivot[3],
          float* buzz) {
    *buzz = 0.0f;
    if (slot < 0 || slot >= kSlots) return false;
    TSV_PERF("pose: blade in body");
    std::lock_guard guard(g_lock);
    Weapon& w = g_weapons[slot];
    w.known = false;
    LARGE_INTEGER time{}, frequency{}, done{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const double period = 1.0 / static_cast<double>(frequency.QuadPart);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - w.last.QuadPart) * period);
    w.last = time;
    const uint64_t now = GetTickCount64();
    const bool fresh = g_config.on && g_tick != 0 && now - g_tick <= kFreshMs;
    if (!g_config.on && !w.contact.held()) {
        w.contact = Contact();
        w.give.person = 0;
        return false;
    }
    float middle[3];
    bladetouch::ToWorld(shape.local[2], frame, middle);
    static Body bodies[kMostBodies];  // under g_lock
    int count = 0;
    const bool active = fresh && !why && !g_pass;
    for (int i = 0; active && i < g_count; ++i) {
        bool unread = false;
        if (g_foes[i].open && BodyNow(g_foes[i], world, middle, &bodies[count], &unread)) ++count;
        g_tally.unread += unread ? 1 : 0;
    }
    const Result r = w.contact.Update(frame, shape, hands, bodies, count, g_config, active, dt, turnLength);
    if (r.began) {
        xr::TickPulse(r.story.kind == Kind::Press ? 0.2f : 0.45f + 0.45f * std::fmin(1.0f, r.story.speed / g_config.full),
                      haptics::Category::Impact);
    }
    if (r.ended) {
        ++g_tally.kinds[static_cast<int>(r.story.kind)];
        ++g_tally.ends[static_cast<int>(r.story.end)];
        if (r.story.held < 0.06f && r.story.blade < 2.0f) ++g_tally.brushes;
        else Say(name, r.story);
    }
    w.give.person = 0;
    if (r.held && r.give > 0.2f) {
        w.give.person = w.contact.who();
        w.give.tick = now;
        w.give.cm = r.give;
        deathprobe::ModelToWorld(world, r.giveAt, w.give.at);
        for (int k = 0; k < 3; ++k) {
            w.give.way[k] = r.giveWay[0] * world[k] + r.giveWay[1] * world[4 + k] + r.giveWay[2] * world[8 + k];
        }
    }
    QueryPerformanceCounter(&done);
    const double us = static_cast<double>(done.QuadPart - time.QuadPart) * period * 1.0e6;
    ++g_tally.images;
    g_tally.us += us;
    g_tally.worst = (std::max)(g_tally.worst, us);
    if (!(r.push > 0.05f)) return false;
    w.known = true;
    w.tick = now;
    w.fix = *fix = r.fix;
    std::memcpy(w.pivot, r.pivot, sizeof(w.pivot));
    std::memcpy(pivot, r.pivot, sizeof(w.pivot));
    if (r.held) *buzz = g_config.buzz * touchbuzz::Strength(-r.push);
    return true;
}

void Unstop(int slot, float point[3]) {
    if (slot < 0 || slot >= kSlots || !g_on.load(std::memory_order_relaxed)) return;
    std::lock_guard guard(g_lock);
    const Weapon& w = g_weapons[slot];
    if (!w.known || GetTickCount64() - w.tick > kPoseMs) return;
    float out[3];
    shieldstop::Unstopped(w.fix, w.pivot, point, out);
    std::memcpy(point, out, sizeof(out));
}

bool Holding(int slot) {
    if (slot < 0 || slot >= kSlots || !g_on.load(std::memory_order_relaxed)) return false;
    std::lock_guard guard(g_lock);
    return g_weapons[slot].known && g_weapons[slot].contact.held();
}

int SlotOf(bool tanto, bool foreign, bool second) {
    if (!foreign) return tanto ? 1 : 0;
    // An enemy's weapon: the right hand's (2) or the left's (3); with one in each hand the right one is the first.
    LARGE_INTEGER last[2]{};
    {
        std::lock_guard guard(g_lock);
        last[0] = g_weapons[2].last;
        last[1] = g_weapons[3].last;
    }
    LARGE_INTEGER now{}, frequency{};
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    const bool right = now.QuadPart - last[0].QuadPart < frequency.QuadPart / 4;
    const bool left = now.QuadPart - last[1].QuadPart < frequency.QuadPart / 4;
    return right && left ? (second ? 3 : 2) : left ? 3 : 2;
}

void NoteHit(int slot, uintptr_t person, float power, float amount, bool killed) {
    if (slot < 0 || slot >= kSlots || !person || !g_on.load(std::memory_order_relaxed)) return;
    Took* took = nullptr;
    for (Took& t : g_took) {
        if (t.person == person) took = &t;
    }
    if (!took) {
        took = &g_took[g_tookNext];
        g_tookNext = (g_tookNext + 1) % static_cast<int>(std::size(g_took));
    }
    *took = killed ? Took{} : Took{person, amount};
    std::lock_guard guard(g_lock);
    g_weapons[slot].contact.Landed(person, power, killed);
}

void NoteGuarded(int slot, uintptr_t person) {
    if (slot < 0 || slot >= kSlots || !person || !g_on.load(std::memory_order_relaxed)) return;
    std::lock_guard guard(g_lock);
    g_weapons[slot].contact.Guarded(person);
}

}  // namespace tsv::bladebody
