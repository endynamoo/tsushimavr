// Offline checks for sunshine.txt (src/game/Sunshine.h): its words, the held clock and its
// window, the weather request's steps and the sun override's.
//
//   build\bin\sunshine_selftest.exe

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "game/MushinStorm.h"
#include "game/Sunshine.h"

using namespace tsv::sunshine;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

bool Near(float a, float b, float tolerance = 1e-4f) { return std::fabs(a - b) < tolerance; }

void TestSettings() {
    Settings s = Parse(false, "");
    Check("settings: no file is off", !s.on && !s.probe);
    s = Parse(true, "");
    Check("settings: an empty file: on, held at 12:00, Clear, no probe",
          s.on && s.time == Time::Hold && s.hour == 12.0f && s.weather == kClear && !s.probe);
    s = Parse(true, "off");
    Check("settings: off", !s.on);
    s = Parse(true, "off\non");
    Check("settings: the last word wins (on)", s.on);
    s = Parse(true, "OFF");
    Check("settings: any case", !s.on);
    s = Parse(true, "hour 10");
    Check("settings: hour 10", s.time == Time::Hold && s.hour == 10.0f);
    s = Parse(true, "hour 13:30");
    Check("settings: hour 13:30", s.time == Time::Hold && Near(s.hour, 13.5f));
    s = Parse(true, "hour 24");
    Check("settings: hour 24 is 0", s.hour == 0.0f);
    s = Parse(true, "hour 25");
    Check("settings: hour 25 leaves the default", s.time == Time::Hold && s.hour == 12.0f);
    s = Parse(true, "hour 12:75");
    Check("settings: hour 12:75 leaves the default", s.hour == 12.0f);
    s = Parse(true, "hour off");
    Check("settings: hour off is the game's clock", s.on && s.time == Time::Game);
    s = Parse(true, "hours 10 14");
    Check("settings: hours 10 14", s.time == Time::Window && s.from == 10.0f && s.to == 14.0f);
    s = Parse(true, "hours 22 4");
    Check("settings: hours 22 4 (over midnight)", s.time == Time::Window && s.from == 22.0f &&
                                                      s.to == 4.0f);
    s = Parse(true, "hours 11 11");
    Check("settings: hours 11 11 is a hold", s.time == Time::Hold && s.hour == 11.0f);
    s = Parse(true, "sun 9.5");
    Check("settings: sun 9.5", s.time == Time::Sun && s.hour == 9.5f);
    s = Parse(true, "sun 9 hour 15");
    Check("settings: the last time word wins", s.time == Time::Hold && s.hour == 15.0f);
    s = Parse(true, "weather off");
    Check("settings: weather off", s.on && s.weather == kGameWeather);
    s = Parse(true, "weather game");
    Check("settings: weather game", s.weather == kGameWeather);
    s = Parse(true, "weather Overcast");
    Check("settings: weather overcast", s.weather == 4);
    s = Parse(true, "weather sunbreak");
    Check("settings: weather sunbreak", s.weather == 3);
    s = Parse(true, "weather rain");
    Check("settings: weather rain", s.weather == 5);
    s = Parse(true, "weather thunder");
    Check("settings: weather thunder", s.weather == 7);
    s = Parse(true, "weather snow");
    Check("settings: an unknown weather leaves Clear", s.weather == kClear);
    s = Parse(true, "probe");
    Check("settings: probe every 3 s", s.on && s.probe && s.probeMs == 3000);
    s = Parse(true, "probe 5");
    Check("settings: probe 5", s.probe && s.probeMs == 5000);
    s = Parse(true, "probe 0.1");
    Check("settings: probe 0.1 is too often: 3 s", s.probe && s.probeMs == 3000);
    s = Parse(true, "probe hour 9");
    Check("settings: probe then hour", s.probe && s.probeMs == 3000 && s.hour == 9.0f);
    s = Parse(true, "off probe");
    Check("settings: off with the probe", !s.on && s.probe);
    s = Parse(true, "# daytime for recording\nhour 11 # late morning\nweather clear\n");
    Check("settings: comments", s.on && s.hour == 11.0f && s.weather == kClear);
    s = Parse(true, "hour 11\r\nweather overcast\r\nprobe\r\n");
    Check("settings: CRLF lines", s.hour == 11.0f && s.weather == 4 && s.probe);
    Check("same: equal", Same(Parse(true, "hour 9"), Parse(true, "hour  9")));
    Check("same: differ", !Same(Parse(true, "hour 9"), Parse(true, "hour 10")));
}

void TestHour() {
    float h = 0.0f;
    Check("clock: 0.5 is 12:00", ClockHour(0.5f, &h) && h == 12.0f);
    Check("clock: 1.0 is 0:00", ClockHour(1.0f, &h) && h == 0.0f);
    Check("clock: 7 is not a fraction", !ClockHour(7.0f, &h));
    Check("clock: NaN is not a fraction", !ClockHour(std::nanf(""), &h));
    Check("fraction: 12 is 0.5", Near(Fraction(12.0f), 0.5f));
    Check("fraction: 18 is 0.75", Near(Fraction(18.0f), 0.75f));
    Check("apart: 23 and 1 are 2 h", Near(Apart(23.0f, 1.0f), 2.0f));
    Check("apart: 6 and 18 are 12 h", Near(Apart(6.0f, 18.0f), 12.0f));
    Check("window: 12 in 10..14", InWindow(12.0f, 10.0f, 14.0f));
    Check("window: 14 not in 10..14", !InWindow(14.0f, 10.0f, 14.0f));
    Check("window: 9.9 not in 10..14", !InWindow(9.9f, 10.0f, 14.0f));
    Check("window: 23 in 22..4", InWindow(23.0f, 22.0f, 4.0f));
    Check("window: 3 in 22..4", InWindow(3.0f, 22.0f, 4.0f));
    Check("window: 12 not in 22..4", !InWindow(12.0f, 22.0f, 4.0f));
    char c[8];
    Clock(13.5f, c);
    Check("clock text: 13:30", std::strcmp(c, "13:30") == 0);
    Clock(0.0f, c);
    Check("clock text: 00:00", std::strcmp(c, "00:00") == 0);
    Clock(23.999f, c);
    Check("clock text: 23:59.94 rounds to 00:00", std::strcmp(c, "00:00") == 0);
}

void TestClock() {
    Settings s = Parse(true, "hour 12");
    float to = -1.0f;
    Check("hold: at 12:00 nothing is written", !ClockWrite(s, 12.0f, &to));
    Check("hold: a second on, nothing", !ClockWrite(s, 12.0f + 1.0f / 3600.0f, &to));
    // 2026-12-09: no more minute's creep (the sun stepped 0.25 degrees every ~10 s).
    Check("hold: half a minute on, back to 12",
          ClockWrite(s, 12.0f + 0.5f / 60.0f, &to) && to == 12.0f);
    Check("hold: three seconds on, back to 12",
          ClockWrite(s, 12.0f + 3.0f / 3600.0f, &to) && to == 12.0f);
    Check("hold: a second before, nothing", !ClockWrite(s, 12.0f - 1.0f / 3600.0f, &to));
    Check("hold: two minutes on, back to 12", ClockWrite(s, 12.0f + 2.0f / 60.0f, &to) && to == 12.0f);
    Check("hold: night (22:00), to 12", ClockWrite(s, 22.0f, &to) && to == 12.0f);
    s = Parse(true, "hour 0");
    Check("hold: at 0:00, 23:59:59 is a second off over midnight (no write)",
          !ClockWrite(s, 23.0f + 3599.0f / 3600.0f, &to));
    Check("hold: at 0:00, 23:59.5 is half a minute off over midnight (back to 0)",
          ClockWrite(s, 23.0f + 59.5f / 60.0f, &to) && to == 0.0f);
    s = Parse(true, "hours 10 14");
    Check("window: 12:00 runs", !ClockWrite(s, 12.0f, &to));
    Check("window: 14:00 back to 10", ClockWrite(s, 14.0f, &to) && to == 10.0f);
    Check("window: 03:00 to 10", ClockWrite(s, 3.0f, &to) && to == 10.0f);
    s = Parse(true, "hour off");
    Check("game: never written", !ClockWrite(s, 3.0f, &to));
    s = Parse(true, "sun 12");
    Check("sun: the clock never written", !ClockWrite(s, 3.0f, &to));
    s = Parse(true, "off");
    Check("off: never written", !ClockWrite(s, 3.0f, &to));
    s = Parse(false, "");
    Check("no file: never written", !ClockWrite(s, 3.0f, &to));
}

void TestWeather() {
    // WeatherStep(on, want, held, heldKind, sameMaker, listed, usable, world)
    Check("weather: on, Clear, none held, world up: Add",
          WeatherStep(true, kClear, false, -1, false, false, true, true) == Ask::Add);
    Check("weather: no world: wait",
          WeatherStep(true, kClear, false, -1, false, false, true, false) == Ask::None);
    Check("weather: functions not found: never",
          WeatherStep(true, kClear, false, -1, false, false, false, true) == Ask::None);
    Check("weather: weather off: never asked",
          WeatherStep(true, kGameWeather, false, -1, false, false, true, true) == Ask::None);
    Check("weather: held and listed: nothing",
          WeatherStep(true, kClear, true, kClear, true, true, true, true) == Ask::None);
    Check("weather: held, turned off: Remove",
          WeatherStep(false, kClear, true, kClear, true, true, true, true) == Ask::Remove);
    Check("weather: held, weather off: Remove",
          WeatherStep(true, kGameWeather, true, kClear, true, true, true, true) == Ask::Remove);
    Check("weather: held Clear, Overcast wanted: Remove (then Add)",
          WeatherStep(true, 4, true, kClear, true, true, true, true) == Ask::Remove);
    Check("weather: a new maker (a load): Forget",
          WeatherStep(true, kClear, true, kClear, false, false, true, true) == Ask::Forget);
    Check("weather: dropped by the game: Forget",
          WeatherStep(true, kClear, true, kClear, true, false, true, true) == Ask::Forget);
    Check("weather: a new maker while off: Forget, never Remove on it",
          WeatherStep(false, kClear, true, kClear, false, false, true, true) == Ask::Forget);
    Check("weather: under Mushin's Thunder, over the game's own",
          kPriority > 2 && kPriority < tsv::mushinstorm::kRequestPriority);
    Check("weather: Clear is 0, Thunder 7 (the exe's names' order)",
          kClear == 0 && std::strcmp(KindName(7), "Thunder") == 0 &&
              tsv::mushinstorm::kThunder == 7 && std::strcmp(KindName(0), "Clear") == 0);
    Check("weather: kind names", std::strcmp(KindName(3), "SunBreak") == 0 &&
                                     std::strcmp(KindName(-1), "the game's own") == 0);
}

void TestSun() {
    // SunStep(want, held, gameByte, nightHolds, usable)
    Check("sun: wanted, game's byte 0: Take", SunStep(true, false, 0, false, true) == Sun::Take);
    Check("sun: wanted, game's byte on (photo mode): Refuse",
          SunStep(true, false, 1, false, true) == Sun::Refuse);
    Check("sun: held and wanted: Write", SunStep(true, true, 1, false, true) == Sun::Write);
    Check("sun: held, not wanted: Release", SunStep(false, true, 1, false, true) == Sun::Release);
    Check("sun: Mushin's night holds it: Yield", SunStep(true, true, 1, true, true) == Sun::Yield);
    Check("sun: Mushin's night holds it, ours not held: None",
          SunStep(true, false, 1, true, true) == Sun::None);
    Check("sun: Mushin's night, turned off meanwhile: Yield (released after)",
          SunStep(false, true, 1, true, true) == Sun::Yield);
    Check("sun: not usable: None", SunStep(true, false, 0, false, false) == Sun::None);
    Check("sun: not wanted, not held: None", SunStep(false, false, 0, false, true) == Sun::None);
    // still (fix/ns-canopy-light): the held clock's sun pinned by the override.
    {
        const Settings plain = Parse(true, "hour 12");
        const Settings still = Parse(true, "hour 12\nstill");
        const Settings sunOnly = Parse(true, "sun 9");
        const Settings window = Parse(true, "hours 10 14 still");
        const Settings off = Parse(true, "hour 12 still off");
        Check("still: the default with hour (fix/ship-flicker)", plain.still && SunWanted(plain));
        const Settings freeSun = Parse(true, "hour 12\nsun free");
        Check("sun free: the old saw, the clock still held",
              !freeSun.still && freeSun.time == Time::Hold && freeSun.hour == 12.0f &&
                  !SunWanted(freeSun));
        Check("sun free then still: the last wins", SunWanted(Parse(true, "hour 12 sun free still")));
        Check("sun 12 after sun free: the sun only", Parse(true, "sun free sun 12").time == Time::Sun);
        Check("still: read, the clock still held", still.still && still.time == Time::Hold &&
                                                       SunWanted(still));
        Check("still: sun free changes the settings", !Same(plain, freeSun) && Same(plain, still));
        Check("still: sun N wants the override as before", SunWanted(sunOnly));
        Check("still: not with a window", window.still && !SunWanted(window));
        Check("still: not when off", !SunWanted(off));
        Check("still: STILL any case", Parse(true, "HOUR 12 STILL").still);
        // fix/ship-flicker: kept through a load or a menu, given back for a cutscene.
        Check("gate: kept through a load", KeepSunThroughGate(true, false, true));
        Check("gate: given back for a cutscene/title", !KeepSunThroughGate(true, false, false));
        Check("gate: open: SunTick's own way", !KeepSunThroughGate(true, true, false));
        Check("gate: not wanted: nothing kept", !KeepSunThroughGate(false, false, true));
        // fix/weather-through-menus: the weather request too, through a menu or fast travel only.
        Check("weather gate: kept through a menu", KeepWeatherThroughGate(true, false, true));
        Check("weather gate: given back for a cutscene/title", !KeepWeatherThroughGate(true, false, false));
        Check("weather gate: open: the usual way", !KeepWeatherThroughGate(true, true, true));
        Check("weather gate: no weather word: nothing kept", !KeepWeatherThroughGate(false, false, true));
        // Kept, the step leaves our listed request alone (no Remove, no Add).
        Check("weather gate: the held request stays", WeatherStep(true, 1, true, 1, true, true, true, false) == Ask::None);
    }
}

void TestBytes() {
    // The step's tail call lands on SetTime (+0x65A1B0).
    int32_t rel = 0;
    std::memcpy(&rel, kStepTailBytes + 1, 4);
    Check("bytes: the step's jmp goes to SetTime",
          kStepTailBytes[0] == 0xE9 &&
              static_cast<intptr_t>(kStepTail + 5) + rel == static_cast<intptr_t>(0x65A1B0));
    Check("bytes: the step reads +0xE0, SetTime stores +0xE0",
          kStepReadBytes[4] == 0xE0 && kSetTimeStoreBytes[4] == 0xE0 &&
              kStepReadBytes[2] == 0x10 && kSetTimeStoreBytes[2] == 0x11 && kClockAt == 0xE0);
    Check("layout: the request list's count right after 8 entries",
          kListAt + kListEntry * kListMost == kListCountAt);
}

}  // namespace

int main() {
    TestSettings();
    TestHour();
    TestClock();
    TestWeather();
    TestSun();
    TestBytes();
    std::printf("sunshine_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
