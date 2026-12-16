// Offline checks for upscale.txt (render/Upscale.h, render/FfxApi.h, shaders/xr_blit_sharp.hlsl,
// docs/UPSCALE.md): the file's words, RCAS on the CPU, the game's settings advice, the FidelityFX
// layouts, frame generation held in passthrough in VR (render/FrameGenPolicy.h), and the sharpened blit drawn on the software device (DXIL and DXBC) against the CPU.
//
//   build\bin\upscale_selftest.exe

#include <d3d12.h>
#include <dxgi1_4.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

#include "render/FfxApi.h"
#include "render/FrameGenPolicy.h"
#include "render/ShaderSet.h"
#include "render/Upscale.h"

using namespace tsv::upscale;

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

bool Near(float a, float b, float within = 1e-4f) { return std::fabs(a - b) <= within; }

void TestParse() {
    Check("parse: empty is off", Parse("").mode == Mode::Off && Parse("").understood);
    Check("parse: off", Parse("off\n").mode == Mode::Off);
    const Settings s = Parse("sharpen 0.7\n");
    Check("parse: sharpen 0.7", s.mode == Mode::Sharpen && Near(s.sharpen, 0.7f));
    Check("parse: sharpen alone is 0.5", Near(Parse("sharpen").sharpen, kDefaultSharpen));
    Check("parse: clamped", Near(Parse("sharpen 3").sharpen, 1.0f) && Near(Parse("sharpen -1").sharpen, 0.0f));
    Check("parse: any case, comments", Near(Parse("# mine\nSHARPEN 0.25 # light\n").sharpen, 0.25f));
    const Settings f = Parse("fsr");
    Check("parse: fsr alone has no sharpening", f.mode == Mode::Fsr && f.sharpen == 0.0f && f.understood);
    const Settings fs = Parse("fsr sharpen 0.3\n");
    Check("parse: fsr sharpen 0.3", fs.mode == Mode::Fsr && Near(fs.sharpen, 0.3f));
    Check("parse: fsr sharpen alone", Near(Parse("fsr sharpen").sharpen, kDefaultSharpen));
    const Settings pe = Parse("fsr per_eye sharpen 0.3\n");
    Check("parse: fsr per_eye sharpen 0.3", pe.mode == Mode::Fsr && pe.perEye && Near(pe.sharpen, 0.3f) && pe.understood);
    Check("parse: fsr per_eye alone", Parse("FSR PER_EYE").perEye && Parse("fsr per_eye").sharpen == 0.0f &&
                                          Parse("fsr per-eye").perEye);
    Check("parse: per eye only when asked", !Parse("fsr").perEye && !Parse("fsr sharpen 0.3").perEye &&
                                                !Parse("sharpen 0.5").perEye);
    for (const char* bad : {"sharp 1", "sharpen x", "sharpen 0.5 more", "fsr blur", "dlss blur", "sharpen nan",
                            "per_eye", "sharpen per_eye", "fsr per_eye blur", "fsr sharpen 0.3 per_eye",
                            "fsr per_eye per_eye"}) {
        const Settings b = Parse(bad);
        char label[64];
        std::snprintf(label, sizeof(label), "parse: '%s' is not understood, off", bad);
        Check(label, b.mode == Mode::Off && !b.understood && b.sharpen == 0.0f);
    }
}

void TestRcas() {
    const Rgb grey{0.5f, 0.5f, 0.5f};
    const Rgb flat = Rcas(grey, grey, grey, grey, grey, 1.0f);
    Check("rcas: a flat area stays flat", Near(flat.r, 0.5f) && Near(flat.g, 0.5f) && Near(flat.b, 0.5f));
    const Rgb black{}, white{1, 1, 1};
    const Rgb b = Rcas(black, black, black, black, black, 1.0f);
    const Rgb w = Rcas(white, white, white, white, white, 1.0f);
    Check("rcas: black and white stay (no 0/0)", Near(b.r, 0.0f) && Near(w.r, 1.0f) && std::isfinite(b.g) &&
                                                     std::isfinite(w.g));
    // A soft edge: a lighter pixel next to darker ones gets lighter, never past the range.
    const Rgb dark{0.3f, 0.3f, 0.3f}, mid{0.5f, 0.5f, 0.5f}, light{0.7f, 0.7f, 0.7f};
    const Rgb up = Rcas(mid, dark, light, light, mid, 1.0f);
    Check("rcas: a pixel brighter than its neighbours gets brighter", up.r > 0.7f && up.r <= 1.0f);
    const Rgb half = Rcas(mid, dark, light, light, mid, 0.5f);
    Check("rcas: half the strength is between", half.r > 0.7f && half.r < up.r);
    const Rgb none = Rcas(mid, dark, light, light, mid, 0.0f);
    Check("rcas: strength 0 is the pixel", Near(none.r, 0.7f));
    // A lone bright pixel: pushed up to exactly the top of the range, not past it (worked by
    // hand: hitMax = (1 - 0.7) / (4 * 0.3 - 4), the pixel (lobe * 1.2 + 0.7) / (4 * lobe + 1) = 1).
    const Rgb spike = Rcas(dark, dark, light, dark, dark, 1.0f);
    Check("rcas: a lone bright pixel goes to the top of the range, no further", Near(spike.r, 1.0f, 1e-3f));
    const SharpConstants c = Constants(0.6f, 2560, 1440);
    Check("constants: strength and texel", Near(c.values[0], 0.6f) && Near(c.values[1], 1.0f / 2560.0f, 1e-9f) &&
                                               Near(c.values[2], 1.0f / 1440.0f, 1e-9f) && c.values[3] == 0.0f);
    Check("constants: clamped, and no size is 0", Constants(4.0f, 0, 0).values[0] == 1.0f &&
                                                      Constants(4.0f, 0, 0).values[1] == 0.0f);
}

void TestAdvice() {
    Check("advice: SMAA with pairs is fine", Advice(1, 0, true, false, Mode::Sharpen)[0] == 0);
    Check("advice: FSR native AA with pairs warns", Advice(5, 0, true, false, Mode::Off)[0] != 0);
    Check("advice: FSR native AA in mono is fine", Advice(5, 0, false, false, Mode::Fsr)[0] == 0);
    Check("advice: FSR under native stereo warns (one history for both eyes, bout 244)",
          std::strstr(Advice(5, 0, true, true, Mode::Fsr), "WARNING") != nullptr &&
              std::strstr(Advice(5, 0, false, true, Mode::Off), "both eyes") != nullptr);
    Check("advice: SMAA under native stereo is fine", Advice(1, 0, false, true, Mode::Off)[0] == 0);
    Check("advice: fsr asked with SMAA says so",
          std::strstr(Advice(1, 0, false, false, Mode::Fsr), "does not use FSR") != nullptr);
    Check("advice: the upscaler FSR is FSR", Advice(1, 2, false, false, Mode::Fsr)[0] == 0);
    Check("advice: names", std::strcmp(GameAaName(5), "FSR native AA") == 0 &&
                               std::strcmp(GameUpscalerName(2), "FSR") == 0 &&
                               std::strcmp(GameAaName(9), "?") == 0);
    Check("advice: temporal", !GameTemporal(1, 0) && !GameTemporal(0, 0) && GameTemporal(5, 0) &&
                                  GameTemporal(3, 0) && GameTemporal(1, 2));
}

// The start's line and the fall-back warning (the launcher's VR anti-aliasing rule).
void TestModeLine() {
    const auto has = [](const std::string& line, const char* word) { return line.find(word) != std::string::npos; };
    Check("mode: FSR with native stereo points at the warning", has(ModeLine(5, 2, true, false), "FSR 4") &&
                                                                    has(ModeLine(5, 2, true, true), "see the warning"));
    Check("mode: DLSS, DLAA, XeSS with native stereo point at the warning",
          has(ModeLine(4, 1, true, false), "DLSS with native stereo") &&
              has(ModeLine(4, 0, true, false), "DLAA with native stereo") &&
              has(ModeLine(6, 3, true, false), "XeSS with native stereo"));
    Check("mode: SMAA because the eyes alternate", ModeLine(1, 0, false, true) == "SMAA because the eyes alternate");
    Check("mode: SMAA because native stereo is on", has(ModeLine(1, 0, true, false), "SMAA because native stereo is on"));
    Check("mode: temporal with alternating eyes points at the warning",
          has(ModeLine(5, 0, false, true), "while the eyes alternate"));
    Check("mode: mono", has(ModeLine(5, 2, false, false), "in mono"));
    Check("mode: FSR per eye under native stereo is not the warning",
          has(ModeLine(5, 0, true, true, true), "each eye its own FSR context") &&
              !has(ModeLine(5, 0, true, true, true), "warning") &&
              has(ModeLine(1, 2, true, false, true), "each eye its own FSR context") &&
              has(ModeLine(5, 0, true, false, true), "native stereo's default"));
    // Native stereo's default since 2026-12-14 (the launcher writes it): FSR per eye, sharpened lightly.
    const Settings def = Parse("fsr per_eye sharpen 0.3\n");
    Check("parse: native stereo's default", def.mode == Mode::Fsr && def.perEye && def.understood &&
                                                std::fabs(def.sharpen - 0.3f) < 1e-6f);
    Check("mode: per eye needs FSR and native stereo",
          has(ModeLine(1, 0, true, false, true), "SMAA because native stereo") &&
              has(ModeLine(4, 1, true, false, true), "see the warning") &&
              has(ModeLine(5, 0, false, true, true), "while the eyes alternate"));
    Check("mode: the fall-back warns only when temporal", FallbackWarning(5, 2)[0] != 0 &&
                                                              FallbackWarning(4, 1)[0] != 0 &&
                                                              FallbackWarning(1, 0)[0] == 0 &&
                                                              FallbackWarning(0, 0)[0] == 0);
    Check("mode: fsr1 is not a word any more (2026-12-09)", !Parse("fsr1").understood);
}

// FSR per eye: which context each dispatch goes to, and when its history starts again.
void TestRouter() {
    const auto in = [](uint64_t right, uint64_t now, float frameMs = 16.0f) {
        RouteIn r;
        r.twin = true;
        r.pairs = true;
        r.rightRenders = right;
        r.gameFrameMs = frameMs;
        r.nowMs = now;
        return r;
    };
    // Off: no twin, or not native pairs: the game's context, its call as it was.
    {
        EyeRouter r;
        RouteIn x = in(1, 100);
        x.twin = false;
        const Route a = r.Next(x);
        Check("router: no twin, not routed", !a.routed && a.eye == 0 && !a.reset && a.frameMs == 16.0f);
        x = in(2, 116);
        x.pairs = false;
        const Route b = r.Next(x);
        Check("router: not native pairs, not routed", !b.routed && b.eye == 0 && !b.reset);
    }
    // A tick of pairs: left (the game's context), then right (the twin) once the right render started.
    EyeRouter r;
    const Route l1 = r.Next(in(0, 1000));
    Check("router: the first dispatch is the left eye's, fresh", l1.routed && l1.eye == 0 && l1.reset && l1.resetByMod);
    const Route r1 = r.Next(in(1, 1005, 0.1f));
    Check("router: after a right render started, the right eye's, fresh",
          r1.routed && r1.eye == 1 && r1.reset && r1.frameByMod && Near(r1.frameMs, kFirstFrameMs));
    const Route l2 = r.Next(in(1, 1016));
    Check("router: the next tick's first is left, no reset", l2.eye == 0 && !l2.reset && l2.frameMs == 16.0f &&
                                                                 !l2.frameByMod && !l2.sameEyeTwice);
    const Route r2 = r.Next(in(2, 1021, 0.1f));
    Check("router: right again, its own frame time", r2.eye == 1 && !r2.reset && r2.frameByMod &&
                                                         Near(r2.frameMs, 16.0f));
    // A tick whose second render was skipped: left twice, which is normal; then right counts once.
    const Route l3 = r.Next(in(2, 1032));
    const Route l4 = r.Next(in(2, 1048));
    Check("router: a skipped second render: left twice", l3.eye == 0 && l4.eye == 0 && l4.sameEyeTwice);
    // Two right renders started (one dispatch lost): one claim, the next is left.
    const Route r3 = r.Next(in(4, 1053, 0.1f));
    const Route l5 = r.Next(in(4, 1064));
    Check("router: a lost right dispatch is claimed once", r3.eye == 1 && l5.eye == 0);
    const Route l6 = r.Next(in(4, 1080));
    Check("router: no new right render, no right eye", l6.eye == 0);
    // The game's reset (a camera cut) goes to both, not counted as the mod's.
    RouteIn cut = in(5, 1085, 0.1f);
    cut.gameReset = true;
    const Route rc = r.Next(cut);
    Check("router: the game's reset kept", rc.eye == 1 && rc.reset && !rc.resetByMod);
    // ns-pairs-drop: native stereo's own cut (history_cut=right) on the right render: the twin's
    // history is the right eye's alone, so it does not start over (it did each frame: the right
    // eye's shimmer, 2026-12-14); the left eye's reset is never taken away.
    {
        EyeRouter o;
        o.Next(in(0, 2000));
        o.Next(in(1, 2005, 0.1f));
        o.Next(in(1, 2016));
        RouteIn own = in(2, 2021, 0.1f);
        own.gameReset = true;
        own.rightOwnCut = true;
        const Route ro = o.Next(own);
        Check("router: our own cut: the right eye keeps its history",
              ro.eye == 1 && !ro.reset && ro.cutKept && !ro.resetByMod);
        RouteIn left = in(2, 2032);
        left.gameReset = true;
        left.rightOwnCut = true;
        const Route lo = o.Next(left);
        Check("router: our own cut never takes the left eye's reset", lo.eye == 0 && lo.reset && !lo.cutKept);
        RouteIn game = in(3, 2037, 0.1f);
        game.gameReset = true;
        const Route rg = o.Next(game);
        Check("router: the game's own cut still resets the right eye", rg.eye == 1 && rg.reset && !rg.cutKept);
    }
    // An eye without its own previous camera (no bank): its motion vectors point at the other eye.
    RouteIn noBank = in(5, 1096);
    noBank.ownPrev[0] = false;
    const Route lb = r.Next(noBank);
    Check("router: no own previous camera, a fresh history", lb.eye == 0 && lb.reset && lb.resetByMod);
    // Stale: more than kStaleMs since the eye's last dispatch.
    const Route ls = r.Next(in(5, 1096 + kStaleMs + 1));
    Check("router: a stale eye starts again", ls.eye == 0 && ls.reset && ls.frameMs == 16.0f);
    const Route rs = r.Next(in(6, 1096 + kStaleMs + 6, 0.1f));
    Check("router: a stale right eye starts again, first frame time", rs.eye == 1 && rs.reset &&
                                                                          Near(rs.frameMs, kFirstFrameMs));
    // Routing stops (paused, AER): the game's context gets one reset (it held the left eye
    // only), a right render from before is not claimed later, and both start fresh after.
    RouteIn off = in(7, 1400);
    off.pairs = false;
    const Route o1 = r.Next(off);
    const Route o2 = r.Next(off);
    Check("router: off: one reset of the game's context", !o1.routed && o1.reset && o1.resetByMod && !o2.reset);
    const Route back = r.Next(in(7, 1420));
    Check("router: back on: the old right render not claimed, left fresh", back.routed && back.eye == 0 && back.reset);
    const Route backR = r.Next(in(8, 1425, 0.1f));
    Check("router: back on: right fresh", backR.eye == 1 && backR.reset);
    // The frame time: kept when it reads as real, the mod's when frozen or not a number.
    EyeRouter f;
    f.Next(in(0, 1000));
    const Route nan = f.Next(in(0, 1020, std::nanf("")));
    Check("router: a frame time that is not a number is the mod's", nan.frameByMod && Near(nan.frameMs, 20.0f));
    const Route big = f.Next(in(0, 1040, 5000.0f));
    Check("router: a frame time over a second is the mod's", big.frameByMod && Near(big.frameMs, 20.0f));
    const Route clamp = f.Next(in(0, 1040, 0.0f));
    Check("router: the mod's frame time is at least 1 ms", clamp.frameByMod && Near(clamp.frameMs, 1.0f));
}

// FSR per eye with the launcher's native stereo words (2026-12-14: present_key=frame,
// pace=pair, history_eyes=1, ...): a long run of ticks with skipped second renders, a right
// dispatch that lands late on a job thread (still before the next tick's left render, B5 step 1),
// pauses (AER) and camera cuts. Each dispatch must go to the context of the eye that rendered it:
// a left image never into the right eye's history or the other way round (the smear).
void TestRouterSession() {
    EyeRouter r;
    uint64_t rights = 0, now = 5000, seed = 12345;
    int crossed = 0, routedL = 0, routedR = 0, resetsAfterWarm = 0, unrouted = 0;
    bool paused = false;
    const auto rnd = [&](int n) {
        seed = seed * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<int>((seed >> 33) % static_cast<uint64_t>(n));
    };
    for (int tick = 0; tick < 5000; ++tick) {
        now += 11;  // 90 pairs a second (pace=pair)
        if (tick % 1000 == 500) paused = true;   // a pause (Backoff, or the menu)
        if (tick % 1000 == 530) paused = false;
        RouteIn left;
        left.twin = true;
        left.pairs = !paused;
        left.rightRenders = rights;
        left.gameFrameMs = 11.1f;
        left.nowMs = now;
        left.gameReset = tick % 777 == 0;  // a camera cut now and then
        const Route l = r.Next(left);
        if (paused) {
            ++unrouted;
            if (l.routed) ++crossed;
            continue;
        }
        if (!l.routed || l.eye != 0) ++crossed;
        ++routedL;
        if (rnd(20) == 0) continue;  // the second render skipped (busy, skinning): no right render
        ++rights;                    // RunSecond: g_rightRenders before RunCalls
        RouteIn right = left;
        right.rightRenders = rights;
        right.gameFrameMs = 0.1f;  // the frozen clock
        right.nowMs = now + static_cast<uint64_t>(rnd(4));  // on a job thread, a little later
        const Route rr = r.Next(right);
        if (!rr.routed || rr.eye != 1) ++crossed;
        ++routedR;
        if (tick > 600 && tick % 1000 > 540 && tick % 777 != 0 && rr.reset) ++resetsAfterWarm;
        if (!rr.frameByMod || rr.frameMs < 1.0f) ++crossed;  // the right eye's frame time is the mod's
    }
    Check("router session: no dispatch crosses to the other eye's context", crossed == 0);
    Check("router session: both eyes routed", routedL > 4000 && routedR > 3500 && unrouted > 100);
    Check("router session: the right eye keeps its history (few resets once warm)", resetsAfterWarm < 20);
}

void TestPerEyeAdvice() {
    Check("advice: per eye under native stereo is not the doubling warning",
          std::string(Advice(5, 2, false, true, Mode::Fsr, true)).find("FSR per eye") != std::string::npos);
    Check("advice: per eye without native stereo says so",
          std::string(Advice(5, 0, false, false, Mode::Fsr, true)).find("native stereo is not on") != std::string::npos);
    Check("advice: without per eye, the doubling warning",
          std::string(Advice(5, 2, false, true, Mode::Fsr)).find("WARNING") != std::string::npos);
}

void TestFfx() {
    namespace ffx = tsv::ffx;
    ffx::DispatchDescUpscale d{};
    d.header.type = ffx::kDispatchUpscale;
    d.renderSize = {2560, 1440};
    d.upscaleSize = {2560, 1440};
    d.jitterOffset = {0.25f, -0.4f};
    Check("ffx: a real dispatch reads as one", ffx::Plausible(d));
    ffx::DispatchDescUpscale wrong = d;
    wrong.renderSize = {0, 7};
    Check("ffx: nonsense sizes do not", !ffx::Plausible(wrong));
    wrong = d;
    wrong.header.type = ffx::kCreateContextUpscale;
    Check("ffx: another type does not", !ffx::Plausible(wrong));
    wrong = d;
    wrong.jitterOffset.x = 1e9f;
    Check("ffx: a jitter past two pixels does not", !ffx::Plausible(wrong));
    Check("ffx: the upscale effect's ids", (ffx::kDispatchUpscale & ffx::kEffectMask) == ffx::kEffectUpscale &&
                                               (ffx::kCreateContextUpscale & ffx::kEffectMask) == ffx::kEffectUpscale);
}

// --- The sharpened blit on the software device -------------------------------------------------

constexpr UINT kWidth = 64, kHeight = 8;  // 256 bytes a row

// A test card: a vertical edge, a checker, a ramp, a dot, and coloured bars.
std::vector<uint8_t> Input() {
    std::vector<uint8_t> image(kWidth * kHeight * 4);
    for (UINT y = 0; y < kHeight; ++y) {
        for (UINT x = 0; x < kWidth; ++x) {
            uint8_t* p = &image[(y * kWidth + x) * 4];
            uint8_t v;
            if (x < 16) v = x < 8 ? 60 : 190;                      // an edge
            else if (x < 32) v = ((x + y) & 1) ? 200 : 40;          // a checker
            else if (x < 48) v = static_cast<uint8_t>(x * 4);       // a ramp
            else v = (x == 55 && y == 4) ? 255 : 128;               // a dot
            p[0] = v;
            p[1] = static_cast<uint8_t>(y < 4 ? v : 255 - v);
            p[2] = static_cast<uint8_t>(x * 3);
            p[3] = static_cast<uint8_t>(255 - y);
        }
    }
    return image;
}

// The CPU's sharpened image, sampled at the pixel centres (clamped edges, as the sampler).
std::vector<uint8_t> Expected(const std::vector<uint8_t>& in, float strength) {
    const auto at = [&](int x, int y) {
        x = x < 0 ? 0 : (x >= static_cast<int>(kWidth) ? kWidth - 1 : x);
        y = y < 0 ? 0 : (y >= static_cast<int>(kHeight) ? kHeight - 1 : y);
        const uint8_t* p = &in[(y * kWidth + x) * 4];
        return Rgb{p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f};
    };
    std::vector<uint8_t> out(in.size());
    for (int y = 0; y < static_cast<int>(kHeight); ++y) {
        for (int x = 0; x < static_cast<int>(kWidth); ++x) {
            const Rgb c = Rcas(at(x, y - 1), at(x - 1, y), at(x, y), at(x + 1, y), at(x, y + 1), strength);
            uint8_t* p = &out[(y * kWidth + x) * 4];
            p[0] = static_cast<uint8_t>(std::lround(c.r * 255.0f));
            p[1] = static_cast<uint8_t>(std::lround(c.g * 255.0f));
            p[2] = static_cast<uint8_t>(std::lround(c.b * 255.0f));
            p[3] = in[(y * kWidth + x) * 4 + 3];
        }
    }
    return out;
}

// The blit's root signature (HeadTracking.cpp CreateBlitRoot): t0, b1 45 values, b2 16 values,
// a linear clamp sampler.
ID3D12RootSignature* BlitRoot(ID3D12Device* device) {
    D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0};
    D3D12_ROOT_PARAMETER parameter[3]{};
    parameter[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameter[0].DescriptorTable = {1, &range};
    parameter[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameter[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter[1].Constants = {1, 0, 45};
    parameter[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameter[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter[2].Constants = {2, 0, 16};
    parameter[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    D3D12_ROOT_SIGNATURE_DESC desc{3, parameter, 1, &sampler,
                                   D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
    ID3DBlob* blob = nullptr;
    ID3D12RootSignature* root = nullptr;
    if (SUCCEEDED(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, nullptr))) {
        device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root));
        blob->Release();
    }
    return root;
}

// Draws Input() through `shader` at its own size and reads it back.
bool Render(const char* shader, tsv::shaders::Kind kind, float strength, std::vector<uint8_t>* out) {
    IDXGIFactory4* factory = nullptr;
    IDXGIAdapter* adapter = nullptr;
    ID3D12Device* device = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
        FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
        std::printf("  no software device\n");
        return false;
    }
    const DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM;
    ID3D12RootSignature* root = BlitRoot(device);
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = root;
    pso.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = format;
    pso.SampleDesc = {1, 0};
    ID3D12PipelineState* state = nullptr;
    const char* step = "";
    const HRESULT made = root ? tsv::shaders::CreatePipelineAs(device, pso, shader, kind, &state, &step) : E_FAIL;
    if (FAILED(made)) {
        std::printf("  %s as %s: %s failed (0x%08X)\n", shader, tsv::shaders::KindName(kind), step,
                    static_cast<unsigned>(made));
        return false;
    }
    ID3D12CommandQueue* queue = nullptr;
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12DescriptorHeap* rtvHeap = nullptr;
    ID3D12DescriptorHeap* srvHeap = nullptr;
    ID3D12Resource *source = nullptr, *upload = nullptr, *target = nullptr, *readback = nullptr;
    ID3D12Fence* fence = nullptr;
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
    D3D12_DESCRIPTOR_HEAP_DESC srvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 1,
                                       D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE};
    D3D12_HEAP_PROPERTIES own{D3D12_HEAP_TYPE_DEFAULT}, up{D3D12_HEAP_TYPE_UPLOAD}, back{D3D12_HEAP_TYPE_READBACK};
    D3D12_RESOURCE_DESC image{};
    image.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    image.Width = kWidth;
    image.Height = kHeight;
    image.DepthOrArraySize = 1;
    image.MipLevels = 1;
    image.Format = format;
    image.SampleDesc = {1, 0};
    D3D12_RESOURCE_DESC rt = image;
    rt.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE clear{format, {0.0f, 0.0f, 0.0f, 1.0f}};
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = static_cast<UINT64>(kWidth) * 4 * kHeight;
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) ||
        FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr, IID_PPV_ARGS(&list))) ||
        FAILED(device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&rtvHeap))) ||
        FAILED(device->CreateDescriptorHeap(&srvDesc, IID_PPV_ARGS(&srvHeap))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &image, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(&source))) ||
        FAILED(device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_GENERIC_READ,
                                               nullptr, IID_PPV_ARGS(&upload))) ||
        FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &rt, D3D12_RESOURCE_STATE_RENDER_TARGET,
                                               &clear, IID_PPV_ARGS(&target))) ||
        FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(&readback))) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
        std::printf("  could not set up the test\n");
        return false;
    }
    const std::vector<uint8_t> input = Input();
    void* mapped = nullptr;
    upload->Map(0, nullptr, &mapped);
    std::memcpy(mapped, input.data(), input.size());
    upload->Unmap(0, nullptr);
    const D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{0, {format, kWidth, kHeight, 1, kWidth * 4}};
    D3D12_TEXTURE_COPY_LOCATION texture{}, linear{};
    texture.pResource = source;
    texture.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    linear.pResource = upload;
    linear.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    linear.PlacedFootprint = footprint;
    list->CopyTextureRegion(&texture, 0, 0, 0, &linear, nullptr);
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = source;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    list->ResourceBarrier(1, &barrier);
    D3D12_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = format;
    view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    view.Texture2D.MipLevels = 1;
    device->CreateShaderResourceView(source, &view, srvHeap->GetCPUDescriptorHandleForHeapStart());
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtvHeap->GetCPUDescriptorHandleForHeapStart();
    device->CreateRenderTargetView(target, nullptr, rtv);
    const D3D12_VIEWPORT viewport{0, 0, kWidth, kHeight, 0, 1};
    const D3D12_RECT scissor{0, 0, kWidth, kHeight};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    list->SetGraphicsRootSignature(root);
    list->SetDescriptorHeaps(1, &srvHeap);
    list->SetGraphicsRootDescriptorTable(0, srvHeap->GetGPUDescriptorHandleForHeapStart());
    list->SetPipelineState(state);
    float b1[45]{};
    list->SetGraphicsRoot32BitConstants(1, 45, b1, 0);
    const SharpConstants c = Constants(strength, kWidth, kHeight);
    list->SetGraphicsRoot32BitConstants(2, 16, c.values, 0);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->DrawInstanced(3, 1, 0, 0);
    barrier.Transition.pResource = target;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->ResourceBarrier(1, &barrier);
    texture.pResource = target;
    linear.pResource = readback;
    list->CopyTextureRegion(&linear, 0, 0, 0, &texture, nullptr);
    list->Close();
    ID3D12CommandList* lists[] = {list};
    queue->ExecuteCommandLists(1, lists);
    queue->Signal(fence, 1);
    HANDLE done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    fence->SetEventOnCompletion(1, done);
    WaitForSingleObject(done, 10000);
    CloseHandle(done);
    out->resize(input.size());
    readback->Map(0, nullptr, &mapped);
    std::memcpy(out->data(), mapped, out->size());
    readback->Unmap(0, nullptr);
    for (IUnknown* u : std::initializer_list<IUnknown*>{fence, readback, target, upload, source, srvHeap, rtvHeap,
                                                        list, allocator, queue, state, root, device, adapter, factory}) {
        if (u) u->Release();
    }
    return true;
}

int MaxDifference(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    int most = 0;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) {
        const int d = std::abs(static_cast<int>(a[i]) - static_cast<int>(b[i]));
        most = d > most ? d : most;
    }
    return most;
}

void TestDraw() {
    Check("draw: the build has its DXIL, signed",
          tsv::shaders::HasDxil("xr_blit_sharp") && tsv::shaders::DxilSigned("xr_blit_sharp"));
    const std::vector<uint8_t> input = Input();
    for (const tsv::shaders::Kind kind : {tsv::shaders::Kind::Dxil, tsv::shaders::Kind::Dxbc}) {
        char label[128];
        const char* kindName = tsv::shaders::KindName(kind);
        std::vector<uint8_t> drawn;
        std::snprintf(label, sizeof(label), "draw: %s makes a pipeline and draws", kindName);
        const bool ok = Render("xr_blit_sharp", kind, 1.0f, &drawn);
        Check(label, ok);
        if (!ok) continue;
        const std::vector<uint8_t> want = Expected(input, 1.0f);
        const int diff = MaxDifference(drawn, want);
        std::snprintf(label, sizeof(label), "draw: %s is the CPU's RCAS (most off %d of 255)", kindName, diff);
        std::printf("  %s\n", label);
        Check(label, diff <= 2);
        Check("draw: it sharpened (the edge's dark side darker)",
              drawn[(2 * kWidth + 7) * 4] < input[(2 * kWidth + 7) * 4] &&
                  drawn[(2 * kWidth + 8) * 4] > input[(2 * kWidth + 8) * 4]);
        std::vector<uint8_t> plain;
        std::snprintf(label, sizeof(label), "draw: %s at strength 0 is the image", kindName);
        Check(label, Render("xr_blit_sharp", kind, 0.0f, &plain) && MaxDifference(plain, input) <= 1);
    }
}

}  // namespace

void TestFrameGen() {
    namespace fg = tsv::framegen;
    namespace ffx = tsv::ffx;
    int dummy = 0;
    fg::ConfigureDescFrameGen d{};
    d.header.type = fg::kConfigureFrameGen;
    d.swapChain = &dummy;
    d.frameGenerationCallback = &dummy;
    d.frameGenerationEnabled = 1;
    d.allowAsyncWorkloads = 1;
    d.generationRect = {0, 0, 2560, 1440};
    d.frameID = 77;
    Check("framegen: VR + ON is held off", fg::Decide(true, &d.header, &d).verdict == fg::Verdict::HoldOff);
    Check("framegen: flat is untouched", fg::Decide(false, &d.header, &d).verdict == fg::Verdict::Flat);
    const fg::ConfigureDescFrameGen held = fg::HeldOff(d);
    Check("framegen: the copy has it false, all else the game's",
          held.frameGenerationEnabled == 0 && held.allowAsyncWorkloads == 1 && held.frameID == 77 &&
              held.swapChain == &dummy && held.header.type == fg::kConfigureFrameGen &&
              held.generationRect.width == 2560 && d.frameGenerationEnabled == 1);
    fg::ConfigureDescFrameGen off = d;
    off.frameGenerationEnabled = 0;
    Check("framegen: already off goes on as it is", fg::Decide(true, &off.header, &off).verdict == fg::Verdict::AlreadyOff);
    fg::ConfigureDescFrameGen empty = d;
    empty.generationRect = {0, 0, 0, 0};
    Check("framegen: an empty rectangle is AMD's default", fg::Decide(true, &empty.header, &empty).verdict == fg::Verdict::HoldOff);
    // Anything that does not read as AMD's layout is left alone.
    fg::ConfigureDescFrameGen bad = d;
    bad.frameGenerationEnabled = 2;
    Check("framegen: a bool not 0/1 is left alone", fg::Decide(true, &bad.header, &bad).verdict == fg::Verdict::Unknown);
    bad = d;
    bad.onlyPresentGenerated = 0xCC;
    Check("framegen: a later bool not 0/1 is left alone", fg::Decide(true, &bad.header, &bad).verdict == fg::Verdict::Unknown);
    bad = d;
    bad.swapChain = nullptr;
    Check("framegen: no swapchain is left alone", fg::Decide(true, &bad.header, &bad).verdict == fg::Verdict::Unknown);
    bad = d;
    bad.flags = 0x12345678u;
    Check("framegen: odd flags are left alone", fg::Decide(true, &bad.header, &bad).verdict == fg::Verdict::Unknown);
    Check("framegen: a reason is given", fg::Decide(true, &bad.header, &bad).why[0] != 0);
    // fix/game-fg-holdoff: an odd rectangle (the game's calls after its first) is still held off,
    // and the copy sends it empty; an already-off call with one too.
    fg::ConfigureDescFrameGen odd = d;
    odd.generationRect = {-5, 0, 100, 100};
    const fg::Decision oddDecision = fg::Decide(true, &odd.header, &odd);
    Check("framegen: an odd rectangle is still held off",
          oddDecision.verdict == fg::Verdict::HoldOff && oddDecision.oddRect);
    const fg::ConfigureDescFrameGen oddHeld = fg::HeldOff(odd);
    Check("framegen: the odd rectangle goes empty in the copy",
          oddHeld.frameGenerationEnabled == 0 && fg::RectEmpty(oddHeld.generationRect) && oddHeld.frameID == 77 &&
              odd.generationRect.left == -5);
    odd.generationRect = {0, 0, 0x7FFFFFFF, 0x7FFFFFFF};
    Check("framegen: a huge rectangle is still held off", fg::Decide(true, &odd.header, &odd).verdict == fg::Verdict::HoldOff);
    odd.frameGenerationEnabled = 0;
    Check("framegen: already off with an odd rectangle",
          fg::Decide(true, &odd.header, &odd).verdict == fg::Verdict::AlreadyOff && fg::Decide(true, &odd.header, &odd).oddRect);
    Check("framegen: a picture's rectangle is not odd", !fg::Decide(true, &d.header, &d).oddRect);
    Check("framegen: an odd rectangle in flat is untouched", fg::Decide(false, &odd.header, &odd).verdict == fg::Verdict::Flat);
    // Our own per-eye frame generation: FSR 4 when offered.
    const char* none[] = {"1.1.3", "1.1.2"};
    const char* withFour[] = {"1.1.3", "4.0.1", "4.1.0"};
    const char* tricky[] = {"40.0", nullptr, "4"};
    Check("framegen: no FSR 4 offered", fg::PickFsr4(none, 2) == -1);
    Check("framegen: the first FSR 4 offered", fg::PickFsr4(withFour, 3) == 1);
    Check("framegen: names read safely", fg::PickFsr4(tricky, 3) == 2 && fg::PickFsr4(nullptr, 3) == -1);
    // Other calls are not frame generation's configure.
    ffx::Header other{ffx::kDispatchUpscale, nullptr};
    Check("framegen: an upscale call is not touched", fg::Decide(true, &other, nullptr).verdict == fg::Verdict::NotFrameGen);
    ffx::Header keyValue{fg::kConfigureFrameGenKeyValue, nullptr};
    Check("framegen: the key-value configure is not touched",
          fg::Decide(true, &keyValue, nullptr).verdict == fg::Verdict::NotFrameGen);
    Check("framegen: no header", fg::Decide(true, nullptr, nullptr).verdict == fg::Verdict::NotFrameGen);
    Check("framegen: names", fg::CreateName(fg::kSwapchainForHwnd) && fg::CreateName(fg::kCreateFrameGen) &&
                                 fg::CreateName(fg::kSwapchainWrap) && !fg::CreateName(ffx::kCreateContextUpscale));

    // Where the cap waits: never twice a frame.
    fg::PaceIn in;
    in.presents = fg::kPaceWindow;
    in.configures = fg::kPaceWindow;
    Check("pace: no frame generation: at the present", fg::ChoosePace(in) == fg::PaceAt::Present);
    in.frameGenSeen = true;
    Check("pace: presents on the game's thread: at the present", fg::ChoosePace(in) == fg::PaceAt::Present);
    in.presentOnGameThread = false;
    Check("pace: AMD's presenter, once a frame: the game's thread", fg::ChoosePace(in) == fg::PaceAt::GameThread);
    in.configures = fg::kPaceWindow * 2;
    Check("pace: twice a frame: at the present (no halving)", fg::ChoosePace(in) == fg::PaceAt::Present);
    in.configures = fg::kPaceWindow / 2;
    Check("pace: every other frame: at the present", fg::ChoosePace(in) == fg::PaceAt::Present);
    in.configures = 0;
    Check("pace: the calls stopped: at the present", fg::ChoosePace(in) == fg::PaceAt::Present);
    in.configures = fg::kPaceWindow;
    in.presents = 10;
    Check("pace: a short window: at the present", fg::ChoosePace(in) == fg::PaceAt::Present);
}

void TestMasks() {
    int a = 0, b = 0, c = 0, d = 0;  // stand-ins for the game's textures
    DispatchInputs in;
    in.color = &a;
    in.motion = &b;
    in.reactive = &c;
    in.composition = &d;
    in.mvScaleX = -1792.0f;
    in.mvScaleY = -1920.0f;
    MaskTally t;
    Check("masks: no dispatch is not both masked", !t.BothMasked() && !t.Lopsided());
    for (int k = 0; k < 4; ++k) {
        t.Note(0, in, 1792, 1920);
        t.Note(1, in, 1792, 1920);
    }
    Check("masks: both eyes masked", t.BothMasked() && !t.Lopsided());
    Check("masks: right shares the left's textures", t.eye[1].reactiveShared == 4 && t.eye[1].colorShared == 4);
    Check("masks: left shares from its second", t.eye[0].reactiveShared == 3);
    Check("masks: mv scale is the game's", t.eye[0].mvScaleOdd == 0 && t.eye[1].mvScaleOdd == 0);
    Check("masks: line says both", t.Line().find("BOTH EYES") != std::string::npos);
    Check("masks: line names the right", t.Line().find("| right 4 dispatches") != std::string::npos);

    MaskTally lop;
    DispatchInputs bare = in;
    bare.reactive = nullptr;
    bare.composition = nullptr;
    lop.Note(0, in, 1792, 1920);
    lop.Note(1, bare, 1792, 1920);
    Check("masks: right without masks is lopsided", lop.Lopsided() && !lop.BothMasked());
    Check("masks: line says the eyes differ", lop.Line().find("THE EYES DIFFER") != std::string::npos);

    MaskTally none;
    none.Note(0, bare, 1792, 1920);
    none.Note(1, bare, 1792, 1920);
    Check("masks: none bound, alike", !none.Lopsided() && !none.BothMasked() &&
                                          none.Line().find("no reactive or t&c") != std::string::npos);

    MaskTally odd;
    DispatchInputs flipped = in;
    flipped.mvScaleX = 1792.0f;
    odd.Note(1, flipped, 1792, 1920);
    odd.Note(1, in, 2688, 2880);
    Check("masks: mv scale not minus the render size counted", odd.eye[1].mvScaleOdd == 2);
    Check("masks: one eye only", odd.Line().find("not both eyes") != std::string::npos);

    MaskTally moved;
    int c2 = 0;
    DispatchInputs other = in;
    other.reactive = &c2;
    moved.Note(0, in, 1792, 1920);
    moved.Note(0, other, 1792, 1920);
    Check("masks: a changed reactive texture counted", moved.eye[0].reactiveMoved == 1);
}

void TestGameSharpen() {
    Check("game_sharpen: not set is the game's", Parse("fsr per_eye sharpen 0.3\n").gameSharpen < 0.0f);
    const Settings a = Parse("fsr per_eye sharpen 0.3 game_sharpen 0\n");
    Check("game_sharpen 0 parsed", a.understood && a.mode == Mode::Fsr && a.perEye && Near(a.sharpen, 0.3f) &&
                                       Near(a.gameSharpen, 0.0f));
    const Settings b = Parse("fsr per_eye game_sharpen 0.25\n");
    Check("game_sharpen without sharpen", b.understood && b.perEye && Near(b.gameSharpen, 0.25f) && Near(b.sharpen, 0.0f));
    Check("game_sharpen last only", !Parse("fsr game_sharpen 0.25 per_eye\n").understood);
    Check("game_sharpen clamped", Near(Parse("fsr game_sharpen 4").gameSharpen, 1.0f));
    Check("game_sharpen game", Parse("fsr per_eye game_sharpen game").gameSharpen < 0.0f &&
                                   Parse("fsr per_eye game_sharpen game").understood);
    Check("game_sharpen without a number not understood", !Parse("fsr per_eye game_sharpen").understood);
    Check("fsr sharpen alone still 0.5", Near(Parse("fsr sharpen").sharpen, kDefaultSharpen));
    Check("fsr junk still not understood", !Parse("fsr per_eye banana").understood);
    FsrSharpen g = ChooseFsrSharpen(true, 0.6f, -1.0f);
    Check("choose: the game's", g.on && Near(g.amount, 0.6f));
    g = ChooseFsrSharpen(true, 0.6f, 0.0f);
    Check("choose: off", !g.on && Near(g.amount, 0.0f));
    g = ChooseFsrSharpen(false, 0.0f, 0.2f);
    Check("choose: set", g.on && Near(g.amount, 0.2f));
    MaskTally t;
    DispatchInputs in;
    in.sharpenOn = false;
    in.sharpenByMod = true;
    t.Note(0, in, 0, 0);
    Check("masks line names the sharpening", t.Line().find("FSR's sharpening off 0.00 (upscale.txt game_sharpen)") !=
                                                 std::string::npos);
}

int main() {
    TestParse();
    TestRcas();
    TestAdvice();
    TestModeLine();
    TestFfx();
    TestRouter();
    TestRouterSession();
    TestPerEyeAdvice();
    TestFrameGen();
    TestDraw();
    TestMasks();
    TestGameSharpen();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
