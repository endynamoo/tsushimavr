#pragma once

// Native stereo, the per-tick state the second render shares (docs/NATIVE-STEREO.md B13): what
// the game advances once a tick and both eyes' renders read. Pure helpers and the places, tested
// in tests/stereo_artifacts_selftest.cpp; the hooks are in StereoArtifactsGame.cpp. Every word is
// off by default, and nothing here runs without native_stereo.txt `on` (the AER path never
// reaches it).
//
// Words (native_stereo.txt, each on its own line, as B11's):
//   noise_hold=shadows   the frame-noise sequence of the sun's shadow mask, the shadow filter, the
//                        lighting and the screen effect is held at one value while pairs run (a
//                        still dither instead of a new pattern every tick)
//   noise_hold=all       the same, and the volumetric fog's too
//   noise_hold=0         the game's own sequence (the default)
//                        (fix/ns-soft-shadows: `shadows` and `all` hold only while the eyes keep no
//                        temporal history of their own; with FSR per eye the game's sequence runs.
//                        noise_hold=always / always_all hold whatever the anti-aliasing, as before)
//   ss_shadows=0         the game's screen-space shadows (+0x652010) are not drawn while pairs run
//                        (its own "Off" path: the target cleared to white); 1, the default: the game's
//   fog_still=1          the volumetric fog draws without its history while pairs run
//   particle_camera=1    the second render runs only the particles' camera (+0x74F2F0) in place
//                        of the whole particle step (wins over particles=1, which hung)

#include <cstdint>
#include <iterator>
#include <string>

#include "game/SyncStereo.h"

namespace tsv::syncstereo::artifacts {

// --- The words -----------------------------------------------------------------------------------

// noise_hold= (Words::noiseHold).
enum class NoiseHold : uint8_t { Game = 0, Shadows = 1, All = 2 };

inline const char* NoiseHoldName(NoiseHold h) {
    return h == NoiseHold::Shadows ? "shadows" : h == NoiseHold::All ? "all" : "0";
}

struct Words {
    NoiseHold noiseHold = NoiseHold::Game;
    bool noiseAlways = false;  // noise_hold=always / always_all: held even with FSR per eye
    bool fogStill = false;  // fog_still=1
    bool particleCamera = false;  // particle_camera=1
    bool ssShadows = true;  // ss_shadows=0 drops the game's screen-space shadows while pairs run
};

inline bool SameWords(const Words& a, const Words& b) {
    return a.noiseHold == b.noiseHold && a.noiseAlways == b.noiseAlways &&
           a.fogStill == b.fogStill && a.particleCamera == b.particleCamera &&
           a.ssShadows == b.ssShadows;
}

// The word's name as written (`always` and `always_all` with noiseAlways).
inline const char* NoiseHoldWord(NoiseHold h, bool always) {
    if (h == NoiseHold::Game) return "0";
    if (always) return h == NoiseHold::All ? "always_all" : "always";
    return NoiseHoldName(h);
}

// "1", "on", "yes" turn a word on; "0", "off", "no" off; anything else leaves it as it was.
inline void WordValue(const std::string& value, bool* word) {
    if (value == "1" || value == "on" || value == "yes") *word = true;
    else if (value == "0" || value == "off" || value == "no") *word = false;
}

// The same lines native_stereo.txt's ParseSwitch reads ('#' comments, `key=value` or `key
// value`, any case); only these words are taken, the rest ignored. "1", "yes" and "shadows" are
// the shadows' set; "0", "no", "game" the game's; anything else leaves it as it was.
inline Words ParseWords(bool there, const std::string& text) {
    Words w;
    if (!there) return w;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos) {
            line = LowerAscii(line.substr(first));
            line.resize(line.find_last_not_of(" \t") + 1);
            const size_t split = line.find_first_of("= \t");
            if (split != std::string::npos) {
                const std::string key = line.substr(0, split);
                const size_t from = line.find_first_not_of("= \t", split);
                const std::string value = from == std::string::npos ? "" : line.substr(from);
                if (key == "noise_hold") {
                    if (value == "1" || value == "yes" || value == "shadows") {
                        w.noiseHold = NoiseHold::Shadows;
                        w.noiseAlways = false;
                    } else if (value == "all") {
                        w.noiseHold = NoiseHold::All;
                        w.noiseAlways = false;
                    } else if (value == "always") {
                        w.noiseHold = NoiseHold::Shadows;
                        w.noiseAlways = true;
                    } else if (value == "always_all") {
                        w.noiseHold = NoiseHold::All;
                        w.noiseAlways = true;
                    } else if (value == "0" || value == "no" || value == "game") {
                        w.noiseHold = NoiseHold::Game;
                        w.noiseAlways = false;
                    }
                } else if (key == "fog_still") {
                    WordValue(value, &w.fogStill);
                } else if (key == "particle_camera") {
                    WordValue(value, &w.particleCamera);
                } else if (key == "ss_shadows") {
                    WordValue(value, &w.ssShadows);
                }
            }
        }
        if (end == text.size()) break;
    }
    return w;
}

// --- 1. The frame noise [static, build v1053.9.1110.1020] -----------------------------------------
// The game's per-frame noise is one sequence: x = frac((counter % 233) * 0.618034) (the golden
// ratio, an R1 sequence), from the frame counter +0x1A06750 (`imul` by 0x8CA29C05 and `sar 7` is
// the division by 233; the float 0.618034 at +0x113CDD0). It is made in three places:
//   +0x638820   a function of its own (returns x in xmm0), called by the shadow filter
//               +0x643350 (+0x6435F9, the shadow manager's screen pass, x to its constants
//               +0x198), the lighting +0x663CDF (+0x664099), +0x666BD0 (+0x666DA3) and the
//               screen effect +0xAF7170 (+0xAF7455);
//   +0x6501BF   inline, in the sun's shadow mask +0x64FB70 (the pass that reads the depth and the
//               sun's cascades and writes the mask [+0x338AEF0]+0x48: x to its constants +0x220,
//               the rotation of the soft shadows' samples);
//   +0x63CB8B   inline, in the volumetric fog pass +0x63C230.
// The game's temporal AA averages that rotating pattern over frames: in AER (the game's TAA or
// FSR) the soft shadows' edges look smooth. Under native stereo the picture is SMAA (no history,
// the launcher's choice) and the counter moves once a pair: every pair both eyes get a new
// pattern, and the dappled leaf shadows and every soft edge crawl at the pair rate (the same
// pattern in both eyes, so it sits on the screen, not in the world). noise_hold holds the counter
// these three places read at one value while pairs run: the dither stands still. With a temporal
// AA per eye (history_eyes=1 and the game's TAA, or SMAA T2x) the game's own sequence is better:
// leave the word out.
inline constexpr uint32_t kNoiseFunction = 0x638820;  // mov ecx, [counter] (6 bytes)
inline constexpr uint32_t kNoiseShadowMask = 0x6501BF;
inline constexpr uint32_t kNoiseFog = 0x63CB8B;
inline constexpr uint32_t kNoiseConstant = 0x113CDD0;  // 0.618034f, the golden ratio
inline constexpr uint32_t kNoiseModulus = 233;

struct NoiseSite {
    uint32_t load;       // mov ecx, [rip + counter]: the hook is right after it (load + 6)
    uint32_t constant;   // its mulss xmm0, [golden ratio] (the instruction)
    bool fog;            // only with noise_hold=all
    const char* name;
};
inline constexpr NoiseSite kNoiseSites[] = {
    {kNoiseFunction, kNoiseFunction + 0x30, false, "the shared noise (shadow filter, lighting, screen effect)"},
    {kNoiseShadowMask, kNoiseShadowMask + 0x28, false, "the sun's shadow mask"},
    {kNoiseFog, kNoiseFog + 0x28, true, "the volumetric fog"},
};
inline constexpr int kNoiseSiteCount = static_cast<int>(std::size(kNoiseSites));

// The bytes at each load: mov ecx, [rip+rel32]; mov eax, 0x8CA29C05; (the function's movss of
// 1.0;) imul ecx; ... % 233 ...; cvtdq2ps; mulss xmm0, [rip+rel32]. The rel32s are checked
// against the frame counter and the golden ratio separately.
inline constexpr const char* kNoiseFunctionPattern =
    "8B 0D ?? ?? ?? ?? B8 05 9C A2 8C F3 0F 10 0D ?? ?? ?? ?? F7 E9 03 D1 C1 FA 07 8B C2 C1 E8 1F "
    "03 D0 69 C2 E9 00 00 00 2B C8 66 0F 6E C1 0F 5B C0 F3 0F 59 05";
inline constexpr const char* kNoiseInlinePattern =
    "8B 0D ?? ?? ?? ?? B8 05 9C A2 8C F7 E9 03 D1 C1 FA 07 8B C2 C1 E8 1F 03 D0 69 C2 E9 00 00 00 "
    "2B C8 66 0F 6E C1 0F 5B C0 F3 0F 59 05";
inline constexpr const char* kNoisePatterns[] = {kNoiseFunctionPattern, kNoiseInlinePattern,
                                                 kNoiseInlinePattern};
inline constexpr uint32_t kNoiseHookAfterLoad = 6;  // the hook: the `mov eax, imm32` after it

// Whether a site is held with this word.
inline bool Holds(NoiseHold h, const NoiseSite& s) {
    return h == NoiseHold::All || (h == NoiseHold::Shadows && !s.fog);
}

// fix/ns-soft-shadows (the owner, 2026-12-15, FSR 4 per eye: "building and environment soft
// shadows can move with the headset ... off distant mountains, at right angles on buildings, and
// at tips"). The held value is one fixed rotation of the soft shadows' samples for every pixel,
// so the dither is fixed to the screen. With SMAA (no history) that is a still grain. With a
// temporal AA per eye (FSR per eye, each eye its own history since 2026-12-14) the game counts on
// the rotation turning every frame: the history, carried in the world by the motion vectors,
// averages the turning pattern into a smooth penumbra. Held, every new frame adds the same
// screen-fixed pattern, and where the history is thrown away (a depth edge: a ridge against the
// sky, a building's corner, the tips of leaves and roofs) only that screen-fixed grain is left:
// soft edges that move with the head. So the plain word holds only while the eyes keep no
// temporal history of their own; `always` keeps the old hold for the A/B.
inline bool HoldNow(NoiseHold h, bool always, bool perEyeTemporal) {
    return h != NoiseHold::Game && (always || !perEyeTemporal);
}

// The value held: one fixed point of the sequence (x = frac(77 * 0.618034) = 0.5886), away from
// 0 (no sample pattern is at its unrotated start).
inline constexpr uint32_t kHeldIndex = 77;

// The game's x for a counter (the selftest's model of the three places).
inline float NoiseOf(uint32_t counter) {
    const int32_t c = static_cast<int32_t>(counter);
    const int32_t m = c % static_cast<int32_t>(kNoiseModulus);
    const float v = static_cast<float>(m) * 0.618034f;
    return v - static_cast<float>(static_cast<int32_t>(v));
}

// Pairs run when the last second render was this tick or the one before (a tick that skipped
// keeps the hold; a pause, the menus and AER end it within two ticks).
inline bool PairsRunning(uint32_t counter, uint32_t lastSecondCounter, bool anySecond) {
    return anySecond && counter - lastSecondCounter <= 2u;
}

template <typename Fetch>
bool CheckNoise(Fetch&& fetch) {
    for (int i = 0; i < kNoiseSiteCount; ++i) {
        const NoiseSite& s = kNoiseSites[i];
        const char* pattern = kNoisePatterns[i];
        if (!Matches(fetch(s.load, PatternSize(pattern)), pattern)) return false;
        if (RelTarget(s.load, 2, 6, fetch) != kFrameCounter) return false;
        // mulss xmm0, [rip+rel32] (F3 0F 59 05 rel32): the golden ratio.
        if (RelTarget(s.constant, 4, 8, fetch) != kNoiseConstant) return false;
    }
    return true;
}

// --- 2. The fog's history while pairs run (fog_still=1) [static] -----------------------------------
// The owner, 2026-12-14, in the headset with native stereo: "when I move my head up and down,
// there's certain effects that rotate and warp. Like the volumetric fog card." The volumetric fog
// (B12-D) is the one effect that blends a history of itself reprojected through the camera's
// clip-to-previous-clip matrix +0x2C0: under native stereo each eye's history is its own
// (fog_history=1), its rays unfolded (fog_rays=1), and its previous camera each eye's bank
// (history_eyes=1); if any of those three disagree while the head turns, the fog's history slides
// against the new image and the fog's slices show as tilted cards that swim with the head. Which
// of them is not known without the headset [guess]. fog_still=1 is the test and the stopgap: the
// fog pass uses its history only when the stamp +0x14AD820 is the frame counter - 1 (+0x63D336:
// mov eax, [counter]; dec eax; cmp [stamp], eax), so while pairs run the stamp is set to a value
// that never passes (counter + 1 before the right render, counter + 2 after it, so the next left
// render fails too): both eyes' fog is drawn from this tick alone (grainier, but it cannot swim).
// B5's rewind and fog_history's first-pass start-over write the same stamp the same way.
inline constexpr uint32_t kFogStamp = 0x14AD820;
inline constexpr uint32_t kFogStampTest = 0x63D336;
inline constexpr uint32_t kFogStampWrite = 0x63D377;  // mov [stamp], r9d (the counter)
inline constexpr const char* kFogStampTestPattern = "8B 05 ?? ?? ?? ?? FF C8 39 05 ?? ?? ?? ??";

// The stamp that makes the fog pass ignore its history at `counter` (the test is stamp ==
// counter - 1).
inline uint32_t NoHistoryStamp(uint32_t counter) {
    return counter + 1;
}

template <typename Fetch>
bool CheckFogStamp(Fetch&& fetch) {
    return Matches(fetch(kFogStampTest, PatternSize(kFogStampTestPattern)), kFogStampTestPattern) &&
           RelTarget(kFogStampTest, 2, 6, fetch) == kFrameCounter &&
           RelTarget(kFogStampTest + 8, 2, 6, fetch) == kFogStamp &&
           Matches(fetch(kFogStampWrite, 3), "44 89 0D") &&
           RelTarget(kFogStampWrite, 3, 7, fetch) == kFogStamp;
}

// --- 3. The particles in the second render (particle_camera=1) [static, log] ---------------------
// The owner, 2026-12-15 09:25:51: with particles=1 and particle_eye=1 the game froze. The log:
// the mod made a smoke bomb at the onryō's feet ("smoke at a point: ammo 19 MADE ... its smoke
// prefab (+0x6C0) EMPTY") and from the next frame (21478) "B12-C HANG: the second render has run
// 3000 ms without finishing (803 second renders so far)", for good. particles=1 runs the whole
// particle step +0x74E5F0 (step 38) a second time in the tick: it first waits on the system's
// own job handle (+0x577510 on +0x349C0D0 + 0x2C0), hands out the simulation's jobs
// (+0x59F7A0) and walks the systems' spawn lists (+0x749E70 on +0x470), all of it meant to run
// once a tick after the simulation half. A system made in that tick (the bomb's smoke, its
// prefab not resolved yet) is what the second run met; which wait never ended is not known
// [guess: a job or a load the simulation half finishes]. The HANG line now names the call it
// is in. What the right eye needs from the step is only its camera: +0x74F2F0(system) writes
// the camera's matrix, planes, origin, FOV and cut into the system's constants [system+0x498]
// (CPU memory, +0x9A1F80 -> +0x4BE830: read when the draws are recorded, so writing it in the
// second render does not touch what the left eye's lists already took). particle_camera=1 calls
// only that, in the second render where step 38 would run, so particle_eye=1 (B12-D) gives it
// the right eye's position. Nothing is simulated, spawned or waited for a second time.
// [guess] It also leaves the system's previous matrix (+0x4D0) the left eye's: the particles'
// motion vectors in the right eye are 6 cm off (nothing reads them under SMAA).
inline constexpr uint32_t kParticleStep = 0x74E5F0;
inline constexpr uint32_t kParticleStepCall = 0x4C4F6B;  // the tick's step 38
inline constexpr uint32_t kParticleCameraFn = 0x74F2F0;
inline constexpr uint32_t kParticleCameraCall = 0x74E751;  // the step's call of it, rcx = the system
inline constexpr const char* kParticleCameraPrologue =
    "4C 8B DC 55 57 41 56 49 8D AB C8 FB FF FF 48 81 EC 20 05 00 00";
// mov rcx, rdi (the system); movss [rdi+0x490], xmm0; call +0x74F2F0
inline constexpr const char* kParticleCameraCallPattern = "48 8B CF F3 0F 11 87 90 04 00 00 E8";

template <typename Fetch>
bool CheckParticleCamera(Fetch&& fetch) {
    return Matches(fetch(kParticleCameraFn, PatternSize(kParticleCameraPrologue)),
                   kParticleCameraPrologue) &&
           Matches(fetch(kParticleCameraCall - 11, 12), kParticleCameraCallPattern) &&
           RelTarget(kParticleCameraCall, 1, 5, fetch) == kParticleCameraFn &&
           RelTarget(kParticleStepCall, 1, 5, fetch) == kParticleStep &&
           Matches(fetch(kParticleStep + 0x2E, 3), "48 8B F9");  // mov rdi, rcx: the system kept
}

// --- 4. The game's screen-space shadows (ss_shadows=0) [static, build v1053.9.1110.1020] --------
// fix/ns-soft-shadows. The ScreenSpaceShadows setting (registered at +0x460F6E) is read through the
// graphics settings object +0x1A07108 by +0x4D4E90 (`cmp [rcx+0x1A4], 0; setne al`). +0x64CC00
// asks it (and two engine bytes) whether the pass runs; its only caller, the render step +0x611340,
// then either calls +0x652010 (the pass: the sun's direction from +0x33C8BA0 times the main
// camera's relative view-projection +0x430, a screen-space light position, then up to four
// compute dispatches that march the render's own depth toward it: per pixel, no history, no frame
// noise) or, when it says no, clears its target (the pool's texture 0x1F) to white, the game's own
// "Off". Each render reads its own depth and camera, so the two eyes' results are each correct for
// their own view, but they are screen-space: an occluder off one eye's screen or behind an edge
// casts nothing there, and at depth edges (ridges, corners, tips) the eyes disagree and the
// shadows slide as the head moves. ss_shadows=0 is the last resort: while pairs run, the check's
// answer (al after the call, at +0x611361) is made "no", so the game takes its own "Off" path.
inline constexpr uint32_t kSsCheck = 0x64CC00;
inline constexpr uint32_t kSsCheckCall = 0x61135C;     // call +0x64CC00 in +0x611340
inline constexpr uint32_t kSsAfterCheck = 0x611361;    // mov rdx, rdi; test al, al: the hook
inline constexpr uint32_t kSsPass = 0x652010;
inline constexpr uint32_t kSsPassCall = 0x61137D;      // call +0x652010
inline constexpr uint32_t kSsGetter = 0x4D4E90;
inline constexpr uint32_t kGraphicsSettings = 0x1A07108;
// mov rdi, rcx; call +0x64CC00; mov rdx, rdi; test al, al; je +0x1C
inline constexpr const char* kSsCallerPattern = "48 8B F9 E8 ?? ?? ?? ?? 48 8B D7 84 C0 74 1C";
// the check's last test: lea rcx, [settings]; call +0x4D4E90; test al, al
inline constexpr uint32_t kSsCheckSettings = 0x64CC1D;
inline constexpr const char* kSsCheckSettingsPattern = "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0";
// cmp dword ptr [rcx+0x1A4], 0; setne al; ret
inline constexpr const char* kSsGetterPattern = "83 B9 A4 01 00 00 00 0F 95 C0 C3";
// The "Off" path's target: mov r8, rdi; lea rcx, [pool]; mov edx, 0x1F
inline constexpr uint32_t kSsOffTarget = 0x6113E2;
inline constexpr const char* kSsOffTargetPattern = "4C 8B C7 48 8D 0D ?? ?? ?? ?? BA 1F 00 00 00";

template <typename Fetch>
bool CheckSsShadows(Fetch&& fetch) {
    return Matches(fetch(kSsCheckCall - 3, PatternSize(kSsCallerPattern)), kSsCallerPattern) &&
           RelTarget(kSsCheckCall, 1, 5, fetch) == kSsCheck &&
           kSsCheckCall + 5 == kSsAfterCheck &&
           Matches(fetch(kSsPassCall, 1), "E8") && RelTarget(kSsPassCall, 1, 5, fetch) == kSsPass &&
           Matches(fetch(kSsCheckSettings, PatternSize(kSsCheckSettingsPattern)),
                   kSsCheckSettingsPattern) &&
           RelTarget(kSsCheckSettings, 3, 7, fetch) == kGraphicsSettings &&
           RelTarget(kSsCheckSettings + 7, 1, 5, fetch) == kSsGetter &&
           Matches(fetch(kSsGetter, PatternSize(kSsGetterPattern)), kSsGetterPattern) &&
           Matches(fetch(kSsOffTarget, PatternSize(kSsOffTargetPattern)), kSsOffTargetPattern);
}

// The check's answer after the hook: "no" (al = 0) only while the word drops the pass and pairs
// run; the rest of rax as it was.
inline uint64_t SsAnswer(uint64_t rax, bool ssShadows, bool pairs) {
    return ssShadows || !pairs ? rax : rax & ~uint64_t{0xFF};
}

// The game's AmbientOcclusionQuality and ScreenSpaceShadows (its registry values), for the log.
inline const char* AoName(uint32_t v) {
    switch (v) {
        case 0: return "none";
        case 1: case 2: return "SSAO (a history of its own per eye with history_eyes=1)";
        case 3: return "XeGTAO (no history)";
        case 4: return "HBAO+ (no history)";
        default: return "unknown";
    }
}

// Every place of this workstream found or not (the selftest's and the log's).
struct Places {
    bool noise = false;
    bool fogStamp = false;
    bool particleCamera = false;
    bool ssShadows = false;
};

template <typename Fetch>
Places CheckPlaces(Fetch&& fetch) {
    Places p;
    p.noise = CheckNoise(fetch);
    p.fogStamp = CheckFogStamp(fetch);
    p.particleCamera = CheckParticleCamera(fetch);
    p.ssShadows = CheckSsShadows(fetch);
    return p;
}

}  // namespace tsv::syncstereo::artifacts
