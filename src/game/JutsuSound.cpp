#include "game/JutsuSound.h"

#include <windows.h>
#include <xaudio2.h>

#include <atomic>
#include <cstring>
#include <thread>
#include <vector>

#include "common/Log.h"
#include "game/JutsuSynth.h"
#include "game/ShieldSynth.h"

namespace tsv::jutsusound {
namespace {

using jutsusynth::Sound;

constexpr int kVoices = 6;           // one-shots at once; the oldest is taken for a seventh
constexpr float kDroneRiseS = 0.6f;  // the drone in, after the realm's own 200 ms
constexpr float kDroneFallS = 0.8f;
constexpr float kDroneLevel = 0.8f;  // of the volume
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
// A held shield's (the game's thread, once g_state is 2).
constexpr int kShieldVoices = 3;
std::vector<float> g_shieldBuffer[shieldsynth::kSounds];
IXAudio2SourceVoice* g_shieldVoice[kShieldVoices] = {};
int g_shieldNext = 0;

// The XR thread's.
bool g_droneOn = false;
float g_droneLevel = 0.0f;
uint64_t g_lastTick = 0;
uint64_t g_droneQuietSince = 0;
std::atomic<bool> g_paused{false};  // the game's thread reads it for a shield's
uint32_t g_played[jutsusynth::kSounds] = {};
uint32_t g_skipped = 0;
float g_droneMost = 0.0f;
uint64_t g_lastLog = 0;

// Post (any thread): each sound's loudest gain asked since the last Tick (0: none).
std::atomic<float> g_posted[jutsusynth::kSounds] = {};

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
    for (int s = 0; s < shieldsynth::kSounds; ++s) {
        g_shieldBuffer[s] = shieldsynth::Render(s >= shieldsynth::kTakes, static_cast<uint32_t>(s % shieldsynth::kTakes));
    }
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
    for (IXAudio2SourceVoice*& v : g_shieldVoice) g_engine->CreateSourceVoice(&v, &format);
    if (SUCCEEDED(g_engine->CreateSourceVoice(&g_drone, &format)) && g_drone) {
        const std::vector<float>& loop = g_buffer[static_cast<int>(Sound::Drone)];
        XAUDIO2_BUFFER b{};
        b.AudioBytes = static_cast<UINT32>(loop.size() * sizeof(float));
        b.pAudioData = reinterpret_cast<const BYTE*>(loop.data());
        b.LoopCount = XAUDIO2_LOOP_INFINITE;
        g_drone->SubmitSourceBuffer(&b);
        g_drone->SetVolume(0.0f);
    }
    Log("jutsu sounds: ready: %d sounds synthesized in %llu ms (ticks, the cast's release, the fizzle, the realm's "
        "drone, the four schools' casts, the arts' own), XAudio2 2.9 with %d voices and the drone, %u output channels",
        jutsusynth::kSounds, static_cast<unsigned long long>(made - began), voices, g_channels);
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

void PlayAt(Sound s, float pan, const char* what, float gain = 1.0f) {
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
    v->SetVolume(g_volume.load(std::memory_order_relaxed) * (gain < 0.0f ? 0.0f : gain > 1.0f ? 1.0f : gain));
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

}  // namespace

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
    PlayAt(jutsusynth::TickFor(sign), jutsusynth::PanFor(hand), nullptr);
}

void Cast(int hand) { PlayAt(Sound::Cast, jutsusynth::PanFor(hand), "the cast's release"); }

void EnableShield(bool on) {
    int expected = 0;
    if (on && g_state.compare_exchange_strong(expected, 1, std::memory_order_acq_rel)) {
        std::thread(Start).detach();
    }
}

bool Shield(bool deep, uint32_t take, int side, float volume) {
    if (g_state.load(std::memory_order_acquire) != 2 || g_paused.load(std::memory_order_relaxed)) return false;
    const std::vector<float>& buf = g_shieldBuffer[shieldsynth::Index(deep, take)];
    IXAudio2SourceVoice* v = g_shieldVoice[g_shieldNext];
    g_shieldNext = (g_shieldNext + 1) % kShieldVoices;
    if (!v || buf.empty()) return false;
    v->Stop(0);
    v->FlushSourceBuffers();
    Pan(v, jutsusynth::PanFor(side));
    v->SetVolume(volume);
    XAUDIO2_BUFFER b{};
    b.Flags = XAUDIO2_END_OF_STREAM;
    b.AudioBytes = static_cast<UINT32>(buf.size() * sizeof(float));
    b.pAudioData = reinterpret_cast<const BYTE*>(buf.data());
    return SUCCEEDED(v->SubmitSourceBuffer(&b)) && SUCCEEDED(v->Start(0));
}

void Clap() { PlayAt(Sound::Clap, 0.0f, "the clap"); }
void Bamboo() { PlayAt(Sound::Bamboo, jutsusynth::PanFor(1), "a bamboo stalk cut"); }

void Play(jutsusynth::Sound sound, int hand, const char* what) {
    if (static_cast<int>(sound) < 0 || sound >= Sound::Count) return;
    PlayAt(sound, jutsusynth::PanFor(hand), what);
}

void Fizzle() { PlayAt(Sound::Fizzle, 0.0f, "the fizzle"); }

void Art(Sound s, float pan, float gain) {
    if (static_cast<int>(s) < 0 || static_cast<int>(s) >= jutsusynth::kSounds) return;
    PlayAt(s, pan, jutsusynth::Name(s), gain);
}

void Post(Sound s, float gain) {
    const int i = static_cast<int>(s);
    if (i < 0 || i >= jutsusynth::kSounds || !(gain > 0.0f)) return;
    float was = g_posted[i].load(std::memory_order_relaxed);
    while (gain > was && !g_posted[i].compare_exchange_weak(was, gain, std::memory_order_relaxed)) {
    }
}

void Tick(uint64_t now, float realmWeight, bool paused) {
    if (paused != g_paused) {
        g_paused = paused;
        if (Ready()) Log("jutsu sounds: %s", paused ? "the game paused: quiet" : "the game in play again");
    }
    // What other threads posted (an art's absorb, break, ...): played here, on the XR thread.
    for (int i = 0; i < jutsusynth::kSounds; ++i) {
        if (g_posted[i].load(std::memory_order_relaxed) <= 0.0f) continue;
        const float gain = g_posted[i].exchange(0.0f, std::memory_order_relaxed);
        if (gain > 0.0f) PlayAt(static_cast<Sound>(i), 0.0f, jutsusynth::Name(static_cast<Sound>(i)), gain);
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
    if (!g_lastLog) g_lastLog = now;
    if (now - g_lastLog >= kLogEveryMs) {
        g_lastLog = now;
        uint32_t any = g_skipped;
        for (uint32_t n : g_played) any += n;
        if (any > 0 || g_droneMost > 0.0f) {
            uint32_t arts = 0;
            for (int i = static_cast<int>(Sound::CastStealth) + 1; i < jutsusynth::kSounds; ++i) arts += g_played[i];
            const auto n = [](Sound s) { return g_played[static_cast<int>(s)]; };
            Log("jutsu sounds 10 s: %u sign ticks, %u casts (%u the plain release, %u combat, %u elements, %u spirit, "
                "%u stealth), %u fizzles, %u of the arts' own, %u not played (paused); the drone at most %.2f",
                n(Sound::Tick1) + n(Sound::Tick2) + n(Sound::Tick3),
                n(Sound::Cast) + n(Sound::CastCombat) + n(Sound::CastElements) + n(Sound::CastSpirit) +
                    n(Sound::CastStealth),
                n(Sound::Cast), n(Sound::CastCombat), n(Sound::CastElements), n(Sound::CastSpirit),
                n(Sound::CastStealth), n(Sound::Fizzle), arts, g_skipped, g_droneMost);
        }
        for (uint32_t& n : g_played) n = 0;
        g_skipped = 0;
        g_droneMost = 0.0f;
    }
}

}  // namespace tsv::jutsusound
