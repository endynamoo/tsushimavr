#include "game/IaiFxGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/Iai.h"
#include "game/IaiFx.h"
#include "game/IaiSynth.h"
#include "game/JutsuSound.h"
#include "game/JutsuSynth.h"
#include "game/RealHit.h"
#include "xr/HeadTracking.h"

namespace tsv::iaifx {
namespace {

// The flash's pulse in the drawing hand at the cut (the flash itself: CuePulse in both, IaiGame.cpp).
constexpr float kCutPulse = 1.0f;
// A cut with no flash of its own this long before (a challenge's): a fresh effect.
constexpr uint64_t kStaleMs = 2000;

// Every time here (ms) is this clock's.
uint64_t NowMs() {
    static LARGE_INTEGER frequency{};
    if (frequency.QuadPart == 0) QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER t{};
    QueryPerformanceCounter(&t);
    return static_cast<uint64_t>(t.QuadPart / (frequency.QuadPart / 1000));
}

std::mutex g_lock;
Trail g_trail;    // under g_lock
Effect g_effect;  // under g_lock
int g_draw = 0;   // the flash g_effect is (its number; 0 a cut with no flash of its own: a challenge's)
uint64_t g_beganAt = 0;
bool g_live = false;
// The look's tally for its end line (under g_lock).
int g_scenes = 0;
int g_mostPieces = 0;
Made g_most;
int g_dropped = 0;

std::atomic<bool> g_fx{true};
std::atomic<bool> g_sound{true};
std::atomic<float> g_strength{iai::kFxStrengthDefault};
std::atomic<float> g_volume{iai::kSoundVolumeDefault};
std::atomic<uint64_t> g_edgeAt{0};
std::atomic<bool> g_edgeStrong{false};  // the cut's impact frame (else an empty flash's, or none)
std::atomic<bool> g_impact{true};
std::atomic<bool> g_emptyImpact{false};  // the last flash was empty: its own impact frame

uint32_t SeedOf(int draw, uint64_t now) {
    uint32_t s = static_cast<uint32_t>(draw) * 0x9E3779B9u ^ static_cast<uint32_t>(now) * 0x85EBCA6Bu;
    return s ? s : 1u;
}

// The sound, posted: what the log line says of it.
const char* PlaySound(iaisynth::Sound which, int side, float volume, char* words, size_t size) {
    if (!g_sound.load(std::memory_order_relaxed)) return "sound off";
    if (!(volume > 0.0f)) return "sound_volume 0";
    if (!jutsusound::PostIai(which, volume, jutsusynth::PanFor(side))) {
        return "NOT played (the sound engine not ready yet, or the game paused)";
    }
    std::snprintf(words, size, "%s at %.2f (pan %+.1f)", iaisynth::Name(which), volume, jutsusynth::PanFor(side));
    return words;
}

// The look's end line (under g_lock).
void EndLine() {
    char whose[32] = "a cut's";
    if (g_draw > 0) std::snprintf(whose, sizeof(whose), "draw #%d's", g_draw);
    Log("%s: %s look ended: drawn in %d stereo pair(s), at most %d piece(s) at once (the arc "
        "%d, its inner line %d, the dash %d, the cut %d, the glint %d)%s",
        kName, whose, g_scenes, g_mostPieces, g_most.arc, g_most.inner, g_most.dash, g_most.cut,
        g_most.glint,
        g_dropped ? "; some pieces NOT drawn: no room left in the bolt's scene (Ikazuchi's)" : "");
    g_live = false;
}

// A new effect for a flash or a cut (under g_lock).
void Begin(int draw, uint64_t now, float strength) {
    if (g_live) EndLine();
    g_effect = Effect();
    g_effect.strength = strength;
    g_effect.seed = SeedOf(draw, now);
    g_draw = draw;
    g_beganAt = now;
    g_scenes = 0;
    g_mostPieces = 0;
    g_most = Made();
    g_dropped = 0;
    g_live = true;
}

}  // namespace

void Configure(const iai::Settings& s) {
    const bool fx = s.on && s.fx;
    const bool sound = s.on && s.sound;
    g_fx.store(fx, std::memory_order_relaxed);
    g_sound.store(sound, std::memory_order_relaxed);
    g_strength.store(s.fxStrength, std::memory_order_relaxed);
    g_volume.store(s.soundVolume, std::memory_order_relaxed);
    g_impact.store(s.impact, std::memory_order_relaxed);
    jutsusound::EnableIai(sound);
}

void ReadBlade() {
    if (!g_fx.load(std::memory_order_relaxed)) return;
    Sample s;
    if (!realhit::HeldBladeEnds(false, s.base, s.tip)) return;
    s.at = NowMs();
    std::lock_guard lock(g_lock);
    g_trail.Add(s);
    if (g_live && g_effect.arc.Open(s.at)) g_effect.arc.Add(s);
}

void Flash(int draw, int side, bool empty) {
    const uint64_t now = NowMs();
    const bool fx = g_fx.load(std::memory_order_relaxed);
    const float strength = g_strength.load(std::memory_order_relaxed);
    char soundWords[96];
    const char* sound = PlaySound(iaisynth::Sound::Draw, side, g_volume.load(std::memory_order_relaxed),
                                  soundWords, sizeof(soundWords));
    if (!fx) {
        Log("%s: draw #%d (%s): %s; nothing drawn (fx off)", kName, draw, empty ? "an empty flash" : "a FLASH",
            sound);
        return;
    }
    int readings = 0;
    {
        std::lock_guard lock(g_lock);
        Begin(draw, now, strength);
        g_effect.arc.flashAt = now;
        Sample before[Trail::kKeep];
        const int n = g_trail.Since(now - kBeforeMs, before, Trail::kKeep);
        for (int i = 0; i < n; ++i) {
            if (g_effect.arc.Add(before[i])) ++readings;
        }
    }
    // An empty flash: its own (weaker) impact frame now; a flash at someone: the edge pulse now,
    // the impact frame at the cut (Struck).
    g_edgeStrong.store(false, std::memory_order_relaxed);
    g_emptyImpact.store(empty, std::memory_order_relaxed);
    g_edgeAt.store(now, std::memory_order_relaxed);
    const bool impact = empty && g_impact.load(std::memory_order_relaxed);
    Log("%s: draw #%d (%s): %s; drawn: the arc along the blade (%d point(s) from the last %llu ms, more for "
        "%llu ms), %s, fx_strength %.1f",
        kName, draw, empty ? "an empty flash" : "a FLASH", sound, readings,
        static_cast<unsigned long long>(kBeforeMs), static_cast<unsigned long long>(kSweepMs),
        impact ? "an impact frame (white, the empty flash's) and the edge pulse"
               : "the edge pulse (the impact frame comes with the cut)",
        strength);
}

void DashLine(const float from[3], const float to[3]) {
    if (!g_fx.load(std::memory_order_relaxed) || !from || !to || !Finite3(from) || !Finite3(to)) return;
    const uint64_t now = NowMs();
    {
        std::lock_guard lock(g_lock);
        if (!g_live) Begin(0, now, g_strength.load(std::memory_order_relaxed));
        g_effect.dash.on = true;
        g_effect.dash.at = now;
        std::memcpy(g_effect.dash.from, from, sizeof(g_effect.dash.from));
        std::memcpy(g_effect.dash.to, to, sizeof(g_effect.dash.to));
    }
    const float dx = to[0] - from[0], dy = to[1] - from[1];
    Log("%s: drawn: the dash line, %.1f m to him", kName, std::sqrt(dx * dx + dy * dy) / 100.0f);
}

void Struck(const float at[3], const float move[3], const float from[3], int side, bool killed, const char* what) {
    const uint64_t now = NowMs();
    xr::PunchPulse(side == 0 ? 0 : 1, kCutPulse);
    char soundWords[96];
    const char* sound = PlaySound(iaisynth::Sound::Cut, side, g_volume.load(std::memory_order_relaxed), soundWords,
                                  sizeof(soundWords));
    if (!g_fx.load(std::memory_order_relaxed) || !at || !Finite3(at)) {
        Log("%s: the cut (%s%s): %s, a pulse in the %s hand; %s", kName, what ? what : "?", killed ? ", a kill" : "",
            sound, side == 0 ? "left" : "right", !g_fx.load(std::memory_order_relaxed) ? "nothing drawn (fx off)"
                                                                                       : "nothing drawn (no place)");
        return;
    }
    float way[3] = {1.0f, 0.0f, 0.0f};
    const bool byMotion = move && Finite3(move) && std::sqrt(move[0] * move[0] + move[1] * move[1] + move[2] * move[2]) > 1.0f;
    CutWay(move, from, at, way);
    {
        std::lock_guard lock(g_lock);
        if (!g_live || g_beganAt + kStaleMs < now) {
            Begin(0, now, g_strength.load(std::memory_order_relaxed));
        }
        g_effect.cut.on = true;
        g_effect.cut.at = now;
        g_edgeStrong.store(true, std::memory_order_relaxed);
        g_edgeAt.store(now, std::memory_order_relaxed);
        std::memcpy(g_effect.cut.centre, at, sizeof(g_effect.cut.centre));
        std::memcpy(g_effect.cut.way, way, sizeof(g_effect.cut.way));
    }
    Log("%s: the cut (%s%s): %s, a pulse in the %s hand; drawn: %sthe slash (%.0f cm, along %s) and the glint at "
        "(%.0f, %.0f, %.0f)",
        kName, what ? what : "?", killed ? ", a kill" : "", sound, side == 0 ? "left" : "right",
        g_impact.load(std::memory_order_relaxed) ? "the impact frame (white, then ink), " : "", kCutLength,
        byMotion ? "the draw's motion" : "a line across him (the draw's motion not known)", at[0], at[1], at[2]);
}

void AddToScene(const float* camera, bolt::Scene* scene) {
    if (!scene || !g_fx.load(std::memory_order_relaxed)) return;
    const uint64_t now = NowMs();
    std::lock_guard lock(g_lock);
    if (!g_live) return;
    if (!g_effect.Showing(now)) {
        EndLine();
        return;
    }
    const Made m = Build(g_effect, now, camera, scene);
    ++g_scenes;
    if (m.total() > g_mostPieces) {
        g_mostPieces = m.total();
        g_most = m;
    }
    g_dropped += m.dropped;
}

float EdgePulse(float tint[3], float* innerDeg, float* outerDeg) {
    if (!g_fx.load(std::memory_order_relaxed)) return 0.0f;
    const uint64_t at = g_edgeAt.load(std::memory_order_relaxed);
    if (!at) return 0.0f;
    const uint64_t now = NowMs();
    if (now < at) return 0.0f;
    // The impact frame first (an empty flash's only when it is that one: g_edgeStrong false and
    // the flash was empty is told by Flash; a flash at someone waits for its cut's).
    const bool strong = g_edgeStrong.load(std::memory_order_relaxed);
    const Ring r = ImpactRing(static_cast<float>(now - at) / 1000.0f, strong, g_strength.load(std::memory_order_relaxed),
                              g_impact.load(std::memory_order_relaxed) && (strong || g_emptyImpact.load(std::memory_order_relaxed)));
    if (tint) std::memcpy(tint, r.tint, sizeof(r.tint));
    if (innerDeg) *innerDeg = r.innerDeg;
    if (outerDeg) *outerDeg = r.outerDeg;
    return r.amount;
}

bool EdgeWanted() { return g_fx.load(std::memory_order_relaxed); }

}  // namespace tsv::iaifx
