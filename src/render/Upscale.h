#pragma once

// upscale.txt (docs/UPSCALE.md): a sharper picture in the headset. No game or Windows code
// here, so it can be tested on its own (tests/upscale_selftest.cpp).
//
//   off                  nothing (the same as no file)
//   sharpen <0..1>       each eye's image sharpened as it is drawn into the headset
//                        (shaders/xr_blit_sharp.hlsl). Spatial only: no history, so it is
//                        right with alternating eyes. Without a number, 0.5.
//   fsr [sharpen <0..1>] the game's own FSR (on a Radeon RX 9000, FSR 4 from the driver):
//                        the mod watches the game's FidelityFX calls and logs which
//                        upscaler really runs ("fsr: the game's upscaler is ..."), how big,
//                        and how often; it changes nothing in them. The sharpening is the
//                        same as above, after the game's FSR.
//   fsr per_eye [sharpen <0..1>]
//                        and under native stereo (native_stereo.txt `on`, both eyes each tick)
//                        a second FSR context for the right eye, made by the game's own SDK
//                        DLL with the game's create description, so each eye keeps its own
//                        history (EyeRouter below; render/UpscaleGame.cpp). Read at start.
//   xess per_eye [sharpen <0..1>]
//   dlss per_eye [sharpen <0..1>]
//                        the same for the game's XeSS (a second XeSS context for the right eye)
//                        and DLSS (a second Streamline viewport, id 1, for the right eye):
//                        render/PerEyeUpscale.h, render/PerEyeUpscaleGame.cpp,
//                        docs/XESS-DLSS-RESEARCH.md. 🧪: not run on an Intel or NVIDIA card yet.
//                        `xess`/`dlss` without per_eye: the game's own, watched in the log only.
//
// The sharpening is AMD's RCAS (robust contrast-adaptive sharpening, FidelityFX FSR 1,
// MIT licence: see the notice in shaders/xr_blit_sharp.hlsl), written again from its
// published formula: each pixel is pushed away from its four neighbours, by at most what
// keeps it inside their range, so edges get crisper without halos and flat areas stay flat.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace tsv::upscale {

enum class Mode { Off, Sharpen, Fsr, Xess, Dlss };

inline const char* ModeName(Mode mode) {
    switch (mode) {
        case Mode::Sharpen: return "sharpen";
        case Mode::Fsr: return "fsr";
        case Mode::Xess: return "xess";
        case Mode::Dlss: return "dlss";
        default: return "off";
    }
}

// The upscaler's name for the log ("FSR", "XeSS", "DLSS"), or "" for off and sharpen.
inline const char* UpscalerOf(Mode mode) {
    switch (mode) {
        case Mode::Fsr: return "FSR";
        case Mode::Xess: return "XeSS";
        case Mode::Dlss: return "DLSS";
        default: return "";
    }
}

// Whether the game's settings run `mode`'s upscaler: as the upscaler (UpscaleMethod 1 DLSS, 2 FSR,
// 3 XeSS), or as the AA with no upscaler (AA 4 DLAA, 5 FSR native AA, 6 XeAA).
inline bool GameRuns(Mode mode, unsigned aa, unsigned method) {
    switch (mode) {
        case Mode::Fsr: return method == 2 || (method == 0 && aa == 5);
        case Mode::Xess: return method == 3 || (method == 0 && aa == 6);
        case Mode::Dlss: return method == 1 || (method == 0 && aa == 4);
        default: return false;
    }
}

inline constexpr float kDefaultSharpen = 0.5f;

struct Settings {
    Mode mode = Mode::Off;
    float sharpen = 0.0f;  // 0..1; 0 draws the plain blit
    bool understood = true;  // false: the text was not understood, so it is off
    bool perEye = false;     // `fsr|xess|dlss per_eye`: the right eye's own history (context or viewport)
    // `fsr ... game_sharpen <0..1>`: the sharpening FSR itself applies in each eye's dispatch
    // under native stereo (the game asks 0.60; RCAS inside FSR, before the mod's own `sharpen`).
    // Below 0: the game's own (no word). 0: FSR's sharpening off. Live.
    float gameSharpen = -1.0f;
};

// The sharpening FSR is asked for, given the game's and upscale.txt's `game_sharpen`.
struct FsrSharpen {
    bool on = false;
    float amount = 0.0f;
};
inline FsrSharpen ChooseFsrSharpen(bool gameOn, float gameAmount, float word) {
    if (!(word >= 0.0f)) return {gameOn, gameAmount};
    const float amount = std::clamp(word, 0.0f, 1.0f);
    return {amount > 0.0f, amount};
}

// The file's text. Words in any case; `#` starts a comment; numbers are clamped to 0..1.
inline Settings Parse(const std::string& text) {
    std::string clean;
    bool comment = false;
    for (const char c : text) {
        if (c == '#') comment = true;
        if (c == '\n' || c == '\r') comment = false;
        if (!comment) clean += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    std::istringstream in(clean);
    std::string word;
    Settings s;
    if (!(in >> word) || word == "off") {
        return s;
    }
    // A number after `sharpen`, or its default. Anything else after it is not understood.
    const auto readSharpen = [&](Settings* out) {
        out->sharpen = kDefaultSharpen;
        std::string next;
        if (!(in >> next)) return true;
        char* end = nullptr;
        const float value = std::strtof(next.c_str(), &end);
        if (end == next.c_str() || *end != 0 || !std::isfinite(value)) return false;
        out->sharpen = std::clamp(value, 0.0f, 1.0f);
        std::string extra;
        return !(in >> extra);
    };
    if (word == "sharpen") {
        s.mode = Mode::Sharpen;
        if (!readSharpen(&s)) return Settings{Mode::Off, 0.0f, false};
        return s;
    }
    if (word == "fsr" || word == "xess" || word == "dlss") {
        s.mode = word == "fsr" ? Mode::Fsr : word == "xess" ? Mode::Xess : Mode::Dlss;
        // Then, each at most once and in this order: `per_eye`, `sharpen [<0..1>]`,
        // `game_sharpen <0..1 | game>`.
        std::vector<std::string> words;
        for (std::string w; in >> w;) words.push_back(w);
        const auto number = [](const std::string& w, float* out) {
            char* end = nullptr;
            const float value = std::strtof(w.c_str(), &end);
            if (end == w.c_str() || *end != 0 || !std::isfinite(value)) return false;
            *out = std::clamp(value, 0.0f, 1.0f);
            return true;
        };
        int stage = 0;  // the next word may only come after the last one's place
        for (size_t i = 0; i < words.size(); ++i) {
            const std::string& w = words[i];
            const int place = (w == "per_eye" || w == "per-eye") ? 1
                              : w == "sharpen"                   ? 2
                              : (w == "game_sharpen" || w == "game-sharpen") ? 3
                                                                             : 0;
            if (place == 0 || place <= stage) return Settings{Mode::Off, 0.0f, false};
            if (place == 3 && s.mode != Mode::Fsr) return Settings{Mode::Off, 0.0f, false};  // FSR's own only
            stage = place;
            if (place == 1) {
                s.perEye = true;
            } else if (place == 2) {
                s.sharpen = kDefaultSharpen;
                float value = 0.0f;
                if (i + 1 < words.size() && number(words[i + 1], &value)) {
                    s.sharpen = value;
                    ++i;
                }
            } else {
                float value = 0.0f;
                if (i + 1 < words.size() && words[i + 1] == "game") {
                    s.gameSharpen = -1.0f;
                    ++i;
                } else if (i + 1 < words.size() && number(words[i + 1], &value)) {
                    s.gameSharpen = value;
                    ++i;
                } else {
                    return Settings{Mode::Off, 0.0f, false};
                }
            }
        }
        return s;
    }
    return Settings{Mode::Off, 0.0f, false};
}

// --- RCAS -----------------------------------------------------------------------------------

// How far the lobe may go (FSR 1's FSR_RCAS_LIMIT): 0.25 - 1/16.
inline constexpr float kRcasLimit = 0.25f - 1.0f / 16.0f;
inline constexpr float kRcasEpsilon = 1.0f / 65536.0f;  // keeps 0/0 out of black and white

struct Rgb {
    float r = 0.0f, g = 0.0f, b = 0.0f;
};

// One pixel `e` with its neighbours above (b), left (d), right (f) and below (h), all 0..1.
// The same arithmetic as the shader's PSMain, for the tests.
inline Rgb Rcas(const Rgb& b, const Rgb& d, const Rgb& e, const Rgb& f, const Rgb& h,
                float strength) {
    const auto lobeOf = [](float b1, float d1, float e1, float f1, float h1) {
        const float mn4 = std::min(std::min(b1, d1), std::min(f1, h1));
        const float mx4 = std::max(std::max(b1, d1), std::max(f1, h1));
        const float hitMin = std::min(mn4, e1) / (4.0f * mx4 + kRcasEpsilon);
        const float hitMax = (1.0f - std::max(mx4, e1)) / (4.0f * mn4 - 4.0f - kRcasEpsilon);
        return std::max(-hitMin, hitMax);
    };
    const float lobe3 = std::max(lobeOf(b.r, d.r, e.r, f.r, h.r),
                                 std::max(lobeOf(b.g, d.g, e.g, f.g, h.g),
                                          lobeOf(b.b, d.b, e.b, f.b, h.b)));
    const float lobe = std::max(-kRcasLimit, std::min(lobe3, 0.0f)) * std::clamp(strength, 0.0f, 1.0f);
    const float rcp = 1.0f / (4.0f * lobe + 1.0f);
    const auto mix = [&](float b1, float d1, float e1, float f1, float h1) {
        return std::clamp((lobe * (b1 + d1 + f1 + h1) + e1) * rcp, 0.0f, 1.0f);
    };
    return {mix(b.r, d.r, e.r, f.r, h.r), mix(b.g, d.g, e.g, f.g, h.g), mix(b.b, d.b, e.b, f.b, h.b)};
}

// The blit's b2 constants for xr_blit_sharp (16 values, as the root signature has them):
// [0] the strength, [1] and [2] one texel of the source in uv. The rest are 0.
struct SharpConstants {
    float values[16] = {};
};

inline SharpConstants Constants(float strength, unsigned width, unsigned height) {
    SharpConstants c;
    c.values[0] = std::clamp(strength, 0.0f, 1.0f);
    c.values[1] = width ? 1.0f / static_cast<float>(width) : 0.0f;
    c.values[2] = height ? 1.0f / static_cast<float>(height) : 0.0f;
    return c;
}

// --- The game's settings, for the log ---------------------------------------------------------

// The game's AA value (registry `AA`) as its menu names it.
inline const char* GameAaName(unsigned aa) {
    static const char* const names[] = {"Off", "SMAA", "SMAA T2x", "TAA", "DLAA", "FSR native AA", "XeAA"};
    return aa < 7 ? names[aa] : "?";
}
inline const char* GameUpscalerName(unsigned method) {
    static const char* const names[] = {"Off", "DLSS", "FSR", "XeSS"};
    return method < 4 ? names[method] : "?";
}

// Whether the game's picture is temporal: an upscaler, or an AA that blends frames.
inline bool GameTemporal(unsigned aa, unsigned method) {
    return method != 0 || aa >= 2;
}

// What the log says about the game's settings with alternating eyes (`pairs`: stereo_on.txt)
// and native stereo (`native`: both eyes from one middle image). Empty when all is well.
// `perEye`: upscale.txt `fsr per_eye` (each eye its own FSR context under native stereo).
inline const char* Advice(unsigned aa, unsigned method, bool pairs, bool native, Mode mode,
                          bool perEye = false) {
    const bool temporal = GameTemporal(aa, method);
    const bool fsr = method == 2 || (method == 0 && aa == 5);
    const bool runs = GameRuns(mode, aa, method);
    if (perEye && mode == Mode::Fsr && fsr && !native) {
        return "upscale.txt says fsr per_eye, but native stereo is not on: one FSR context, as "
               "the game made it (per_eye works only with native_stereo.txt `on`)";
    }
    if (perEye && mode == Mode::Fsr && fsr && native) {
        return "FSR per eye: the right eye gets a second FSR context with its own history (look "
               "for `fsr per eye: the right eye's context made`); not headset-tested yet";
    }
    if (perEye && mode == Mode::Xess && runs) {
        return native ? "XeSS per eye (test): the right eye gets a second XeSS context with its own history "
                        "(look for `xess per eye: the right eye's context made`)"
                      : "upscale.txt says xess per_eye, but native stereo is not on: one XeSS context, as "
                        "the game made it";
    }
    if (perEye && mode == Mode::Dlss && runs) {
        return native ? "DLSS per eye (test): the right eye gets Streamline viewport 1 with its own history "
                        "(look for `dlss per eye: viewport 1 options set`)"
                      : "upscale.txt says dlss per_eye, but native stereo is not on: one DLSS viewport, as "
                        "the game made it";
    }
    if (mode == Mode::Fsr && !fsr) {
        return "upscale.txt says fsr, but the game does not use FSR: set FSR native AA, or "
               "the upscaler FSR, in the game's graphics (the launcher's Graphics page)";
    }
    if (mode == Mode::Xess && !runs) {
        return "upscale.txt says xess, but the game does not use XeSS: set XeAA, or the upscaler XeSS, in "
               "the game's graphics (the launcher's VR upscaling)";
    }
    if (mode == Mode::Dlss && !runs) {
        return "upscale.txt says dlss, but the game does not use DLSS: set DLAA, or the upscaler DLSS, in "
               "the game's graphics (the launcher's VR upscaling; NVIDIA RTX only)";
    }
    if (temporal && pairs && !native) {
        return "the game's picture is temporal while the eyes alternate (stereo_on.txt): its one "
               "history mixes the two eyes, which softens and ghosts near edges. SMAA has no "
               "history; FSR is right in mono (docs/UPSCALE.md)";
    }
    if (temporal && native) {
        // Bout 244 (2026-12-09): FSR native AA under native stereo doubled the picture. The
        // game keeps one history for both eyes (docs/NATIVE-STEREO.md B6), and each render
        // blends in the last one, the other eye's.
        return "WARNING: the game's picture is temporal under native stereo: the game keeps one "
               "history for both eyes, so each eye blends in the other eye's last image (soft, "
               "doubled near edges). SMAA has no history: the launcher writes it with native "
               "stereo (docs/UPSCALE.md)";
    }
    return "";
}

// The game's temporal upscaler or AA by name, or nullptr for SMAA / off.
inline const char* GameTemporalName(unsigned aa, unsigned method) {
    switch (method) {
        case 1: return "DLSS";
        case 2: return "FSR (the driver makes it FSR 4 on a Radeon RX 9000)";
        case 3: return "XeSS";
        default: break;
    }
    switch (aa) {
        case 2: return "SMAA T2x";
        case 3: return "TAA";
        case 4: return "DLAA";
        case 5: return "FSR native AA (the driver makes it FSR 4 on a Radeon RX 9000)";
        case 6: return "XeAA";
        default: return nullptr;
    }
}

// The start's line: which anti-aliasing is in effect and why (the launcher's rule,
// LauncherCore.h ChooseVrAa: SMAA in stereo, native or alternating, as the game keeps one
// history for both eyes). `native`: native stereo `on` runs; `pairs`: stereo_on.txt.
// `perEye`: upscale.txt `fsr per_eye` (each eye its own FSR context under native stereo).
// `mode`: which upscaler `perEye` is for (upscale.txt's first word).
inline std::string ModeLine(unsigned aa, unsigned method, bool native, bool pairs, bool perEye = false,
                            Mode mode = Mode::Fsr) {
    const char* temporal = GameTemporalName(aa, method);
    const bool fsr = method == 2 || (method == 0 && aa == 5);
    if (native && perEye && mode == Mode::Fsr && fsr) {
        return std::string(temporal) +
               " with native stereo, each eye its own FSR context (upscale.txt fsr per_eye; native stereo's default)";
    }
    if (native && perEye && mode == Mode::Xess && GameRuns(mode, aa, method)) {
        return std::string(temporal) + " with native stereo, each eye its own XeSS context (upscale.txt xess per_eye; test)";
    }
    if (native && perEye && mode == Mode::Dlss && GameRuns(mode, aa, method)) {
        return std::string(temporal) +
               " with native stereo, each eye its own DLSS history: Streamline viewport 1 for the right eye "
               "(upscale.txt dlss per_eye; test)";
    }
    if (native) {
        if (temporal) return std::string(temporal) + " with native stereo on (see the warning below)";
        return std::string(GameAaName(aa)) +
               " because native stereo is on (the game keeps one history for both eyes)";
    }
    if (pairs) {
        if (!temporal) return std::string(GameAaName(aa)) + " because the eyes alternate";
        return std::string(temporal) + " while the eyes alternate (see the warning below)";
    }
    return std::string(temporal ? temporal : GameAaName(aa)) + " in mono";
}

// The warning when native stereo falls back to alternating eyes while the game's picture is
// temporal. The game's AA cannot be changed while it runs: only a warning.
inline const char* FallbackWarning(unsigned aa, unsigned method) {
    return GameTemporal(aa, method)
               ? "WARNING: native stereo fell back to alternating eyes (AER) while the game's AA "
                 "or upscaler is temporal: its one history now mixes the two eyes (soft, ghosts "
                 "near edges). It cannot be changed while the game runs; if it falls back again, "
                 "take native stereo off and the launcher writes SMAA"
               : "";
}

// --- FSR per eye under native stereo (upscale.txt `fsr per_eye`, docs/UPSCALE.md) ----------
//
// The game makes one FSR context; the mod makes a second (the twin) with the same create
// description through the same SDK DLL, so AMD's driver makes both FSR 4. Each tick of native
// stereo renders the left eye (the first render) and then the right (the second render); each
// render dispatches FSR once. The left eye's dispatches go to the game's context, the right
// eye's to the twin, so each context's history is one eye's.
//
// Which eye a dispatch is: the dispatch may run on a job thread after the render that made it,
// so the mod does not ask "is the second render running now". The second render waits for all
// of the first render's jobs before it starts (docs/NATIVE-STEREO.md B5, step 1), so every left
// dispatch of a tick comes before the right eye's second render starts. Native stereo counts the
// right-eye renders it starts (`rightRenders`); the first dispatch after that count moved is the
// right eye's (it takes that count), and every other one is a left eye's.
//
// Reset (a fresh history for that eye): the game's own reset (a camera cut), the eye's first
// dispatch after routing (re)starts, more than kStaleMs since the eye's last dispatch, or the
// eye's last temporal update without its own previous camera (native stereo's bank, so its
// motion vectors pointed at the other eye's last image).
//
// Frame time: the second render runs with the game's clock frozen (1e-4 s), so the right eye's
// dispatch says ~0.1 ms. Under 1 ms (or not a number) the mod gives the time since that eye's
// last dispatch (1..100 ms; 11.1 ms for its first).

inline constexpr uint64_t kStaleMs = 250;
inline constexpr float kFirstFrameMs = 11.1f;

struct RouteIn {
    bool twin = false;         // the twin context was made
    bool pairs = false;        // native stereo renders both eyes each tick (not paused, not AER)
    uint64_t rightRenders = 0; // right-eye second renders started so far
    bool ownPrev[2] = {true, true};  // each eye's last temporal update had its own previous camera
    bool gameReset = false;
    float gameFrameMs = 0.0f;
    uint64_t nowMs = 0;
    // ns-pairs-drop: the newest right render's camera cut is native stereo's own (history_cut=,
    // the game had none). It is there for the passes both eyes share; the twin's history is the
    // right eye's alone, so its dispatch does not start over for it.
    bool rightOwnCut = false;
};

struct Route {
    int eye = 0;            // 0: the left eye, the game's context; 1: the right eye, the twin
    bool routed = false;    // per eye at all (else the game's call as it was)
    bool reset = false;     // the dispatch's reset as sent
    bool resetByMod = false;  // the mod set reset (the game's was false)
    float frameMs = 0.0f;   // the dispatch's frame time as sent
    bool frameByMod = false;
    bool sameEyeTwice = false;  // the last routed dispatch was the same eye (out of step for 1)
    bool cutKept = false;   // ns-pairs-drop: the game's reset was native stereo's own cut: not sent
};

struct EyeRouter {
    uint64_t rightTaken = 0;
    uint64_t lastMs[2] = {0, 0};
    bool fresh[2] = {true, true};
    bool routing = false;
    int lastEye = -1;
    bool resetGameNext = false;  // the first unrouted dispatch after routing: the game's context
                                 // holds only the left eye's history

    Route Next(const RouteIn& in) {
        Route r;
        r.frameMs = in.gameFrameMs;
        r.reset = in.gameReset;
        if (!in.twin || !in.pairs) {
            if (routing) {
                routing = false;
                resetGameNext = in.twin;
                fresh[0] = fresh[1] = true;
                lastEye = -1;
            }
            rightTaken = in.rightRenders;  // a right render that started before the pause is not claimed later
            if (resetGameNext) {
                resetGameNext = false;
                r.resetByMod = !r.reset;
                r.reset = true;
            }
            return r;
        }
        if (!routing) {
            routing = true;
            resetGameNext = false;
            fresh[0] = fresh[1] = true;
            lastEye = -1;
        }
        r.routed = true;
        if (in.rightRenders > rightTaken) {
            r.eye = 1;
            rightTaken = in.rightRenders;
        }
        const int e = r.eye;
        r.sameEyeTwice = lastEye == e;
        lastEye = e;
        const bool stale = lastMs[e] != 0 && in.nowMs - lastMs[e] > kStaleMs;
        // ns-pairs-drop: the right eye's reset from native stereo's own cut is not the game's.
        const bool gameReset = in.gameReset && !(e == 1 && in.rightOwnCut);
        r.cutKept = in.gameReset && !gameReset;
        const bool reset = gameReset || fresh[e] || stale || !in.ownPrev[e];
        r.resetByMod = reset && !in.gameReset;
        r.reset = reset;
        const bool frameOk = std::isfinite(in.gameFrameMs) && in.gameFrameMs >= 1.0f && in.gameFrameMs <= 1000.0f;
        if (!frameOk) {
            r.frameByMod = true;
            r.frameMs = lastMs[e] != 0 && !stale
                            ? std::clamp(static_cast<float>(in.nowMs - lastMs[e]), 1.0f, 100.0f)
                            : kFirstFrameMs;
        }
        fresh[e] = false;
        lastMs[e] = in.nowMs;
        return r;
    }
};

// FSR per eye: what each eye's dispatch was given (docs/UPSCALE.md "Masks per eye"). The game
// fills the dispatch from its own per-render block (static RE 0x1404696D0: colour +0x80, depth
// +0xA0, motion vectors +0xB0, reactive +0xD0, transparency and composition +0xE0, exposure +0xC0
// unless +0x40, pre-exposure a constant, flags 0) and never calls AMD's reactive-mask generation
// (no 0x10006 in the code). The router sends that description on unchanged except reset and frame
// time, so each eye's context reads the masks the game bound for that render. The same texture
// for both eyes is expected (the game reuses its targets; each render rewrites them before its
// own dispatch, in GPU order on one queue). A mask that is null, or that only one eye gets, is
// what this tally shows in its 10 s line.
struct DispatchInputs {
    const void* color = nullptr;
    const void* depth = nullptr;
    const void* motion = nullptr;
    const void* exposure = nullptr;
    const void* reactive = nullptr;
    const void* composition = nullptr;  // transparency and composition
    uint32_t flags = 0;
    float preExposure = 0.0f;
    float mvScaleX = 0.0f, mvScaleY = 0.0f;
    bool sharpenOn = false;      // FSR's own sharpening as sent (after game_sharpen)
    float sharpness = 0.0f;
    bool sharpenByMod = false;   // upscale.txt game_sharpen changed the game's
};

inline constexpr uint64_t kMaskLineMs = 10000;

struct MaskTally {
    struct Eye {
        int dispatches = 0;
        int reactive = 0, composition = 0, exposure = 0;  // dispatches with the mask bound
        int reactiveShared = 0, compositionShared = 0;    // the same texture as the other eye's last
        int colorShared = 0, motionShared = 0;
        int reactiveMoved = 0;  // a different reactive texture than this eye's last
        int mvScaleOdd = 0;     // motion-vector scale not minus the render size (the game's own)
        DispatchInputs last{};
        bool haveLast = false;
    } eye[2];

    void Note(int e, const DispatchInputs& in, uint32_t renderW, uint32_t renderH) {
        if (e < 0 || e > 1) return;
        Eye& m = eye[e];
        const Eye& o = eye[1 - e];
        ++m.dispatches;
        if (in.reactive) ++m.reactive;
        if (in.composition) ++m.composition;
        if (in.exposure) ++m.exposure;
        if (o.haveLast) {
            if (in.reactive && in.reactive == o.last.reactive) ++m.reactiveShared;
            if (in.composition && in.composition == o.last.composition) ++m.compositionShared;
            if (in.color && in.color == o.last.color) ++m.colorShared;
            if (in.motion && in.motion == o.last.motion) ++m.motionShared;
        }
        if (m.haveLast && in.reactive != m.last.reactive) ++m.reactiveMoved;
        if (std::fabs(in.mvScaleX + static_cast<float>(renderW)) > 0.5f ||
            std::fabs(in.mvScaleY + static_cast<float>(renderH)) > 0.5f) {
            ++m.mvScaleOdd;
        }
        m.last = in;
        m.haveLast = true;
    }

    // Each routed eye got the reactive and the transparency-and-composition masks every dispatch.
    bool BothMasked() const {
        for (const Eye& m : eye) {
            if (m.dispatches == 0 || m.reactive != m.dispatches || m.composition != m.dispatches) return false;
        }
        return true;
    }

    // A mask one eye has and the other lacks (the right eye fed differently from the left).
    bool Lopsided() const {
        if (eye[0].dispatches == 0 || eye[1].dispatches == 0) return false;
        const auto has = [](const Eye& m, int n) { return n == m.dispatches ? 2 : (n == 0 ? 0 : 1); };
        return has(eye[0], eye[0].reactive) != has(eye[1], eye[1].reactive) ||
               has(eye[0], eye[0].composition) != has(eye[1], eye[1].composition);
    }

    std::string Line() const {
        char text[1100];
        const auto part = [](const Eye& m, char* out, size_t size) {
            snprintf(out, size,
                     "%d dispatches: reactive %d (%p), transparency+composition %d (%p), exposure %d; the same "
                     "texture as the other eye's: reactive %d, t&c %d, colour %d, motion vectors %d; reactive "
                     "texture changed %d; flags 0x%X, pre-exposure %.2f, mv scale (%.0f, %.0f), %d not minus "
                     "the render size; FSR's sharpening %s %.2f (%s)",
                     m.dispatches, m.reactive, m.last.reactive, m.composition, m.last.composition, m.exposure,
                     m.reactiveShared, m.compositionShared, m.colorShared, m.motionShared, m.reactiveMoved,
                     m.last.flags, m.last.preExposure, m.last.mvScaleX, m.last.mvScaleY, m.mvScaleOdd,
                     m.last.sharpenOn ? "on" : "off", m.last.sharpness,
                     m.last.sharpenByMod ? "upscale.txt game_sharpen" : "the game's");
        };
        char left[480], right[480];
        part(eye[0], left, sizeof(left));
        part(eye[1], right, sizeof(right));
        const char* verdict =
            eye[0].dispatches == 0 || eye[1].dispatches == 0 ? "not both eyes in this window"
            : BothMasked() ? "BOTH EYES got the game's reactive and t&c masks each dispatch (one texture each, "
                             "rewritten by each eye's render before its own dispatch)"
            : Lopsided()   ? "THE EYES DIFFER: a mask one eye gets and the other does not"
                           : "the game bound no reactive or t&c mask on some dispatches (alike in both eyes)";
        snprintf(text, sizeof(text), "upscale: fsr per eye: masks 10 s: left %s | right %s | %s", left, right,
                 verdict);
        return text;
    }
};

}  // namespace tsv::upscale
