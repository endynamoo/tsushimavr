#pragma once

// The jutsu's sounds, synthesized (the owner, 2026-12-16: "Synthesize a jutsu noise so there is
// audio feedback for the player"). No recorded audio and nothing of another game or mod: each sound
// is made at start from sines, noise, filters and envelopes into a buffer (game/JutsuSound.cpp plays
// them through XAudio2 inside the game's process, so the game-only recording has them).
//   Tick1..3  a sign of the chain made: an air slice, the swish a fast hand makes (the owner,
//             2026-12-16 11:45: "they should just sound like AIR SLICES"; a woodblock, then a chime)
//   Cast      the release: a breath's whoosh, a low taiko thump and a shimmering bell tail (1 s)
//   Fizzle    a broken or wrong chain: a dull, muted click
//   Drone     Kanashibari's realm: a sub-bass hum beating slowly (a 4 s loop, seamless)
// Each school's cast (2026-12-16, the owner: "Jutsus should always get sounds so it's more
// immersive"; docs/JUTSU-TREE.md 2.3, the arts' sound lines), each about a second:
//   CastCombat    Urami's grudge: a low growl (two detuned saws through a low pass) under a taiko
//                 thump, fading to a near-silent bed
//   CastElements  Onibi and Ikazuchi: a crack (a short burst of white noise), a crackle of fire
//                 (gated band-passed noise) and a rumble (low-passed brown noise)
//   CastSpirit    Gofu, Hitodama, Tsukumo, Genjutsu: a breath in (band-passed noise
//                 sweeping up) under a rising glide, into a high temple bell's tail
//   CastStealth   Sumigakure and the stealth arts: an ink drop (a sine falling 900 -> 300 Hz in
//                 80 ms) and a slow exhale of filtered noise; quiet, no thump
// Each art names its cast sound in Jutsu.h's kSpellTable (`sound`); an art's own file may name
// another (JutsuArts.h Art::sound). Every spell has one (tests/jutsu_selftest.cpp).
// The arts of wave A5 (docs/JUTSU-TREE.md 2.3), their own sounds:
//   UramiLight   Urami lit: a low growl opening and closing, a whine gliding up under it (1.2 s)
//   UramiHum     the lit blade's hum: a low buzz beating slowly (a 2 s loop, seamless)
//   UramiWhine   the lit blade's whine: thin and high, raised with the swing (a 2 s loop, seamless)
//   UramiMark    a cut that marks: a heavy, dry hit (a low thump, a knock, a crack)
//   UramiBurst   the grudge bursts: a reversed swell into a heavy thump and a dark ring (1 s)
//   SumiIn       Sumigakure: an ink drop and the ink swirling in (1.2 s)
//   SumiOut      the ink lifts: a soft exhale (1.1 s)
// Wave A2's, Gofu and Hitodama (the same section), over the signs' chime and release:
//   GofuCast       the ward raised: paper fluttering (short high bursts of noise) and a faint chime
//   GofuAbsorb     a blow the ward took: a short struck bell (the chime's partials an octave down)
//                  and a paper tear
//   GofuBreak      the ward's last talisman burned (and, softer, its time run out): a lower bell
//                  bending down, a long tear and a falling rush
//   HitodamaSwell  the souls drawn in: a breath in (noise, its band sweeping up) under a sine
//                  gliding 220 to 660 Hz with a slow vibrato, the heal's soft swell
// The onryō's arts of wave A3 (docs/JUTSU-TREE.md; the owner, 2026-12-16: "Jutsus should always get
// sounds so it's more immersive"):
//   OnibiRoar      Onibi's cast: the fire catching in the hand, a low whump and a roar
//   OnibiCrackle   while it burns in the hand: a soft bed and crackles (a 2 s loop, seamless)
//   OnibiWhoosh    its throw: a whoosh falling in pitch
//   OnibiBurst     its end: a crack, a boom and the fire's rush dying away
//   TsukumoSummon  Tsukumo's cast: a whisper swelling up into glass
//   TsukumoHum     while the spirit kunai circle: a whispering hum, two tones beating 1 Hz apart
//                  (a 4 s loop, seamless)
//   TsukumoLaunch  a kunai sent: a metallic ping (an FM bell) and a short whisper
//   TsukumoHit     its hit: a glassy strike
// Ikazuchi's (game/Ikazuchi.h, wave A4):
//   IkazuchiCrackle  while a hand aims: sparse electric clicks that come faster and faster over a
//                    rising buzz and hiss (1.6 s)
//   IkazuchiCrack    the strike: a sharp white-noise crack (a 0.5 ms attack, most of it in 20 ms)
//                    with a bright snap and a low punch under it
//   IkazuchiThunder  after the crack: brown noise through a low pass (120 Hz), a first swell and
//                    three rolls, dying over about 3 s
// Bunshin's, the shadow double (game/jutsu/ShadowDouble.h, 2026-12-18):
//   BunshinAppear    its cast, the double stepping out: a whoosh (noise swept up and back down) under
//                    two tones a few Hz apart (one voice and its double) swelling in (0.9 s)
//   BunshinEcho      each echo that lands: a soft "shing" (a high ring, its partials inharmonic) and
//                    the same ring again, quieter, 90 ms later: its echo (0.5 s)
//   BunshinFade      the double fades: a sigh (noise falling 1.4 kHz -> 300 Hz) over a tone gliding
//                    down (1.0 s)
// The war horn's (ChallengeOverhaul.h, the challenge's call; 2026-12-21, fix/war-horn: "a horn needs
// a horn"):
//   WarHorn  a low horn (about 2.6 s): three detuned saws round 98 Hz and a sine an octave under,
//            through two low passes whose cutoff rises with the breath (brass is brighter louder),
//            scooping up into its pitch, swelling in over 0.6 s, a slow vibrato, a little breath
//            noise, and a long tail that sags a little in pitch as the breath runs out
// Every buffer is mono float at kRate, its peak under kMostPeak (no clipping), its end silent
// (a loop's end runs on into its start instead: IsLoop).
//
// Pure: no Windows code (tests/jutsu_synth_selftest.cpp; it also writes each as a WAV:
// docs/jutsu-sounds/).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace tsv::jutsusynth {

inline constexpr int kRate = 48000;
inline constexpr float kMostPeak = 0.9f;
inline constexpr double kTwoPi = 6.283185307179586;

enum class Sound : int {
    Tick1, Tick2, Tick3, Cast, Fizzle, Drone, Clap, Bamboo, CastCombat, CastElements, CastSpirit, CastStealth,
    // The arts' own: Urami (UramiGame.h) and Sumigakure (SumigakureGame.h).
    UramiLight, UramiHum, UramiWhine, UramiMark, UramiBurst, SumiIn, SumiOut,
    // The arts' own (Gofu, Hitodama).
    GofuCast, GofuAbsorb, GofuBreak, HitodamaSwell,
    // The arts' own: Onibi and Tsukumo.
    OnibiRoar, OnibiCrackle, OnibiWhoosh, OnibiBurst, TsukumoSummon, TsukumoHum, TsukumoLaunch, TsukumoHit,
    // Ikazuchi.
    IkazuchiCrackle, IkazuchiCrack, IkazuchiThunder,
    // Bunshin, the shadow double.
    BunshinAppear, BunshinEcho, BunshinFade,
    // The war horn (the challenge's call).
    WarHorn,
    Count
};
inline constexpr int kSounds = static_cast<int>(Sound::Count);

inline const char* Name(Sound s) {
    switch (s) {
        case Sound::Tick1: return "tick1";
        case Sound::Tick2: return "tick2";
        case Sound::Tick3: return "tick3";
        case Sound::Cast: return "cast";
        case Sound::Fizzle: return "fizzle";
        case Sound::Drone: return "drone";
        case Sound::Clap: return "clap";
        case Sound::Bamboo: return "bamboo";
        case Sound::CastCombat: return "cast_combat";
        case Sound::CastElements: return "cast_elements";
        case Sound::CastSpirit: return "cast_spirit";
        case Sound::CastStealth: return "cast_stealth";
        case Sound::UramiLight: return "urami_light";
        case Sound::UramiHum: return "urami_hum";
        case Sound::UramiWhine: return "urami_whine";
        case Sound::UramiMark: return "urami_mark";
        case Sound::UramiBurst: return "urami_burst";
        case Sound::SumiIn: return "sumi_in";
        case Sound::SumiOut: return "sumi_out";
        case Sound::GofuCast: return "gofu_cast";
        case Sound::GofuAbsorb: return "gofu_absorb";
        case Sound::GofuBreak: return "gofu_break";
        case Sound::HitodamaSwell: return "hitodama_swell";
        case Sound::OnibiRoar: return "onibi_roar";
        case Sound::OnibiCrackle: return "onibi_crackle";
        case Sound::OnibiWhoosh: return "onibi_whoosh";
        case Sound::OnibiBurst: return "onibi_burst";
        case Sound::TsukumoSummon: return "tsukumo_summon";
        case Sound::TsukumoHum: return "tsukumo_hum";
        case Sound::TsukumoLaunch: return "tsukumo_launch";
        case Sound::TsukumoHit: return "tsukumo_hit";
        case Sound::IkazuchiCrackle: return "ikazuchi_crackle";
        case Sound::IkazuchiCrack: return "ikazuchi_crack";
        case Sound::IkazuchiThunder: return "ikazuchi_thunder";
        case Sound::BunshinAppear: return "bunshin_appear";
        case Sound::BunshinEcho: return "bunshin_echo";
        case Sound::BunshinFade: return "bunshin_fade";
        case Sound::WarHorn: return "war_horn";
        default: return "?";
    }
}

// A loop: its end runs on into its start.
inline bool IsLoop(Sound s) {
    return s == Sound::Drone || s == Sound::UramiHum || s == Sound::UramiWhine || s == Sound::OnibiCrackle ||
           s == Sound::TsukumoHum;
}

// A sound a cast may play (a spell's cast sound): no loop, not the fizzle.
inline bool CastLike(Sound s) {
    return !IsLoop(s) && s != Sound::Fizzle && s != Sound::Count && static_cast<int>(s) >= 0 &&
           static_cast<int>(s) < static_cast<int>(Sound::Count);
}

// Lengths (s).
inline constexpr float kCastS = 1.0f;
inline constexpr float kFizzleS = 0.1f;
inline constexpr float kDroneS = 4.0f;  // every partial whole cycles in it: the loop is seamless
inline constexpr float kClapS = 0.45f;  // the seal's clap (owner 2026-12-16: "synthesize a jutsu clap noise")
inline constexpr float kSchoolCastS = 1.0f;
// The arts' own.
inline constexpr float kUramiLightS = 1.2f;
inline constexpr float kUramiLoopS = 2.0f;  // the hum's and the whine's: every partial whole cycles
inline constexpr float kUramiMarkS = 0.35f;
inline constexpr float kUramiBurstS = 1.0f;
inline constexpr float kSumiInS = 1.2f;
inline constexpr float kSumiOutS = 1.1f;
inline constexpr float kGofuCastS = 0.8f;
inline constexpr float kGofuAbsorbS = 0.6f;
inline constexpr float kGofuBreakS = 1.1f;
inline constexpr float kHitodamaS = 1.7f;

// The arts' own.
inline constexpr float kOnibiRoarS = 1.1f;
inline constexpr float kOnibiCrackleS = 2.0f;  // a loop
inline constexpr float kOnibiWhooshS = 0.6f;
inline constexpr float kOnibiBurstS = 1.4f;
inline constexpr float kTsukumoSummonS = 1.2f;
inline constexpr float kTsukumoHumS = 4.0f;  // a loop: its tones make whole cycles in it
inline constexpr float kTsukumoLaunchS = 0.4f;
inline constexpr float kTsukumoHitS = 0.5f;
inline constexpr float kIkazuchiCrackleS = 1.6f;
inline constexpr float kIkazuchiCrackS = 0.5f;
inline constexpr float kIkazuchiThunderS = 3.5f;
inline constexpr float kBunshinAppearS = 0.9f;
inline constexpr float kBunshinEchoS = 0.5f;
inline constexpr float kBunshinFadeS = 1.0f;
inline constexpr float kWarHornS = 2.6f;  // the war horn (its blow, its tail)
inline constexpr float kBambooS = 0.4f;  // a stalk cut through (Walkup.h: the stand cut in normal play)

// The air slices: each sign its own length, its own sweep's top and its own noise, so a chain of
// them sounds like quick hand motions, each a little higher and longer than the last.
inline float SliceS(int sign) {
    sign = sign < 1 ? 1 : sign > 3 ? 3 : sign;
    return 0.13f + 0.025f * static_cast<float>(sign - 1);  // 0.13, 0.155, 0.18 s
}
inline float SliceTopHz(int sign) {
    sign = sign < 1 ? 1 : sign > 3 ? 3 : sign;
    return 2600.0f + 600.0f * static_cast<float>(sign - 1);  // 2.6, 3.2, 3.8 kHz
}

// A small noise, the same on every machine.
struct Noise {
    uint32_t s = 0x1234567u;
    float Next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return static_cast<float>(s) / 2147483648.0f - 1.0f;  // -1 .. 1
    }
};

// A one-pole low pass at `hz`.
struct LowPass {
    float y = 0.0f;
    float Step(float x, float hz) {
        const float a = 1.0f - static_cast<float>(std::exp(-kTwoPi * hz / kRate));
        y += a * (x - y);
        return y;
    }
};

// A state-variable filter's band pass at `hz`, damping `q` (lower: narrower).
struct BandPass {
    float low = 0.0f, band = 0.0f;
    float Step(float x, float hz, float damping) {
        const float f = 2.0f * static_cast<float>(std::sin(kTwoPi * 0.5 * hz / kRate));
        const float high = x - low - damping * band;
        band += f * high;
        low += f * band;
        return band;
    }
};

inline int Samples(float seconds) { return static_cast<int>(std::lround(seconds * kRate)); }

inline float Peak(const std::vector<float>& b) {
    float p = 0.0f;
    for (float v : b) p = std::fmax(p, std::fabs(v));
    return p;
}

// To `peak`, then the last `fadeS` faded to silence (the end is 0).
inline void Finish(std::vector<float>* b, float peak, float fadeS) {
    const float p = Peak(*b);
    if (p > 0.0f) {
        for (float& v : *b) v *= peak / p;
    }
    const int n = static_cast<int>(b->size());
    const int fade = std::min(n, Samples(fadeS));
    for (int i = 0; i < fade; ++i) {
        const float k = static_cast<float>(i) / static_cast<float>(fade > 1 ? fade - 1 : 1);
        (*b)[static_cast<size_t>(n - 1 - i)] *= k;
    }
}

// A sign made: an air slice. Noise through a band pass that sweeps up from 500 Hz to the slice's
// top and back as the hand passes (its loudest 40% of the way), with a softer, wider layer under
// it for the air's rush.
inline std::vector<float> Tick(int sign) {
    std::vector<float> b(static_cast<size_t>(Samples(SliceS(sign))));
    Noise noise;
    noise.s = 0xA1Bu * static_cast<uint32_t>(sign < 1 ? 1 : sign) + 0x9E37u;
    BandPass narrow, wide;
    const double length = SliceS(sign);
    const double top = SliceTopHz(sign);
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double x = t / length;  // 0 .. 1 along the slice
        const double peakAt = 0.4;
        // The sweep: up to the top at the peak, then down a little more slowly.
        const double rise = x < peakAt ? x / peakAt : 1.0 - (x - peakAt) / (1.0 - peakAt);
        const double hz = 500.0 * std::pow(top / 500.0, rise);
        // The swell: in and out, the out longer.
        const double env = x < peakAt ? std::pow(x / peakAt, 2.0) : std::pow(1.0 - (x - peakAt) / (1.0 - peakAt), 1.6);
        const float n = noise.Next();
        const float swish = narrow.Step(n, static_cast<float>(hz), 0.7f);
        const float rush = 0.35f * wide.Step(n, static_cast<float>(hz * 0.6), 1.6f);
        b[i] = static_cast<float>(env) * (swish + rush);
    }
    Finish(&b, 0.5f, 0.01f);
    return b;
}

// A broken chain: low-passed noise and a low knock, short and soft.
inline std::vector<float> Fizzle() {
    std::vector<float> b(static_cast<size_t>(Samples(kFizzleS)));
    Noise noise;
    noise.s = 0xBADC0DEu;
    LowPass lp;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float attack = static_cast<float>(std::fmin(1.0, t / 0.002));
        const float thud = lp.Step(noise.Next(), 600.0f) * static_cast<float>(std::exp(-t / 0.012)) * 2.5f;
        const float knock = 0.6f * static_cast<float>(std::sin(kTwoPi * 170.0 * t) * std::exp(-t / 0.03));
        b[i] = attack * (thud + knock);
    }
    Finish(&b, 0.35f, 0.02f);
    return b;
}

// The release: a breath's whoosh (band-passed noise sweeping up and back), a taiko's thump (a
// sine falling 120 -> 50 Hz with a low thud) at 0.17 s as the breath peaks, and a bell's tail
// (inharmonic partials, each a detuned pair that beats: the shimmer) from 0.19 s.
inline std::vector<float> Cast() {
    std::vector<float> b(static_cast<size_t>(Samples(kCastS)));
    Noise noise;
    noise.s = 0xC0FFEEu;
    Noise thudNoise;
    thudNoise.s = 0x51DE5u;
    BandPass whoosh;
    LowPass thudLow;
    double thumpPhase = 0.0;
    constexpr double kBell = 523.25;  // C5
    const double ratio[4] = {1.0, 2.0, 2.76, 5.40};
    const double amp[4] = {1.0, 0.5, 0.45, 0.25};
    const double decay[4] = {0.9, 0.6, 0.45, 0.25};
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        // The whoosh: its band up to 2.2 kHz by 0.35 s, down to 800 Hz by 0.7 s.
        const double sweep = t < 0.35 ? 300.0 * std::pow(2200.0 / 300.0, t / 0.35)
                                      : 2200.0 * std::pow(800.0 / 2200.0, std::fmin(1.0, (t - 0.35) / 0.35));
        const double breathEnv = t < 0.16 ? (t / 0.16) * (t / 0.16) : std::exp(-(t - 0.16) / 0.2);
        const float breath = 3.0f * whoosh.Step(noise.Next(), static_cast<float>(sweep), 1.2f) *
                             static_cast<float>(breathEnv);
        // The thump.
        float thump = 0.0f;
        if (t >= 0.17) {
            const double u = t - 0.17;
            const double hz = 50.0 + 70.0 * std::exp(-u / 0.04);
            thumpPhase += kTwoPi * hz / kRate;
            const double env = std::fmin(1.0, u / 0.003) * std::exp(-u / 0.22);
            const float thud = thudLow.Step(thudNoise.Next(), 200.0f) * static_cast<float>(std::exp(-u / 0.02)) * 3.0f;
            thump = static_cast<float>(0.9 * std::sin(thumpPhase) * env) + thud;
        }
        // The bell.
        float bell = 0.0f;
        if (t >= 0.19) {
            const double u = t - 0.19;
            const double attack = std::fmin(1.0, u / 0.005);
            double sum = 0.0;
            for (int k = 0; k < 4; ++k) {
                const double hz = kBell * ratio[k];
                sum += amp[k] * std::exp(-u / decay[k]) *
                       0.5 * (std::sin(kTwoPi * hz * u) + std::sin(kTwoPi * (hz + 1.5 + 0.7 * k) * u));
            }
            bell = static_cast<float>(0.35 * attack * sum);
        }
        b[i] = breath + thump + bell;
    }
    Finish(&b, 0.85f, 0.03f);
    return b;
}

// The realm's drone: 55 Hz and 55.75 Hz beating (0.75 Hz), their octave and fifth above, swelling
// at 0.25 Hz. Every frequency makes whole cycles in kDroneS: played as a loop it never clicks.
inline constexpr double kDroneHz[4] = {55.0, 55.75, 110.5, 165.25};
inline double DroneAt(double t) {
    const double tone = 0.5 * std::sin(kTwoPi * kDroneHz[0] * t) + 0.5 * std::sin(kTwoPi * kDroneHz[1] * t) +
                        0.25 * std::sin(kTwoPi * kDroneHz[2] * t) + 0.08 * std::sin(kTwoPi * kDroneHz[3] * t);
    return tone * (1.0 + 0.15 * std::sin(kTwoPi * 0.25 * t));
}
inline constexpr double kDroneScale = 0.6 / 1.53;  // its peak (1.33 * 1.15) to about 0.6

inline std::vector<float> Drone() {
    std::vector<float> b(static_cast<size_t>(Samples(kDroneS)));
    for (size_t i = 0; i < b.size(); ++i) b[i] = static_cast<float>(DroneAt(static_cast<double>(i) / kRate) * kDroneScale);
    return b;
}

// The seal's clap, the palms meeting as the seal stance forms (owner 2026-12-16: "We need to
// synthesize a jutsu clap noise"; then "more like a clap and less like a snare drum"; 2026-12-18:
// "I don't really hear it ... it doesn't sound like an actual clap"). Third voice: a real clap is
// one sharp crack, the air between the palms bursting out in well under a millisecond. Here: two
// broadband cracks 1.6 ms apart (the fingers, then the palms), high-passed so they snap, each gone
// in about 5 ms; the cupped hands' body around 1 kHz (and 2.2 kHz) under them, gone in 15 ms;
// the palms' thump (low-passed noise and a 190 Hz knock) for weight; then a little room. At full
// level (it was at 0.6). No asset: made here, the same on every machine.
inline std::vector<float> Clap() {
    std::vector<float> b(static_cast<size_t>(Samples(kClapS)));
    Noise noise, thumpNoise;
    noise.s = 0xC1A9u;
    thumpNoise.s = 0x7A1Bu;
    BandPass body, body2;
    LowPass snapLow;  // the crack high-passed: the noise less its lows
    LowPass thumpLow;
    const double cracks[2] = {0.0, 0.0016};
    const double weights[2] = {0.7, 1.0};
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float n = noise.Next();
        double crackEnv = 0.0;
        for (int k = 0; k < 2; ++k) {
            const double d = t - cracks[k];
            if (d >= 0.0) crackEnv += weights[k] * std::fmin(1.0, d / 0.0002) * std::exp(-d / 0.0022);
        }
        const double crack = 1.6 * crackEnv * (n - snapLow.Step(n, 900.0f));
        const double bodyEnv = std::fmin(1.0, t / 0.0004) * std::exp(-t / 0.0065);
        const double cupped = bodyEnv * (1.4 * body.Step(n, 1050.0f, 0.5f) + 0.7 * body2.Step(n, 2200.0f, 0.7f));
        const double thump = std::fmin(1.0, t / 0.0006) * std::exp(-t / 0.006) *
                             (1.1 * thumpLow.Step(thumpNoise.Next(), 350.0f) + 0.35 * std::sin(kTwoPi * 190.0 * t));
        b[i] = static_cast<float>(crack + cupped + thump);
    }
    // A little reverb (the owner: "add a little bit of reverb to it"): three damped feedback
    // combs (a small wooden room's 23, 31 and 41 ms) and an all-pass to smear them, mixed in at
    // a quarter, so the clap rings briefly in the space around the onryō.
    const int dl[3] = {Samples(0.023f), Samples(0.031f), Samples(0.041f)};
    const float fb[3] = {0.52f, 0.48f, 0.44f};
    std::vector<float> comb[3];
    for (int c = 0; c < 3; ++c) comb[c].assign(static_cast<size_t>(dl[c]), 0.0f);
    float damp[3] = {0.0f, 0.0f, 0.0f};
    const int ap = Samples(0.0067f);
    std::vector<float> apBuf(static_cast<size_t>(ap), 0.0f);
    size_t pos[3] = {0, 0, 0}, apPos = 0;
    for (size_t i = 0; i < b.size(); ++i) {
        float wet = 0.0f;
        for (int c = 0; c < 3; ++c) {
            const float out = comb[c][pos[c]];
            damp[c] += 0.35f * (out - damp[c]);  // the walls soak up the highs
            comb[c][pos[c]] = b[i] + fb[c] * damp[c];
            pos[c] = (pos[c] + 1) % comb[c].size();
            wet += out;
        }
        wet /= 3.0f;
        const float delayed = apBuf[apPos];
        const float apOut = -0.5f * wet + delayed;
        apBuf[apPos] = wet + 0.5f * apOut;
        apPos = (apPos + 1) % apBuf.size();
        b[i] += 0.18f * apOut;
    }
    Finish(&b, kMostPeak, 0.06f);
    return b;
}

// A bamboo stalk cut through: the edge's short hiss, a crack, and the hollow tube's knock (three
// damped tones, as a struck tube open at one end: odd partials) with the cut piece's second,
// higher knock a moment later. No asset: made here.
inline std::vector<float> Bamboo() {
    std::vector<float> b(static_cast<size_t>(Samples(kBambooS)));
    Noise noise;
    noise.s = 0xBA3B00u;
    BandPass hiss, crack;
    const auto knock = [](double t, double hz, double decay) {
        if (t < 0.0) return 0.0;
        return (std::sin(kTwoPi * hz * t) * std::exp(-t / decay) +
                0.45 * std::sin(kTwoPi * hz * 2.94 * t) * std::exp(-t / (decay * 0.5)) +
                0.2 * std::sin(kTwoPi * hz * 4.8 * t) * std::exp(-t / (decay * 0.3)));
    };
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float n = noise.Next();
        const double air = hiss.Step(n, 4200.0f, 1.0f) * std::exp(-t / 0.02);
        const double snap = crack.Step(n, 1900.0f, 0.9f) * (t >= 0.012 ? std::exp(-(t - 0.012) / 0.006) : 0.0);
        const double attack = std::fmin(1.0, t / 0.0008);
        b[i] = static_cast<float>(attack * (0.5 * air + 1.2 * snap + 0.8 * knock(t - 0.012, 430.0, 0.045) +
                                            0.35 * knock(t - 0.11, 610.0, 0.03)));
    }
    Finish(&b, 0.6f, 0.08f);
    return b;
}

// Urami's grudge: two saws at 80 and 80.6 Hz (a slow beat) through a low pass, swelling in
// 0.15 s, a taiko thump (a sine falling 110 -> 45 Hz) at 0.12 s, then the growl fading to a
// near-silent bed.
inline std::vector<float> CastCombat() {
    std::vector<float> b(static_cast<size_t>(Samples(kSchoolCastS)));
    LowPass growlLow, growlLow2;
    double phaseA = 0.0, phaseB = 0.0, thumpPhase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        phaseA += 80.0 / kRate;
        phaseB += 80.6 / kRate;
        phaseA -= std::floor(phaseA);
        phaseB -= std::floor(phaseB);
        const float saws = static_cast<float>((2.0 * phaseA - 1.0) + (2.0 * phaseB - 1.0));
        const float growl = growlLow2.Step(growlLow.Step(saws, 320.0f), 320.0f);
        const double env = t < 0.15 ? t / 0.15 : 0.12 + 0.88 * std::exp(-(t - 0.15) / 0.18);
        float thump = 0.0f;
        if (t >= 0.12) {
            const double u = t - 0.12;
            thumpPhase += kTwoPi * (45.0 + 65.0 * std::exp(-u / 0.05)) / kRate;
            thump = static_cast<float>(std::sin(thumpPhase) * std::fmin(1.0, u / 0.003) * std::exp(-u / 0.2));
        }
        b[i] = static_cast<float>(1.6 * growl * env * std::exp(-t / 0.7)) + 0.8f * thump;
    }
    Finish(&b, 0.8f, 0.05f);
    return b;
}

// Onibi's and Ikazuchi's: a crack (white noise, 1 ms attack, gone in about 25 ms), a crackle of
// fire (noise band-passed round 3 kHz, gated at random 6 ms grains) and a rumble (brown noise
// through a 120 Hz low pass, a 0.45 s decay).
inline std::vector<float> CastElements() {
    std::vector<float> b(static_cast<size_t>(Samples(kSchoolCastS)));
    Noise crackNoise, crackleNoise, gateNoise, rumbleNoise;
    crackNoise.s = 0xC4AC4u;
    crackleNoise.s = 0xF14E5u;
    gateNoise.s = 0x6A7E5u;
    rumbleNoise.s = 0xB2093u;
    BandPass crackle;
    LowPass rumbleLow, brown;
    float gate = 0.0f;
    const int grain = Samples(0.006f);
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float crack = crackNoise.Next() * static_cast<float>(std::fmin(1.0, t / 0.001) * std::exp(-t / 0.008));
        if (i % static_cast<size_t>(grain) == 0) gate = gateNoise.Next() > 0.35f ? 1.0f : 0.0f;
        const float fire = crackle.Step(crackleNoise.Next(), 3000.0f, 0.6f) * gate *
                           static_cast<float>(std::fmin(1.0, t / 0.03) * std::exp(-t / 0.35));
        const float rumble = rumbleLow.Step(brown.Step(rumbleNoise.Next(), 40.0f), 120.0f) *
                             static_cast<float>(std::fmin(1.0, t / 0.02) * std::exp(-t / 0.45));
        b[i] = 1.6f * crack + 2.0f * fire + 22.0f * rumble;
    }
    Finish(&b, 0.85f, 0.05f);
    return b;
}

// A temple bell's partials (inharmonic, each a detuned pair that beats), for CastSpirit's tail.
// (The sign ticks' crystal chime had the same ones until the ticks became air slices, 2026-12-16.)
inline constexpr double kTempleBellRatio[4] = {1.0, 2.76, 5.40, 8.93};
inline constexpr double kTempleBellAmp[4] = {1.0, 0.45, 0.25, 0.12};
inline constexpr double kTempleBellDecay[4] = {0.3, 0.14, 0.07, 0.035};  // s: e^-1 (CastSpirit: twice as long)
inline constexpr double kTempleBellBeat[4] = {2.1, 3.3, 4.7, 6.1};       // Hz between each pair

// Gofu's, Hitodama's, Tsukumo's: a breath in (noise band-passed from 400 Hz up to 2 kHz over
// 0.3 s) under a glide from E4 up to E5 (330 -> 659 Hz), into a temple bell's tail at E5 (the
// partials above, slower) from 0.28 s.
inline std::vector<float> CastSpirit() {
    std::vector<float> b(static_cast<size_t>(Samples(kSchoolCastS)));
    Noise noise;
    noise.s = 0x5B1217u;
    BandPass breathBand;
    double glidePhase = 0.0;
    constexpr double kBellHz = 659.26;  // E5
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double sweep = 400.0 * std::pow(5.0, std::fmin(1.0, t / 0.3));
        const double breathEnv = t < 0.28 ? (t / 0.28) * (t / 0.28) : std::exp(-(t - 0.28) / 0.08);
        const float breath = 2.2f * breathBand.Step(noise.Next(), static_cast<float>(sweep), 1.0f) *
                             static_cast<float>(breathEnv);
        const double glideHz = 330.0 * std::pow(2.0, std::fmin(1.0, t / 0.28));
        glidePhase += kTwoPi * glideHz / kRate;
        const double glideEnv = t < 0.28 ? 0.5 * t / 0.28 : 0.5 * std::exp(-(t - 0.28) / 0.05);
        float bell = 0.0f;
        if (t >= 0.28) {
            const double u = t - 0.28;
            double sum = 0.0;
            for (int k = 0; k < 4; ++k) {
                const double hz = kBellHz * kTempleBellRatio[k];
                sum += kTempleBellAmp[k] * std::exp(-u / (2.0 * kTempleBellDecay[k])) *
                       0.5 * (std::sin(kTwoPi * hz * u) + std::sin(kTwoPi * (hz + kTempleBellBeat[k]) * u));
            }
            bell = static_cast<float>(std::fmin(1.0, u / 0.004) * sum);
        }
        b[i] = breath + static_cast<float>(glideEnv * std::sin(glidePhase)) + 0.9f * bell;
    }
    Finish(&b, 0.75f, 0.05f);
    return b;
}

// The stealth arts': an ink drop (a sine falling 900 -> 300 Hz in 80 ms) and a slow exhale
// (noise through a 1.5 kHz low pass, swelling to 0.3 s and fading by 1 s). Quiet: no thump.
inline std::vector<float> CastStealth() {
    std::vector<float> b(static_cast<size_t>(Samples(kSchoolCastS)));
    Noise noise;
    noise.s = 0x1A4D20u;
    LowPass breathLow, breathLow2;
    double dropPhase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double dropHz = 300.0 + 600.0 * std::exp(-t / 0.03);
        dropPhase += kTwoPi * dropHz / kRate;
        const double dropEnv = std::fmin(1.0, t / 0.002) * std::exp(-t / 0.07);
        const double exhaleEnv = t < 0.3 ? t / 0.3 : std::exp(-(t - 0.3) / 0.22);
        const float exhale = breathLow2.Step(breathLow.Step(noise.Next(), 1500.0f), 1500.0f) *
                             static_cast<float>(exhaleEnv);
        b[i] = static_cast<float>(dropEnv * std::sin(dropPhase)) + 2.0f * exhale;
    }
    Finish(&b, 0.5f, 0.05f);
    return b;
}

// --- Urami: the blade's grudge (UramiGame.h) ---------------------------------------------------

// A loop's buffer scaled to `peak` with no fade (its end runs on into its start).
inline void ToPeak(std::vector<float>* b, float peak) {
    const float p = Peak(*b);
    if (p > 0.0f) {
        for (float& v : *b) v *= peak / p;
    }
}

// Urami lit: a low growl (two saws a hair apart, 55 and 55.6 Hz, their partials up to 2 kHz)
// through a low pass that opens from 120 to 900 Hz over 0.3 s and closes to 200 Hz, a thin whine
// gliding up an octave under it (660 to 1320 Hz: the hum's own whine) and a soft breath at its
// front; it settles toward the hum's level.
inline constexpr double kGrowlHz[2] = {55.0, 55.6};
inline constexpr int kGrowlPartials = 36;
inline std::vector<float> UramiLight() {
    std::vector<float> b(static_cast<size_t>(Samples(kUramiLightS)));
    Noise noise;
    noise.s = 0x0DA11u;
    LowPass low1, low2;
    BandPass breath;
    double whinePhase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        double saw = 0.0;
        for (double hz : kGrowlHz) {
            const double phase = std::fmod(kTwoPi * hz * t, kTwoPi);
            for (int k = 1; k <= kGrowlPartials; ++k) saw += std::sin(k * phase) / k;
        }
        const double cutoff = t < 0.3 ? 120.0 * std::pow(900.0 / 120.0, t / 0.3)
                                      : 900.0 * std::pow(200.0 / 900.0, std::fmin(1.0, (t - 0.3) / 0.6));
        const float growl = low2.Step(low1.Step(static_cast<float>(0.25 * saw), static_cast<float>(cutoff)),
                                      static_cast<float>(cutoff));
        const double env = t < 0.08 ? (t / 0.08) * (t / 0.08) : 0.25 + 0.75 * std::exp(-(t - 0.08) / 0.35);
        const double whineHz = 660.0 * std::pow(2.0, std::fmin(1.0, t / 0.8));
        whinePhase += kTwoPi * whineHz / kRate;
        const double whineEnv = std::fmin(1.0, t / 0.2) * (t < 0.9 ? 1.0 : std::exp(-(t - 0.9) / 0.15));
        const float whine = static_cast<float>(0.07 * std::sin(whinePhase) * whineEnv);
        const float air = 0.6f * breath.Step(noise.Next(), 1500.0f, 1.0f) *
                          static_cast<float>(std::fmin(1.0, t / 0.01) * std::exp(-t / 0.12));
        b[i] = static_cast<float>(env) * 2.5f * growl + whine + air;
    }
    Finish(&b, 0.8f, 0.05f);
    return b;
}

// The lit blade's hum, a seamless 2 s loop: a buzz at 82.5 Hz (a saw's first 10 partials) and a
// sine at 83 Hz beside it (a 0.5 Hz beat), swelling at 0.5 Hz. Every partial makes whole cycles in
// kUramiLoopS (all are multiples of 0.5 Hz).
inline constexpr double kHumHz = 82.5;
inline constexpr double kHumPairHz = 83.0;
inline constexpr int kHumPartials = 10;
inline double HumAt(double t) {
    double saw = 0.0;
    for (int k = 1; k <= kHumPartials; ++k) saw += std::sin(kTwoPi * kHumHz * k * t) / k;
    return (0.45 * saw + 0.6 * std::sin(kTwoPi * kHumPairHz * t)) * (1.0 + 0.15 * std::sin(kTwoPi * 0.5 * t));
}
inline std::vector<float> UramiHum() {
    std::vector<float> b(static_cast<size_t>(Samples(kUramiLoopS)));
    for (size_t i = 0; i < b.size(); ++i) b[i] = static_cast<float>(HumAt(static_cast<double>(i) / kRate));
    ToPeak(&b, 0.55f);
    return b;
}

// The lit blade's whine, a seamless 2 s loop: 1320 Hz and 1321.5 Hz beating, a fifth over them
// (1980 Hz) and the octave (2640.5 Hz) faint, swelling at 1.5 Hz. UramiGame.cpp raises its
// level with the swing (JutsuSound.h SetLoop). Whole cycles in kUramiLoopS.
inline constexpr double kWhineHz[4] = {1320.0, 1321.5, 1980.0, 2640.5};
inline constexpr double kWhineAmp[4] = {1.0, 0.7, 0.25, 0.12};
inline double WhineAt(double t) {
    double sum = 0.0;
    for (int k = 0; k < 4; ++k) sum += kWhineAmp[k] * std::sin(kTwoPi * kWhineHz[k] * t + 0.4 * k);
    return sum * (1.0 + 0.2 * std::sin(kTwoPi * 1.5 * t));
}
inline std::vector<float> UramiWhine() {
    std::vector<float> b(static_cast<size_t>(Samples(kUramiLoopS)));
    for (size_t i = 0; i < b.size(); ++i) b[i] = static_cast<float>(WhineAt(static_cast<double>(i) / kRate));
    ToPeak(&b, 0.45f);
    return b;
}

// A cut that marks: a heavy, dry hit. A low thump (a sine falling 110 to 45 Hz, 90 ms), a knock
// (noise band-passed at 1.8 kHz, gone in 10 ms) and a crack at its front (noise, 3 ms).
inline std::vector<float> UramiMark() {
    std::vector<float> b(static_cast<size_t>(Samples(kUramiMarkS)));
    Noise noise;
    noise.s = 0x4A11Du;
    BandPass knock;
    double phase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double hz = 45.0 + 65.0 * std::exp(-t / 0.03);
        phase += kTwoPi * hz / kRate;
        const double attack = std::fmin(1.0, t / 0.0015);
        const double thump = std::sin(phase) * std::exp(-t / 0.09);
        const float n = noise.Next();
        const float knocked = 2.2f * knock.Step(n, 1800.0f, 0.6f) * static_cast<float>(std::exp(-t / 0.01));
        const float crack = t < 0.003 ? 0.5f * n * static_cast<float>(1.0 - t / 0.003) : 0.0f;
        b[i] = static_cast<float>(attack) * (static_cast<float>(thump) + knocked + crack);
    }
    Finish(&b, 0.8f, 0.03f);
    return b;
}

// The grudge bursts: a reversed swell (low-passed noise opening up and a tone rising 55 to 110 Hz,
// swelling as a cube over kBurstHitS and cut at its peak) into a heavy thump (a sine falling 90 to
// 38 Hz, 0.3 s) with a crack, and a dark ring after it (110 and 111.3 Hz beating, 0.5 s).
inline constexpr double kBurstHitS = 0.32;
inline std::vector<float> UramiBurst() {
    std::vector<float> b(static_cast<size_t>(Samples(kUramiBurstS)));
    Noise noise;
    noise.s = 0xB0057u;
    LowPass swellLow;
    double tonePhase = 0.0, thumpPhase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float n = noise.Next();
        float out = 0.0f;
        if (t < kBurstHitS) {
            const double k = t / kBurstHitS;
            tonePhase += kTwoPi * (55.0 + 55.0 * k) / kRate;
            const float swept = swellLow.Step(n, static_cast<float>(400.0 + 2600.0 * k));
            out = static_cast<float>(k * k * k) * (1.6f * swept + 0.5f * static_cast<float>(std::sin(tonePhase)));
        } else {
            const double u = t - kBurstHitS;
            const double hz = 38.0 + 52.0 * std::exp(-u / 0.05);
            thumpPhase += kTwoPi * hz / kRate;
            const double thump = std::sin(thumpPhase) * std::fmin(1.0, u / 0.002) * std::exp(-u / 0.3);
            const double crack = n * std::exp(-u / 0.006) * 0.8;
            const double ring = 0.3 * std::fmin(1.0, u / 0.01) * std::exp(-u / 0.5) *
                                (std::sin(kTwoPi * 110.0 * u) + std::sin(kTwoPi * 111.3 * u));
            out = static_cast<float>(thump + crack + ring);
        }
        b[i] = out;
    }
    Finish(&b, 0.88f, 0.05f);
    return b;
}

// --- Sumigakure: the ink cloak (SumigakureGame.h) ----------------------------------------------

// The ink swirls in: a drop (a sine falling 900 to 300 Hz in 80 ms) and noise through a band that
// swirls (its middle swinging 3 times a second) as it sinks from 1.8 kHz to 400 Hz, swelling to
// 0.45 s and settling; a faint 70 Hz under it, the ink's weight.
inline std::vector<float> SumiIn() {
    std::vector<float> b(static_cast<size_t>(Samples(kSumiInS)));
    Noise noise;
    noise.s = 0x5E141u;
    BandPass swirl;
    double dropPhase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double dropHz = 900.0 * std::pow(300.0 / 900.0, std::fmin(1.0, t / 0.08));
        dropPhase += kTwoPi * dropHz / kRate;
        const double drop = 0.7 * std::sin(dropPhase) * std::fmin(1.0, t / 0.002) * std::exp(-t / 0.12);
        const double center = 1800.0 * std::pow(400.0 / 1800.0, t / kSumiInS) * (1.0 + 0.35 * std::sin(kTwoPi * 3.0 * t));
        const double env = t < 0.45 ? (t / 0.45) * (t / 0.45) : std::exp(-(t - 0.45) / 0.3);
        const float swirled = 2.2f * swirl.Step(noise.Next(), static_cast<float>(center), 0.5f) * static_cast<float>(env);
        const double weight = 0.15 * std::sin(kTwoPi * 70.0 * t) * env;
        b[i] = static_cast<float>(drop + weight) + swirled;
    }
    Finish(&b, 0.7f, 0.06f);
    return b;
}

// The ink lifts: a soft exhale, noise through a low pass closing from 2.2 kHz to 250 Hz (two poles)
// with a little of a 600 Hz band (the breath's voice), in over 0.15 s and out slowly.
inline std::vector<float> SumiOut() {
    std::vector<float> b(static_cast<size_t>(Samples(kSumiOutS)));
    Noise noise;
    noise.s = 0xE7A1Eu;
    LowPass low1, low2;
    BandPass voice;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float cutoff = static_cast<float>(2200.0 * std::pow(250.0 / 2200.0, t / kSumiOutS));
        const float n = noise.Next();
        const float breath = low2.Step(low1.Step(n, cutoff), cutoff) + 0.3f * voice.Step(n, 600.0f, 1.2f);
        const double env = t < 0.15 ? (t / 0.15) * (t / 0.15) : std::exp(-(t - 0.15) / 0.35);
        b[i] = breath * static_cast<float>(env);
    }
    Finish(&b, 0.45f, 0.1f);
    return b;
}

// --- The arts' own (wave A2) ---------------------------------------------------------------------

// The ward's bells are the temple bell's (its partials above), tuned under E6: the absorb an octave
// down, the break two.
inline constexpr float kWardBellHz = 1318.51f;

// A paper's crackle: noise let through in short random runs (a tear, not a hiss).
struct Crackle {
    Noise gate;
    int left = 0;
    float level = 0.0f;
    float Step() {
        if (left <= 0) {
            const float r = 0.5f + 0.5f * gate.Next();  // 0 .. 1
            level = r > 0.55f ? 1.0f : 0.2f;
            left = 40 + static_cast<int>(r * 220.0f);  // 1 to 5 ms
        }
        --left;
        return level;
    }
};

// The ward raised: seven flutters of a paper strip (high band-passed noise, each a few ms) slowing
// and softening, a soft low whump as the strips lift, and a faint chime (B6) under them.
inline std::vector<float> GofuCast() {
    std::vector<float> b(static_cast<size_t>(Samples(kGofuCastS)));
    Noise noise;
    noise.s = 0x6F7FA11u;
    Noise low;
    low.s = 0x10F7u;
    BandPass hi, mid;
    LowPass whump;
    constexpr double kFlutter[7] = {0.0, 0.045, 0.087, 0.14, 0.195, 0.262, 0.345};
    constexpr double kFlutterAmp[7] = {1.0, 0.9, 0.8, 0.7, 0.55, 0.45, 0.35};
    constexpr double kWard = 1975.53;  // B6
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        double env = 0.0;
        for (int k = 0; k < 7; ++k) {
            const double u = t - kFlutter[k];
            if (u < 0.0 || u > 0.05) continue;
            env += kFlutterAmp[k] * std::fmin(1.0, u / 0.0012) * std::exp(-u / 0.007);
        }
        const float n = noise.Next();
        const float paper = static_cast<float>(env) * (1.6f * hi.Step(n, 4500.0f, 0.9f) + 0.9f * mid.Step(n, 2200.0f, 1.1f));
        const float lift = whump.Step(low.Next(), 300.0f) * static_cast<float>(std::fmin(1.0, t / 0.004) * std::exp(-t / 0.035)) * 2.2f;
        double chime = 0.0;
        if (t >= 0.03) {
            const double u = t - 0.03;
            for (int k = 0; k < 3; ++k) {
                const double hz = kWard * kTempleBellRatio[k];
                if (hz * 2.0 >= kRate * 0.9) continue;
                chime += kTempleBellAmp[k] * std::exp(-u / (kTempleBellDecay[k] * 1.2)) * std::sin(kTwoPi * hz * u);
            }
            chime *= std::fmin(1.0, u / 0.002) * 0.22;
        }
        b[i] = paper + lift + static_cast<float>(chime);
    }
    Finish(&b, 0.6f, 0.04f);
    return b;
}

// A blow the ward took: a short struck bell (the chimes' partials an octave below the first sign's,
// E5) and a paper tear over its first 90 ms.
inline std::vector<float> GofuAbsorb() {
    std::vector<float> b(static_cast<size_t>(Samples(kGofuAbsorbS)));
    Noise noise;
    noise.s = 0xAB50Bu;
    Crackle crackle;
    crackle.gate.s = 0x7EA7u;
    BandPass tear;
    const double f = kWardBellHz * 0.5;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        double bell = 0.0;
        for (int k = 0; k < 4; ++k) {
            const double hz = f * kTempleBellRatio[k];
            bell += kTempleBellAmp[k] * std::exp(-t / (kTempleBellDecay[k] * 0.8)) *
                    (std::sin(kTwoPi * hz * t) + 0.3 * std::sin(kTwoPi * (hz + kTempleBellBeat[k]) * t + 0.4 * k)) / 1.3;
        }
        bell *= std::fmin(1.0, t / 0.001);
        float rip = 0.0f;
        if (t < 0.09) {
            const float env = static_cast<float>(std::fmin(1.0, t / 0.003) * (1.0 - t / 0.09));
            rip = 1.4f * env * crackle.Step() * tear.Step(noise.Next(), 3800.0f, 0.7f);
        }
        b[i] = static_cast<float>(bell) + rip;
    }
    Finish(&b, 0.75f, 0.05f);
    return b;
}

// The ward broken: a lower bell (E4) bending down 3 %, a long tear over 0.28 s and a rush falling from
// 3 kHz to 400 Hz.
inline std::vector<float> GofuBreak() {
    std::vector<float> b(static_cast<size_t>(Samples(kGofuBreakS)));
    Noise noise;
    noise.s = 0xB4EA4u;
    Noise rushNoise;
    rushNoise.s = 0x4C5Bu;
    Crackle crackle;
    crackle.gate.s = 0x3A11u;
    BandPass tear, rush;
    double phase[4] = {};
    const double f = kWardBellHz * 0.25;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double bend = 1.0 - 0.03 * std::fmin(1.0, t / 1.0);
        double bell = 0.0;
        for (int k = 0; k < 4; ++k) {
            phase[k] += kTwoPi * f * kTempleBellRatio[k] * bend / kRate;
            bell += kTempleBellAmp[k] * std::exp(-t / (kTempleBellDecay[k] * 1.6)) * std::sin(phase[k]);
        }
        bell *= std::fmin(1.0, t / 0.001);
        float rip = 0.0f;
        if (t < 0.28) {
            const float env = static_cast<float>(std::fmin(1.0, t / 0.004) * (1.0 - t / 0.28));
            rip = 1.3f * env * crackle.Step() * tear.Step(noise.Next(), 3000.0f, 0.7f);
        }
        const double sweep = 3000.0 * std::pow(400.0 / 3000.0, std::fmin(1.0, t / 0.7));
        const double rushEnv = std::fmin(1.0, t / 0.02) * std::exp(-t / 0.3);
        const float whoosh = 1.4f * rush.Step(rushNoise.Next(), static_cast<float>(sweep), 1.0f) * static_cast<float>(rushEnv);
        b[i] = static_cast<float>(0.8 * bell) + rip + whoosh;
    }
    Finish(&b, 0.8f, 0.06f);
    return b;
}

// The souls drawn in, the heal's swell: a breath in (noise, its band sweeping 300 to 2500 Hz, growing
// over 1.2 s) under a sine gliding 220 to 660 Hz over 1.2 s with a slow vibrato (5 Hz, 0.6 %), its
// octave softer, swelling in and easing out by 1.65 s.
inline std::vector<float> HitodamaSwell() {
    std::vector<float> b(static_cast<size_t>(Samples(kHitodamaS)));
    Noise noise;
    noise.s = 0x50717u;
    BandPass breath;
    double phase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double g = std::fmin(t, 1.2) / 1.2;
        const double hz = 220.0 * std::pow(3.0, g) * (1.0 + 0.006 * std::sin(kTwoPi * 5.0 * t));
        phase += kTwoPi * hz / kRate;
        double rise = std::fmin(1.0, t / 0.35);
        rise = rise * rise * (3.0 - 2.0 * rise);
        const double fall = t < 1.25 ? 1.0 : t > 1.65 ? 0.0 : 0.5 + 0.5 * std::cos(3.141592653589793 * (t - 1.25) / 0.4);
        const double tone = (std::sin(phase) + 0.3 * std::sin(2.0 * phase)) * rise * fall;
        const double sweep = 300.0 * std::pow(2500.0 / 300.0, g);
        const double breathEnv = t < 1.2 ? g * g : std::exp(-(t - 1.2) / 0.15);
        const float air = 1.3f * breath.Step(noise.Next(), static_cast<float>(sweep), 1.0f) * static_cast<float>(breathEnv);
        b[i] = static_cast<float>(0.55 * tone) + air;
    }
    Finish(&b, 0.65f, 0.08f);
    return b;
}

// --- The arts of wave A3: Onibi and Tsukumo -----------------------------------------------------

// A one-pole high pass at `hz` (the noise's hiss and the glass's click).
struct HighPass {
    LowPass lp;
    float Step(float x, float hz) { return x - lp.Step(x, hz); }
};

// To `peak` with no fade (a loop runs on into its start).
inline void Normalize(std::vector<float>* b, float peak) {
    const float p = Peak(*b);
    if (p > 0.0f) {
        for (float& v : *b) v *= peak / p;
    }
}

// A loop's seam: `tail` holds what came after the loop's end (as long as the crossfade); the first
// samples are faded from it into the loop's own start (equal power: the two are uncorrelated noise),
// so the last sample runs on into the first as the render ran on.
inline void Seam(std::vector<float>* loop, const std::vector<float>& tail) {
    const size_t n = std::min(loop->size(), tail.size());
    for (size_t i = 0; i < n; ++i) {
        const double w = static_cast<double>(i) / static_cast<double>(n);
        (*loop)[i] = static_cast<float>((*loop)[i] * std::sqrt(w) + tail[i] * std::sqrt(1.0 - w));
    }
}

// Crackles: short popping sine bursts at random pitches (`fromHz` .. `toHz`), `perS` a second on
// average while `rate` (0 .. 1) says so, each dying in a few ms. Deterministic from its seed.
struct Crackles {
    static constexpr int kMost = 8;
    Noise pick;
    struct One {
        double at = -1.0, hz = 0.0, decay = 0.0, amp = 0.0, phase = 0.0;
    } one[kMost];
    float Step(double t, float perS, float rate, float fromHz, float toHz) {
        const float u = 0.5f * (pick.Next() + 1.0f);
        if (u < perS * rate / kRate) {
            int slot = 0;
            for (int i = 0; i < kMost; ++i) {
                if (one[i].at < 0.0 || t - one[i].at > 0.05) {
                    slot = i;
                    break;
                }
                if (one[i].at < one[slot].at) slot = i;
            }
            One& o = one[slot];
            o.at = t;
            o.hz = fromHz + (toHz - fromHz) * 0.5 * (pick.Next() + 1.0);
            o.decay = 0.003 + 0.007 * 0.5 * (pick.Next() + 1.0);
            o.amp = 0.35 + 0.65 * 0.5 * (pick.Next() + 1.0);
            o.phase = 3.14159 * pick.Next();
        }
        double sum = 0.0;
        for (const One& o : one) {
            if (o.at < 0.0) continue;
            const double u2 = t - o.at;
            if (u2 > 0.06) continue;
            sum += o.amp * std::exp(-u2 / o.decay) * std::sin(kTwoPi * o.hz * u2 + o.phase);
        }
        return static_cast<float>(sum);
    }
};

// Onibi's cast: the fire catching in the hand. A low whump (a sine falling 75 -> 40 Hz), a roar (noise
// through a band sweeping 180 -> 900 Hz in 0.25 s and back down to 300 Hz), its low rumble, and a few
// crackles as it settles.
inline std::vector<float> OnibiRoar() {
    std::vector<float> b(static_cast<size_t>(Samples(kOnibiRoarS)));
    Noise noise;
    noise.s = 0x0F1BEu;
    BandPass roar;
    LowPass rumble;
    Crackles crackles;
    crackles.pick.s = 0xC4AC1Eu;
    double phase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double hz = 40.0 + 35.0 * std::exp(-t / 0.12);
        phase += kTwoPi * hz / kRate;
        const double whumpEnv = std::fmin(1.0, t / 0.01) * std::exp(-t / 0.35);
        const float whump = static_cast<float>(0.8 * std::sin(phase) * whumpEnv);
        const double sweep = t < 0.25 ? 180.0 * std::pow(900.0 / 180.0, t / 0.25)
                                      : 900.0 * std::pow(300.0 / 900.0, std::fmin(1.0, (t - 0.25) / 0.75));
        const double roarEnv = (t < 0.06 ? t / 0.06 : 1.0) * (t < 0.25 ? 1.0 : std::exp(-(t - 0.25) / 0.35));
        const float n = noise.Next();
        const float body = 2.6f * roar.Step(n, static_cast<float>(sweep), 1.4f) * static_cast<float>(roarEnv);
        const float low = 1.2f * rumble.Step(n, 150.0f) * static_cast<float>(roarEnv);
        const float pops = t > 0.2 ? 0.12f * crackles.Step(t, 25.0f, static_cast<float>(std::exp(-(t - 0.2) / 0.4)),
                                                           1800.0f, 4200.0f)
                                   : 0.0f;
        b[i] = whump + body + low + pops;
    }
    Finish(&b, 0.85f, 0.05f);
    return b;
}

// While Onibi burns in the hand: a soft low bed that flutters and crackles (a 2 s loop).
inline float OnibiCrackleAt(double t, Noise* noise, LowPass* bed, LowPass* deep, Crackles* crackles) {
    const float n = noise->Next();
    const double flutter = 0.65 + 0.35 * std::sin(kTwoPi * 1.5 * t) * std::sin(kTwoPi * 0.5 * t + 0.4);
    const float low = static_cast<float>((1.1 * bed->Step(n, 420.0f) + 1.6 * deep->Step(n, 110.0f)) * flutter);
    return low + 0.22f * crackles->Step(t, 16.0f, 1.0f, 1700.0f, 4500.0f);
}

inline std::vector<float> OnibiCrackle() {
    const size_t len = static_cast<size_t>(Samples(kOnibiCrackleS));
    const size_t fade = static_cast<size_t>(Samples(0.12f));
    std::vector<float> b(len), tail(fade);
    Noise noise;
    noise.s = 0xF14EBEDu;
    LowPass bed, deep;
    Crackles crackles;
    crackles.pick.s = 0x9A7C4u;
    for (size_t i = 0; i < len + fade; ++i) {
        const float v = OnibiCrackleAt(static_cast<double>(i) / kRate, &noise, &bed, &deep, &crackles);
        if (i < len) b[i] = v;
        else tail[i - len] = v;
    }
    Seam(&b, tail);
    Normalize(&b, 0.5f);
    return b;
}

// Onibi thrown: a whoosh, its band falling 3.2 kHz -> 500 Hz as it leaves, over a little roar.
inline std::vector<float> OnibiWhoosh() {
    std::vector<float> b(static_cast<size_t>(Samples(kOnibiWhooshS)));
    Noise noise;
    noise.s = 0x3005Bu;
    BandPass air;
    LowPass roar;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double sweep = 3200.0 * std::pow(500.0 / 3200.0, std::fmin(1.0, t / 0.5));
        const double env = t < 0.06 ? (t / 0.06) * (t / 0.06) : (t < 0.12 ? 1.0 : std::exp(-(t - 0.12) / 0.15));
        const float n = noise.Next();
        b[i] = static_cast<float>(env) * (2.4f * air.Step(n, static_cast<float>(sweep), 0.9f) + 0.5f * roar.Step(n, 300.0f));
    }
    Finish(&b, 0.7f, 0.04f);
    return b;
}

// Onibi's end: a crack (bright noise, 30 ms), a boom (a sine falling 95 -> 38 Hz), and the fire's rush
// (noise through a band falling 1.2 kHz -> 250 Hz) with crackles, dying away.
inline std::vector<float> OnibiBurst() {
    std::vector<float> b(static_cast<size_t>(Samples(kOnibiBurstS)));
    Noise noise;
    noise.s = 0xB0057u;
    HighPass bright;
    BandPass rush;
    Crackles crackles;
    crackles.pick.s = 0x51A2Du;
    double phase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float n = noise.Next();
        const double attack = std::fmin(1.0, t / 0.001);
        const float crack = static_cast<float>(1.3 * attack * std::exp(-t / 0.03)) * bright.Step(n, 1500.0f);
        const double hz = 38.0 + 57.0 * std::exp(-t / 0.09);
        phase += kTwoPi * hz / kRate;
        const float boom = static_cast<float>(1.0 * std::fmin(1.0, t / 0.003) * std::exp(-t / 0.45) * std::sin(phase));
        const double sweep = 1200.0 * std::pow(250.0 / 1200.0, std::fmin(1.0, t / 1.0));
        const double rushEnv = std::fmin(1.0, t / 0.02) * std::exp(-t / 0.5);
        const float fire = 2.2f * rush.Step(n, static_cast<float>(sweep), 1.1f) * static_cast<float>(rushEnv);
        const float pops = t > 0.08 ? 0.15f * crackles.Step(t, 30.0f, static_cast<float>(std::exp(-(t - 0.08) / 0.45)),
                                                            1500.0f, 4000.0f)
                                    : 0.0f;
        b[i] = crack + boom + fire + pops;
    }
    Finish(&b, 0.9f, 0.05f);
    return b;
}

// Tsukumo's cast: a whisper swelling (a narrow band of noise rising 900 Hz -> 3 kHz), glass partials
// coming in over it (C6: 1, 2.76 and 5.40 times), and the hum's two tones beginning.
inline std::vector<float> TsukumoSummon() {
    std::vector<float> b(static_cast<size_t>(Samples(kTsukumoSummonS)));
    Noise noise;
    noise.s = 0x5011Du;
    BandPass whisper;
    constexpr double kGlass = 1046.5;
    const double ratio[3] = {1.0, 2.76, 5.40};
    const double amp[3] = {1.0, 0.45, 0.2};
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double sweep = 900.0 * std::pow(3000.0 / 900.0, std::fmin(1.0, t / 1.0));
        const double rise = t < 0.8 ? (t / 0.8) * (t / 0.8) : std::exp(-(t - 0.8) / 0.15);
        const float air = 2.2f * whisper.Step(noise.Next(), static_cast<float>(sweep), 0.6f) * static_cast<float>(rise);
        double glass = 0.0;
        if (t >= 0.45) {
            const double u = t - 0.45;
            for (int k = 0; k < 3; ++k) {
                glass += amp[k] * std::fmin(1.0, u / 0.15) * std::exp(-u / (0.35 / (1.0 + k))) *
                         std::sin(kTwoPi * kGlass * ratio[k] * u);
            }
        }
        const double hum = (0.5 * std::sin(kTwoPi * 220.0 * t) + 0.5 * std::sin(kTwoPi * 221.0 * t)) * rise;
        b[i] = air + static_cast<float>(0.25 * glass + 0.3 * hum);
    }
    Finish(&b, 0.7f, 0.06f);
    return b;
}

// The spirit kunai's whispering hum: 220 and 221 Hz beating once a second, their octave and a fifth
// above it, and a breath of whisper (a band of noise at 2.4 kHz swelling at 0.5 Hz). Every tone makes
// whole cycles in kTsukumoHumS; the whisper's seam is crossfaded: a seamless loop.
inline constexpr double kRingHumHz[4] = {220.0, 221.0, 440.0, 660.5};
inline double HumToneAt(double t) {
    const double tone = 0.5 * std::sin(kTwoPi * kRingHumHz[0] * t) + 0.5 * std::sin(kTwoPi * kRingHumHz[1] * t) +
                        0.15 * std::sin(kTwoPi * kRingHumHz[2] * t) + 0.06 * std::sin(kTwoPi * kRingHumHz[3] * t);
    return tone * (1.0 + 0.1 * std::sin(kTwoPi * 0.25 * t));
}

inline std::vector<float> TsukumoHum() {
    const size_t len = static_cast<size_t>(Samples(kTsukumoHumS));
    const size_t fade = static_cast<size_t>(Samples(0.2f));
    std::vector<float> air(len), tail(fade);
    Noise noise;
    noise.s = 0x40Bu;
    BandPass whisper;
    for (size_t i = 0; i < len + fade; ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double swell = 0.55 + 0.45 * std::sin(kTwoPi * 0.5 * t);
        const float v = 1.6f * whisper.Step(noise.Next(), 2400.0f, 0.5f) * static_cast<float>(swell);
        if (i < len) air[i] = v;
        else tail[i - len] = v;
    }
    Seam(&air, tail);
    std::vector<float> b(len);
    for (size_t i = 0; i < len; ++i) b[i] = static_cast<float>(HumToneAt(static_cast<double>(i) / kRate) * 0.6) + 0.35f * air[i];
    Normalize(&b, 0.5f);
    return b;
}

// A spirit kunai sent: a metallic ping (an FM bell: 1760 Hz, its modulator 1.4 times it, the
// brightness dying in 80 ms) and a short whisper rising 1 -> 4 kHz.
inline constexpr double kPingHz = 1760.0;
inline std::vector<float> TsukumoLaunch() {
    std::vector<float> b(static_cast<size_t>(Samples(kTsukumoLaunchS)));
    Noise noise;
    noise.s = 0x1A0C4u;
    BandPass whisper;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double index = 3.0 * std::exp(-t / 0.08);
        const double bell = std::sin(kTwoPi * kPingHz * t + index * std::sin(kTwoPi * 1.4 * kPingHz * t)) *
                            std::fmin(1.0, t / 0.001) * std::exp(-t / 0.12);
        const double sweep = 1000.0 * std::pow(4.0, std::fmin(1.0, t / 0.15));
        const double airEnv = std::fmin(1.0, t / 0.02) * std::exp(-t / 0.06);
        const float air = 1.8f * whisper.Step(noise.Next(), static_cast<float>(sweep), 0.8f) * static_cast<float>(airEnv);
        b[i] = static_cast<float>(0.8 * bell) + air;
    }
    Finish(&b, 0.6f, 0.03f);
    return b;
}

// A spirit kunai's hit: glass struck (2350 Hz and 2.32, 4.25, 6.63 times it, each with a twin a few
// Hz off, dying fast), a bright click and a short shatter of high noise.
inline constexpr double kGlassHz = 2350.0;
inline std::vector<float> TsukumoHit() {
    std::vector<float> b(static_cast<size_t>(Samples(kTsukumoHitS)));
    Noise noise;
    noise.s = 0x6A55u;
    HighPass click, shatter;
    const double ratio[4] = {1.0, 2.32, 4.25, 6.63};
    const double amp[4] = {1.0, 0.6, 0.4, 0.25};
    const double decay[4] = {0.12, 0.08, 0.05, 0.03};
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double attack = std::fmin(1.0, t / 0.0005);
        double glass = 0.0;
        for (int k = 0; k < 4; ++k) {
            const double hz = kGlassHz * ratio[k];
            if (hz * 2.0 >= kRate * 0.9) continue;
            glass += amp[k] * std::exp(-t / decay[k]) *
                     (std::sin(kTwoPi * hz * t) + 0.4 * std::sin(kTwoPi * (hz + 3.1 + 1.7 * k) * t + 0.9)) / 1.4;
        }
        const float n = noise.Next();
        const float tick = click.Step(n, 4000.0f) * static_cast<float>(std::exp(-t / 0.004));
        const float shards = shatter.Step(n, 6000.0f) * static_cast<float>(0.3 * std::exp(-t / 0.05));
        b[i] = static_cast<float>(attack * (0.7 * glass + tick + shards));
    }
    Finish(&b, 0.65f, 0.03f);
    return b;
}

// --- Ikazuchi (game/Ikazuchi.h) ------------------------------------------------------------------

// The clicks' rate (a second) at `u` (0 the start .. 1 the end of the build-up): from kCrackleFirst
// to kCrackleLast, faster and faster.
inline constexpr double kCrackleFirst = 12.0, kCrackleLast = 140.0;
inline double CrackleRate(double u) {
    u = u < 0.0 ? 0.0 : u > 1.0 ? 1.0 : u;
    return kCrackleFirst + (kCrackleLast - kCrackleFirst) * u * u;
}
// The buzz under it glides up an octave (kBuzzFrom to 2 x).
inline constexpr double kBuzzFrom = 70.0;

// The build-up: each click a 1 to 3 ms burst of noise through a high band (4.5 kHz), at a rising
// rate; under them a buzz (a square-ish wave's first odd partials, gliding up an octave, low-passed)
// and a hiss (band-passed noise at 7 kHz), both rising. The last 0.12 s fade out. `clicksAt` gets the
// sample each click starts at (the selftest measures the sound against it).
inline std::vector<float> IkazuchiCrackle(std::vector<size_t>* clicksAt = nullptr) {
    std::vector<float> b(static_cast<size_t>(Samples(kIkazuchiCrackleS)));
    Noise noise;
    noise.s = 0x1CA2C41u;
    Noise pick;
    pick.s = 0x5EED5u;
    BandPass clickBand, hissBand;
    LowPass buzzLow;
    double phase = 0.0;
    float click = 0.0f;       // the click's envelope now
    float clickDecay = 0.0f;  // a sample's multiplier
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double u = t / kIkazuchiCrackleS;
        const double swell = std::fmin(1.0, t / 0.04) * (0.25 + 0.75 * u * u);
        // A new click: its chance this sample is the rate's share of a second.
        const float r = 0.5f * (pick.Next() + 1.0f);
        if (r < static_cast<float>(CrackleRate(u) / kRate)) {
            if (clicksAt) clicksAt->push_back(i);
            click = 0.35f + 0.65f * 0.5f * (pick.Next() + 1.0f);
            const float ms = 1.0f + 2.0f * 0.5f * (pick.Next() + 1.0f);
            clickDecay = static_cast<float>(std::exp(-1.0 / (ms * 0.001 * kRate / 3.0)));
        }
        const float n = noise.Next();
        const float clicks = 4.0f * clickBand.Step(n, 4500.0f, 0.9f) * click;
        click *= clickDecay;
        // The buzz: 1st, 3rd and 5th partials of a square, gliding up.
        const double hz = kBuzzFrom * std::pow(2.0, u);
        phase += kTwoPi * hz / kRate;
        const double square = std::sin(phase) + std::sin(3.0 * phase) / 3.0 + std::sin(5.0 * phase) / 5.0;
        const float buzz = buzzLow.Step(static_cast<float>(square), 900.0f) * 0.25f *
                           static_cast<float>(0.6 + 0.4 * std::sin(kTwoPi * 9.0 * t));
        const float hiss = 0.8f * hissBand.Step(n, 7000.0f, 1.4f);
        b[i] = static_cast<float>(swell) * (clicks + buzz + static_cast<float>(0.5 + 0.5 * u) * hiss);
    }
    Finish(&b, 0.55f, 0.12f);
    return b;
}

// The strike: a crack of white noise (a 0.5 ms attack; most of it gone in 20 ms, a faint tail of
// 60 ms), a bright snap (noise band-passed at 2.5 kHz) and a low punch (a 90 Hz sine falling to 55 Hz).
inline std::vector<float> IkazuchiCrack() {
    std::vector<float> b(static_cast<size_t>(Samples(kIkazuchiCrackS)));
    Noise noise;
    noise.s = 0xC2AC4u;
    BandPass snap;
    double phase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double attack = std::fmin(1.0, t / 0.0005);
        const float n = noise.Next();
        const double burst = std::exp(-t / 0.006) + 0.12 * std::exp(-t / 0.06);
        const float bright = 2.5f * snap.Step(n, 2500.0f, 1.0f) * static_cast<float>(std::exp(-t / 0.025));
        const double hz = 55.0 + 35.0 * std::exp(-t / 0.05);
        phase += kTwoPi * hz / kRate;
        const double punch = 0.7 * std::sin(phase) * std::exp(-t / 0.04);
        b[i] = static_cast<float>(attack * (n * burst + punch)) + static_cast<float>(attack) * bright;
    }
    Finish(&b, 0.85f, 0.05f);
    return b;
}

// The rolls after the first swell: when (s), how big, how long they take to die (s).
inline constexpr double kRollAt[3] = {0.75, 1.35, 2.1};
inline constexpr double kRollSize[3] = {0.75, 0.55, 0.35};
inline constexpr double kRollDie[3] = {0.35, 0.45, 0.55};

// A swell: up over `rise` s from `at`, then dying with `die` (0 before `at`).
inline double Swell(double t, double at, double rise, double die) {
    if (t < at) return 0.0;
    const double u = t - at;
    return u < rise ? (u / rise) * (u / rise) : std::exp(-(u - rise) / die);
}

// The thunder: brown noise (white noise summed with a slow leak) through two low passes at 120 Hz,
// a first swell (up by 0.2 s, dying over about 0.6 s) and three rolls; some low-passed noise at
// 400 Hz in the first swell for its rasp. The last 0.4 s fade out.
inline std::vector<float> IkazuchiThunder() {
    std::vector<float> b(static_cast<size_t>(Samples(kIkazuchiThunderS)));
    Noise noise;
    noise.s = 0x7B0DDu;
    LowPass low1, low2, rasp;
    float brown = 0.0f;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float n = noise.Next();
        brown = 0.997f * brown + 0.05f * n;
        const float deep = low2.Step(low1.Step(brown, 120.0f), 120.0f);
        double env = Swell(t, 0.0, 0.2, 0.6);
        for (int k = 0; k < 3; ++k) env += kRollSize[k] * Swell(t, kRollAt[k], 0.15, kRollDie[k]);
        const float grit = rasp.Step(n, 400.0f) * static_cast<float>(0.25 * Swell(t, 0.0, 0.1, 0.35));
        b[i] = static_cast<float>(env) * (18.0f * deep) + grit;
    }
    Finish(&b, 0.8f, 0.4f);
    return b;
}

// --- Bunshin, the shadow double (game/jutsu/ShadowDouble.h) ------------------------------------------

// The double steps out: a whoosh (band-passed noise swept 350 Hz -> 2.6 kHz over the first 0.35 s and
// back down to 700 Hz) and, swelling in under it, two tones 3 Hz apart (one voice and its double:
// 294 and 297 Hz, their octave and a fifth faintly), with a glassy shimmer at the top.
inline std::vector<float> BunshinAppear() {
    std::vector<float> b(static_cast<size_t>(Samples(kBunshinAppearS)));
    Noise noise;
    noise.s = 0xB0D51u;
    BandPass air;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double up = std::fmin(1.0, t / 0.35);
        const double sweep = t < 0.35 ? 350.0 * std::pow(2600.0 / 350.0, up)
                                      : 2600.0 * std::pow(700.0 / 2600.0, std::fmin(1.0, (t - 0.35) / 0.5));
        const double whooshEnv = std::fmin(1.0, t / 0.12) * (t < 0.35 ? 1.0 : std::exp(-(t - 0.35) / 0.18));
        const float whoosh = 2.4f * air.Step(noise.Next(), static_cast<float>(sweep), 0.7f) *
                             static_cast<float>(whooshEnv);
        const double swell = std::fmin(1.0, t / 0.3) * std::exp(-t / 0.55);
        const double voices = 0.5 * std::sin(kTwoPi * 294.0 * t) + 0.5 * std::sin(kTwoPi * 297.0 * t) +
                              0.18 * std::sin(kTwoPi * 588.0 * t) + 0.08 * std::sin(kTwoPi * 882.0 * t);
        const double shimmer = t > 0.25 ? 0.12 * std::sin(kTwoPi * 2349.0 * t) * std::exp(-(t - 0.25) / 0.2) : 0.0;
        b[i] = whoosh + static_cast<float>(0.45 * swell * voices + shimmer);
    }
    Finish(&b, 0.7f, 0.08f);
    return b;
}

// One soft "shing" `t` s after it was struck (0 before): a high ring (2.8 kHz and 2.41, 3.87 times it,
// each dying faster) and a breath of high noise `n` at its start.
inline double ShingAt(double t, float n) {
    if (t < 0.0) return 0.0;
    constexpr double kShingHz = 2800.0;
    const double ratio[3] = {1.0, 2.41, 3.87};
    const double amp[3] = {1.0, 0.35, 0.15};
    const double decay[3] = {0.16, 0.09, 0.05};
    double ring = 0.0;
    for (int k = 0; k < 3; ++k) {
        const double hz = kShingHz * ratio[k];
        if (hz * 2.0 >= kRate * 0.9) continue;
        ring += amp[k] * std::exp(-t / decay[k]) * std::sin(kTwoPi * hz * t);
    }
    const double attack = std::fmin(1.0, t / 0.003);
    return attack * (0.7 * ring + 0.25 * n * std::exp(-t / 0.02));
}

// An echo lands: the shing, and the same again quieter 90 ms later (its echo).
inline constexpr double kBunshinEchoDelayS = 0.09;
inline std::vector<float> BunshinEcho() {
    std::vector<float> b(static_cast<size_t>(Samples(kBunshinEchoS)));
    Noise noise;
    noise.s = 0x5E1A6u;
    HighPass hiss;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float n = hiss.Step(noise.Next(), 5000.0f);
        b[i] = static_cast<float>(ShingAt(t, n) + 0.45 * ShingAt(t - kBunshinEchoDelayS, n));
    }
    Finish(&b, 0.55f, 0.06f);
    return b;
}

// The double fades: a sigh (band-passed noise falling 1.4 kHz -> 300 Hz, swelling in over 0.2 s and
// dying) over a tone gliding 330 -> 196 Hz.
inline std::vector<float> BunshinFade() {
    std::vector<float> b(static_cast<size_t>(Samples(kBunshinFadeS)));
    Noise noise;
    noise.s = 0xFADE5u;
    BandPass breath;
    double phase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double u = std::fmin(1.0, t / kBunshinFadeS);
        const double sweep = 1400.0 * std::pow(300.0 / 1400.0, u);
        const double env = std::fmin(1.0, t / 0.2) * std::exp(-std::fmax(0.0, t - 0.2) / 0.35);
        const float sigh = 2.0f * breath.Step(noise.Next(), static_cast<float>(sweep), 0.9f) * static_cast<float>(env);
        const double hz = 330.0 * std::pow(196.0 / 330.0, u);
        phase += kTwoPi * hz / kRate;
        b[i] = sigh + static_cast<float>(0.3 * env * std::sin(phase));
    }
    Finish(&b, 0.5f, 0.15f);
    return b;
}

// The war horn: three saws (polyBLEP, so no aliasing) at kWarHornHz and a few cents either side, a
// sine an octave under for weight, through two one-pole low passes whose cutoff follows the breath
// (kWarHornDullHz at rest to kWarHornBrightHz full: brass brightens as it gets louder). The pitch
// scoops up from 8% flat in 0.25 s (the lips finding the note), a 4.5 Hz vibrato comes in after
// 0.8 s, and the last second sags 3% as the breath runs out. The breath swells in over 0.6 s, holds
// to 1.6 s, then dies away (0.4 s), with a little band-passed breath noise over it all.
inline constexpr double kWarHornHz = 98.0;  // G2
inline constexpr double kWarHornDetune[3] = {1.0, 1.0035, 0.9968};
inline constexpr float kWarHornDullHz = 220.0f;
inline constexpr float kWarHornBrightHz = 1900.0f;
inline double WarHornBreath(double t) {
    if (t < 0.0) return 0.0;
    if (t < 0.6) {
        const double u = t / 0.6;
        return u * u * (3.0 - 2.0 * u);  // a smooth swell
    }
    if (t < 1.6) return 1.0 - 0.08 * (t - 0.6);  // held, easing a little
    return 0.92 * std::exp(-(t - 1.6) / 0.4);
}
inline std::vector<float> WarHorn() {
    std::vector<float> b(static_cast<size_t>(Samples(kWarHornS)));
    Noise noise;
    noise.s = 0x4A0A1u;
    LowPass tone1, tone2;
    BandPass breath;
    double phase[3] = {0.0, 0.31, 0.67};
    double sub = 0.0;
    const auto blep = [](double p, double dp) {  // polyBLEP: the saw's step smoothed
        if (p < dp) {
            const double x = p / dp;
            return x + x - x * x - 1.0;
        }
        if (p > 1.0 - dp) {
            const double x = (p - 1.0) / dp;
            return x * x + x + x + 1.0;
        }
        return 0.0;
    };
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double env = WarHornBreath(t);
        const double scoop = t < 0.25 ? 0.92 + 0.08 * std::sin(0.5 * 3.141592653589793 * t / 0.25) : 1.0;
        const double sag = t > 1.6 ? 1.0 - 0.03 * std::fmin(1.0, (t - 1.6) / 1.0) : 1.0;
        const double vib = 1.0 + 0.004 * std::fmin(1.0, std::fmax(0.0, (t - 0.8) / 0.4)) * std::sin(kTwoPi * 4.5 * t);
        const double hz = kWarHornHz * scoop * sag * vib;
        double saw = 0.0;
        for (int v = 0; v < 3; ++v) {
            const double dp = hz * kWarHornDetune[v] / kRate;
            phase[v] += dp;
            if (phase[v] >= 1.0) phase[v] -= 1.0;
            saw += (2.0 * phase[v] - 1.0) - blep(phase[v], dp);
        }
        sub += kTwoPi * 0.5 * hz / kRate;
        const float cutoff = kWarHornDullHz + (kWarHornBrightHz - kWarHornDullHz) * static_cast<float>(env * env);
        const float bright = tone2.Step(tone1.Step(static_cast<float>(saw / 3.0), cutoff), cutoff);
        const float air = breath.Step(noise.Next(), 1100.0f, 1.2f);
        b[i] = static_cast<float>(env * (1.6 * bright + 0.35 * std::sin(sub)) + 0.04 * env * air);
    }
    Finish(&b, 0.8f, 0.25f);
    return b;
}

inline std::vector<float> Render(Sound s) {
    switch (s) {
        case Sound::Tick1: return Tick(1);
        case Sound::Tick2: return Tick(2);
        case Sound::Tick3: return Tick(3);
        case Sound::Cast: return Cast();
        case Sound::Fizzle: return Fizzle();
        case Sound::Drone: return Drone();
        case Sound::Clap: return Clap();
        case Sound::Bamboo: return Bamboo();
        case Sound::CastCombat: return CastCombat();
        case Sound::CastElements: return CastElements();
        case Sound::CastSpirit: return CastSpirit();
        case Sound::CastStealth: return CastStealth();
        case Sound::UramiLight: return UramiLight();
        case Sound::UramiHum: return UramiHum();
        case Sound::UramiWhine: return UramiWhine();
        case Sound::UramiMark: return UramiMark();
        case Sound::UramiBurst: return UramiBurst();
        case Sound::SumiIn: return SumiIn();
        case Sound::SumiOut: return SumiOut();
        case Sound::GofuCast: return GofuCast();
        case Sound::GofuAbsorb: return GofuAbsorb();
        case Sound::GofuBreak: return GofuBreak();
        case Sound::HitodamaSwell: return HitodamaSwell();
        case Sound::OnibiRoar: return OnibiRoar();
        case Sound::OnibiCrackle: return OnibiCrackle();
        case Sound::OnibiWhoosh: return OnibiWhoosh();
        case Sound::OnibiBurst: return OnibiBurst();
        case Sound::TsukumoSummon: return TsukumoSummon();
        case Sound::TsukumoHum: return TsukumoHum();
        case Sound::TsukumoLaunch: return TsukumoLaunch();
        case Sound::TsukumoHit: return TsukumoHit();
        case Sound::IkazuchiCrackle: return IkazuchiCrackle();
        case Sound::IkazuchiCrack: return IkazuchiCrack();
        case Sound::IkazuchiThunder: return IkazuchiThunder();
        case Sound::BunshinAppear: return BunshinAppear();
        case Sound::BunshinEcho: return BunshinEcho();
        case Sound::BunshinFade: return BunshinFade();
        case Sound::WarHorn: return WarHorn();
        default: return {};
    }
}

// How long each sound is (s).
inline float LengthS(Sound s) {
    switch (s) {
        case Sound::Tick1: return SliceS(1);
        case Sound::Tick2: return SliceS(2);
        case Sound::Tick3: return SliceS(3);
        case Sound::Cast: return kCastS;
        case Sound::Fizzle: return kFizzleS;
        case Sound::Drone: return kDroneS;
        case Sound::Clap: return kClapS;
        case Sound::Bamboo: return kBambooS;
        case Sound::CastCombat:
        case Sound::CastElements:
        case Sound::CastSpirit:
        case Sound::CastStealth: return kSchoolCastS;
        case Sound::UramiLight: return kUramiLightS;
        case Sound::UramiHum:
        case Sound::UramiWhine: return kUramiLoopS;
        case Sound::UramiMark: return kUramiMarkS;
        case Sound::UramiBurst: return kUramiBurstS;
        case Sound::SumiIn: return kSumiInS;
        case Sound::SumiOut: return kSumiOutS;
        case Sound::GofuCast: return kGofuCastS;
        case Sound::GofuAbsorb: return kGofuAbsorbS;
        case Sound::GofuBreak: return kGofuBreakS;
        case Sound::HitodamaSwell: return kHitodamaS;
        case Sound::OnibiRoar: return kOnibiRoarS;
        case Sound::OnibiCrackle: return kOnibiCrackleS;
        case Sound::OnibiWhoosh: return kOnibiWhooshS;
        case Sound::OnibiBurst: return kOnibiBurstS;
        case Sound::TsukumoSummon: return kTsukumoSummonS;
        case Sound::TsukumoHum: return kTsukumoHumS;
        case Sound::TsukumoLaunch: return kTsukumoLaunchS;
        case Sound::TsukumoHit: return kTsukumoHitS;
        case Sound::IkazuchiCrackle: return kIkazuchiCrackleS;
        case Sound::IkazuchiCrack: return kIkazuchiCrackS;
        case Sound::IkazuchiThunder: return kIkazuchiThunderS;
        case Sound::BunshinAppear: return kBunshinAppearS;
        case Sound::BunshinEcho: return kBunshinEchoS;
        case Sound::BunshinFade: return kBunshinFadeS;
        case Sound::WarHorn: return kWarHornS;
        default: return 0.0f;
    }
}

// The sign's tick: 1, 2, 3 and on (the fourth and later sound as the third).
inline Sound TickFor(int sign) { return sign <= 1 ? Sound::Tick1 : sign == 2 ? Sound::Tick2 : Sound::Tick3; }

// Equal-power gains for `pan` (-1 the left, 0 the middle, +1 the right).
inline void PanGains(float pan, float* left, float* right) {
    pan = pan < -1.0f ? -1.0f : pan > 1.0f ? 1.0f : pan;
    const double a = (pan + 1.0) * 0.25 * 3.141592653589793;
    *left = static_cast<float>(std::cos(a));
    *right = static_cast<float>(std::sin(a));
}

// The pan toward the hand that made it: 0 the left hand, 1 the right, else the middle. Light: the
// sound stays round the head.
inline constexpr float kHandPan = 0.3f;
inline float PanFor(int hand) { return hand == 0 ? -kHandPan : hand == 1 ? kHandPan : 0.0f; }

// The drone's level, eased toward `target` (rising over `riseS`, falling over `fallS`).
inline float Slew(float level, float target, float dtS, float riseS, float fallS) {
    if (!(dtS > 0.0f)) return level;
    if (target > level) return std::fmin(target, level + dtS / (riseS > 0.0f ? riseS : 1e-3f));
    return std::fmax(target, level - dtS / (fallS > 0.0f ? fallS : 1e-3f));
}

// A 16-bit PCM WAV of `b` (mono, kRate).
inline std::string Wav(const std::vector<float>& b) {
    std::string w;
    const auto u32 = [&w](uint32_t v) {
        for (int i = 0; i < 4; ++i) w.push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
    };
    const auto u16 = [&w](uint16_t v) {
        w.push_back(static_cast<char>(v & 0xFF));
        w.push_back(static_cast<char>(v >> 8));
    };
    const uint32_t data = static_cast<uint32_t>(b.size() * 2);
    w += "RIFF";
    u32(36 + data);
    w += "WAVEfmt ";
    u32(16);
    u16(1);  // PCM
    u16(1);  // mono
    u32(kRate);
    u32(kRate * 2);
    u16(2);
    u16(16);
    w += "data";
    u32(data);
    for (float v : b) {
        const float c = v < -1.0f ? -1.0f : v > 1.0f ? 1.0f : v;
        u16(static_cast<uint16_t>(static_cast<int16_t>(std::lround(c * 32767.0f))));
    }
    return w;
}

}  // namespace tsv::jutsusynth
