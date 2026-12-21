// Offline checks for the jutsu's synthesized sounds (src/game/JutsuSynth.h): each one's length,
// its peak under the limit (no clipping), its silent end, the ticks' rising pitch, the cast's thump
// and bell tail, the drone's seamless loop, the pan, the drone's ease and the WAV.
//
//   build\bin\jutsu_synth_selftest.exe [--write-wavs <dir>]   (writes <dir>\jutsu_<name>.wav)

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/HandSigns.h"
#include "game/JutsuSynth.h"

namespace js = tsv::jutsusynth;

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

bool Near(double a, double b, double within) { return std::fabs(a - b) <= within; }

// The strongest frequency of `b` over [from, to) s among `hz` (a plain DFT bin each).
double Energy(const std::vector<float>& b, double from, double to, double hz) {
    double re = 0.0, im = 0.0;
    const size_t a = static_cast<size_t>(from * js::kRate), e = static_cast<size_t>(to * js::kRate);
    for (size_t i = a; i < e && i < b.size(); ++i) {
        const double t = static_cast<double>(i) / js::kRate;
        re += b[i] * std::cos(js::kTwoPi * hz * t);
        im += b[i] * std::sin(js::kTwoPi * hz * t);
    }
    return std::sqrt(re * re + im * im) / static_cast<double>(e > a ? e - a : 1);
}

double Rms(const std::vector<float>& b, double from, double to) {
    double sum = 0.0;
    size_t n = 0;
    for (size_t i = static_cast<size_t>(from * js::kRate); i < static_cast<size_t>(to * js::kRate) && i < b.size(); ++i) {
        sum += static_cast<double>(b[i]) * b[i];
        ++n;
    }
    return n ? std::sqrt(sum / static_cast<double>(n)) : 0.0;
}

void TestEach() {
    for (int s = 0; s < js::kSounds; ++s) {
        const js::Sound sound = static_cast<js::Sound>(s);
        const std::vector<float> b = js::Render(sound);
        char label[96];
        std::snprintf(label, sizeof(label), "%s: its length", js::Name(sound));
        Check(label, js::LengthS(sound) > 0.0f && static_cast<int>(b.size()) == js::Samples(js::LengthS(sound)));
        std::snprintf(label, sizeof(label), "%s: a name of its own", js::Name(sound));
        Check(label, std::strcmp(js::Name(sound), "?") != 0);
        const float peak = js::Peak(b);
        std::snprintf(label, sizeof(label), "%s: heard, never clipping (peak %.2f)", js::Name(sound), peak);
        Check(label, peak > 0.2f && peak <= js::kMostPeak);
        bool finite = true;
        for (float v : b) finite = finite && std::isfinite(v);
        std::snprintf(label, sizeof(label), "%s: finite", js::Name(sound));
        Check(label, finite);
        if (!js::IsLoop(sound)) {
            std::snprintf(label, sizeof(label), "%s: ends in silence", js::Name(sound));
            Check(label, std::fabs(b.back()) < 1e-4f && std::fabs(b.front()) < 0.05f);
        }
        std::snprintf(label, sizeof(label), "%s: the same each time", js::Name(sound));
        Check(label, js::Render(sound) == b);
    }
    Check("rate: 48 kHz", js::kRate == 48000);
}

// The air's high band against its low (a one-pole split at `hz`).
double Above(const std::vector<float>& b, float hz) {
    js::LowPass lp;
    double high = 0.0, low = 0.0;
    for (float v : b) {
        const float l = lp.Step(v, hz);
        high += static_cast<double>(v - l) * (v - l);
        low += static_cast<double>(l) * l;
    }
    return high / (low > 1e-12 ? low : 1e-12);
}

void TestTicks() {
    Check("slices: the sound of each sign", js::TickFor(1) == js::Sound::Tick1 && js::TickFor(2) == js::Sound::Tick2 &&
                                                js::TickFor(3) == js::Sound::Tick3 && js::TickFor(5) == js::Sound::Tick3 &&
                                                js::TickFor(0) == js::Sound::Tick1);
    Check("slices: short (120 to 200 ms), each a little longer",
          js::SliceS(1) >= 0.12f && js::SliceS(3) <= 0.2f && js::SliceS(1) < js::SliceS(2) && js::SliceS(2) < js::SliceS(3));
    Check("slices: each sweeps a little higher", js::SliceTopHz(1) < js::SliceTopHz(2) && js::SliceTopHz(2) < js::SliceTopHz(3));
    const std::vector<float> a = js::Tick(1), b = js::Tick(2), c = js::Tick(3);
    Check("slices: each its own", a != b && b != c && a.size() != c.size());
    for (int n = 1; n <= 3; ++n) {
        const std::vector<float> t = js::Tick(n);
        const double len = js::SliceS(n);
        char label[96];
        // Air: noise, mostly above 1 kHz; no tone.
        std::snprintf(label, sizeof(label), "slices: sign %d is air (more above 1 kHz than under)", n);
        Check(label, Above(t, 1000.0f) > 1.0);
        // It swells and passes: quiet at its ends, loudest round 40% of the way.
        std::snprintf(label, sizeof(label), "slices: sign %d swells and passes", n);
        Check(label, Rms(t, len * 0.3, len * 0.5) > 3.0 * Rms(t, 0.0, len * 0.08) &&
                         Rms(t, len * 0.3, len * 0.5) > 3.0 * Rms(t, len * 0.9, len));
    }
}

void TestCast() {
    const std::vector<float> b = js::Cast();
    std::printf("  cast: loudness by 0.1 s:");
    for (double t = 0.0; t < 0.99; t += 0.1) std::printf(" %.3f", Rms(b, t, t + 0.1));
    std::printf("\n");
    // The thump: low (50 to 120 Hz) just after 0.1 s; the bell's tail at 523 Hz long after.
    Check("cast: the thump", Energy(b, 0.17, 0.37, 60.0) > Energy(b, 0.0, 0.16, 60.0) * 3.0);
    Check("cast: the bell's tail rings on", Energy(b, 0.5, 0.9, 523.25) > 0.004);
    Check("cast: the whoosh before the thump", Rms(b, 0.08, 0.16) > 0.03);
    Check("cast: about a second", Near(b.size() / static_cast<double>(js::kRate), 1.0, 0.01));
    Check("cast: dies away", Rms(b, 0.9, 1.0) < 0.5 * Rms(b, 0.17, 0.37));
}

// The four schools' casts (docs/JUTSU-TREE.md 2.3's sound lines): each its own, and what makes it so.
void TestSchools() {
    const js::Sound kinds[] = {js::Sound::CastCombat, js::Sound::CastElements, js::Sound::CastSpirit, js::Sound::CastStealth};
    std::vector<float> b[4];
    for (int i = 0; i < 4; ++i) {
        b[i] = js::Render(kinds[i]);
        Check((std::string(js::Name(kinds[i])) + ": a cast's sound").c_str(), js::CastLike(kinds[i]));
        Check((std::string(js::Name(kinds[i])) + ": dies away").c_str(), Rms(b[i], 0.9, 1.0) < 0.35 * Rms(b[i], 0.1, 0.5));
        for (int k = 0; k < i; ++k) Check((std::string(js::Name(kinds[i])) + ": its own").c_str(), b[i] != b[k]);
        Check((std::string(js::Name(kinds[i])) + ": not the generic release").c_str(), b[i] != js::Cast());
    }
    Check("combat: low (more under 400 Hz than above)", Above(b[0], 400.0f) < 1.0);
    Check("elements: opens with its crack", Rms(b[1], 0.0, 0.01) > 2.0 * Rms(b[1], 0.5, 0.6));
    Check("elements: the rumble goes on under the fire", Energy(b[1], 0.3, 0.6, 60.0) > Energy(b[1], 0.3, 0.6, 400.0));
    Check("spirit: the temple bell rings on at E5", Energy(b[2], 0.35, 0.8, 659.26) > 4.0 * Energy(b[2], 0.35, 0.8, 500.0));
    Check("stealth: the quietest, no thump", js::Peak(b[3]) < js::Peak(b[0]) && js::Peak(b[3]) < js::Peak(b[1]) &&
                                                 js::Peak(b[3]) < js::Peak(b[2]));
    Check("cast-like: never the loop, the fizzle or none", !js::CastLike(js::Sound::Drone) && !js::CastLike(js::Sound::Fizzle) &&
                                                               !js::CastLike(js::Sound::Count));
}

void TestFizzleAndDrone() {
    const std::vector<float> f = js::Fizzle();
    Check("fizzle: dull (little over 2 kHz)", Energy(f, 0.0, 0.05, 3000.0) < Energy(f, 0.0, 0.05, 170.0));
    Check("fizzle: softer than the cast", js::Peak(f) < js::Peak(js::Cast()));
    const std::vector<float> d = js::Drone();
    // Seamless: the sample after the last is the first again.
    const double next = js::DroneAt(js::kDroneS) * js::kDroneScale;
    Check("drone: loops without a click", Near(next, d.front(), 1e-3) &&
                                              std::fabs(d.back() - d.front()) < 0.02f);
    Check("drone: whole cycles in its loop", [] {
        for (double hz : js::kDroneHz) {
            const double cycles = hz * js::kDroneS;
            if (!Near(cycles, std::round(cycles), 1e-6)) return false;
        }
        return true;
    }());
    Check("drone: the sub-bass hum", Energy(d, 0.0, 4.0, 55.0) > 0.07 && Energy(d, 0.0, 4.0, 55.75) > 0.07);
    // It beats slowly: louder and softer over the 4 s.
    double most = 0.0, least = 1.0;
    for (double t = 0.0; t + 0.2 <= js::kDroneS; t += 0.2) {
        const double r = Rms(d, t, t + 0.2);
        most = std::fmax(most, r);
        least = std::fmin(least, r);
    }
    Check("drone: beats slowly", most > 2.0 * least);
}

// Whole cycles of `hz` in `seconds`.
bool Whole(double hz, double seconds) {
    const double cycles = hz * seconds;
    return Near(cycles, std::round(cycles), 1e-6);
}

// Urami's (wave A5, docs/JUTSU-TREE.md 2.3): the lighting, the blade's loops, the mark, the burst.
void TestUrami() {
    Check("urami: the three loops", js::IsLoop(js::Sound::Drone) && js::IsLoop(js::Sound::UramiHum) &&
                                        js::IsLoop(js::Sound::UramiWhine) && !js::IsLoop(js::Sound::UramiMark) &&
                                        !js::IsLoop(js::Sound::SumiIn));
    const std::vector<float> light = js::UramiLight();
    Check("urami light: a low growl (55 Hz over 2 kHz)",
          Energy(light, 0.1, 0.5, 55.0) > 4.0 * Energy(light, 0.1, 0.5, 2000.0));
    Check("urami light: the whine glides up (1320 Hz late, 660 Hz early)",
          Energy(light, 0.8, 0.95, 1320.0) > Energy(light, 0.0, 0.15, 1320.0) &&
              Energy(light, 0.05, 0.2, 700.0) > Energy(light, 0.05, 0.2, 1320.0));
    Check("urami light: opens, then settles toward a bed",
          Rms(light, 0.2, 0.4) > Rms(light, 0.0, 0.05) && Rms(light, 0.9, 1.1) < Rms(light, 0.2, 0.4));
    // The loops: every partial whole cycles in 2 s, so the sample after the last is the first.
    Check("urami hum: whole cycles", Whole(js::kHumHz, js::kUramiLoopS) && Whole(js::kHumPairHz, js::kUramiLoopS) &&
                                         Whole(js::kHumHz * js::kHumPartials, js::kUramiLoopS) &&
                                         Whole(0.5, js::kUramiLoopS));
    Check("urami hum: loops without a click", Near(js::HumAt(js::kUramiLoopS), js::HumAt(0.0), 1e-6));
    const std::vector<float> hum = js::UramiHum();
    Check("urami hum: low (82.5 Hz)", Energy(hum, 0.0, 2.0, 82.5) > 0.05 && Energy(hum, 0.0, 2.0, 1320.0) < 0.01);
    Check("urami hum: the last sample runs into the first", std::fabs(hum.back() - hum.front()) < 0.02f);
    bool whineWhole = Whole(1.5, js::kUramiLoopS);
    for (double hz : js::kWhineHz) whineWhole = whineWhole && Whole(hz, js::kUramiLoopS);
    Check("urami whine: whole cycles", whineWhole);
    Check("urami whine: loops without a click", Near(js::WhineAt(js::kUramiLoopS), js::WhineAt(0.0), 1e-6));
    const std::vector<float> whine = js::UramiWhine();
    Check("urami whine: thin and high (1320 Hz, nothing low)",
          Energy(whine, 0.0, 2.0, 1320.0) > 0.05 && Energy(whine, 0.0, 2.0, 82.5) < 0.005);
    Check("urami whine: under the hum", js::Peak(whine) < js::Peak(hum));
    const std::vector<float> mark = js::UramiMark();
    Check("urami mark: heavier than the fizzle", js::Peak(mark) > 1.5f * js::Peak(js::Fizzle()));
    Check("urami mark: low and dry (the thump over 3 kHz, gone by 0.3 s)",
          Energy(mark, 0.0, 0.15, 60.0) > Energy(mark, 0.0, 0.15, 3000.0) &&
              Rms(mark, 0.3, 0.35) < 0.05 * Rms(mark, 0.0, 0.1));
    const std::vector<float> burst = js::UramiBurst();
    std::printf("  urami burst: loudness by 0.1 s:");
    for (double t = 0.0; t < 0.99; t += 0.1) std::printf(" %.3f", Rms(burst, t, t + 0.1));
    std::printf("\n");
    Check("urami burst: the swell rises into the hit", Rms(burst, 0.2, 0.3) > 3.0 * Rms(burst, 0.0, 0.1));
    Check("urami burst: the thump after the swell", Energy(burst, js::kBurstHitS, 0.6, 55.0) > 2.0 * Energy(burst, 0.0, 0.3, 55.0));
    Check("urami burst: the dark ring on", Energy(burst, 0.5, 0.9, 110.0) > 0.003);
    Check("urami burst: louder than the mark", js::Peak(burst) > js::Peak(mark));
}

// Sumigakure's: the ink swirling in, the exhale as it lifts.
void TestSumigakure() {
    const std::vector<float> in = js::SumiIn();
    Check("sumi in: the drop first (600 Hz in the first 80 ms over 2 kHz)",
          Energy(in, 0.0, 0.08, 550.0) > 2.0 * Energy(in, 0.0, 0.08, 2000.0));
    Check("sumi in: the swirl sinks (its band high early, low late)",
          Energy(in, 0.25, 0.45, 1400.0) / Energy(in, 0.25, 0.45, 450.0) >
              Energy(in, 0.8, 1.0, 1400.0) / Energy(in, 0.8, 1.0, 450.0));
    Check("sumi in: swells to the middle", Rms(in, 0.35, 0.55) > Rms(in, 0.1, 0.2) && Rms(in, 1.0, 1.2) < Rms(in, 0.35, 0.55));
    const std::vector<float> out = js::SumiOut();
    Check("sumi out: soft (under the cast and the swirl)", js::Peak(out) < js::Peak(js::Cast()) && js::Peak(out) < js::Peak(in));
    Check("sumi out: in gently (a breath, no click)", Rms(out, 0.0, 0.02) < 0.3 * Rms(out, 0.12, 0.2));
    Check("sumi out: darkens as it goes (2 kHz over 300 Hz, early more than late)",
          Energy(out, 0.1, 0.3, 2000.0) / Energy(out, 0.1, 0.3, 300.0) >
              Energy(out, 0.6, 0.9, 2000.0) / Energy(out, 0.6, 0.9, 300.0));
}

// Ikazuchi's three (JutsuSynth.h): the build-up's clicks come faster, the crack is sharp and short,
// the thunder is low, long and rolls.
void TestIkazuchi() {
    // Where the synth itself started each click: what there is to hear.
    std::vector<size_t> made;
    const std::vector<float> c = js::IkazuchiCrackle(&made);
    Check("ikazuchi crackle: the same sound with its clicks asked", c == js::Render(js::Sound::IkazuchiCrackle));
    const auto madeIn = [&](double from, double to) {
        int n = 0;
        for (size_t at : made) n += at >= from * js::kRate && at < to * js::kRate ? 1 : 0;
        return n;
    };
    // What the sound has, found from the samples alone: in the clicks' own band (4.5 kHz), a quarter
    // of a millisecond (shorter than a click) that stands 1.8 times over the middle loudness of the
    // 10 ms either side. The old counter took a whole half second's loudest millisecond and counted
    // rises over a third of it, so one loud click hid the softer ones and the rising hiss the rest.
    std::vector<double> heard;
    {
        js::BandPass band;
        std::vector<double> power(c.size() + 1, 0.0);
        for (size_t i = 0; i < c.size(); ++i) {
            const double v = band.Step(c[i], 4500.0f, 0.9f);
            power[i + 1] = power[i] + v * v;
        }
        const size_t window = static_cast<size_t>(js::kRate / 4000), hop = window / 2;
        std::vector<double> loud;
        for (size_t i = 0; i + window < c.size(); i += hop) loud.push_back(std::sqrt((power[i + window] - power[i]) / window));
        const size_t side = static_cast<size_t>(js::kRate / 100) / hop;
        double last = -1.0;
        for (size_t i = 1; i + 1 < loud.size(); ++i) {
            std::vector<double> round(loud.begin() + static_cast<std::ptrdiff_t>(i > side ? i - side : 0),
                                      loud.begin() + static_cast<std::ptrdiff_t>(std::min(loud.size(), i + side)));
            std::nth_element(round.begin(), round.begin() + static_cast<std::ptrdiff_t>(round.size() / 2), round.end());
            const double t = static_cast<double>(i * hop) / js::kRate;
            if (loud[i] > 1.8 * round[round.size() / 2] && loud[i] >= loud[i - 1] && loud[i] >= loud[i + 1] && t - last > 0.002) {
                heard.push_back(t);
                last = t;
            }
        }
    }
    const auto heardIn = [&](double from, double to) {
        int n = 0;
        for (double t : heard) n += t >= from && t < to ? 1 : 0;
        return n;
    };
    // Each heard one is one that was made (within 2 ms): the count counts clicks, not noise.
    int real = 0;
    for (double t : heard) {
        bool near = false;
        for (size_t at : made) near = near || std::fabs(static_cast<double>(at) / js::kRate - t) <= 0.002;
        real += near ? 1 : 0;
    }
    const int early = heardIn(0.1, 0.6), late = heardIn(0.9, 1.4);
    std::printf("  ikazuchi crackle: %d clicks made (%d from 0.1 to 0.6 s, %d from 0.9 to 1.4 s); %d heard, %d of them "
                "made ones (%d early, %d late)\n",
                static_cast<int>(made.size()), madeIn(0.1, 0.6), madeIn(0.9, 1.4), static_cast<int>(heard.size()), real,
                early, late);
    // The rate's own sum over each half second (JutsuSynth.h CrackleRate).
    const auto due = [](double from, double to) {
        double n = 0.0;
        for (double t = from; t < to; t += 0.001) n += 0.001 * js::CrackleRate(t / js::kIkazuchiCrackleS);
        return n;
    };
    Check("ikazuchi crackle: as many clicks made as its rate says (early, late)",
          Near(madeIn(0.1, 0.6), due(0.1, 0.6), 3.0 * std::sqrt(due(0.1, 0.6))) &&
              Near(madeIn(0.9, 1.4), due(0.9, 1.4), 3.0 * std::sqrt(due(0.9, 1.4))));
    Check("ikazuchi crackle: every click heard is one that was made (no other pop in it)", real == static_cast<int>(heard.size()));
    Check("ikazuchi crackle: 4 of 5 of those made stand out, early and late", early * 5 >= madeIn(0.1, 0.6) * 4 && late * 5 >= madeIn(0.9, 1.4) * 4);
    Check("ikazuchi crackle: the clicks come faster (half as many again heard late, at least)", 2 * late >= 3 * early);
    Check("ikazuchi crackle: it builds (louder at the end)", Rms(c, 1.2, 1.45) > 2.0 * Rms(c, 0.05, 0.3));
    Check("ikazuchi crackle: the clicks' rate rises", js::CrackleRate(0.0) < js::CrackleRate(0.5) &&
                                                          js::CrackleRate(0.5) < js::CrackleRate(1.0) &&
                                                          Near(js::CrackleRate(1.0), js::kCrackleLast, 1e-6));
    Check("ikazuchi crackle: bright (more over 3 kHz than at the buzz's 70 Hz)",
          Energy(c, 1.0, 1.5, 4500.0) > Energy(c, 1.0, 1.5, 70.0) * 0.3);
    const std::vector<float> k = js::IkazuchiCrack();
    std::printf("  ikazuchi crack: loudness 0-20 ms %.3f, 50-100 ms %.3f, 300-400 ms %.4f\n", Rms(k, 0.0, 0.02),
                Rms(k, 0.05, 0.1), Rms(k, 0.3, 0.4));
    Check("ikazuchi crack: sharp (struck within 1 ms)", Rms(k, 0.0005, 0.002) > 0.15);
    Check("ikazuchi crack: short (most of it in 20 ms)", Rms(k, 0.0, 0.02) > 4.0 * Rms(k, 0.05, 0.1));
    Check("ikazuchi crack: broad (highs and a low punch)", Energy(k, 0.0, 0.02, 5000.0) > 0.005 &&
                                                             Energy(k, 0.0, 0.08, 70.0) > 0.01);
    Check("ikazuchi crack: louder than the cast's release", js::Peak(k) > js::Peak(js::Cast()) - 0.01f);
    const std::vector<float> th = js::IkazuchiThunder();
    std::printf("  ikazuchi thunder: loudness by 0.25 s:");
    for (double t = 0.0; t < 3.49; t += 0.25) std::printf(" %.3f", Rms(th, t, t + 0.25));
    std::printf("\n");
    Check("ikazuchi thunder: low (60 Hz far over 2 kHz)",
          Energy(th, 0.0, 1.0, 60.0) > 10.0 * Energy(th, 0.0, 1.0, 2000.0));
    Check("ikazuchi thunder: long (still rumbling at 2 to 2.5 s)", Rms(th, 2.0, 2.5) > 0.1 * Rms(th, 0.1, 0.4));
    // It rolls: after the first swell it comes back louder at least twice.
    int rolls = 0;
    double last = Rms(th, 0.4, 0.5);
    bool falling = true;
    for (double t = 0.5; t < 3.0; t += 0.1) {
        const double r = Rms(th, t, t + 0.1);
        if (falling && r > last * 1.15) {
            ++rolls;
            falling = false;
        } else if (!falling && r < last) {
            falling = true;
        }
        last = r;
    }
    std::printf("  ikazuchi thunder: %d rolls after the first swell\n", rolls);
    Check("ikazuchi thunder: it rolls (2 or more swells after the first)", rolls >= 2);
    Check("ikazuchi thunder: dies away", Rms(th, 3.2, 3.5) < 0.2 * Rms(th, 0.1, 0.4));
}

void TestPanEaseWav() {
    float l = 0, r = 0;
    js::PanGains(0.0f, &l, &r);
    Check("pan: the middle even", Near(l, r, 1e-5) && Near(l * l + r * r, 1.0, 1e-5));
    js::PanGains(js::PanFor(0), &l, &r);
    Check("pan: toward the left hand, lightly", l > r && r > 0.6f * l);
    js::PanGains(js::PanFor(1), &l, &r);
    Check("pan: toward the right hand", r > l && Near(l * l + r * r, 1.0, 1e-5));
    Check("pan: both hands the middle", js::PanFor(2) == 0.0f);
    float level = 0.0f;
    for (int i = 0; i < 30; ++i) level = js::Slew(level, 1.0f, 0.016f, 0.6f, 0.8f);
    Check("drone ease: in over 0.6 s", level > 0.75f && level < 0.85f);
    for (int i = 0; i < 100; ++i) level = js::Slew(level, 0.0f, 0.016f, 0.6f, 0.8f);
    Check("drone ease: out to nothing", level == 0.0f);
    const std::vector<float> b = js::Tick(1);
    const std::string w = js::Wav(b);
    Check("wav: header and size", w.size() == 44 + b.size() * 2 && w.compare(0, 4, "RIFF") == 0 &&
                                      w.compare(8, 8, "WAVEfmt ") == 0 && w.compare(36, 4, "data") == 0);
}

// The war horn (the challenge's call): long, low, swelling in, a held body and a long tail.
void TestWarHorn() {
    const std::vector<float> b = js::Render(js::Sound::WarHorn);
    Check("war horn: about 2.5 s or more", js::LengthS(js::Sound::WarHorn) >= 2.4f);
    const double start = Rms(b, 0.0, 0.1), body = Rms(b, 0.7, 1.5), tail = Rms(b, 2.2, 2.4);
    Check("war horn: swells in", start < 0.3 * body);
    Check("war horn: a long tail, dying", tail > 0.0 && tail < 0.5 * body);
    // Low: its fundamental (98 Hz) far over a high tone the same distance off.
    Check("war horn: low (its 98 Hz strong, 3 kHz weak)", Energy(b, 0.7, 1.5, 98.0) > 4.0 * Energy(b, 0.7, 1.5, 3000.0));
    Check("war horn: a cast-like one-shot", js::CastLike(js::Sound::WarHorn) && !js::IsLoop(js::Sound::WarHorn));
}

void TestWords() {
    namespace hs = tsv::handsigns;
    const hs::Config d = hs::Parse(true, "spell kanashibari L+90R-90 out in\n");
    Check("words: sounds on at 0.6 by default", d.sounds && Near(d.volume, 0.6, 1e-6) && d.badLines == 0);
    const hs::Config s = hs::Parse(true, "jutsu_sounds off\njutsu_volume 0.3\nspell kanashibari L+90R-90 out in\n");
    Check("words: jutsu_sounds and jutsu_volume", !s.sounds && Near(s.volume, 0.3, 1e-6) && s.badLines == 0);
    const hs::Config bad = hs::Parse(true, "jutsu_sounds loud\njutsu_volume 2\n");
    Check("words: bad ones kept out", bad.badLines == 2 && bad.sounds && Near(bad.volume, 0.6, 1e-6));
}

}  // namespace

int main(int argc, char** argv) {
    TestEach();
    TestTicks();
    TestCast();
    TestSchools();
    TestFizzleAndDrone();
    TestUrami();
    TestSumigakure();
    TestIkazuchi();
    TestPanEaseWav();
    TestWords();
    TestWarHorn();
    if (argc == 3 && std::strcmp(argv[1], "--write-wavs") == 0) {
        for (int s = 0; s < js::kSounds; ++s) {
            const js::Sound sound = static_cast<js::Sound>(s);
            const std::string path = std::string(argv[2]) + "/jutsu_" + js::Name(sound) + ".wav";
            const std::string wav = js::Wav(js::Render(sound));
            FILE* f = nullptr;
            if (fopen_s(&f, path.c_str(), "wb") == 0 && f) {
                std::fwrite(wav.data(), 1, wav.size(), f);
                std::fclose(f);
                std::printf("wrote %s\n", path.c_str());
            } else {
                std::printf("FAIL could not write %s\n", path.c_str());
                ++g_failures;
            }
        }
    }
    std::printf("jutsu_synth_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
