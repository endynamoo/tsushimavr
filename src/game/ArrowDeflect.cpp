#include "game/ArrowDeflect.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "game/ThreatCues.h"
#include "feature/Feature.h"
#include "game/BladeBlock.h"
#include "game/BlockHit.h"
#include "game/RealHit.h"
#include "game/SlowMotion.h"
#include "xr/HeadTracking.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::arrows {
namespace {

// The game's update lists (RE-NOTES.md "Arrows in flight"): {entries, count} every 0x18
// bytes. Every ammo (arrows, bombs, ...) puts its entry at +0x590 into list [+0x59C] (0)
// when it spawns, at slot [+0x598], and clears that slot when it goes.
constexpr uintptr_t kLists = 0x1EF27C8;
constexpr uintptr_t kTicks = 0x149EDF4;  // int: the game's clock, in 1/1440 s (NativeDrop.h)
constexpr uintptr_t kNode = 0x590;
constexpr uintptr_t kSlot = 0x598;
constexpr uintptr_t kList = 0x59C;
// In an ammo.
constexpr uintptr_t kParent = 0x38;      // attached to this, if [+0xF4] too
constexpr uintptr_t kAttached = 0xF4;
constexpr uintptr_t kPlace = 0x120;      // where it is, in the world when not attached
constexpr uintptr_t kMove = 0x1E0;       // cm/s: its velocity (vtable +0x178 sets it; +0x370
                                         // is the pull on it, its gravity: RE-NOTES.md)
constexpr uintptr_t kStuckIn = 0x5A0;    // what it hit and stuck in
constexpr uintptr_t kLaunchedAt = 0x630;  // where it was when it was launched
constexpr uintptr_t kTarget = 0x670;     // what it was aimed at, or 0
constexpr uintptr_t kFlying = 0x678;     // byte: launched
constexpr uintptr_t kArrival = 0x730;    // int: when it reaches its target, on the clock

struct Class {
    const char* name;
    uint32_t vtable;
    uint32_t node;      // the vtable of its entry in the list
    uint32_t nodeCall;  // that vtable's first function
    uint8_t id;         // what vtable +0x20 returns
};
constexpr Class kClasses[] = {
    {"CAmmo", 0x1274618, 0x12748A8, 0xBAB900, 0x1D},
    {"CBullet", 0x12748C0, 0x1274B70, 0xBAB900, 0x21},
    {"CBomb", 0x1274F98, 0x1275238, 0xBB0D60, 0x1E},
    {"CGrenade", 0x1275250, 0x12754F0, 0xBB10D0, 0x20},
    {"CMissile", 0x129E6A8, 0x129E948, 0xBB0D60, 0x1F},
};
constexpr int kKinds = static_cast<int>(sizeof(kClasses) / sizeof(kClasses[0]));

// The code that has to be as expected: the ammo's tick (+0xBAC9B0) reads the clock, its
// launched byte, its target and its arrival, and its velocity; GetPosition (+0x93C070)
// reads +0x38, +0xF4 and +0x120; the ammo's spawn (+0xBAB170) adds its entry to the lists.
struct Code {
    uint32_t at;
    uint8_t bytes[8];
    uint8_t size;
};
constexpr Code kCode[] = {
    {0xBAC9D3, {0x80, 0xB9, 0x78, 0x06, 0x00, 0x00, 0x00}, 7},
    {0xBAC9E9, {0x48, 0x8B, 0x89, 0x70, 0x06, 0x00, 0x00}, 7},
    {0xBACA24, {0x8B, 0x87, 0x30, 0x07, 0x00, 0x00}, 6},
    {0xBACCE1, {0x0F, 0x10, 0x87, 0x70, 0x03, 0x00, 0x00}, 7},
    {0x93C070, {0x4C, 0x8B, 0x41, 0x38}, 4},
    {0x93C07C, {0x80, 0xB9, 0xF4, 0x00, 0x00, 0x00, 0x00}, 7},
    {0x93C0DB, {0x0F, 0x10, 0x81, 0x20, 0x01, 0x00, 0x00}, 7},
    {0xBAB180, {0x48, 0x8D, 0x93, 0x90, 0x05, 0x00, 0x00}, 7},
};
// Instructions whose rip-relative operand must name the globals above.
struct Global {
    uint32_t at;     // the instruction
    uint8_t op[3];   // its first bytes, then the int32
    uint8_t opSize;
    uint32_t names;  // what it must name
};
constexpr Global kGlobals[] = {
    {0xBAC9F8, {0x8B, 0x1D}, 2, kTicks},         // mov ebx, [clock]
    {0xBAB19F, {0x48, 0x8D, 0x05}, 3, kLists},   // lea rax, [lists]
};

constexpr int kTracked = 32;
constexpr int kPerFrame = 512;      // list entries looked at in each frame, round the list
constexpr int kLongest = 1 << 20;   // a longer list is not the game's
constexpr double kOutcome = 0.4;    // s after it lands that what it did is logged
constexpr double kClashAfter = 0.05;  // s after it lands that the clash is felt
constexpr ULONGLONG kAfterDodgeMs = 700;  // no LB this soon after B (as BlockHit.cpp)
constexpr int kTrail = 16;

struct Arrow {
    uintptr_t object = 0;
    int kind = -1;
    double seen = 0.0;      // when it was found
    double placeTime = 0.0;
    float place[3] = {};
    float move[3] = {};
    bool moveKnown = false;
    bool done = false;      // it landed, or stuck in something: nothing more to do
    // At Jin.
    bool at = false;
    float from = 0.0f;      // m from his chest where it was launched
    float nearest = 1.0e9f;  // cm, the blade from its path, at best
    float health = 0.0f;
    double crossed = -1.0;  // when the blade was last in its path
    float swat = 0.0f;      // cm/s, the tip's fastest while it was in its path
    double landAt = 0.0;
    bool pressed = false;
    bool upgraded = false;
    Grade grade = Grade::None;
    Why why = Why::None;
    double pressedAt = 0.0;
    bool clashed = false;
    bool back = false;      // it flew away from him after it landed
    double vanished = 0.0;  // when it went from the game, or 0
    uintptr_t target = 0;
};

struct Sample {
    double time = 0.0;
    float hilt[3] = {}, tip[3] = {}, jin[3] = {};
};

uintptr_t g_base = 0;
std::atomic<bool> g_ready{false};
std::mutex g_configLock;

// Where the arrows at Jin were loosed (RecentLaunches), newest last.
struct Launch {
    float at[3] = {};
    uint64_t tick = 0;
};
std::mutex g_launchLock;
Launch g_launches[8];
int g_launchNext = 0;
Config g_config;
std::atomic<bool> g_on{false};

// The camera update's only.
uintptr_t g_jin = 0;
Arrow g_arrows[kTracked];
int g_cursor = 0;     // the next entry of the round
int g_lastCount = 0;  // entries the last frame
bool g_firstRead = false;
bool g_kindSeen[kKinds] = {};
Sample g_trail[kTrail];
int g_trailNext = 0;
LARGE_INTEGER g_frequency{};

double Now() {
    LARGE_INTEGER time{};
    QueryPerformanceCounter(&time);
    return static_cast<double>(time.QuadPart) / static_cast<double>(g_frequency.QuadPart);
}

// No C++ objects in here: it must not need unwinding.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) {
        return false;
    }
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

float Health() {
    float health = 0.0f;
    ReadValue(g_jin + 0x1974, &health);
    return health;
}

// Which of kClasses this object is, or -1. The entry's vtable as well as the object's.
int KindOf(uintptr_t object) {
    uintptr_t vtable = 0, node = 0;
    if (!ReadValue(object, &vtable) || !ReadValue(object + kNode, &node)) {
        return -1;
    }
    for (int i = 0; i < kKinds; ++i) {
        if (vtable == g_base + kClasses[i].vtable && node == g_base + kClasses[i].node) {
            return i;
        }
    }
    return -1;
}

// Still in the list: the object has not gone.
bool Alive(const Arrow& arrow) {
    int32_t slot = -1;
    return KindOf(arrow.object) == arrow.kind && ReadValue(arrow.object + kSlot, &slot) &&
           slot >= 0;
}

bool Where(uintptr_t object, float out[3]) {
    uintptr_t parent = 0;
    uint8_t attached = 0;
    if (!ReadValue(object + kParent, &parent) || !ReadValue(object + kAttached, &attached)) {
        return false;
    }
    if (parent != 0 && attached != 0) {
        return false;  // held or stuck: not flying
    }
    float place[4];
    if (!Read(object + kPlace, place, sizeof(place))) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        if (!std::isfinite(place[k]) || std::fabs(place[k]) > 1.0e7f) {
            return false;
        }
        out[k] = place[k];
    }
    return true;
}

bool Flying(uintptr_t object) {
    uint8_t flying = 0;
    return ReadValue(object + kFlying, &flying) && flying != 0;
}

// Follow this one, if there is room: a flying one takes the place of one that is done,
// waits, or was found first.
void Track(uintptr_t object, int kind, double now) {
    Arrow* free = nullptr;
    Arrow* oldest = nullptr;
    for (Arrow& arrow : g_arrows) {
        if (arrow.object == object && arrow.vanished <= 0.0) {
            return;
        }
        if (!arrow.object && !free) {
            free = &arrow;
        }
    }
    float place[3];
    const bool flying = Flying(object) && Where(object, place);
    if (!free && flying) {
        for (Arrow& arrow : g_arrows) {
            // Done, not launched yet, or lying still where it fell.
            const bool idle = arrow.done || !Flying(arrow.object) ||
                              (arrow.moveKnown && Length(arrow.move) < kMinSpeed);
            if (idle && !arrow.at && (!oldest || arrow.seen < oldest->seen)) {
                oldest = &arrow;
            }
        }
        free = oldest;
    }
    if (!free) {
        return;
    }
    *free = Arrow();
    free->object = object;
    free->kind = kind;
    free->seen = now;
    if (!g_kindSeen[kind]) {
        g_kindSeen[kind] = true;
        Log("arrows: the first %s seen (%s)", kClasses[kind].name,
            flying ? "in flight" : "not launched yet");
    }
}

// New entries at the end of the list, and kPerFrame more of the rest, round and round.
void Look(double now) {
    uintptr_t entries = 0;
    int32_t count = 0;
    if (!ReadValue(g_base + kLists, &entries) || !ReadValue(g_base + kLists + 8, &count) ||
        count < 0 || count > kLongest || (!entries && count > 0)) {
        return;
    }
    if (!g_firstRead) {
        g_firstRead = true;
        Log("arrows: the game's update list holds %d entries", count);
    }
    auto visit = [&](int from, int to) {
        uintptr_t chunk[256];
        for (int i = from; i < to; i += 256) {
            const int n = to - i < 256 ? to - i : 256;
            if (!Read(entries + static_cast<uintptr_t>(i) * 8, chunk, n * sizeof(uintptr_t))) {
                return;
            }
            for (int j = 0; j < n; ++j) {
                if (!chunk[j] || chunk[j] < kNode) {
                    continue;
                }
                uintptr_t node = 0;
                if (!ReadValue(chunk[j], &node)) {
                    continue;
                }
                for (int k = 0; k < kKinds; ++k) {
                    if (node == g_base + kClasses[k].node) {
                        const uintptr_t object = chunk[j] - kNode;
                        if (KindOf(object) == k) {
                            Track(object, k, now);
                        }
                        break;
                    }
                }
            }
        }
    };
    // Entries are added at the end. If the list got shorter, the round finds them.
    const int fresh = g_lastCount > 0 && count >= g_lastCount
                          ? (g_lastCount > 8 ? g_lastCount - 8 : 0)
                          : count;
    visit(fresh, count);
    if (g_cursor >= fresh) {
        g_cursor = 0;
    }
    const int end = g_cursor + kPerFrame < fresh ? g_cursor + kPerFrame : fresh;
    visit(g_cursor, end);
    g_cursor = end >= fresh ? 0 : end;
    g_lastCount = count;
}

// The blade and Jin, for how they move.
void AddSample(double now, const float* hilt, const float* tip, const float jin[3]) {
    g_trailNext = (g_trailNext + 1) % kTrail;
    Sample& s = g_trail[g_trailNext];
    s.time = now;
    for (int k = 0; k < 3; ++k) {
        s.hilt[k] = hilt[k];
        s.tip[k] = tip[k];
        s.jin[k] = jin[k];
    }
}

// How the hilt and the tip move now (cm/s, over 0.02 to 0.08 s), and the tip's fastest
// in the last 0.15 s with Jin's own move left out.
void BladeMoves(float hiltMove[3], float tipMove[3], float* swing) {
    for (int k = 0; k < 3; ++k) {
        hiltMove[k] = tipMove[k] = 0.0f;
    }
    *swing = 0.0f;
    const Sample& a = g_trail[g_trailNext];
    bool moveSet = false;
    for (int i = 0; i < kTrail; ++i) {
        const Sample& b = g_trail[(g_trailNext - i + kTrail) % kTrail];
        if (b.time <= 0.0 || a.time - b.time > 0.15) {
            break;
        }
        for (int j = i + 1; j < kTrail; ++j) {
            const Sample& c = g_trail[(g_trailNext - j + kTrail) % kTrail];
            const double dt = b.time - c.time;
            if (c.time <= 0.0 || dt > 0.08) {
                break;
            }
            if (dt < 0.02) {
                continue;
            }
            float d[3];
            for (int k = 0; k < 3; ++k) {
                d[k] = (b.tip[k] - c.tip[k]) - (b.jin[k] - c.jin[k]);
            }
            const float speed = Length(d) / static_cast<float>(dt);
            if (std::isfinite(speed) && speed > *swing) {
                *swing = speed;
            }
            if (!moveSet) {
                moveSet = true;
                for (int k = 0; k < 3; ++k) {
                    hiltMove[k] = (b.hilt[k] - c.hilt[k]) / static_cast<float>(dt);
                    tipMove[k] = (b.tip[k] - c.tip[k]) / static_cast<float>(dt);
                }
            }
            break;
        }
    }
}

bool MayPress() {
    if (realhit::JinIsDown()) {  // downed or dead (JinDown.h): no swat, no guard
        return false;
    }
    if (blockhit::SlowMotion()) {
        return false;
    }
    return !(input::LastGuardWasDodge() && GetTickCount64() - input::LastGuardPress() < kAfterDodgeMs);
}

blade::Guard GuardOf(Grade grade) {
    return grade == Grade::Perfect ? blade::Guard::Perfect : blade::Guard::Soft;
}

// What it did, once it has landed (or gone, if that was sooner).
void Outcome(Arrow& arrow, double now, bool twoHands) {
    if (!arrow.at || arrow.done) {
        return;
    }
    const double landed =
        arrow.vanished > 0.0 ? std::fmin(arrow.landAt, arrow.vanished) : arrow.landAt;
    if (now < landed) {
        return;
    }
    uintptr_t stuck = 0;
    if (arrow.vanished <= 0.0) {
        ReadValue(arrow.object + kStuckIn, &stuck);
    }
    const float health = Health();
    const bool hit = health < arrow.health - 0.01f || (stuck != 0 && stuck == g_jin);
    if (arrow.pressed && !arrow.clashed && now >= landed + kClashAfter) {
        arrow.clashed = true;
        if (!hit) {
            xr::Clash(GuardOf(arrow.grade), twoHands, 0.8f);
        }
    }
    if (now < landed + kOutcome) {
        return;
    }
    arrow.done = true;
    if (arrow.pressed) {
        if (hit) {
            Log("parry: the arrow from %.1f m HIT Jin after LB for a %s (%s), health %.1f -> "
                "%.1f",
                arrow.from, Name(arrow.grade), Name(arrow.why), arrow.health, health);
        } else {
            Log("parry: arrow from %.1f m deflected%s: LB for a %s %.0f ms before it was to "
                "land (%s), health %.1f",
                arrow.from, arrow.back ? " and sent back" : "", Name(arrow.grade),
                (arrow.landAt - arrow.pressedAt) * 1000.0, Name(arrow.why), health);
        }
    } else {
        Log("arrow: the one from %.1f m %s, no LB: the blade came %.0f cm from its path at "
            "best, swatting at %.0f cm/s there, health %.1f -> %.1f",
            arrow.from, hit ? "HIT Jin" : "missed him", arrow.nearest, arrow.swat, arrow.health,
            health);
    }
}

void Follow(Arrow& arrow, double now, const float chest[3], const float* hilt, const float* tip,
            bool twoHands, int ticks, float scale, const Config& config) {
    if (arrow.vanished <= 0.0 && !Alive(arrow)) {
        arrow.vanished = now;
    }
    if (arrow.vanished > 0.0) {
        // Gone from the game: kept only until what it did is known (its health).
        Outcome(arrow, now, twoHands);
        if (!arrow.at || arrow.done) {
            arrow = Arrow();
        }
        return;
    }
    if (arrow.done) {
        return;
    }
    float place[3];
    if (!Flying(arrow.object) || !Where(arrow.object, place)) {
        if (arrow.at) {
            Outcome(arrow, now, twoHands);  // it stuck in something
        } else if (Flying(arrow.object)) {
            arrow.done = true;  // launched, and held or stuck
        }
        arrow.moveKnown = false;
        return;
    }
    // How it moves: from the last frame, or at first the game's own velocity.
    const double dt = now - arrow.placeTime;
    if (arrow.placeTime > 0.0 && dt >= 0.005 && dt <= 0.2) {
        for (int k = 0; k < 3; ++k) {
            arrow.move[k] = (place[k] - arrow.place[k]) / static_cast<float>(dt);
        }
        arrow.moveKnown = true;
    } else if (!arrow.moveKnown) {
        float move[4];
        if (Read(arrow.object + kMove, move, sizeof(move)) && std::isfinite(move[0]) &&
            std::isfinite(move[1]) && std::isfinite(move[2])) {
            for (int k = 0; k < 3; ++k) {
                arrow.move[k] = move[k] * scale;
            }
            arrow.moveKnown = true;
        }
    }
    std::memcpy(arrow.place, place, sizeof(place));
    arrow.placeTime = now;
    if (!arrow.moveKnown) {
        return;
    }
    if (arrow.at && now >= arrow.landAt) {
        // After it lands: one that flies away from him was sent back.
        const float away[3] = {place[0] - chest[0], place[1] - chest[1], place[2] - chest[2]};
        if (Dot(arrow.move, away) > 0.0f && Length(arrow.move) >= kMinSpeed) {
            arrow.back = true;
        }
        Outcome(arrow, now, twoHands);
        return;
    }
    uintptr_t target = 0;
    int32_t arrival = 0;
    ReadValue(arrow.object + kTarget, &target);
    ReadValue(arrow.object + kArrival, &arrival);
    const bool homing = target != 0 && target == g_jin;
    const Incoming in =
        Toward(place, arrow.move, chest, homing, SecondsUntil(arrival, ticks, scale));
    if (!in.at) {
        return;
    }
    arrow.landAt = now + in.eta;
    // The peripheral cues' arrow (xr/PeripheralCues.h): where it is, and how soon it lands.
    threatcues::NoteArrow(static_cast<int>(&arrow - g_arrows), arrow.object, place, in.eta);
    if (!arrow.at) {
        arrow.at = true;
        arrow.target = target;
        arrow.health = Health();
        float launched[4];
        const bool known = Read(arrow.object + kLaunchedAt, launched, sizeof(launched)) &&
                           std::isfinite(launched[0]) && Length(launched) > 1.0f;
        arrow.from = (known ? Distance(launched, chest) : Distance(place, chest)) / 100.0f;
        if (known) {
            std::lock_guard lock(g_launchLock);
            Launch& l = g_launches[g_launchNext];
            std::memcpy(l.at, launched, sizeof(l.at));
            l.tick = GetTickCount64();
            g_launchNext = (g_launchNext + 1) % static_cast<int>(std::size(g_launches));
        }
        Log("arrow: a %s at Jin from %.1f m, %.0f cm/s, lands in %.2f s (%s, aimed at %llX, "
            "Jin %llX, passes %.0f cm from his chest)",
            kClasses[arrow.kind].name, arrow.from, Length(arrow.move), in.eta,
            homing ? "steered at him" : "by its flight", static_cast<unsigned long long>(target),
            static_cast<unsigned long long>(g_jin), in.miss);
    }
    if (!hilt || !tip) {
        return;
    }
    float hiltMove[3], tipMove[3], swing = 0.0f;
    BladeMoves(hiltMove, tipMove, &swing);
    Judgement judged =
        Judge(place, in.impact, hilt, tip, hiltMove, tipMove, in.eta, config.radius);
    arrow.nearest = std::fmin(arrow.nearest, judged.distance);
    if (judged.why == Why::Across || judged.why == Why::Swing) {
        if (arrow.crossed < 0.0 || now - arrow.crossed > kRemember) {
            arrow.swat = 0.0f;
        }
        arrow.crossed = now;
        if (std::isfinite(swing)) {
            arrow.swat = std::fmax(arrow.swat, swing);
        }
    } else if (judged.why == Why::None && arrow.crossed >= 0.0 && now - arrow.crossed <= kRemember) {
        judged.why = Why::Crossed;
    }
    // The swat: its fastest in the path just now, as a ball meets the racket mid swing.
    if (judged.why == Why::Crossed && arrow.swat > swing) {
        swing = arrow.swat;
    }
    const Grade grade = GradeOf(judged.why, swing, config.swat, config.perfect);
    if (grade == Grade::None || !PressNow(in.eta, LeadOf(grade, config)) || !MayPress()) {
        return;
    }
    const bool upgrade = arrow.pressed && !arrow.upgraded && arrow.grade == Grade::Deflect &&
                         grade == Grade::Perfect;
    if (arrow.pressed && !upgrade) {
        return;
    }
    const unsigned hold = HoldMs(grade, in.eta);
    // The game's guard: by key (DirectBlock.h, block_direct) or LB, as BlockHit's.
    if (upgrade) {
        arrow.upgraded = true;
    }
    const bool byKey = blockhit::GuardForGame(hold, upgrade, 40, false, "an arrow");
    xr::HitPulse(0.3f);  // the tick: the guard began for it
    arrow.pressed = true;
    arrow.pressedAt = now;
    arrow.grade = grade;
    arrow.why = judged.why;
    Log("parry: %s%s for an arrow from %.1f m, %.0f ms before it lands: %s, %s (%.1f cm from "
        "its path, swing %.0f cm/s, held %u ms, %s)",
        byKey ? "the guard by key" : "LB", upgrade ? " AGAIN (a perfect deflect)" : "", arrow.from, in.eta * 1000.0f, Name(grade),
        Name(judged.why), judged.distance, swing, hold, twoHands ? "both hands" : "one hand");
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    QueryPerformanceFrequency(&g_frequency);
    bool ok = true;
    for (const Code& code : kCode) {
        ok = ok && std::memcmp(reinterpret_cast<const void*>(base + code.at), code.bytes,
                               code.size) == 0;
    }
    for (const Global& global : kGlobals) {
        int32_t disp = 0;
        ok = ok && std::memcmp(reinterpret_cast<const void*>(base + global.at), global.op,
                               global.opSize) == 0;
        if (ok) {
            std::memcpy(&disp, reinterpret_cast<const void*>(base + global.at + global.opSize),
                        sizeof(disp));
            const uintptr_t named = global.at + global.opSize + 4 + static_cast<intptr_t>(disp);
            ok = named == global.names;
        }
    }
    // Each class's vtable +0x20 is `mov eax, id; ret`, and its entry's vtable calls its
    // own update.
    for (const Class& kind : kClasses) {
        uintptr_t id = 0, call = 0;
        uint8_t body[6] = {};
        const uint8_t want[6] = {0xB8, kind.id, 0x00, 0x00, 0x00, 0xC3};
        ok = ok && ReadValue(base + kind.vtable + 0x20, &id) && Read(id, body, sizeof(body)) &&
             std::memcmp(body, want, sizeof(want)) == 0 && ReadValue(base + kind.node, &call) &&
             call == base + kind.nodeCall;
    }
    g_ready.store(ok);
    Log("arrows: %s", ok ? "ready (arrow_deflect.txt turns the blade's deflection on)"
                         : "NOT ready: the game's arrows are not as expected");
}

void Set(const Config& config) {
    Config use = config;
    use.on = config.on && g_ready.load(std::memory_order_relaxed);
    bool changed = false;
    {
        std::lock_guard lock(g_configLock);
        changed = use.on != g_config.on || use.radius != g_config.radius ||
                  use.lead != g_config.lead || use.perfectLead != g_config.perfectLead ||
                  use.swat != g_config.swat || use.perfect != g_config.perfect;
        g_config = use;
    }
    g_on.store(use.on, std::memory_order_relaxed);
    if (!changed) {
        return;
    }
    if (use.on) {
        Log("arrows: arrow_deflect.txt ON: the blade swatting within %.0f cm of an arrow's path "
            "at %.0f cm/s or more deflects it (%.0f for perfect); LB goes down %.0f ms before it "
            "lands, %.0f ms for a perfect",
            use.radius, use.swat, use.perfect, use.lead * 1000.0f, use.perfectLead * 1000.0f);
    } else {
        Log("arrows: arrow deflection off");
    }
}

bool On() { return g_on.load(std::memory_order_relaxed); }

void Update(uintptr_t jin, const float* hilt, const float* tip, bool twoHands) {
    if (jin != g_jin || !On()) {
        for (Arrow& arrow : g_arrows) {
            arrow = Arrow();
        }
        for (Sample& sample : g_trail) {
            sample = Sample();
        }
        g_jin = jin;
    }
    if (!jin || !On()) {
        return;
    }
    Config config;
    {
        std::lock_guard lock(g_configLock);
        config = g_config;
    }
    float feet[3];
    if (!Read(jin + 0x180, feet, sizeof(feet))) {
        return;
    }
    const float chest[3] = {feet[0], feet[1], feet[2] + kChestHeight};
    const double now = Now();
    if (hilt && tip) {
        AddSample(now, hilt, tip, feet);
    } else {
        for (Sample& sample : g_trail) {
            sample = Sample();
        }
    }
    int32_t ticks = 0;
    float scale = 1.0f;
    ReadValue(g_base + kTicks, &ticks);
    ReadValue(g_base + slowmotion::kTimeScale, &scale);
    Look(now);
    for (Arrow& arrow : g_arrows) {
        if (arrow.object) {
            Follow(arrow, now, chest, hilt, tip, twoHands, ticks, scale, config);
        }
    }
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "arrows"; }
    bool Install(const feature::InstallCtx& c) override {
        arrows::Install(c.base);
        return true;
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // arrow_deflect.txt: "<radius cm> <lead s> <perfect lead s> <swat cm/s> <perfect
        // cm/s>", each optional. The blade swatting at an arrow presses LB just before it
        // lands (ArrowPath.h).
        {
            const bool exists = switches::SwitchOn(v.Dir(), L"arrow_deflect.txt");
            float numbers[5] = {};
            int count = 0;
            if (exists) {
                switches::Stream file(v.Dir(), L"arrow_deflect.txt");
                while (count < 5 && file >> numbers[count]) {
                    ++count;
                }
            }
            arrows::Set(arrows::Parse(exists, numbers, count));
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

int RecentLaunches(float (*out)[3], int most, uint64_t withinMs) {
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_launchLock);
    int n = 0;
    const int size = static_cast<int>(std::size(g_launches));
    for (int k = 1; k <= size && n < most; ++k) {
        const Launch& l = g_launches[(g_launchNext - k + size) % size];
        if (!l.tick || now - l.tick > withinMs) continue;
        std::memcpy(out[n++], l.at, sizeof(l.at));
    }
    return n;
}

}  // namespace tsv::arrows
