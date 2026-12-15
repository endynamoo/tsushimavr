// Native stereo, the per-tick state the two renders share (StereoArtifacts.h, docs/NATIVE-STEREO.md
// B13), each off by default:
//   noise_hold=shadows|all   the frame-noise sequence held while pairs run
//   fog_still=1              the volumetric fog without its history while pairs run
//   ss_shadows=0             the game's screen-space shadows not drawn while pairs run
// noise_hold=shadows|all hold only while the eyes keep no temporal history of their own (not with
// FSR per eye); noise_hold=always|always_all hold whatever the anti-aliasing (fix/ns-soft-shadows).

#include "game/StereoArtifactsGame.h"

#include <windows.h>

#include <atomic>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"

namespace tsv::syncstereo::artifacts {
namespace {

uintptr_t g_base = 0;
Places g_places;

safetyhook::MidHook g_noiseHooks[kNoiseSiteCount];
std::atomic<bool> g_noiseHooked{false};
safetyhook::MidHook g_ssHook;
std::atomic<bool> g_ssHooked{false};

std::mutex g_wordsLock;
Words g_words;  // under g_wordsLock
bool g_applied = false;
std::atomic<uint8_t> g_noiseHold{0};  // NoiseHold
std::atomic<bool> g_noiseAlways{false};  // noise_hold=always / always_all
std::atomic<bool> g_perEyeTemporal{false};  // FSR per eye: each eye its own history
std::atomic<bool> g_ssShadows{true};  // ss_shadows= (true: the game's)
std::atomic<bool> g_fogStill{false};
std::atomic<bool> g_particleCamera{false};
std::atomic<uint64_t> g_particleCalls{0};

// The last tick that had a second render (BeforeSecond).
std::atomic<uint32_t> g_lastSecond{0};
std::atomic<bool> g_anySecond{false};

struct Counts {
    std::atomic<uint64_t> held[kNoiseSiteCount] = {};
    std::atomic<uint64_t> game[kNoiseSiteCount] = {};  // read while the word is on, no pairs
    std::atomic<uint64_t> fogRight{0}, fogLeft{0}, fogFailed{0};  // fog_still=1's stamps
    std::atomic<uint64_t> perEye{0};  // reads left as the game's: FSR per eye (the plain word)
    std::atomic<uint64_t> ssDropped{0}, ssDrawn{0}, ssGameOff{0};  // ss_shadows: the check's answers
};
Counts g_n;

unsigned long long Take(std::atomic<uint64_t>& n) {
    return static_cast<unsigned long long>(n.exchange(0, std::memory_order_relaxed));
}

// The fog's stamp (fog_still=1), written guarded: a value its history test never passes.
bool WriteFogStamp(uint32_t value) {
    __try {
        *reinterpret_cast<volatile uint32_t*>(g_base + kFogStamp) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool FogStillNow() {
    return g_places.fogStamp && g_base && g_fogStill.load(std::memory_order_relaxed);
}

// The hook right after `mov ecx, [frame counter]` at site i: ecx is the counter the noise is made
// from.
template <int I>
void OnNoise(SafetyHookContext& ctx) {
    const auto hold = static_cast<NoiseHold>(g_noiseHold.load(std::memory_order_relaxed));
    if (!Holds(hold, kNoiseSites[I])) return;
    if (!HoldNow(hold, g_noiseAlways.load(std::memory_order_relaxed),
                 g_perEyeTemporal.load(std::memory_order_relaxed))) {
        g_n.perEye.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const uint32_t counter = static_cast<uint32_t>(ctx.rcx);
    if (!PairsRunning(counter, g_lastSecond.load(std::memory_order_relaxed),
                      g_anySecond.load(std::memory_order_relaxed))) {
        g_n.game[I].fetch_add(1, std::memory_order_relaxed);
        return;
    }
    ctx.rcx = kHeldIndex;
    g_n.held[I].fetch_add(1, std::memory_order_relaxed);
}

// Right after +0x611340's call of the screen-space shadows' check (+0x64CC00): al is its answer.
uint32_t ReadCounter() {
    __try {
        return *reinterpret_cast<volatile uint32_t*>(g_base + kFrameCounter);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void OnSsCheck(SafetyHookContext& ctx) {
    if ((ctx.rax & 0xFF) == 0) {
        g_n.ssGameOff.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const bool word = g_ssShadows.load(std::memory_order_relaxed);
    const bool pairs = !word && PairsRunning(ReadCounter(), g_lastSecond.load(std::memory_order_relaxed),
                                             g_anySecond.load(std::memory_order_relaxed));
    ctx.rax = SsAnswer(ctx.rax, word, pairs);
    ((ctx.rax & 0xFF) == 0 ? g_n.ssDropped : g_n.ssDrawn).fetch_add(1, std::memory_order_relaxed);
}

// The game's two settings these passes depend on (its registry; read once, for the log).
bool GameValue(const wchar_t* name, DWORD* value) {
    DWORD size = sizeof(*value);
    return RegGetValueW(HKEY_CURRENT_USER,
                        L"Software\\Sucker Punch Productions\\Ghost of Tsushima DIRECTOR'S CUT\\Graphics",
                        name, RRF_RT_REG_DWORD, nullptr, value, &size) == ERROR_SUCCESS;
}

using NoiseFn = void (*)(SafetyHookContext&);
constexpr NoiseFn kNoiseFns[kNoiseSiteCount] = {&OnNoise<0>, &OnNoise<1>, &OnNoise<2>};

const char* State(bool hooked, bool on, const char* what) {
    return !hooked ? "its places were NOT found: nothing changes" : on ? what : "as before";
}

}  // namespace

void Hook(uintptr_t base, const Places& places) {
    g_base = base;
    g_places = places;
    if (places.noise) {
        bool all = true;
        for (int i = 0; i < kNoiseSiteCount; ++i) {
            g_noiseHooks[i] = safetyhook::create_mid(
                reinterpret_cast<void*>(base + kNoiseSites[i].load + kNoiseHookAfterLoad),
                kNoiseFns[i]);
            all = all && static_cast<bool>(g_noiseHooks[i]);
        }
        if (!all) {
            for (auto& h : g_noiseHooks) h = {};
        }
        g_noiseHooked.store(all, std::memory_order_release);
    }
    Log("sync stereo: B13 places: the frame noise (+0x%X, the sun's shadow mask +0x%X, the fog "
        "+0x%X; frac((counter %% %u) x 0.618)) %s",
        kNoiseFunction, kNoiseShadowMask, kNoiseFog, kNoiseModulus,
        g_noiseHooked.load()  ? "found and hooked: noise_hold= holds it while pairs run"
        : places.noise        ? "found but NOT hooked"
                              : "NOT found");
    if (places.ssShadows) {
        g_ssHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kSsAfterCheck), &OnSsCheck);
        g_ssHooked.store(static_cast<bool>(g_ssHook), std::memory_order_release);
    }
    Log("sync stereo: ns-soft-shadows places: the screen-space shadows (the check +0x%X, its answer "
        "at +0x%X, the pass +0x%X, the setting +0x%X) %s",
        kSsCheck, kSsAfterCheck, kSsPass, kSsGetter,
        g_ssHooked.load() ? "found and hooked: ss_shadows=0 takes the game's own Off path while pairs run"
        : places.ssShadows ? "found but NOT hooked: ss_shadows= does nothing"
                           : "NOT found: ss_shadows= does nothing");
    DWORD ao = 0, sss = 0;
    const bool aoRead = GameValue(L"AmbientOcclusionQuality", &ao);
    const bool sssRead = GameValue(L"ScreenSpaceShadows", &sss);
    Log("sync stereo: ns-soft-shadows: the game's settings at start: AmbientOcclusionQuality %s%lu (%s), "
        "ScreenSpaceShadows %s%lu (%s); each render's AO and screen-space shadows read its own depth "
        "and camera",
        aoRead ? "" : "NOT READ ", static_cast<unsigned long>(ao), aoRead ? AoName(ao) : "-",
        sssRead ? "" : "NOT READ ", static_cast<unsigned long>(sss),
        !sssRead ? "-" : sss ? "drawn in each render, no history" : "the game's Off");
    Log("sync stereo: B13 places: the particles' camera (+0x%X, called by the particle step +0x%X) "
        "%s",
        kParticleCameraFn, kParticleStep,
        places.particleCamera ? "found: particle_camera=1 runs only it in the second render"
                              : "NOT found: particle_camera= does nothing");
    Log("sync stereo: B13 places: the fog's history stamp (+0x%X, its test +0x%X) %s", kFogStamp,
        kFogStampTest,
        places.fogStamp ? "found: fog_still=1 draws the fog without its history while pairs run"
                        : "NOT found: fog_still= does nothing");
}

void Unhook() {
    for (auto& h : g_noiseHooks) h = {};
    g_noiseHooked.store(false, std::memory_order_release);
    g_ssHook = {};
    g_ssHooked.store(false, std::memory_order_release);
    g_places = {};
}

void Apply(bool there, const std::string& text) {
    const Words w = ParseWords(there, text);
    {
        std::lock_guard lock(g_wordsLock);
        if (g_applied && SameWords(w, g_words)) return;
        g_words = w;
    }
    g_applied = true;
    g_noiseHold.store(static_cast<uint8_t>(w.noiseHold), std::memory_order_relaxed);
    g_noiseAlways.store(w.noiseAlways, std::memory_order_relaxed);
    Log("sync stereo: B13 words: noise_hold=%s (%s; %s)", NoiseHoldWord(w.noiseHold, w.noiseAlways),
        State(g_noiseHooked.load(), w.noiseHold != NoiseHold::Game,
              w.noiseHold == NoiseHold::All
                  ? "the shadows', the lighting's, the screen effect's and the fog's noise held "
                    "still while pairs run"
                  : "the shadows', the lighting's and the screen effect's noise held still while "
                    "pairs run; the fog's as the game's"),
        w.noiseHold == NoiseHold::Game ? "the soft shadows' dither turns every tick"
        : w.noiseAlways ? "held even with FSR per eye (its history then keeps a screen-fixed grain)"
        : g_perEyeTemporal.load() ? "FSR per eye runs now: NOT held, the game's turning dither for "
                                    "each eye's history (noise_hold=always holds it anyway)"
                                  : "held while no eye keeps a history of its own (not with FSR per eye)");
    g_ssShadows.store(w.ssShadows, std::memory_order_relaxed);
    Log("sync stereo: ns-soft-shadows words: ss_shadows=%d (%s)", w.ssShadows ? 1 : 0,
        !g_ssHooked.load() ? "its place was NOT hooked: the game's setting decides"
        : w.ssShadows      ? "the game's screen-space shadows as its setting says"
                           : "the game's screen-space shadows NOT drawn while pairs run (its own Off: "
                             "contact shadows from the sun's maps only)");
    g_particleCamera.store(w.particleCamera, std::memory_order_relaxed);
    Log("sync stereo: B13 words: particle_camera=%d (%s)", w.particleCamera ? 1 : 0,
        !g_places.particleCamera ? "its place was NOT found: nothing changes"
        : w.particleCamera       ? "the second render runs only the particles' camera, never "
                                   "their whole step (particles=1 is not used); particle_eye=1 "
                                   "puts it at the right eye"
                                 : "as before");
    g_fogStill.store(w.fogStill, std::memory_order_relaxed);
    Log("sync stereo: B13 words: fog_still=%d (%s)", w.fogStill ? 1 : 0,
        !g_places.fogStamp ? "its place was NOT found: nothing changes"
        : w.fogStill       ? "the volumetric fog without its history while pairs run"
                           : "as before");
}

void BeforeSecond(uint32_t counter) {
    g_lastSecond.store(counter, std::memory_order_relaxed);
    g_anySecond.store(true, std::memory_order_relaxed);
    // After B5's rewind (which gives the right eye the left's stamp - 1): the right eye's fog pass
    // finds no history.
    if (FogStillNow()) {
        if (WriteFogStamp(NoHistoryStamp(counter))) g_n.fogRight.fetch_add(1, std::memory_order_relaxed);
        else g_n.fogFailed.fetch_add(1, std::memory_order_relaxed);
    }
}

void AfterSecond(uint32_t counter) {
    // The next tick's left render (counter + 1) finds none either.
    if (FogStillNow()) {
        if (WriteFogStamp(NoHistoryStamp(counter + 1))) g_n.fogLeft.fetch_add(1, std::memory_order_relaxed);
        else g_n.fogFailed.fetch_add(1, std::memory_order_relaxed);
    }
}

uintptr_t ParticleCameraFn() {
    if (!g_places.particleCamera || !g_base || !g_particleCamera.load(std::memory_order_relaxed)) {
        return 0;
    }
    g_particleCalls.fetch_add(1, std::memory_order_relaxed);
    return g_base + kParticleCameraFn;
}

void SetPerEyeTemporal(bool on) {
    if (g_perEyeTemporal.exchange(on, std::memory_order_relaxed) == on) return;
    const auto hold = static_cast<NoiseHold>(g_noiseHold.load());
    Log("sync stereo: ns-soft-shadows: FSR per eye %s: noise_hold=%s %s", on ? "on" : "off",
        NoiseHoldWord(hold, g_noiseAlways.load()),
        hold == NoiseHold::Game ? "(the game's noise either way)"
        : g_noiseAlways.load()  ? "holds it anyway"
        : on                    ? "leaves the soft shadows' noise to the game now (each eye's FSR averages it)"
                                : "holds it again while pairs run");
}

void Log10s() {
    Counts& n = g_n;
    if (g_ssHooked.load() && !g_ssShadows.load()) {
        Log("sync stereo: ns-soft-shadows 10 s: ss_shadows=0: the screen-space shadows dropped in %llu "
            "renders, drawn in %llu (no pairs), off by the game's setting in %llu",
            Take(n.ssDropped), Take(n.ssDrawn), Take(n.ssGameOff));
    }
    if (g_particleCamera.load()) {
        Log("sync stereo: B13 10 s: particle_camera=1%s: %llu second renders ran only the "
            "particles' camera",
            g_places.particleCamera ? "" : " (NOT found)", Take(g_particleCalls));
    }
    if (g_fogStill.load()) {
        Log("sync stereo: B13 10 s: fog_still=1%s: the fog without history in %llu right and %llu "
            "left renders, %llu writes FAILED",
            g_places.fogStamp ? "" : " (NOT found)", Take(n.fogRight), Take(n.fogLeft),
            Take(n.fogFailed));
    }
    const auto hold = static_cast<NoiseHold>(g_noiseHold.load());
    if (hold == NoiseHold::Game) return;
    Log("sync stereo: B13 10 s: noise_hold=%s%s: held reads %llu shared, %llu sun's shadow mask, "
        "%llu fog; as the game's (no pairs) %llu, %llu, %llu; as the game's (FSR per eye) %llu",
        NoiseHoldWord(hold, g_noiseAlways.load()), g_noiseHooked.load() ? "" : " (NOT hooked)",
        Take(n.held[0]), Take(n.held[1]), Take(n.held[2]), Take(n.game[0]), Take(n.game[1]),
        Take(n.game[2]), Take(n.perEye));
}

}  // namespace tsv::syncstereo::artifacts
