#include "game/SunshineGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/MushinStorm.h"
#include "game/MushinStormGame.h"
#include "game/Sunshine.h"
#include "game/WorldLookGame.h"

// The Eternal Sunshine switch (Sunshine.h has the rules and the static notes).
namespace tsv::sunshine {
namespace {

constexpr const char* kName = "sunshine";
constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin (StandoffWatch.h): a world is up
constexpr uint64_t kMakerCheckMs = 500;      // the weather request looked at this often
constexpr uint64_t kAddRetryMs = 3000;       // and asked again at most this often

std::mutex g_lock;  // g_settings
Settings g_settings;
bool g_known = false;  // a sunshine.txt state was logged once
std::atomic<uint32_t> g_version{0};  // bumped on each settings change

std::atomic<uintptr_t> g_base{0};
std::atomic<bool> g_clockOk{false};    // the step's read, its tail call and SetTime's store
std::atomic<bool> g_sunOk{false};      // the sun's read of the override
std::atomic<bool> g_weatherOk{false};  // the maker's Add, Remove and pointer

// The sun's override, for Mushin's night (HoldsSun).
std::atomic<bool> g_sunHeldShared{false};
std::atomic<float> g_sunHourShared{0.0f};

// The game's thread only (Tick).
uint32_t g_seenVersion = 0;
uint64_t g_nextMakerAt = 0;
uint64_t g_nextAddAt = 0;
uint64_t g_nextProbeAt = 0;
uintptr_t g_requestMaker = 0;
int g_requestId = -1;
int g_requestKind = -1;
bool g_sunHeld = false;
uint8_t g_sunKeptByte = 0;
float g_sunKeptHour = 0.0f;
bool g_sunRefused = false;
uint32_t g_clockWrites = 0;
uint64_t g_nextJumpLogAt = 0;  // a jump of the clock logged at most every 5 s
GameClock g_gameClock;         // the game's own hour while ours holds (given back on release)
bool g_gateOpen = true;        // worldlook::Allowed() as last seen (its changes logged here)
bool g_periodsLogged = false;

struct Tag {
    int32_t ref;  // 0: static, the game never counts or frees it
    char text[28];
};
alignas(8) Tag g_tag = {0, "tsushimavr: sunshine"};
const void* g_tagSlot = &g_tag;

using WeatherAddFn = int(__fastcall*)(uintptr_t maker, int priority, int kind, int blend,
                                     int mode, const void* const* tag);
using WeatherRemoveFn = void(__fastcall*)(uintptr_t maker, int id);

// No C++ objects in the __try functions.
bool BytesSame(uintptr_t at, const uint8_t* bytes, size_t size) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(at), bytes, size) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadPointer(uintptr_t address, uintptr_t* out) {
    __try {
        *out = *reinterpret_cast<const uintptr_t*>(address);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct TimeRead {
    uint8_t override_ = 0;
    float sunHour = 0.0f;
    float clock = 0.0f;
    int32_t period = 0;
    float rate = 0.0f;
    int32_t day = 0;
    float periodStart[kPeriods] = {};
};

bool ReadTime(uintptr_t state, TimeRead* t) {
    __try {
        t->override_ = *reinterpret_cast<const volatile uint8_t*>(state + kOverrideAt);
        t->sunHour = *reinterpret_cast<const volatile float*>(state + kSunHourAt);
        t->clock = *reinterpret_cast<const volatile float*>(state + kClockAt);
        t->period = *reinterpret_cast<const volatile int32_t*>(state + kPeriodAt);
        t->rate = *reinterpret_cast<const volatile float*>(state + kRateAt);
        t->day = *reinterpret_cast<const volatile int32_t*>(state + kDayAt);
        for (int i = 0; i < kPeriods; ++i) {
            t->periodStart[i] = *reinterpret_cast<const volatile float*>(
                state + kPeriodStartAt + kPeriodStride * static_cast<size_t>(i));
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteClock(uintptr_t state, float fraction) {
    __try {
        *reinterpret_cast<volatile float*>(state + kClockAt) = fraction;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The hour first, then the byte (the sun's read takes the byte, then the hour); on the way
// back the byte first, then the hour (as Mushin's night does).
bool WriteSun(uintptr_t state, uint8_t byte, float hour) {
    __try {
        auto* b = reinterpret_cast<volatile uint8_t*>(state + kOverrideAt);
        auto* h = reinterpret_cast<volatile float*>(state + kSunHourAt);
        if (byte) {
            *h = hour;
            *b = byte;
        } else {
            *b = byte;
            *h = hour;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct Request {
    int32_t priority, id, applied, kind, blend, mode;
};

struct MakerRead {
    int32_t count = 0;
    uint8_t disabled = 0;
    Request list[kListMost] = {};
};

bool ReadMaker(uintptr_t maker, MakerRead* m) {
    __try {
        m->count = *reinterpret_cast<const volatile int32_t*>(maker + kListCountAt);
        m->disabled = *reinterpret_cast<const volatile uint8_t*>(maker + kDisableAt);
        const int n = m->count < 0 ? 0 : (m->count > kListMost ? kListMost : m->count);
        for (int i = 0; i < n; ++i) {
            std::memcpy(&m->list[i],
                        reinterpret_cast<const void*>(maker + kListAt + kListEntry * i),
                        sizeof(Request));
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallAdd(uintptr_t base, uintptr_t maker, int kind, int* id) {
    __try {
        const auto add = reinterpret_cast<WeatherAddFn>(base + mushinstorm::kWeatherAdd);
        *id = add(maker, kPriority, kind, kBlend, kMode, &g_tagSlot);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallRemove(uintptr_t base, uintptr_t maker, int id) {
    __try {
        const auto remove = reinterpret_cast<WeatherRemoveFn>(base + mushinstorm::kWeatherRemove);
        remove(maker, id);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Listed(const MakerRead& m, int id) {
    const int n = m.count < 0 ? 0 : (m.count > kListMost ? kListMost : m.count);
    for (int i = 0; i < n; ++i) {
        if (m.list[i].id == id) return true;
    }
    return false;
}

const char* TimeWords(const Settings& s, char (&out)[96]) {
    char a[8], b[8];
    switch (s.time) {
        case Time::Game:
            std::snprintf(out, sizeof(out), "the clock is the game's (hour off)");
            break;
        case Time::Hold:
            Clock(s.hour, a);
            std::snprintf(out, sizeof(out), "the world's clock held at %s%s", a,
                          s.still ? ", the sun pinned there (still)"
                                  : ", the sun follows the held clock's steps (sun free)");
            break;
        case Time::Window:
            Clock(s.from, a);
            Clock(s.to, b);
            std::snprintf(out, sizeof(out), "the world's clock runs from %s to %s, then back", a, b);
            break;
        case Time::Sun:
            Clock(s.hour, a);
            std::snprintf(out, sizeof(out),
                          "the sun only held at %s (visual; the world's clock is the game's)", a);
            break;
    }
    return out;
}

// --- The weather request (the game's thread) ----------------------------------------------

void WeatherTick(uintptr_t base, const Settings& s, uint64_t now, bool world) {
    if (now < g_nextMakerAt) return;
    g_nextMakerAt = now + kMakerCheckMs;
    uintptr_t maker = 0;
    const bool makerOk = ReadPointer(base + mushinstorm::kWeatherMaker, &maker) && maker >= 0x10000;
    MakerRead m;
    const bool read = makerOk && ReadMaker(maker, &m);
    const bool held = g_requestId >= 0;
    const bool sameMaker = makerOk && maker == g_requestMaker;
    const bool listed = held && sameMaker && read && Listed(m, g_requestId);
    const Ask ask = WeatherStep(s.on, s.weather, held, g_requestKind, sameMaker, listed,
                                g_weatherOk.load(std::memory_order_relaxed), world && read);
    switch (ask) {
        case Ask::None:
            return;
        case Ask::Forget:
            Log("%s: weather: our %s request %d is gone (%s): asked again", kName,
                KindName(g_requestKind), g_requestId,
                sameMaker ? "the game dropped it" : "a new weather maker, a load?");
            g_requestId = -1;
            g_requestKind = -1;
            g_requestMaker = 0;
            g_nextAddAt = 0;
            return;
        case Ask::Remove: {
            const bool ok = CallRemove(base, maker, g_requestId);
            Log("%s: weather: our %s request %d %s: the game's weather picks its own again",
                kName, KindName(g_requestKind), g_requestId,
                ok ? "taken away" : "NOT taken away (an exception)");
            g_requestId = -1;
            g_requestKind = -1;
            g_requestMaker = 0;
            g_nextAddAt = 0;
            return;
        }
        case Ask::Add: {
            if (now < g_nextAddAt) return;
            g_nextAddAt = now + kAddRetryMs;
            int id = -1;
            if (!CallAdd(base, maker, s.weather, &id)) {
                Log("%s: weather: asking the game's weather maker for %s FAILED (an exception)",
                    kName, KindName(s.weather));
            } else if (id < 0) {
                Log("%s: weather: the game's weather maker is full (8 requests): no %s yet, "
                    "asked again in %.0f s",
                    kName, KindName(s.weather), kAddRetryMs / 1000.0);
            } else {
                g_requestMaker = maker;
                g_requestId = id;
                g_requestKind = s.weather;
                Log("%s: weather: the game's weather maker %llX asked for %s (priority %d, over "
                    "the game's 1 and 2, under Mushin's Thunder %d; blended): request %d%s",
                    kName, static_cast<unsigned long long>(maker), KindName(s.weather), kPriority,
                    mushinstorm::kRequestPriority, id,
                    m.disabled ? " (DISABLE_WEATHER is on: the game ignores requests now)" : "");
            }
            return;
        }
    }
}

// --- The sun's override ("sun <h>", the game's thread) --------------------------------------

void SunTick(uintptr_t state, const Settings& s, const TimeRead& t, bool readOk) {
    const bool want = SunWanted(s) && !g_sunRefused;
    const bool nightHolds = mushin::NightHoldsSun();
    const Sun step =
        SunStep(want, g_sunHeld, t.override_, nightHolds,
                readOk && g_sunOk.load(std::memory_order_relaxed));
    char at[8];
    switch (step) {
        case Sun::None:
        case Sun::Yield:
            break;
        case Sun::Refuse:
            g_sunRefused = true;
            Log("%s: sun: the game's own sun override is on (photo mode?): not taken; "
                "sunshine.txt again to retry",
                kName);
            break;
        case Sun::Take:
            g_sunKeptByte = t.override_;
            g_sunKeptHour = t.sunHour;
            if (WriteSun(state, 1, Wrap(s.hour))) {
                g_sunHeld = true;
                Clock(s.hour, at);
                Log("%s: sun: the game's sun override taken (it was %u, %.2f h): the sun at %s; %s",
                    kName, static_cast<unsigned>(t.override_), t.sunHour, at,
                    s.time == Time::Hold ? "still: the held clock's steps no longer move the sun"
                                         : "the world's clock is not touched");
            } else {
                g_sunRefused = true;
                Log("%s: sun: writing the sun's override FAILED (an exception)", kName);
            }
            break;
        case Sun::Write:
            if (t.override_ != 1 || t.sunHour != Wrap(s.hour)) WriteSun(state, 1, Wrap(s.hour));
            break;
        case Sun::Release: {
            const bool ok = WriteSun(state, g_sunKeptByte, g_sunKeptHour);
            g_sunHeld = false;
            float clockHour = 0.0f;
            ClockHour(t.clock, &clockHour);
            Clock(clockHour, at);
            Log("%s: sun: %s: the sun follows the world's clock again (%s)", kName,
                ok ? "the game's sun override given back" : "giving it back FAILED (an exception)",
                at);
            break;
        }
    }
    g_sunHeldShared.store(g_sunHeld, std::memory_order_relaxed);
    g_sunHourShared.store(Wrap(s.hour), std::memory_order_relaxed);
}

void ProbeLog(uintptr_t base, const TimeRead& t, bool readOk, bool world) {
    char clock[8], sun[8];
    float clockHour = 0.0f;
    const bool clockOk = readOk && ClockHour(t.clock, &clockHour);
    Clock(clockHour, clock);
    Clock(t.sunHour, sun);
    char line[1024];
    int at = 0;
    if (readOk) {
        at = std::snprintf(line, sizeof(line),
                           "%s probe: clock %s (%.5f%s, day %d, period %d, rate %.3f); sun "
                           "override %u at %s; world %s",
                           kName, clockOk ? clock : "??", static_cast<double>(t.clock),
                           clockOk ? "" : " NOT a fraction", t.day, t.period,
                           static_cast<double>(t.rate), static_cast<unsigned>(t.override_), sun,
                           world ? "up" : "not up (no Jin)");
    } else {
        at = std::snprintf(line, sizeof(line), "%s probe: the time-of-day state UNREADABLE", kName);
    }
    uintptr_t maker = 0;
    MakerRead m;
    if (ReadPointer(base + mushinstorm::kWeatherMaker, &maker) && maker >= 0x10000 &&
        ReadMaker(maker, &m)) {
        at += std::snprintf(line + at, sizeof(line) - at,
                            "; weather maker %llX, DISABLE_WEATHER %u, %d request(s)",
                            static_cast<unsigned long long>(maker),
                            static_cast<unsigned>(m.disabled), m.count);
        const int n = m.count < 0 ? 0 : (m.count > kListMost ? kListMost : m.count);
        for (int i = 0; i < n && at > 0 && at < static_cast<int>(sizeof(line)) - 96; ++i) {
            const Request& r = m.list[i];
            at += std::snprintf(line + at, sizeof(line) - at,
                                " [prio %d id %d %s applied %d blend %d mode %d%s]", r.priority,
                                r.id, KindName(r.kind), r.applied, r.blend, r.mode,
                                r.id == g_requestId && maker == g_requestMaker ? " OURS" : "");
        }
        if (!n) at += std::snprintf(line + at, sizeof(line) - at, " (the game's own pick)");
    } else if (at > 0 && at < static_cast<int>(sizeof(line))) {
        std::snprintf(line + at, sizeof(line) - at, "; no weather maker");
    }
    Log("%s; clock writes so far %u", line, g_clockWrites);
    if (readOk && !g_periodsLogged) {
        g_periodsLogged = true;
        char p[kPeriods][8];
        for (int i = 0; i < kPeriods; ++i) Clock(t.periodStart[i] * 24.0f, p[i]);
        Log("%s probe: the clock's 4 periods start at %s, %s, %s, %s (fractions %.4f %.4f %.4f "
            "%.4f)",
            kName, p[0], p[1], p[2], p[3], static_cast<double>(t.periodStart[0]),
            static_cast<double>(t.periodStart[1]), static_cast<double>(t.periodStart[2]),
            static_cast<double>(t.periodStart[3]));
    }
}

}  // namespace

void Install(uintptr_t base) {
    g_base.store(base, std::memory_order_relaxed);
    const bool read = BytesSame(base + kStepRead, kStepReadBytes, sizeof(kStepReadBytes));
    const bool tail = BytesSame(base + kStepTail, kStepTailBytes, sizeof(kStepTailBytes));
    const bool store = BytesSame(base + kSetTimeStore, kSetTimeStoreBytes, sizeof(kSetTimeStoreBytes));
    // The step is given the state (+0x4C4B76: lea rcx, [rip+0xFE8DF3] -> +0x14AD970).
    static constexpr uint8_t kStepCall[12] = {0x48, 0x8D, 0x0D, 0xF3, 0x8D, 0xFE, 0x00,
                                              0xE8, 0x3E, 0x5A, 0x19, 0x00};
    const bool call = BytesSame(base + 0x4C4B76, kStepCall, sizeof(kStepCall));
    g_clockOk.store(read && tail && store && call, std::memory_order_relaxed);
    // The sun's read of the override (MushinNight.h kSunRead).
    static constexpr uint8_t kSunRead[18] = {0x80, 0x3E, 0x00, 0xF3, 0x0F, 0x10, 0xB6, 0xE0, 0x00,
                                             0x00, 0x00, 0x74, 0x0D, 0xF3, 0x0F, 0x10, 0x76, 0x04};
    const bool sunRead = BytesSame(base + 0x65B3EE, kSunRead, sizeof(kSunRead));
    g_sunOk.store(sunRead && call, std::memory_order_relaxed);
    const bool add = BytesSame(base + mushinstorm::kWeatherAdd, mushinstorm::kWeatherAddBytes,
                               sizeof(mushinstorm::kWeatherAddBytes));
    const bool remove = BytesSame(base + mushinstorm::kWeatherRemove,
                                  mushinstorm::kWeatherRemoveBytes,
                                  sizeof(mushinstorm::kWeatherRemoveBytes));
    const bool maker = BytesSame(base + mushinstorm::kWeatherMakerStore,
                                 mushinstorm::kWeatherMakerStoreBytes,
                                 sizeof(mushinstorm::kWeatherMakerStoreBytes));
    g_weatherOk.store(add && remove && maker, std::memory_order_relaxed);
    Log("%s: the clock's step (+0x4C4B76 -> +0x65A5C0: reads +0xE0 at +0x65A780, SetTime at "
        "+0x65A7F6, its store at +0x65A1D8) %s; the sun's override read (+0x65B3EE) %s; the "
        "weather maker's Add %s, Remove %s, pointer %s: sunshine.txt can hold %s",
        kName, g_clockOk.load() ? "found" : "NOT found", sunRead ? "found" : "NOT found",
        add ? "found" : "NOT found", remove ? "found" : "NOT found", maker ? "found" : "NOT found",
        g_clockOk.load() && g_weatherOk.load() ? "the clock and the weather"
        : g_clockOk.load()                     ? "the clock only (no weather)"
        : g_weatherOk.load()                   ? "the weather only (no clock)"
                                               : "nothing");
}

void SetSettings(bool exists, const std::string& text) {
    const Settings next = Parse(exists, text);
    {
        std::lock_guard lock(g_lock);
        if (g_known && Same(next, g_settings)) return;
        const bool first = !g_known;
        g_known = true;
        g_settings = next;
        g_version.fetch_add(1, std::memory_order_relaxed);
        worldlook::NoteUser(0, next.on);
        if (first && !exists) return;  // no file at start: nothing to say
    }
    if (!exists) {
        Log("%s: sunshine.txt removed: OFF (the game's clock, given back, and its weather)", kName);
        return;
    }
    if (!next.on) {
        Log("%s: sunshine.txt says off: OFF (the game's clock and weather)%s", kName,
            next.probe ? "; probe still logging" : "");
        return;
    }
    char time[96];
    Log("%s: sunshine.txt ON: %s; weather %s%s; probe %s", kName, TimeWords(next, time),
        KindName(next.weather),
        next.weather >= 0 ? " (asked of the game's weather maker; Mushin's storm still wins)" : "",
        next.probe ? "every few s" : "off");
    if (next.probe) Log("%s: probe every %.1f s", kName, next.probeMs / 1000.0);
}

void Tick() {
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!base) return;
    Settings s;
    {
        std::lock_guard lock(g_lock);
        s = g_settings;
    }
    const uint32_t version = g_version.load(std::memory_order_relaxed);
    if (version != g_seenVersion) {
        g_seenVersion = version;
        g_sunRefused = false;  // a new sunshine.txt tries the sun's override again
        g_nextAddAt = 0;
        g_nextMakerAt = 0;
    }
    // Nothing on and nothing of ours left: nothing to do.
    if (!s.on && !s.probe && g_requestId < 0 && !g_sunHeld && !g_gameClock.kept()) return;
    const uint64_t now = GetTickCount64();
    uintptr_t hero = 0;
    const bool world = ReadPointer(base + kLocalHero, &hero) && hero >= 0x10000;
    const uintptr_t state = base + kState;
    TimeRead t;
    const bool readOk = ReadTime(state, &t);
    // The world look's gate (WorldLook.h): closed in the prologue, the title, a cutscene or a
    // load. Closed, ours acts as off: the clock given back, the sun's override given back, our
    // weather request taken away, so the game's scene has its own light (bouts 254-256).
    const bool open = worldlook::Allowed();
    // fix/ship-flicker: the sun stays pinned through a load or a menu (no sun snap at each one).
    const bool keepSun = KeepSunThroughGate(SunWanted(s), open, worldlook::ClosedForLoad());
    // fix/weather-through-menus: our weather request kept through a menu or a fast travel too.
    const bool keepWeather = KeepWeatherThroughGate(s.on && s.weather >= 0, open, worldlook::ClosedForLoad());
    if (s.on && open != g_gateOpen) {
        Log("%s: %s (%s)%s%s", kName,
            open ? "on again: the world look's gate is open"
                 : "held back: the world look's gate is closed; the game's clock, sun and weather",
            open ? "play" : worldlook::WhyNow(),
            keepSun ? "; the sun's override kept at the held hour (no sun snap)" : "",
            keepWeather ? "; our weather request kept (no rain or wet roads from the game's own weather)" : "");
    }
    g_gateOpen = open;
    const Settings sunSettings = s;
    if (!open) s.on = false;

    // The game's own clock: given back once ours no longer holds it (off, or the gate closed).
    float clockRead = 0.0f;
    const bool clockReadOk = readOk && ClockHour(t.clock, &clockRead);
    const bool clockOurs = s.on && (s.time == Time::Hold || s.time == Time::Window) &&
                           g_clockOk.load(std::memory_order_relaxed);
    if (!clockOurs && g_gameClock.kept() && clockReadOk) {
        float back = 0.0f;
        char a[8], b[8];
        Clock(clockRead, a);
        if (g_gameClock.Release(clockRead, &back) && WriteClock(state, Fraction(back))) {
            Clock(back, b);
            Log("%s: clock: given back to the game: from %s to its own %s", kName, a, b);
            t.clock = Fraction(back);
        } else {
            Log("%s: clock: given back to the game at %s (its own already)", kName, a);
        }
    } else if (clockOurs && world && clockReadOk) {
        g_gameClock.Note(clockRead);
    }

    // The world's clock (Hold, Window): written back when it has run off; the next tick of the
    // game's step takes it and SetTime fires the period's events as for the game's own change.
    float clockHour = 0.0f, to = 0.0f;
    if (s.on && world && readOk && g_clockOk.load(std::memory_order_relaxed) &&
        ClockHour(t.clock, &clockHour) && ClockWrite(s, clockHour, &to)) {
        if (WriteClock(state, Fraction(to))) {
            ++g_clockWrites;
            g_gameClock.Wrote(to);
            // The creep back in Hold (kHoldStep, a few times a second): logged only when it jumps.
            if (Apart(clockHour, to) > 0.25f && now >= g_nextJumpLogAt) {
                g_nextJumpLogAt = now + 5000;
                char a[8], b[8];
                Clock(clockHour, a);
                Clock(to, b);
                Log("%s: clock: the world's clock set from %s to %s (period %d before; the game's "
                    "step takes it next tick)",
                    kName, a, b, t.period);
            }
        }
    }
    SunTick(state, keepSun ? sunSettings : s, t, readOk && world);
    WeatherTick(base, keepWeather ? sunSettings : s, now, world);
    if (s.probe && now >= g_nextProbeAt) {
        g_nextProbeAt = now + s.probeMs;
        ProbeLog(base, t, readOk, world);
    }
}

bool HoldsSun(float* hour) {
    if (!g_sunHeldShared.load(std::memory_order_relaxed)) return false;
    *hour = g_sunHourShared.load(std::memory_order_relaxed);
    return true;
}

// The feature table's row (docs/FEATURE-BASE.md P4): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "sunshine"; }
    // The world's clock held in daytime and the weather asked Clear, before Mushin's storm and
    // night (they still win while the focus lasts).
    void OnBlend(const feature::BlendCtx&) override {
        sunshine::Tick();
    }
    // Optional: sunshine.txt's clock, sun and weather, each checked by its bytes.
    bool Install(const feature::InstallCtx& c) override {
        sunshine::Install(c.base);
        return true;
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // sunshine.txt: the Eternal Sunshine switch (Sunshine.h): on while it is there, the world's
        // clock held at 12:00 and the weather Clear; its words ("hour 12", "weather clear",
        // "off", "probe") on any line.
        {
            switches::Stream file(v.Dir(), L"sunshine.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            sunshine::SetSettings(exists, text);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::sunshine
