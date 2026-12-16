#include "game/JutsuSound.h"

#include <windows.h>
#include <xaudio2.h>

#include <atomic>
#include <cstring>
#include <thread>
#include <vector>

#include "common/Log.h"
#include "game/JutsuSynth.h"

namespace tsv::jutsusound {
namespace {

using jutsusynth::Sound;

constexpr int kVoices = 8;           // one-shots at once; the oldest is taken for a ninth
constexpr float kDroneRiseS = 0.6f;  // the drone in, after the realm's own 200 ms
constexpr float kDroneFallS = 0.8f;
constexpr float kDroneLevel = 0.8f;  // of the volume
// Urami's blade (SetBlade): the hum and the whine eased in and out, the whine's pitch up to
// kWhineMostRatio at a full swing (the voice is made for twice).
constexpr float kBladeRiseS = 0.25f;
constexpr float kBladeFallS = 0.5f;
constexpr float kHumLevel = 0.5f;    // of the volume
constexpr float kWhineLevel = 0.45f;
constexpr float kWhineMostRatio = 1.6f;
constexpr uint64_t kLogEveryMs = 10000;

// The engine's state: 0 not started, 1 starting (the worker), 2 ready, -1 failed.
std::atomic<int> g_state{0};
std::atomic<bool> g_on{false};
std::atomic<float> g_volume{0.6f};

// The worker's, read by the XR thread once g_state is 2.
HMODULE g_dll = nullptr;
IXAudio2* g_engine = nullptr;
IXAudio2MasteringVoice* g_master = nullptr;
UINT32 g_channels = 2;
std::vector<float> g_buffer[jutsusynth::kSounds];
IXAudio2SourceVoice* g_voice[kVoices] = {};
uint64_t g_voiceAt[kVoices] = {};
IXAudio2SourceVoice* g_drone = nullptr;

// A loop eased by the XR thread (Urami's hum and whine; the drone keeps its own lines below).
struct Loop {
    IXAudio2SourceVoice* voice = nullptr;
    const char* what = "";
    bool on = false;
    float level = 0.0f;
    float most = 0.0f;  // its most in the last 10 s
    uint64_t quietSince = 0;
};
Loop g_hum{nullptr, "Urami's blade hum"};
Loop g_whine{nullptr, "Urami's blade whine"};

// Any thread's: the arts' one-shots posted (Post) and the blade's targets (SetBlade).
std::atomic<uint32_t> g_posted[jutsusynth::kSounds] = {};
std::atomic<int> g_postedHand[jutsusynth::kSounds] = {};
std::atomic<float> g_humTarget{0.0f};
std::atomic<float> g_whineTarget{0.0f};

// The XR thread's.
bool g_droneOn = false;
float g_droneLevel = 0.0f;
uint64_t g_lastTick = 0;
uint64_t g_droneQuietSince = 0;
bool g_paused = false;
uint32_t g_played[jutsusynth::kSounds] = {};
uint32_t g_skipped = 0;
float g_droneMost = 0.0f;
uint64_t g_lastLog = 0;

WAVEFORMATEX Format() {
    WAVEFORMATEX f{};
    f.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    f.nChannels = 1;
    f.nSamplesPerSec = jutsusynth::kRate;
    f.wBitsPerSample = 32;
    f.nBlockAlign = 4;
    f.nAvgBytesPerSec = jutsusynth::kRate * 4;
    return f;
}

// The worker: the buffers made, the engine and its voices started. Never on the game's threads.
void Start() {
    const uint64_t began = GetTickCount64();
    for (int s = 0; s < jutsusynth::kSounds; ++s) g_buffer[s] = jutsusynth::Render(static_cast<Sound>(s));
    const uint64_t made = GetTickCount64();
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    (void)com;  // S_FALSE or a mode already set are fine: XAudio2 2.9 does not need it
    g_dll = LoadLibraryW(L"XAudio2_9.dll");
    using CreateFn = HRESULT(WINAPI*)(IXAudio2**, UINT32, XAUDIO2_PROCESSOR);
    const auto create = g_dll ? reinterpret_cast<CreateFn>(GetProcAddress(g_dll, "XAudio2Create")) : nullptr;
    HRESULT hr = create ? create(&g_engine, 0, XAUDIO2_DEFAULT_PROCESSOR) : E_NOINTERFACE;
    if (FAILED(hr) || !g_engine) {
        Log("jutsu sounds: NOT available: XAudio2 2.9 could not be started (0x%08X)", static_cast<unsigned>(hr));
        g_state.store(-1, std::memory_order_release);
        return;
    }
    hr = g_engine->CreateMasteringVoice(&g_master);
    if (FAILED(hr) || !g_master) {
        Log("jutsu sounds: NOT available: no output for XAudio2 (0x%08X)", static_cast<unsigned>(hr));
        g_state.store(-1, std::memory_order_release);
        return;
    }
    XAUDIO2_VOICE_DETAILS details{};
    g_master->GetVoiceDetails(&details);
    g_channels = details.InputChannels ? details.InputChannels : 2;
    const WAVEFORMATEX format = Format();
    int voices = 0;
    for (IXAudio2SourceVoice*& v : g_voice) {
        if (SUCCEEDED(g_engine->CreateSourceVoice(&v, &format))) ++voices;
    }
    if (SUCCEEDED(g_engine->CreateSourceVoice(&g_drone, &format)) && g_drone) {
        const std::vector<float>& loop = g_buffer[static_cast<int>(Sound::Drone)];
        XAUDIO2_BUFFER b{};
        b.AudioBytes = static_cast<UINT32>(loop.size() * sizeof(float));
        b.pAudioData = reinterpret_cast<const BYTE*>(loop.data());
        b.LoopCount = XAUDIO2_LOOP_INFINITE;
        g_drone->SubmitSourceBuffer(&b);
        g_drone->SetVolume(0.0f);
    }
    // Urami's blade loops, silent until SetBlade asks (the whine's pitch may go up to twice).
    const auto makeLoop = [&](Loop* loop, Sound s) {
        if (FAILED(g_engine->CreateSourceVoice(&loop->voice, &format, 0, XAUDIO2_DEFAULT_FREQ_RATIO)) || !loop->voice) {
            loop->voice = nullptr;
            return 0;
        }
        const std::vector<float>& buffer = g_buffer[static_cast<int>(s)];
        XAUDIO2_BUFFER b{};
        b.AudioBytes = static_cast<UINT32>(buffer.size() * sizeof(float));
        b.pAudioData = reinterpret_cast<const BYTE*>(buffer.data());
        b.LoopCount = XAUDIO2_LOOP_INFINITE;
        loop->voice->SubmitSourceBuffer(&b);
        loop->voice->SetVolume(0.0f);
        return 1;
    };
    const int loops = makeLoop(&g_hum, Sound::UramiHum) + makeLoop(&g_whine, Sound::UramiWhine);
    Log("jutsu sounds: ready: %d sounds synthesized in %llu ms (ticks, the cast's release, the fizzle, the realm's "
        "drone; Urami's lighting, hum, whine, mark and burst; Sumigakure's ink in and out), XAudio2 2.9 with %d "
        "voices, the drone and %d of Urami's 2 blade loops, %u output channels",
        jutsusynth::kSounds, static_cast<unsigned long long>(made - began), voices, loops, g_channels);
    g_state.store(2, std::memory_order_release);
}

// The output matrix for `pan` (the first two channels; a mono output gets it all).
void Pan(IXAudio2Voice* v, float pan) {
    float m[8] = {};
    const UINT32 n = g_channels > 8 ? 8 : g_channels;
    float l = 1.0f, r = 1.0f;
    jutsusynth::PanGains(pan, &l, &r);
    if (n == 1) {
        m[0] = 1.0f;
    } else {
        m[0] = l;
        m[1] = r;
    }
    v->SetOutputMatrix(g_master, 1, n, m);
}

bool Ready() { return g_on.load(std::memory_order_relaxed) && g_state.load(std::memory_order_acquire) == 2; }

void Play(Sound s, float pan, const char* what) {
    if (!Ready()) return;
    if (g_paused) {
        ++g_skipped;
        return;
    }
    const std::vector<float>& buf = g_buffer[static_cast<int>(s)];
    if (buf.empty()) return;
    // A free voice, or the one that started first.
    int pick = -1;
    for (int i = 0; i < kVoices; ++i) {
        if (!g_voice[i]) continue;
        XAUDIO2_VOICE_STATE st{};
        g_voice[i]->GetState(&st, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        if (st.BuffersQueued == 0) {
            pick = i;
            break;
        }
        if (pick < 0 || g_voiceAt[i] < g_voiceAt[pick]) pick = i;
    }
    if (pick < 0) return;
    IXAudio2SourceVoice* v = g_voice[pick];
    XAUDIO2_VOICE_STATE st{};
    v->GetState(&st, XAUDIO2_VOICE_NOSAMPLESPLAYED);
    if (st.BuffersQueued > 0) {
        v->Stop(0);
        v->FlushSourceBuffers();
    }
    Pan(v, pan);
    v->SetVolume(g_volume.load(std::memory_order_relaxed));
    XAUDIO2_BUFFER b{};
    b.Flags = XAUDIO2_END_OF_STREAM;
    b.AudioBytes = static_cast<UINT32>(buf.size() * sizeof(float));
    b.pAudioData = reinterpret_cast<const BYTE*>(buf.data());
    if (SUCCEEDED(v->SubmitSourceBuffer(&b))) {
        v->Start(0);
        g_voiceAt[pick] = GetTickCount64();
        ++g_played[static_cast<int>(s)];
        if (what) Log("jutsu sounds: %s (pan %+.1f)", what, pan);
    }
}

// A blade loop eased toward `target` (0 .. 1): started when it rises from nothing, stopped a second
// after it is back at nothing (where it is in its loop is kept). `ratio` its pitch now.
void DriveLoop(Loop* loop, float target, float dt, float gain, float ratio, uint64_t now) {
    if (!loop->voice) return;
    loop->level = jutsusynth::Slew(loop->level, target, dt, kBladeRiseS, kBladeFallS);
    if (loop->level > 0.0f && !loop->on) {
        Pan(loop->voice, 0.0f);
        loop->voice->SetVolume(0.0f);
        loop->voice->Start(0);
        loop->on = true;
        loop->quietSince = 0;
        Log("jutsu sounds: %s starts", loop->what);
    }
    if (!loop->on) return;
    loop->voice->SetVolume(loop->level * gain * g_volume.load(std::memory_order_relaxed));
    loop->voice->SetFrequencyRatio(ratio < 0.5f ? 0.5f : ratio > XAUDIO2_DEFAULT_FREQ_RATIO ? XAUDIO2_DEFAULT_FREQ_RATIO : ratio);
    if (loop->level > loop->most) loop->most = loop->level;
    if (loop->level <= 0.0f) {
        if (!loop->quietSince) loop->quietSince = now;
        if (now - loop->quietSince > 1000) {
            loop->voice->Stop(0);
            loop->on = false;
            Log("jutsu sounds: %s stops", loop->what);
        }
    } else {
        loop->quietSince = 0;
    }
}

void StopLoop(Loop* loop) {
    if (loop->voice && loop->on) loop->voice->Stop(0);
    loop->on = false;
    loop->level = 0.0f;
}

// The arts' one-shots posted since the last Tick: each played once (the newest hand's pan).
// UramiMark is counted, not logged (one each cut; the 10 s line has them).
void PlayPosted() {
    for (int i = 0; i < jutsusynth::kSounds; ++i) {
        const Sound s = static_cast<Sound>(i);
        if (jutsusynth::Loops(s) || g_posted[i].exchange(0, std::memory_order_acq_rel) == 0) continue;
        const int hand = g_postedHand[i].load(std::memory_order_relaxed);
        Play(s, jutsusynth::PanFor(hand), s == Sound::UramiMark ? nullptr : jutsusynth::Name(s));
    }
}

}  // namespace

void Post(jutsusynth::Sound s, int hand) {
    const int i = static_cast<int>(s);
    if (i < 0 || i >= jutsusynth::kSounds || jutsusynth::Loops(s) || !Ready()) return;
    g_postedHand[i].store(hand, std::memory_order_relaxed);
    g_posted[i].fetch_add(1, std::memory_order_acq_rel);
}

void SetBlade(float hum, float whine) {
    const auto clean = [](float v) { return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f; };  // NAN: 0
    g_humTarget.store(clean(hum), std::memory_order_relaxed);
    g_whineTarget.store(clean(whine), std::memory_order_relaxed);
}

void Configure(bool on, float volume) {
    const bool was = g_on.exchange(on, std::memory_order_relaxed);
    g_volume.store(volume < 0.0f ? 0.0f : volume > 1.0f ? 1.0f : volume, std::memory_order_relaxed);
    if (on != was || on) {
        Log("jutsu sounds: %s (jutsu_volume %.2f)", on ? "on" : "off (jutsu_sounds off, or no hand signs)",
            g_volume.load(std::memory_order_relaxed));
    }
    int expected = 0;
    if (on && g_state.compare_exchange_strong(expected, 1, std::memory_order_acq_rel)) {
        std::thread(Start).detach();  // the buffers and the engine, off the XR and game threads
    }
}

void Sign(int sign, int hand) {
    Play(jutsusynth::TickFor(sign), jutsusynth::PanFor(hand), nullptr);
}

void Cast(int hand) { Play(Sound::Cast, jutsusynth::PanFor(hand), "the cast's release"); }

void Fizzle() { Play(Sound::Fizzle, 0.0f, "the fizzle"); }

void Tick(uint64_t now, float realmWeight, bool paused) {
    if (paused != g_paused) {
        g_paused = paused;
        if (Ready()) Log("jutsu sounds: %s", paused ? "the game paused: quiet" : "the game in play again");
    }
    const float dt = g_lastTick && now > g_lastTick ? static_cast<float>(now - g_lastTick) / 1000.0f : 0.0f;
    g_lastTick = now;
    if (Ready() && g_drone) {
        const float target = paused || !(realmWeight > 0.0f) ? 0.0f : realmWeight;
        g_droneLevel = jutsusynth::Slew(g_droneLevel, target, dt > 0.25f ? 0.016f : dt, kDroneRiseS, kDroneFallS);
        if (g_droneLevel > 0.0f && !g_droneOn) {
            Pan(g_drone, 0.0f);
            g_drone->Start(0);
            g_droneOn = true;
            g_droneQuietSince = 0;
            Log("jutsu sounds: the realm's drone starts");
        }
        if (g_droneOn) {
            g_drone->SetVolume(g_droneLevel * kDroneLevel * g_volume.load(std::memory_order_relaxed));
            if (g_droneLevel > g_droneMost) g_droneMost = g_droneLevel;
            if (g_droneLevel <= 0.0f) {
                if (!g_droneQuietSince) g_droneQuietSince = now;
                if (now - g_droneQuietSince > 1000) {
                    g_drone->Stop(0);  // where it is in its loop is kept: the next start goes on from there
                    g_droneOn = false;
                    Log("jutsu sounds: the realm's drone stops");
                }
            } else {
                g_droneQuietSince = 0;
            }
        }
    } else if (!Ready() && g_droneOn && g_drone) {
        g_drone->Stop(0);
        g_droneOn = false;
    }
    // The arts' one-shots, and Urami's blade: quiet while paused (the posts are dropped then).
    PlayPosted();
    if (Ready()) {
        const float step = dt > 0.25f ? 0.016f : dt;
        const float hum = paused ? 0.0f : g_humTarget.load(std::memory_order_relaxed);
        const float whine = paused ? 0.0f : g_whineTarget.load(std::memory_order_relaxed);
        DriveLoop(&g_hum, hum, step, kHumLevel, 1.0f, now);
        DriveLoop(&g_whine, whine, step, kWhineLevel, 1.0f + (kWhineMostRatio - 1.0f) * g_whine.level, now);
    } else {
        StopLoop(&g_hum);
        StopLoop(&g_whine);
    }
    if (!g_lastLog) g_lastLog = now;
    if (now - g_lastLog >= kLogEveryMs) {
        g_lastLog = now;
        uint32_t any = g_skipped;
        for (uint32_t n : g_played) any += n;
        const auto played = [](Sound s) { return g_played[static_cast<int>(s)]; };
        if (any > 0 || g_droneMost > 0.0f || g_hum.most > 0.0f) {
            Log("jutsu sounds 10 s: %u sign ticks, %u casts, %u fizzles, %u not played (paused); the drone at most "
                "%.2f; Urami: %u lit, %u marks, %u bursts, the hum at most %.2f, the whine at most %.2f; Sumigakure: %u "
                "in, %u out",
                played(Sound::Tick1) + played(Sound::Tick2) + played(Sound::Tick3), played(Sound::Cast),
                played(Sound::Fizzle), g_skipped, g_droneMost, played(Sound::UramiLight), played(Sound::UramiMark),
                played(Sound::UramiBurst), g_hum.most, g_whine.most, played(Sound::SumiIn), played(Sound::SumiOut));
        }
        for (uint32_t& n : g_played) n = 0;
        g_skipped = 0;
        g_droneMost = 0.0f;
        g_hum.most = 0.0f;
        g_whine.most = 0.0f;
    }
}

}  // namespace tsv::jutsusound
