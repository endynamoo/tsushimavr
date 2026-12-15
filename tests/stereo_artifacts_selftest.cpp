// Offline checks for native stereo's per-tick state the two renders share
// (src/game/StereoArtifacts.h, docs/NATIVE-STEREO.md B13):
// 1. Its words in native_stereo.txt (off by default; the rest of the file and the other
//    workstreams' words not taken; ParseSwitch not changed by them).
// 2. The frame noise: the model of the game's sequence (frac((counter % 233) * golden ratio)),
//    which sites each word holds, the value held, and the "pairs run" rule.
// 3. The places on the game's exe when it is there (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's
//    folder), and refused on a copy with one byte changed at each site.

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "game/StereoArtifacts.h"

using namespace tsv::syncstereo;
using namespace tsv::syncstereo::artifacts;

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

// --- 1. The words ----------------------------------------------------------------------------------

void TestWords() {
    Check("no file: the game's noise", ParseWords(false, "noise_hold=1\n").noiseHold == NoiseHold::Game);
    Check("`on` alone: the game's noise",
          ParseWords(true, "on fallback\nfog_history=1\n").noiseHold == NoiseHold::Game);
    Check("noise_hold=1 is the shadows' set",
          ParseWords(true, "on\nnoise_hold=1\n").noiseHold == NoiseHold::Shadows);
    Check("NOISE_HOLD shadows (any case, a space)",
          ParseWords(true, "on\r\nNOISE_HOLD shadows\r\n").noiseHold == NoiseHold::Shadows);
    Check("noise_hold=all", ParseWords(true, "noise_hold = all # with the fog\n").noiseHold ==
                                NoiseHold::All);
    Check("the last value wins, a bad value leaves it, a comment is not read",
          ParseWords(true, "noise_hold=all\nnoise_hold=0\nnoise_hold=maybe\n# noise_hold=1\n")
                  .noiseHold == NoiseHold::Game);
    Check("noise_hold=game", ParseWords(true, "noise_hold=1\nnoise_hold=game\n").noiseHold ==
                                 NoiseHold::Game);
    Check("a longer key is not it", ParseWords(true, "noise_holds=1\n").noiseHold == NoiseHold::Game);
    Words a, b;
    b.noiseHold = NoiseHold::All;
    Check("SameWords", SameWords(a, a) && !SameWords(a, b));
    Check("names", std::strcmp(NoiseHoldName(NoiseHold::Shadows), "shadows") == 0 &&
                       std::strcmp(NoiseHoldName(NoiseHold::All), "all") == 0 &&
                       std::strcmp(NoiseHoldName(NoiseHold::Game), "0") == 0);
    Check("fog_still off by default", !ParseWords(true, "on\nnoise_hold=1\n").fogStill);
    Check("fog_still=1", ParseWords(true, "on\nFOG_STILL = 1\n").fogStill);
    Check("fog_still on, then 0", !ParseWords(true, "fog_still on\nfog_still=0\n").fogStill);
    Check("fog_still: a bad value leaves it", ParseWords(true, "fog_still=1\nfog_still=x\n").fogStill);
    Check("no file: fog_still off", !ParseWords(false, "fog_still=1\n").fogStill);
    Words f1, f2;
    f2.fogStill = true;
    Check("SameWords sees fog_still", !SameWords(f1, f2));
    Check("particle_camera off by default", !ParseWords(true, "on\nparticles=1\n").particleCamera);
    Check("particle_camera=1", ParseWords(true, "particle_camera=1\n").particleCamera);
    Check("particle_camera yes, then off",
          !ParseWords(true, "particle_camera yes\nparticle_camera=off\n").particleCamera);
    Words p1, p2;
    p2.particleCamera = true;
    Check("SameWords sees particle_camera", !SameWords(p1, p2));
    Check("ParseSwitch keeps particles=1 its own", ParseSwitch(true, "on\nparticles=1\nparticle_camera=1\n").particles);
    // fix/ns-soft-shadows: noise_hold=always / always_all, ss_shadows=.
    const Words al = ParseWords(true, "on\nnoise_hold=always\n");
    Check("noise_hold=always: the shadows' set, held always",
          al.noiseHold == NoiseHold::Shadows && al.noiseAlways);
    const Words aa = ParseWords(true, "NOISE_HOLD always_all\n");
    Check("noise_hold=always_all", aa.noiseHold == NoiseHold::All && aa.noiseAlways);
    const Words back = ParseWords(true, "noise_hold=always\nnoise_hold=1\n");
    Check("noise_hold=1 after always: the plain word again",
          back.noiseHold == NoiseHold::Shadows && !back.noiseAlways);
    Check("noise_hold=0 after always: the game's",
          !ParseWords(true, "noise_hold=always\nnoise_hold=0\n").noiseAlways);
    Check("noise_hold=1 is not always", !ParseWords(true, "noise_hold=1\n").noiseAlways);
    Check("noise_hold: a bad value leaves always", ParseWords(true, "noise_hold=always\nnoise_hold=x\n").noiseAlways);
    Words n1, n2;
    n1.noiseHold = n2.noiseHold = NoiseHold::Shadows;
    n2.noiseAlways = true;
    Check("SameWords sees always", !SameWords(n1, n2));
    Check("word names", std::strcmp(NoiseHoldWord(NoiseHold::Shadows, true), "always") == 0 &&
                            std::strcmp(NoiseHoldWord(NoiseHold::All, true), "always_all") == 0 &&
                            std::strcmp(NoiseHoldWord(NoiseHold::Shadows, false), "shadows") == 0 &&
                            std::strcmp(NoiseHoldWord(NoiseHold::Game, true), "0") == 0);
    Check("ss_shadows: the game's by default", ParseWords(true, "on\n").ssShadows);
    Check("ss_shadows: no file, the game's", ParseWords(false, "ss_shadows=0\n").ssShadows);
    Check("ss_shadows=0", !ParseWords(true, "on\nSS_SHADOWS = 0 # drop\n").ssShadows);
    Check("ss_shadows off, then 1", ParseWords(true, "ss_shadows off\nss_shadows=1\n").ssShadows);
    Check("ss_shadows: a bad value leaves it", !ParseWords(true, "ss_shadows=0\nss_shadows=x\n").ssShadows);
    Words s1, s2;
    s2.ssShadows = false;
    Check("SameWords sees ss_shadows", !SameWords(s1, s2));
    Check("a longer key is not ss_shadows", ParseWords(true, "ss_shadows_x=0\n").ssShadows);
    const Settings s = ParseSwitch(true, "on fallback\nnoise_hold=all\nfog_still=1\n");
    Check("ParseSwitch still reads `on fallback`", s.mode == Mode::On && s.fallback);
}

// --- 2. The frame noise ----------------------------------------------------------------------------

void TestNoise() {
    // The game's sequence: in [0, 1), period 233, a new value every counter.
    bool inRange = true, repeats = true, moves = true;
    for (uint32_t c = 0; c < 2000; ++c) {
        const float x = NoiseOf(c);
        inRange = inRange && x >= 0.0f && x < 1.0f;
        repeats = repeats && std::fabs(NoiseOf(c + kNoiseModulus) - x) < 1e-6f;
        moves = moves && (c % kNoiseModulus == 0 || std::fabs(NoiseOf(c + 1) - x) > 1e-3f);
    }
    Check("the sequence is in [0, 1)", inRange);
    Check("its period is 233", repeats);
    Check("it moves every counter (so it crawls at the pair rate under native stereo)", moves);
    Check("the counter 0 gives 0", NoiseOf(0) == 0.0f);
    // The value held: not 0, and the golden ratio's 77th point.
    const float held = NoiseOf(kHeldIndex);
    Check("the held value is away from 0 and 1", held > 0.1f && held < 0.9f);
    Check("the held value is frac(77 * 0.618034)", std::fabs(held - 0.588618f) < 1e-3f);

    // Which sites each word holds.
    int shadows = 0, all = 0, game = 0, fog = 0;
    for (const NoiseSite& s : kNoiseSites) {
        shadows += Holds(NoiseHold::Shadows, s) ? 1 : 0;
        all += Holds(NoiseHold::All, s) ? 1 : 0;
        game += Holds(NoiseHold::Game, s) ? 1 : 0;
        fog += s.fog ? 1 : 0;
    }
    Check("three sites, one of them the fog's", kNoiseSiteCount == 3 && fog == 1);
    Check("noise_hold=shadows holds the two that are not the fog's", shadows == 2);
    Check("noise_hold=all holds all three", all == 3);
    Check("noise_hold=0 holds none", game == 0);
    Check("the fog's site is the fog pass's", kNoiseSites[2].fog && kNoiseSites[2].load == kNoiseFog);

    // fix/ns-soft-shadows: the plain word holds only without FSR per eye; always holds anyway.
    Check("shadows, no per-eye history: held", HoldNow(NoiseHold::Shadows, false, false));
    Check("shadows, FSR per eye: the game's", !HoldNow(NoiseHold::Shadows, false, true));
    Check("all, FSR per eye: the game's", !HoldNow(NoiseHold::All, false, true));
    Check("always, FSR per eye: held", HoldNow(NoiseHold::Shadows, true, true));
    Check("always_all, FSR per eye: held", HoldNow(NoiseHold::All, true, true));
    Check("0: never held", !HoldNow(NoiseHold::Game, true, false) && !HoldNow(NoiseHold::Game, false, false));
    // ss_shadows: the check's answer.
    Check("ss_shadows=1: the answer kept", SsAnswer(0x1234501, true, true) == 0x1234501);
    Check("ss_shadows=0, no pairs: kept", SsAnswer(0x1234501, false, false) == 0x1234501);
    Check("ss_shadows=0, pairs: al 0, the rest kept", SsAnswer(0x1234501, false, true) == 0x1234500);
    Check("ss_shadows=0, pairs, al 0xFF: 0", SsAnswer(0xFF, false, true) == 0);
    Check("AO names", std::strstr(AoName(4), "HBAO+") && std::strstr(AoName(1), "SSAO") &&
                          std::strstr(AoName(3), "XeGTAO") && std::strcmp(AoName(0), "none") == 0 &&
                          std::strcmp(AoName(9), "unknown") == 0);

    // Pairs run: the last second render this tick or the one before.
    Check("no second render yet: not held", !PairsRunning(100, 0, false));
    Check("a second render this tick: held", PairsRunning(100, 100, true));
    Check("the left render of the next tick: held", PairsRunning(101, 100, true));
    Check("one skipped tick: still held", PairsRunning(102, 100, true));
    Check("three ticks without one (menus, AER): the game's", !PairsRunning(103, 100, true));
    Check("the counter wrapping", PairsRunning(1, 0xFFFFFFFFu, true));

    // fog_still: the fog pass uses its history only when stamp == counter - 1.
    for (uint32_t c : {5u, 1000u, 0u, 0xFFFFFFFFu}) {
        // Before the right render (counter c) and after it (for the next left render, c + 1).
        Check("fog_still: the right render finds no history", NoHistoryStamp(c) != c - 1);
        Check("fog_still: the next left render finds none", NoHistoryStamp(c + 1) != (c + 1) - 1);
    }
}

// --- 3. The places ------------------------------------------------------------------------------

void TestMadeImage() {
    // A made .text with the three sites in the game's form: found; a byte changed: refused.
    const uint32_t base = 0x630000;
    std::vector<uint8_t> text(0x30000, 0xCC);
    const auto fetchMade = [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (rva < base || static_cast<uint64_t>(rva) + size > base + text.size()) return nullptr;
        return text.data() + (rva - base);
    };
    Check("an empty image: refused", !CheckNoise(fetchMade));
    const auto rel = [&](uint32_t at, uint32_t next, uint32_t target) {
        const int32_t r = static_cast<int32_t>(target - next);
        std::memcpy(&text[at - base], &r, 4);
    };
    for (int i = 0; i < kNoiseSiteCount; ++i) {
        const NoiseSite& s = kNoiseSites[i];
        tsv::sigs::Pattern p;
        Check("a site's pattern parses", tsv::sigs::Parse(kNoisePatterns[i], p));
        for (size_t k = 0; k < p.bytes.size(); ++k) text[s.load - base + k] = p.keep[k] ? p.bytes[k] : 0;
        rel(s.load + 2, s.load + 6, kFrameCounter);
        rel(s.constant + 4, s.constant + 8, kNoiseConstant);
        Check("the mulss is where the site says",
              text[s.constant - base] == 0xF3 && text[s.constant - base + 2] == 0x59);
    }
    Check("the made image: found", CheckNoise(fetchMade));
    text[kNoiseFog - base + 7] ^= 0xFF;
    Check("the fog's divisor changed: refused (all or none)", !CheckNoise(fetchMade));
    text[kNoiseFog - base + 7] ^= 0xFF;
    rel(kNoiseShadowMask + 2, kNoiseShadowMask + 6, kFrameCounter + 4);
    Check("the shadow mask reading another global: refused", !CheckNoise(fetchMade));
    rel(kNoiseShadowMask + 2, kNoiseShadowMask + 6, kFrameCounter);
    Check("put back: found", CheckNoise(fetchMade));
}
void TestGame(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<uint8_t> exe((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
    if (exe.empty()) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    FileText text;
    Check("the exe has a .text section", TextOfFile(exe.data(), exe.size(), &text));
    if (!text.data) return;
    if (exe.size() != tsv::modswitch::kPinnedSize) {
        std::printf("skipped: the exe is not the pinned build (%zu bytes)\n", exe.size());
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) { return FetchText(text, rva, size); };
    const Places p = CheckPlaces(fetch);
    Check("the exe: the frame noise's three sites as written", p.noise);

    // A copy with one byte changed at each site in turn: refused; put back: found.
    std::vector<uint8_t> copy(text.data, text.data + text.size);
    FileText moved = text;
    moved.data = copy.data();
    const auto fetchCopy = [&](uint32_t rva, size_t size) { return FetchText(moved, rva, size); };
    const auto flip = [&](uint32_t rva) { copy[rva - text.rva] ^= 0xFF; };
    for (const NoiseSite& s : kNoiseSites) {
        flip(s.load + 2);  // the counter's rel32: another global
        Check("a load of another global: refused", !CheckNoise(fetchCopy));
        flip(s.load + 2);
        flip(s.load + 7);  // the 233 divisor's magic
        Check("another divisor: refused", !CheckNoise(fetchCopy));
        flip(s.load + 7);
        flip(s.constant + 4);  // the golden ratio's rel32
        Check("another constant: refused", !CheckNoise(fetchCopy));
        flip(s.constant + 4);
    }
    Check("the copy put back: found", CheckNoise(fetchCopy));
    Check("the exe: the fog's history stamp as written", p.fogStamp);
    flip(kFogStampTest + 10);  // the compare's rel32: another stamp
    Check("another stamp in the fog's test: refused", !CheckFogStamp(fetchCopy));
    flip(kFogStampTest + 10);
    flip(kFogStampWrite + 3);  // the write's rel32
    Check("the fog's stamp written elsewhere: refused", !CheckFogStamp(fetchCopy));
    flip(kFogStampWrite + 3);
    Check("put back: the fog's stamp found", CheckFogStamp(fetchCopy));
    Check("the exe: the particles' camera as written", p.particleCamera);
    flip(kParticleCameraCall + 1);  // the step calls something else
    Check("the step's call moved: refused", !CheckParticleCamera(fetchCopy));
    flip(kParticleCameraCall + 1);
    flip(kParticleStepCall + 2);  // the tick's step 38 calls something else
    Check("the tick's particle step moved: refused", !CheckParticleCamera(fetchCopy));
    flip(kParticleStepCall + 2);
    flip(kParticleStep + 0x2E + 2);  // mov rdi, rcx changed: the system not kept in rdi
    Check("the step's system register changed: refused", !CheckParticleCamera(fetchCopy));
    flip(kParticleStep + 0x2E + 2);
    Check("put back: the particles' camera found", CheckParticleCamera(fetchCopy));
    // fix/ns-soft-shadows: the screen-space shadows' check, its caller, the setting, the Off path.
    Check("the exe: the screen-space shadows as written", p.ssShadows);
    for (uint32_t at : {kSsCheckCall + 1,          // the caller calls something else
                        kSsCheckCall + 6,          // mov rdx, rdi changed
                        kSsCheckCall + 9,          // test al, al changed
                        kSsPassCall + 1,           // the pass moved
                        kSsCheckSettings + 3,      // another settings object
                        kSsCheckSettings + 8,      // another getter
                        kSsGetter + 2,             // the getter reads another field
                        kSsOffTarget + 11}) {      // the Off path clears another texture
        flip(at);
        Check("a screen-space shadows byte changed: refused", !CheckSsShadows(fetchCopy));
        flip(at);
    }
    Check("put back: the screen-space shadows found", CheckSsShadows(fetchCopy));
}

}  // namespace

int main(int argc, char** argv) {
    TestWords();
    TestNoise();
    TestMadeImage();
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        const char* env = std::getenv("TSUSHIMAVR_GAME_EXE");
        exe = env ? env
                  : "C:\\Program Files (x86)\\Steam\\steamapps\\common\\"
                    "Ghost of Tsushima DIRECTOR'S CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
