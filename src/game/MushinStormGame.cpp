#include "game/MushinStormGame.h"
#include "feature/Feature.h"
#include "game/Mushin.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/CameraProbe.h"
#include "game/MushinGame.h"
#include "game/MushinNight.h"
#include "game/MushinStorm.h"
#include "game/MushinWind.h"
#include "game/SteadyRender.h"
#include "game/SunshineGame.h"
#include "xr/HeadTracking.h"

// Mushin's storm (MushinStorm.h has the rules and the static notes). The owner, 2026-12-06:
// "When mushin activates make it cloudy and stormy, and make lightning strikes hit very close
// to where all the action is. And then once the sword gets put back in, or it gets disabled,
// everything goes back to normal."
namespace tsv::mushin {
namespace {

constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin (StandoffWatch.h)
constexpr int kMostFoes = 48;
// The focus is believed gone when Active() stays false this long while the sky is closing or
// closed, without StormEnd (a missed end must never leave the storm on).
constexpr uint64_t kLostFocusMs = 600;
// Jin's feet below his eyes (cm), for a strike's height when an effect is played there.
constexpr float kEyeHeight = 160.0f;

std::mutex g_lock;  // the settings and the envelope
mushinstorm::Settings g_settings;
mushinstorm::Envelope g_envelope;
uint64_t g_startedAt = 0;  // GetTickCount64 as the storm began (the last Begin)

// InstallStorm: which of kLook were found by name (bit i), and the particle spawn.
std::atomic<uint32_t> g_found{0};
std::atomic<bool> g_installed{false};
std::atomic<bool> g_spawnOk{false};
std::atomic<bool> g_weatherOk{false};  // the weather maker's Add, Remove and pointer matched

// The game's thread only (ApplyStorm).
uint64_t g_nextStrikeAt = 0;  // real ms; 0: not scheduled (the first comes as the sky closes)
uint64_t g_flashAt = 0;       // the last strike, real ms
uint64_t g_lostSince = 0;     // Active() first seen false while the storm is on
uint64_t g_stormFor = 0;      // the storm these belong to (its start)
uint32_t g_strikes = 0;
bool g_writing = false;       // the last blend was written
// The weather request (MushinStorm.h "The game's weather maker"): the maker it was made on and
// its id (-1: none stands), and whether this storm asked already.
uintptr_t g_requestMaker = 0;
int g_requestId = -1;
bool g_askedThisStorm = false;
mushinstorm::Rolls g_rolls{0};

// The night (MushinNight.h): its settings and ramp (under g_lock), and what InstallStorm found.
mushinnight::Settings g_night;
mushinstorm::Envelope g_nightEnvelope;
uint64_t g_nightStartedAt = 0;
std::atomic<bool> g_nightOk{false};      // the sun's override and the clock checked
std::atomic<uint32_t> g_darkFound{0};    // which of kDark were found by name (bit i)
// The game's thread only (ApplyNight).
bool g_nightHeld = false;                // the sun's override is ours now
std::atomic<bool> g_nightHeldShared{false};  // the same, for sunshine (SunshineGame.cpp)
mushinnight::Kept g_nightKept;           // the game's byte and hour before it
int g_nightWay = 1;
uint64_t g_nightFor = 0;                 // the night these belong to (its start)
uint64_t g_nightLostSince = 0;
bool g_nightRefused = false;             // this night found the game's own override on

// The night's ramp times, in the storm's Envelope's terms.
mushinstorm::Settings NightTimes(const mushinnight::Settings& n) {
    mushinstorm::Settings t;
    t.riseMs = n.riseMs;
    t.easeMs = n.easeMs;
    return t;
}

bool ReadPointer(uintptr_t address, uintptr_t* out) {
    __try {
        *out = *reinterpret_cast<const uintptr_t*>(address);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The exe's own name of parameter `id` is `name` (the table +0x181E2D0, SteadyRender.h).
bool NameIs(uintptr_t base, int id, const char* name) {
    __try {
        const auto* table = reinterpret_cast<const char* const*>(base + steady::kNamesTable);
        const char* got = table[id];
        return got && std::strcmp(got, name) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SpawnBytesSame(uintptr_t base) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(base + mushinwind::kTriggerAt),
                           mushinwind::kTriggerAtBytes, sizeof(mushinwind::kTriggerAtBytes)) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool BytesSame(uintptr_t at, const uint8_t* bytes, size_t size) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(at), bytes, size) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct EffectTag {
    int32_t ref;  // 0: static, the game never counts or frees it
    char text[28];
};
alignas(8) EffectTag g_effectTag = {0, "tsushimavr: Mushin's storm"};
const void* g_effectTagSlot = &g_effectTag;

using TriggerAtFn = void(__fastcall*)(uintptr_t owner, const void* const* tag, uint64_t effect,
                                      const float* position);

using WeatherAddFn = int(__fastcall*)(uintptr_t maker, int priority, int kind, int blend,
                                     int mode, const void* const* tag);
using WeatherRemoveFn = void(__fastcall*)(uintptr_t maker, int id);

// No C++ objects here (__try). False on an exception; `*id` the game's answer (-1: full).
bool CallWeatherAdd(uintptr_t base, uintptr_t maker, int* id) {
    __try {
        const auto add = reinterpret_cast<WeatherAddFn>(base + mushinstorm::kWeatherAdd);
        *id = add(maker, mushinstorm::kRequestPriority, mushinstorm::kThunder,
                  mushinstorm::kRequestBlend, mushinstorm::kRequestMode, &g_effectTagSlot);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallWeatherRemove(uintptr_t base, uintptr_t maker, int id) {
    __try {
        const auto remove = reinterpret_cast<WeatherRemoveFn>(base + mushinstorm::kWeatherRemove);
        remove(maker, id);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's thread: the game's own Thunder asked for as the storm rises, taken away as it
// eases (MushinStorm.h WeatherAsk). A maker that is not the one the request was made on (a
// load made a new one) has no request of ours: it is forgotten, never removed there.
void AskWeather(uintptr_t base, const mushinstorm::Settings& s, bool rising) {
    const bool usable = g_weatherOk.load(std::memory_order_relaxed);
    const mushinstorm::Ask ask =
        mushinstorm::WeatherAsk(rising, s.rain, usable, g_requestId >= 0, g_askedThisStorm);
    if (ask == mushinstorm::Ask::None) return;
    uintptr_t maker = 0;
    const bool read = ReadPointer(base + mushinstorm::kWeatherMaker, &maker) && maker >= 0x10000;
    if (ask == mushinstorm::Ask::Add) {
        g_askedThisStorm = true;
        int id = -1;
        if (!read) {
            Log("%s: storm: the game's weather maker is not there (no world?): no Thunder asked",
                kName);
        } else if (!CallWeatherAdd(base, maker, &id)) {
            Log("%s: storm: asking the game's weather maker for Thunder FAILED (an exception)",
                kName);
        } else if (id < 0) {
            Log("%s: storm: the game's weather maker is full (8 requests): no Thunder", kName);
        } else {
            g_requestMaker = maker;
            g_requestId = id;
            Log("%s: storm: the game's weather maker %llX asked for Thunder (priority %d, blended): "
                "request %d (the place's weather may have no Thunder: then it stays)",
                kName, static_cast<unsigned long long>(maker), mushinstorm::kRequestPriority, id);
        }
        return;
    }
    const int id = g_requestId;
    g_requestId = -1;
    if (!read || maker != g_requestMaker) {
        Log("%s: storm: the weather maker changed (a load?): request %d forgotten, not removed",
            kName, id);
        return;
    }
    const bool ok = CallWeatherRemove(base, maker, id);
    Log("%s: storm: the Thunder request %d %s: the game's weather picks its own again", kName, id,
        ok ? "taken away" : "NOT taken away (an exception)");
}

// No C++ objects here (__try).
bool CallTriggerAt(uintptr_t base, uintptr_t owner, uint64_t effect, const float* position) {
    __try {
        const auto trigger = reinterpret_cast<TriggerAtFn>(base + mushinwind::kTriggerAt);
        trigger(owner, &g_effectTagSlot, effect, position);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's thread: one strike near the action (MushinStorm.h PickStrike), its flash from now
// on, its rumble, and the game's effect at its place when mushin.txt names one.
void StrikeNow(uintptr_t base, const mushinstorm::Settings& s, uint64_t now) {
    static debugtools::NearFoe listed[kMostFoes];
    mushinstorm::Foe foes[kMostFoes];
    debugtools::FoeCount counted;
    const int n = debugtools::AllFoesNear(listed, kMostFoes, s.nearCm, &counted);
    for (int i = 0; i < n; ++i) {
        foes[i].dx = listed[i].dx;
        foes[i].dy = listed[i].dy;
        foes[i].dz = listed[i].dz;
    }
    const float r1 = g_rolls.Next(), r2 = g_rolls.Next(), r3 = g_rolls.Next();
    const mushinstorm::Strike at = mushinstorm::PickStrike(foes, n, s, r1, r2, r3);
    const float distance = std::sqrt(at.dx * at.dx + at.dy * at.dy);
    const uint32_t wait = mushinstorm::NextWait(s, g_rolls.Next());
    g_nextStrikeAt = now + wait;
    g_flashAt = now;
    ++g_strikes;
    const float rumble = mushinstorm::Rumble(distance, s);
    xr::CuePulse(rumble, 160);
    const char* played = "no effect (no \"bolts effect <hex>\")";
    if (s.effect) {
        uintptr_t jin = 0;
        camera::EyePose eye{};
        if (!g_spawnOk.load(std::memory_order_relaxed)) {
            played = "the effect NOT played (the spawn's bytes differ)";
        } else if (!ReadPointer(base + kLocalHero, &jin) || jin < 0x10000) {
            played = "the effect NOT played (no Jin)";
        } else if (!camera::GetEyePose(&eye) || GetTickCount64() - eye.tickMs >= 1000) {
            played = "the effect NOT played (no eye pose)";
        } else {
            alignas(16) float place[4] = {eye.position[0] + at.dx, eye.position[1] + at.dy,
                                          eye.position[2] - kEyeHeight + at.dz, 1.0f};
            played = CallTriggerAt(base, jin, s.effect, place) ? "the effect played"
                                                               : "the effect FAILED (an exception)";
        }
    }
    if (at.foe >= 0) {
        const float fx = at.dx - foes[at.foe].dx, fy = at.dy - foes[at.foe].dy;
        Log("%s: storm: LIGHTNING %u, %.1f m from Jin, %.1f m beside enemy %llX (%d within %.0f "
            "m); rumble %.2f; %s; next in %.1f s",
            kName, g_strikes, distance / 100.0f, std::sqrt(fx * fx + fy * fy) / 100.0f,
            static_cast<unsigned long long>(listed[at.foe].who), n, s.nearCm / 100.0f, rumble,
            played, wait / 1000.0);
    } else {
        Log("%s: storm: LIGHTNING %u, %.1f m from Jin (no enemy within %.0f m: round him); rumble "
            "%.2f; %s; next in %.1f s",
            kName, g_strikes, distance / 100.0f, s.nearCm / 100.0f, rumble, played, wait / 1000.0);
    }
}

// --- The night (MushinNight.h) ----------------------------------------------------------------

// The instruction at base+`at` begins with `bytes` and its displacement (`dispAt` bytes in, the
// instruction `length` long) points at base+`want`. No C++ objects here (__try).
bool RipIs(uintptr_t base, uintptr_t at, const uint8_t* bytes, size_t size, size_t dispAt,
           size_t length, uintptr_t want) {
    __try {
        if (std::memcmp(reinterpret_cast<const void*>(base + at), bytes, size) != 0) return false;
        int32_t disp = 0;
        std::memcpy(&disp, reinterpret_cast<const void*>(base + at + dispAt), 4);
        return mushinnight::RipTarget(at, length, disp) == want;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The state's byte, hour and clock (false on an exception).
bool ReadNight(uintptr_t state, uint8_t* byte, float* hour, float* clock) {
    __try {
        *byte = *reinterpret_cast<const volatile uint8_t*>(state + mushinnight::kOverrideAt);
        *hour = *reinterpret_cast<const volatile float*>(state + mushinnight::kHourAt);
        *clock = *reinterpret_cast<const volatile float*>(state + mushinnight::kClockAt);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The hour first, then the byte (the sun's read takes the byte, then the hour: never ours with
// a stale hour); on the way back the byte first, then the hour.
bool WriteNight(uintptr_t state, uint8_t byte, float hour) {
    __try {
        auto* b = reinterpret_cast<volatile uint8_t*>(state + mushinnight::kOverrideAt);
        auto* h = reinterpret_cast<volatile float*>(state + mushinnight::kHourAt);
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

const char* WayName(int way) { return way >= 0 ? "forward, through the evening" : "back"; }

// "HH:MM" of an hour.
void Clock(float hour, char (&out)[8]) {
    const int minutes = static_cast<int>(mushinnight::Wrap(hour) * 60.0f + 0.5f) % (24 * 60);
    std::snprintf(out, sizeof(out), "%02d:%02d", minutes / 60, minutes % 60);
}

// Once per night: the game's exposure and light values as the night begins (how dark a night
// of the period's own weather comes out is not known statically).
void LogNightValues(const uint8_t* set) {
    struct Shown {
        int id;
        const char* name;
    };
    constexpr Shown kShown[] = {{0, "EXPOSURE"},          {66, "EXPOSURE_MIN"},
                                {67, "EXPOSURE_MAX"},     {83, "SUN_BRIGHTNESS"},
                                {85, "MOON_BRIGHTNESS"},  {208, "SKY_EXPOSURE_BIAS"}};
    char line[384];
    size_t at = 0;
    for (const Shown& s : kShown) {
        if (at >= sizeof(line) - 48) break;
        if (!steady::EntryIs(set, s.id, steady::Float)) {
            at += std::snprintf(line + at, sizeof(line) - at, " %s ?", s.name);
            continue;
        }
        float v = 0.0f;
        std::memcpy(&v, set + static_cast<size_t>(s.id) * steady::kEntry, 4);
        at += std::snprintf(line + at, sizeof(line) - at, " %s %g", s.name, v);
    }
    int32_t adaptType = -1;
    uint8_t adapt = 0;
    std::memcpy(&adaptType, set + 2 * steady::kEntry + steady::kTypeAt, 4);
    std::memcpy(&adapt, set + 2 * steady::kEntry, 1);
    Log("%s: night: the game's values as it begins:%s; EXPOSURE_ADAPTATION %u (type %d)", kName,
        line, static_cast<unsigned>(adapt), adaptType);
}

// The game's thread, each blend (ApplyStorm): the night's ramp, the sun's override taken,
// written and given back, and "night dark"'s values written into `set`. Returns the night's
// weight now (0: none), for the storm's flashes.
float ApplyNight(uint8_t* set, uint64_t now) {
    mushinnight::Settings n;
    float weight = 0.0f;
    uint64_t started = 0;
    {
        std::lock_guard lock(g_lock);
        // A missed end never leaves the night on: the focus gone this long brings the day back.
        if (g_nightEnvelope.Rising()) {
            if (Active()) {
                g_nightLostSince = 0;
            } else if (!g_nightLostSince) {
                g_nightLostSince = now;
            } else if (now - g_nightLostSince >= kLostFocusMs) {
                g_nightEnvelope.End(now, NightTimes(g_night), false);
                Log("%s: night: the focus is gone without its end (%.1f s): the game's sun comes "
                    "back in %.1f s",
                    kName, (now - g_nightLostSince) / 1000.0, g_night.easeMs / 1000.0);
            }
        }
        g_nightEnvelope.Over(now);
        n = g_night;
        weight = g_nightEnvelope.Weight(now);
        started = g_nightStartedAt;
    }
    if (!g_nightHeld && !(weight > 0.0f)) return 0.0f;
    if (g_nightFor != started) {
        g_nightFor = started;
        g_nightRefused = false;
        g_nightLostSince = 0;
    }
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const uintptr_t state = base + mushinnight::kState;
    uint8_t byte = 0;
    float hour = 0.0f, clock = 0.0f, clockHour = 0.0f;
    const bool read = ReadNight(state, &byte, &hour, &clock);
    bool clockOk = read && mushinnight::ClockHour(clock, &clockHour);
    // sunshine.txt's "sun <h>" holds the override (SunshineGame.h HoldsSun): the night takes it
    // from that hour (not the clock's) and gives back sunshine's byte and hour as they were.
    uint8_t seen = byte;
    float sunHour = 0.0f;
    if (read && sunshine::HoldsSun(&sunHour)) {
        seen = 0;
        clockHour = sunHour;
        clockOk = true;
    }
    const bool usable = g_nightOk.load(std::memory_order_relaxed) && clockOk;
    const float w = g_nightRefused ? 0.0f : weight;
    char at[8], to[8];
    switch (mushinnight::Next(w, g_nightHeld, seen, usable)) {
        case mushinnight::Step::None:
            break;
        case mushinnight::Step::Refuse:
            g_nightRefused = true;
            Log("%s: night: the game's own sun override is on (photo mode?): no night this time",
                kName);
            break;
        case mushinnight::Step::Take: {
            g_nightKept = {byte, hour};
            g_nightWay = mushinnight::Way(clockHour, n.hour);
            const float h = mushinnight::NightHour(clockHour, n.hour, weight, g_nightWay);
            if (WriteNight(state, 1, h)) {
                g_nightHeld = true;
                g_nightHeldShared.store(true, std::memory_order_relaxed);
                Clock(clockHour, at);
                Clock(n.hour, to);
                Log("%s: night: the game's sun override taken (it was %u, %.2f h): the sun goes "
                    "from the clock's %s to %s (%s) in %.1f s; the world's clock is not touched",
                    kName, static_cast<unsigned>(byte), hour, at, to, WayName(g_nightWay),
                    n.riseMs / 1000.0);
                LogNightValues(set);
            } else {
                g_nightRefused = true;
                Log("%s: night: writing the sun's override FAILED (an exception): no night", kName);
            }
            break;
        }
        case mushinnight::Step::Write: {
            // The clock unreadable for a moment: the last hour stays.
            if (clockOk) {
                WriteNight(state, 1,
                           mushinnight::NightHour(clockHour, n.hour, weight, g_nightWay));
            }
            break;
        }
        case mushinnight::Step::Release: {
            const bool ok = WriteNight(state, g_nightKept.byte, g_nightKept.hour);
            g_nightHeld = false;
            g_nightHeldShared.store(false, std::memory_order_relaxed);
            Clock(clockHour, at);
            Log("%s: night: %s after %.1f s: the game's sun is its own again at the clock's %s",
                kName, ok ? "the sun's override given back as it was" : "giving the override "
                           "back FAILED (an exception)",
                (now - started) / 1000.0, at);
            break;
        }
    }
    // "night dark": the environment's values, weighted as the sun (none at weight 0).
    if (n.look == mushinnight::Look::Dark && g_nightHeld && weight > 0.0f) {
        const uint32_t found = g_darkFound.load(std::memory_order_relaxed);
        for (int i = 0; i < mushinnight::kDarkCount; ++i) {
            if (!(found & (1u << i))) continue;
            const mushinnight::Value& v = mushinnight::kDark[i];
            if (!steady::EntryIs(set, v.id, steady::Float)) continue;
            uint8_t* e = set + static_cast<size_t>(v.id) * steady::kEntry;
            float game = 0.0f;
            std::memcpy(&game, e, 4);
            const float out = mushinnight::ApplyDark(v, game, weight);
            if (out != game) std::memcpy(e, &out, 4);
        }
    }
    return g_nightHeld ? weight : 0.0f;
}

}  // namespace

bool NightHoldsSun() { return g_nightHeldShared.load(std::memory_order_relaxed); }

bool StormWrites() { return g_writing; }

void InstallStorm(uintptr_t base) {
    uint32_t found = 0;
    int count = 0;
    char missing[256] = "";
    size_t at = 0;
    for (int i = 0; i < mushinstorm::kLookCount; ++i) {
        const mushinstorm::Look& l = mushinstorm::kLook[i];
        if (NameIs(base, l.id, l.name)) {
            found |= 1u << i;
            ++count;
        } else if (at < sizeof(missing) - 40) {
            at += std::snprintf(missing + at, sizeof(missing) - at, " %s(%d)", l.name, l.id);
        }
    }
    const bool spawn = SpawnBytesSame(base);
    const bool add = BytesSame(base + mushinstorm::kWeatherAdd, mushinstorm::kWeatherAddBytes,
                               sizeof(mushinstorm::kWeatherAddBytes));
    const bool remove = BytesSame(base + mushinstorm::kWeatherRemove,
                                  mushinstorm::kWeatherRemoveBytes,
                                  sizeof(mushinstorm::kWeatherRemoveBytes));
    const bool store = BytesSame(base + mushinstorm::kWeatherMakerStore,
                                 mushinstorm::kWeatherMakerStoreBytes,
                                 sizeof(mushinstorm::kWeatherMakerStoreBytes));
    g_weatherOk.store(add && remove && store, std::memory_order_relaxed);
    Log("%s: storm: the game's weather maker: Add (+0x%X) %s, Remove (+0x%X) %s, its pointer's "
        "store (+0x%X) %s: %s",
        kName, static_cast<unsigned>(mushinstorm::kWeatherAdd), add ? "found" : "NOT found",
        static_cast<unsigned>(mushinstorm::kWeatherRemove), remove ? "found" : "NOT found",
        static_cast<unsigned>(mushinstorm::kWeatherMakerStore), store ? "found" : "NOT found",
        add && remove && store ? "the storm asks it for Thunder (the game's rain and bolts)"
                               : "no Thunder asked (the sky and flashes only)");
    // The night (MushinNight.h): the sun's read of the override, the game's two setters and the
    // sun's update naming the same state, and the clock's getter naming its clock.
    {
        namespace mn = mushinnight;
        const bool sunRead = BytesSame(base + mn::kSunRead, mn::kSunReadBytes,
                                       sizeof(mn::kSunReadBytes));
        const bool setOverride =
            RipIs(base, mn::kSetOverride, mn::kSetOverrideBytes, sizeof(mn::kSetOverrideBytes),
                  mn::kSetOverrideDispAt, mn::kSetOverrideLength, mn::kState + mn::kOverrideAt);
        const bool setHour =
            RipIs(base, mn::kSetHour, mn::kSetHourBytes, sizeof(mn::kSetHourBytes),
                  mn::kSetHourDispAt, mn::kSetHourLength, mn::kState + mn::kHourAt);
        const bool update = RipIs(base, mn::kSunUpdateCall, mn::kSunUpdateCallBytes,
                                  sizeof(mn::kSunUpdateCallBytes), mn::kSunUpdateCallDispAt,
                                  mn::kSunUpdateCallLength, mn::kState);
        const bool getHour =
            RipIs(base, mn::kGetHour, mn::kGetHourBytes, sizeof(mn::kGetHourBytes),
                  mn::kGetHourDispAt, mn::kGetHourLength, mn::kState + mn::kClockAt);
        const bool all = sunRead && setOverride && setHour && update && getHour;
        g_nightOk.store(all, std::memory_order_relaxed);
        uint32_t dark = 0;
        int darkCount = 0;
        for (int i = 0; i < mn::kDarkCount; ++i) {
            if (NameIs(base, mn::kDark[i].id, mn::kDark[i].name)) {
                dark |= 1u << i;
                ++darkCount;
            }
        }
        g_darkFound.store(dark, std::memory_order_relaxed);
        Log("%s: night: the sun's override read (+0x%X) %s, SetOverrideSunPosition (+0x%X) %s, "
            "OverrideSunTime (+0x%X) %s, the sun's update (+0x%X) %s, the clock (+0x%X) %s; "
            "\"night dark\"'s values %d of %d found by name: %s",
            kName, static_cast<unsigned>(mn::kSunRead), sunRead ? "found" : "NOT found",
            static_cast<unsigned>(mn::kSetOverride), setOverride ? "found" : "NOT found",
            static_cast<unsigned>(mn::kSetHour), setHour ? "found" : "NOT found",
            static_cast<unsigned>(mn::kSunUpdateCall), update ? "found" : "NOT found",
            static_cast<unsigned>(mn::kGetHour), getHour ? "found" : "NOT found",
            darkCount, mn::kDarkCount,
            all ? "the focus can bring the night (the game's sun override, the world's clock "
                  "untouched)"
                : "no night (another build?)");
    }
    g_found.store(found, std::memory_order_relaxed);
    g_spawnOk.store(spawn, std::memory_order_relaxed);
    g_installed.store(true, std::memory_order_relaxed);
    g_rolls = mushinstorm::Rolls(GetTickCount64() * 0x9E3779B97F4A7C15ull);
    if (count == mushinstorm::kLookCount) {
        Log("%s: storm: found all %d of the weather's parameters by name in the exe's table "
            "(+0x%llX): the focus can bring the storm; the particle spawn (+0x%X) %s",
            kName, count, static_cast<unsigned long long>(steady::kNamesTable),
            static_cast<unsigned>(mushinwind::kTriggerAt),
            spawn ? "found (a strike's effect can be played)" : "NOT found (no strike effects)");
    } else {
        Log("%s: storm: %d of %d of the weather's parameters found by name (+0x%llX); NOT "
            "found:%s%s; the particle spawn (+0x%X) %s",
            kName, count, mushinstorm::kLookCount,
            static_cast<unsigned long long>(steady::kNamesTable), missing,
            count ? " (left out; the rest are used)" : " (another build? no storm)",
            static_cast<unsigned>(mushinwind::kTriggerAt), spawn ? "found" : "NOT found");
    }
}

void SetStormSettings(bool exists, const std::string& text) {
    const mushinstorm::Settings s = mushinstorm::Parse(exists, text);
    const mushinnight::Settings n = mushinnight::Parse(exists, text);
    mushinstorm::Settings was;
    mushinnight::Settings nightWas;
    static bool logged = false;
    {
        std::lock_guard lock(g_lock);
        was = g_settings;
        g_settings = s;
        nightWas = g_night;
        g_night = n;
    }
    if (logged && mushinstorm::Same(was, s) && mushinnight::Same(nightWas, n)) return;
    logged = true;
    if (!n.on) {
        Log("%s: mushin.txt: night off: the focus leaves the game's sun alone", kName);
    } else {
        char to[8];
        Clock(n.hour, to);
        Log("%s: mushin.txt: the focus brings the night (%s, the sun to %s; \"night off\" to "
            "keep the day): down in %.1f s, back in %.1f s (%.1f s for a cutscene, a menu or "
            "death); the game's sun override only, the world's clock untouched",
            kName, n.look == mushinnight::Look::Dark ? "dark" : "moonlit", to,
            n.riseMs / 1000.0, n.easeMs / 1000.0,
            (n.easeMs < mushinnight::kQuickEaseMs ? n.easeMs : mushinnight::kQuickEaseMs) /
                1000.0);
    }
    if (!s.on) {
        Log("%s: mushin.txt: storm off: the focus leaves the game's weather alone", kName);
        return;
    }
    Log("%s: mushin.txt: the focus brings a storm (%.0f%%): the sky closes in %.1f s and opens "
        "in %.1f s (%.1f s for a cutscene, a menu or death); lightning %s",
        kName, s.dark * 100.0f, s.riseMs / 1000.0, s.easeMs / 1000.0,
        (s.easeMs < mushinstorm::kQuickEaseMs ? s.easeMs : mushinstorm::kQuickEaseMs) / 1000.0,
        s.bolts ? "on" : "off (\"bolts off\")");
    if (s.bolts) {
        Log("%s: mushin.txt: lightning every %.1f to %.1f s, beside the enemies within %.0f m "
            "(else round Jin), never within %.1f m of him; %s",
            kName, s.everyLeastMs / 1000.0, s.everyMostMs / 1000.0, s.nearCm / 100.0f,
            s.clearCm / 100.0f, s.effect ? "an effect at each strike" : "no effect ID (flash only)");
    }
}

void StormBegin() {
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_lock);
    // The night (MushinNight.h): the sun goes down.
    if (g_night.on) {
        if (!g_nightOk.load(std::memory_order_relaxed)) {
            Log("%s: night: not brought (the sun's override was not found at the start)", kName);
        } else {
            g_nightEnvelope.Begin(now, NightTimes(g_night));
            g_nightStartedAt = now;
            Log("%s: effect: NIGHT: the sun goes down in %.1f s", kName, g_night.riseMs / 1000.0);
        }
    }
    if (!g_settings.on) return;
    if (!g_installed.load(std::memory_order_relaxed) ||
        g_found.load(std::memory_order_relaxed) == 0) {
        Log("%s: storm: not brought (its parameters were not found at the start)", kName);
        return;
    }
    g_envelope.Begin(now, g_settings);
    g_startedAt = now;
    Log("%s: effect: STORM: the sky closes in %.1f s%s", kName, g_settings.riseMs / 1000.0,
        g_settings.bolts ? ", lightning near the action as it does" : "");
}

void StormEnd(bool quick) {
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_lock);
    if (g_nightEnvelope.Rising()) {
        const mushinstorm::Settings t = NightTimes(g_night);
        g_nightEnvelope.End(now, t, quick);
        Log("%s: night: the focus ended: the game's sun comes back in %.1f s%s", kName,
            (quick ? (t.easeMs < mushinstorm::kQuickEaseMs ? t.easeMs : mushinstorm::kQuickEaseMs)
                   : t.easeMs) /
                1000.0,
            quick ? " (at once)" : "");
    }
    if (!g_envelope.Rising()) return;
    g_envelope.End(now, g_settings, quick);
    Log("%s: storm: the focus ended: the game's weather comes back in %.1f s%s", kName,
        (quick ? (g_settings.easeMs < mushinstorm::kQuickEaseMs ? g_settings.easeMs
                                                                : mushinstorm::kQuickEaseMs)
               : g_settings.easeMs) /
            1000.0,
        quick ? " (at once)" : "");
}

void ApplyStorm(uint8_t* set) {
    if (!set) return;
    const uint64_t now = GetTickCount64();
    // The night first (its own ramp; the sun's override and "night dark"'s values).
    const float night = ApplyNight(set, now);
    mushinstorm::Settings s;
    float weight = 0.0f;
    bool rising = false;
    uint64_t started = 0;
    bool off = false;
    {
        std::lock_guard lock(g_lock);
        if (!g_envelope.On()) {
            if (g_writing) {
                g_writing = false;
                Log("%s: storm: the game's weather is its own again (%u strikes)", kName,
                    g_strikes);
            }
            off = true;
        }
        // A missed end never leaves the storm on: the focus gone this long eases it out.
        if (!off && g_envelope.Rising()) {
            if (Active()) {
                g_lostSince = 0;
            } else if (!g_lostSince) {
                g_lostSince = now;
            } else if (now - g_lostSince >= kLostFocusMs) {
                g_envelope.End(now, g_settings, false);
                Log("%s: storm: the focus is gone without its end (%.1f s): the game's weather "
                    "comes back in %.1f s",
                    kName, (now - g_lostSince) / 1000.0, g_settings.easeMs / 1000.0);
            }
        }
        if (!off && g_envelope.Over(now)) {
            if (g_writing) {
                g_writing = false;
                Log("%s: storm: the game's weather is its own again after %.1f s (%u strikes)",
                    kName, (now - g_startedAt) / 1000.0, g_strikes);
            }
            off = true;
        }
        s = g_settings;
        weight = g_envelope.Weight(now);
        rising = g_envelope.Rising();
        started = g_startedAt;
    }
    if (off) {
        if (g_requestId >= 0) {
            AskWeather(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)), s, false);
        }
        return;
    }
    if (g_stormFor != started) {
        g_stormFor = started;
        g_nextStrikeAt = 0;
        g_flashAt = 0;
        g_lostSince = 0;
        g_strikes = 0;
        g_askedThisStorm = false;
    }
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    AskWeather(base, s, rising);
    // The strikes: while the sky is closed and the focus is on, every 1 to 3 real seconds.
    if (s.bolts && rising && weight >= mushinstorm::kStrikeWeight &&
        (!g_nextStrikeAt || now >= g_nextStrikeAt)) {
        StrikeNow(base, s, now);
    }
    const float flash = g_flashAt ? mushinstorm::Flash(now - g_flashAt) : 0.0f;
    const uint32_t found = g_found.load(std::memory_order_relaxed);
    int written = 0, skipped = 0;
    for (int i = 0; i < mushinstorm::kLookCount; ++i) {
        if (!(found & (1u << i))) continue;
        const mushinstorm::Look& l = mushinstorm::kLook[i];
        if (!steady::EntryIs(set, l.id, steady::Float)) {
            ++skipped;
            continue;
        }
        uint8_t* at = set + static_cast<size_t>(l.id) * steady::kEntry;
        float game = 0.0f;
        std::memcpy(&game, at, 4);
        const float out =
            mushinstorm::Apply(l, game, weight, s.dark, flash, mushinnight::FlashGain(night));
        if (out != game) {
            std::memcpy(at, &out, 4);
            ++written;
        }
    }
    static uint64_t loggedFor = 0;
    if (loggedFor != started) {
        loggedFor = started;
        Log("%s: storm: the environment's set at %p: %d values written on the first blend%s", kName,
            static_cast<void*>(set), written,
            skipped ? " (some entries not Floats as expected: left alone)" : "");
    }
    g_writing = true;
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class StormRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "mushinstorm"; }
    // The storm's looks and the weather maker, checked by name and bytes.
    bool Install(const feature::InstallCtx& c) override {
        mushin::InstallStorm(c.base);
        return true;
    }
};
StormRowFeature g_stormRow;

}  // namespace

feature::Feature& StormRow() { return g_stormRow; }

}  // namespace tsv::mushin
