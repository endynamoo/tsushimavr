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
//   fsr1                 each eye's image upscaled into the headset by AMD FSR 1's EASU
//                        (edge-adaptive spatial upsampling, MIT: shaders/xr_blit_easu.hlsl)
//                        in place of the bilinear stretch. Spatial only, no history: right
//                        with alternating eyes. One pass, no RCAS after it (docs/HEADSET-RESOLUTION.md).
//
// `nis` (NVIDIA Image Scaling, MIT) and `osr` are known words that are not built: the log
// says so and the picture is the plain blit. "ANR" (the owner's name for what the Cyberpunk
// VR port ships) is Apex Neural Rendering, frame generation with no licence: not usable.
//
// The sharpening is AMD's RCAS (robust contrast-adaptive sharpening, FidelityFX FSR 1,
// MIT licence: see the notice in shaders/xr_blit_sharp.hlsl), written again from its
// published formula: each pixel is pushed away from its four neighbours, by at most what
// keeps it inside their range, so edges get crisper without halos and flat areas stay flat.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string>

namespace tsv::upscale {

enum class Mode { Off, Sharpen, Fsr, Fsr1 };

inline const char* ModeName(Mode mode) {
    switch (mode) {
        case Mode::Sharpen: return "sharpen";
        case Mode::Fsr: return "fsr";
        case Mode::Fsr1: return "fsr1";
        default: return "off";
    }
}

inline constexpr float kDefaultSharpen = 0.5f;

struct Settings {
    Mode mode = Mode::Off;
    float sharpen = 0.0f;  // 0..1; 0 draws the plain blit
    bool understood = true;  // false: the text was not understood, so it is off
};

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
    if (word == "fsr") {
        s.mode = Mode::Fsr;
        std::string next;
        if (!(in >> next)) return s;
        if (next != "sharpen" || !readSharpen(&s)) return Settings{Mode::Off, 0.0f, false};
        return s;
    }
    if (word == "fsr1") {
        s.mode = Mode::Fsr1;
        std::string extra;
        if (in >> extra) return Settings{Mode::Off, 0.0f, false};
        return s;
    }
    return Settings{Mode::Off, 0.0f, false};
}

// Known words for upscalers that are not built (NotBuilt names them in the log).
inline const char* NotBuilt(const std::string& text) {
    std::string word;
    std::istringstream in(text);
    in >> word;
    for (char& c : word) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (word == "nis") return "nis (NVIDIA Image Scaling) is not built yet: MIT and usable, see docs/HEADSET-RESOLUTION.md";
    if (word == "osr") return "osr is the Cyberpunk VR port's other-eye reconstruction, not an upscaler: not built";
    if (word == "anr") return "anr (Apex Neural Rendering) is frame generation with no licence: it cannot be shipped";
    return nullptr;
}

// --- EASU (FSR 1's upscaler) ------------------------------------------------------------------

// The four constant vectors of FSR 1's FsrEasuCon (ffx_fsr1.h, MIT), for the blit's b2: the
// game's image (inW x inH, all of it) drawn into an eye's image of outW x outH. Floats, sent
// as floats (AMD's code sends their bits; the same values).
struct EasuConstants {
    float values[16] = {};
};

inline EasuConstants Easu(unsigned inW, unsigned inH, unsigned outW, unsigned outH) {
    EasuConstants c;
    if (!inW || !inH || !outW || !outH) return c;
    const float iw = static_cast<float>(inW), ih = static_cast<float>(inH);
    const float ow = static_cast<float>(outW), oh = static_cast<float>(outH);
    float* v = c.values;
    v[0] = iw / ow;                // con0: output pixel to input pixel
    v[1] = ih / oh;
    v[2] = 0.5f * iw / ow - 0.5f;
    v[3] = 0.5f * ih / oh - 0.5f;
    v[4] = 1.0f / iw;              // con1: input pixel to uv, and the first gather's offset
    v[5] = 1.0f / ih;
    v[6] = 1.0f / iw;
    v[7] = -1.0f / ih;
    v[8] = -1.0f / iw;             // con2: the second and third gathers, from the first
    v[9] = 2.0f / ih;
    v[10] = 1.0f / iw;
    v[11] = 2.0f / ih;
    v[12] = 0.0f;                  // con3: the fourth
    v[13] = 4.0f / ih;
    return c;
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
inline const char* Advice(unsigned aa, unsigned method, bool pairs, bool native, Mode mode) {
    const bool temporal = GameTemporal(aa, method);
    const bool fsr = method == 2 || (method == 0 && aa == 5);
    if (mode == Mode::Fsr && !fsr) {
        return "upscale.txt says fsr, but the game does not use FSR: set FSR native AA, or "
               "the upscaler FSR, in the game's graphics (the launcher's Graphics page)";
    }
    if (temporal && pairs && !native) {
        return "the game's picture is temporal while the eyes alternate (stereo_on.txt): its one "
               "history mixes the two eyes, which softens and ghosts near edges. SMAA has no "
               "history; FSR is right in mono or native stereo (docs/UPSCALE.md)";
    }
    return "";
}

}  // namespace tsv::upscale
