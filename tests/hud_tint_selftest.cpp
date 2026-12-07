// Offline checks for the hit tint guard (src/render/HudTint.h; its pixels in src/xr/HudLayout.h
// TintKeep and shaders/hud.hlsl): which readings are a tint, how long the guard holds it, and that
// a low-health vignette drawn in the UI pass leaves no red on the HUD's quads while the HUD's
// white text and gold icons stay.
//
//   build\bin\hud_tint_selftest.exe

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "render/HudTint.h"
#include "xr/HudLayout.h"

using namespace tsv;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, float value = 0.0f) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s (%.4f)\n", name, value);
    }
}

// ---------------------------------------------------------------- a synthetic image

// The scene before the UI pass: greens and browns with some texture (no pure greys).
void Scene(float u, float v, float out[3]) {
    const float t = 0.5f + 0.5f * std::sin(37.0f * u + 23.0f * v) * std::cos(19.0f * u - 7.0f * v);
    out[0] = 0.20f + 0.25f * t + 0.20f * v;
    out[1] = 0.30f + 0.20f * (1.0f - t) + 0.10f * u;
    out[2] = 0.15f + 0.15f * t;
}

// The game's low-health vignette as drawn in the UI pass: one dark red, nothing in the middle,
// strongest at the corners, with the blood's texture (its strength varies by 30 %).
const float kRed[3] = {0.55f, 0.03f, 0.02f};

float Vignette(float u, float v, float level) {
    const float du = u - 0.5f, dv = (v - 0.5f) * 0.5625f;
    const float r = std::sqrt(du * du + dv * dv);
    float s = hud::Clamp((r - 0.35f) / 0.25f, 0.0f, 1.0f);
    s = s * std::sqrt(s);
    const float blood = 0.7f + 0.3f * (0.5f + 0.5f * std::sin(91.0f * u) * std::sin(57.0f * v));
    return hud::Clamp(0.9f * s * blood * level, 0.0f, 1.0f);
}

// The HUD: white text and bars in the corners, gold icons, white dots (premultiplied over).
bool Hud(float u, float v, float colour[3], float* alpha) {
    const float white[3] = {1.0f, 1.0f, 1.0f}, gold[3] = {1.0f, 0.80f, 0.30f};
    const float* c = nullptr;
    float a = 0.0f;
    if (u > 0.04f && u < 0.22f && v > 0.90f && v < 0.92f) c = white, a = 0.95f;  // health bar
    else if (u > 0.04f && u < 0.16f && v > 0.93f && v < 0.95f && std::fmod(u * 100.0f, 2.0f) < 1.0f)
        c = white, a = 1.0f;  // resolve's dots
    else if (u > 0.80f && u < 0.86f && v > 0.82f && v < 0.90f) c = gold, a = 1.0f;  // a tool's icon
    else if (u > 0.04f && u < 0.28f && v > 0.05f && v < 0.07f && std::fmod(u * 300.0f, 3.0f) < 1.5f)
        c = white, a = 1.0f;  // the objective's text
    else if (u > 0.86f && u < 0.95f && v > 0.84f && v < 0.88f) c = white, a = 0.5f;  // a soft panel
    if (!c) return false;
    for (int i = 0; i < 3; ++i) colour[i] = c[i];
    *alpha = a;
    return true;
}

// pre and post at (u, v): the vignette at `level`, then the HUD over it if `hud`.
void Pixel(float u, float v, float level, bool hud, float pre[3], float post[3]) {
    Scene(u, v, pre);
    const float s = Vignette(u, v, level);
    for (int i = 0; i < 3; ++i) post[i] = pre[i] + s * (kRed[i] - pre[i]);
    float c[3], a = 0.0f;
    if (hud && Hud(u, v, c, &a)) {
        for (int i = 0; i < 3; ++i) post[i] = a * c[i] + (1.0f - a) * post[i];
    }
}

// The rows the present thread reads (HudTint.h kRows, every kStep-th of 2560 pixels).
std::vector<hudtint::Sample> Rows(float level, bool hud) {
    std::vector<hudtint::Sample> out;
    for (int i = 0; i < hudtint::kRows; ++i) {
        const float v = (static_cast<float>(hudtint::RowY(i, 1440)) + 0.5f) / 1440.0f;
        for (int x = hudtint::kStep / 2; x < 2560; x += hudtint::kStep) {
            hudtint::Sample s;
            Pixel((x + 0.5f) / 2560.0f, v, level, hud, s.pre, s.post);
            // 8 bits a channel, as the readback has them.
            for (int c = 0; c < 3; ++c) {
                s.pre[c] = std::round(s.pre[c] * 255.0f) / 255.0f;
                s.post[c] = std::round(s.post[c] * 255.0f) / 255.0f;
            }
            out.push_back(s);
        }
    }
    return out;
}

hudtint::Verdict Read(std::vector<hudtint::Sample>& rows) {
    std::unique_ptr<bool[]> scratch(new bool[rows.size()]);
    return hudtint::Classify(rows.data(), static_cast<int>(rows.size()), scratch.get());
}

// ---------------------------------------------------------------- Classify

void TestClassify() {
    {
        std::vector<hudtint::Sample> rows = Rows(0.0f, false);
        const hudtint::Verdict v = Read(rows);
        Check("classify: 2,080 points", v.points == 13 * 160, static_cast<float>(v.points));
        Check("classify: nothing changed, no tint", !v.tint && v.share == 0.0f && v.changed == 0.0f);
    }
    {
        std::vector<hudtint::Sample> rows = Rows(0.0f, true);
        const hudtint::Verdict v = Read(rows);
        Check("classify: the HUD alone is no tint", !v.tint, v.share);
        Check("classify: the HUD is a few % of the points", v.changed < 0.08f, v.changed);
    }
    {
        std::vector<hudtint::Sample> rows = Rows(1.0f, true);
        const hudtint::Verdict v = Read(rows);
        Check("classify: the vignette with the HUD is a tint", v.tint, v.share);
        Check("classify: its share of the screen", v.share > 0.2f && v.share < 0.8f, v.share);
        Check("classify: its colour is the red", std::fabs(v.colour[0] - kRed[0]) < 0.02f &&
                                                     std::fabs(v.colour[1] - kRed[1]) < 0.02f &&
                                                     std::fabs(v.colour[2] - kRed[2]) < 0.02f,
              v.colour[1]);
        Check("classify: most changed points on its lines", v.coherent > 0.8f, v.coherent);
    }
    {
        // A weak pulse (the vignette at 35 %): still a tint.
        std::vector<hudtint::Sample> rows = Rows(0.35f, true);
        const hudtint::Verdict v = Read(rows);
        Check("classify: a weak pulse is a tint", v.tint, v.share);
    }
    // A red flash over the whole image at 50 % (were one drawn in the UI pass).
    {
        std::vector<hudtint::Sample> rows = Rows(0.0f, false);
        for (hudtint::Sample& s : rows)
            for (int c = 0; c < 3; ++c) s.post[c] = s.pre[c] + 0.5f * (kRed[c] - s.pre[c]);
        const hudtint::Verdict v = Read(rows);
        Check("classify: a red flash is a tint", v.tint && v.share > 0.95f, v.share);
    }
    // The cutscene's letterbox: black bars over the top and bottom 12 %: not coloured.
    {
        std::vector<hudtint::Sample> rows = Rows(0.0f, false);
        for (int i = 0; i < hudtint::kRows; ++i) {
            if (hudtint::kRowV[i] > 0.12f && hudtint::kRowV[i] < 0.88f) continue;
            for (int x = 0; x < 160; ++x)
                for (int c = 0; c < 3; ++c) rows[i * 160 + x].post[c] = 0.0f;
        }
        const hudtint::Verdict v = Read(rows);
        Check("classify: the letterbox is no tint (black)", !v.tint, v.share);
    }
    // The area banner's grey veil at 50 % over the whole image: not coloured.
    {
        std::vector<hudtint::Sample> rows = Rows(0.0f, true);
        for (hudtint::Sample& s : rows)
            for (int c = 0; c < 3; ++c) s.post[c] = 0.5f * s.post[c] + 0.5f * 0.6f;
        const hudtint::Verdict v = Read(rows);
        Check("classify: a grey veil is no tint", !v.tint, v.share);
    }
    // A picture over the bottom half (a menu, a map: colours everywhere): not on one colour's lines.
    {
        std::vector<hudtint::Sample> rows = Rows(0.0f, false);
        for (size_t p = 0; p < rows.size(); ++p) {
            rows[p].post[0] = 0.5f + 0.5f * std::sin(p * 1.7f);
            rows[p].post[1] = 0.5f + 0.5f * std::sin(p * 2.3f + 1.0f);
            rows[p].post[2] = 0.5f + 0.5f * std::sin(p * 0.9f + 2.0f);
        }
        const hudtint::Verdict v = Read(rows);
        Check("classify: a picture is no tint", !v.tint, v.coherent);
    }
    // Too few points say nothing.
    {
        std::vector<hudtint::Sample> rows = Rows(1.0f, false);
        bool scratch[hudtint::kLeast] = {};
        Check("classify: too few points", !hudtint::Classify(rows.data(), hudtint::kLeast - 1, scratch).tint);
        Check("classify: no points", !hudtint::Classify(nullptr, 0, nullptr).tint);
    }
}

// ---------------------------------------------------------------- the readback's helpers

void TestRows() {
    bool bgra = true;
    Check("rows: R8G8B8A8_UNORM", hudtint::Readable(28, &bgra) && !bgra);
    Check("rows: B8G8R8A8_UNORM", hudtint::Readable(87, &bgra) && bgra);
    Check("rows: the sRGB ones", hudtint::Readable(29, nullptr) && hudtint::Readable(91, nullptr));
    Check("rows: not R10G10B10A2 or float", !hudtint::Readable(24, nullptr) && !hudtint::Readable(10, nullptr));
    const uint8_t px[4] = {255, 128, 0, 255};
    float c[3];
    hudtint::Decode(px, false, c);
    Check("rows: decode RGBA", c[0] == 1.0f && std::fabs(c[1] - 128.0f / 255.0f) < 1e-6f && c[2] == 0.0f);
    hudtint::Decode(px, true, c);
    Check("rows: decode BGRA", c[0] == 0.0f && c[2] == 1.0f);
    Check("rows: the first row near the top", hudtint::RowY(0, 1440) == 14);
    Check("rows: the last row near the bottom", hudtint::RowY(hudtint::kRows - 1, 1440) == 1425);
    bool ordered = true;
    for (int i = 1; i < hudtint::kRows; ++i) ordered = ordered && hudtint::RowY(i, 1440) > hudtint::RowY(i - 1, 1440);
    Check("rows: in order, all different", ordered);
    Check("rows: no row past the image", hudtint::RowY(hudtint::kRows - 1, 10) < 10 && hudtint::RowY(99, 1440) == 0);
    // The rows' share of the edges: 4 rows in the top 15 %, 4 in the bottom 15 %.
    int top = 0, bottom = 0;
    for (float v : hudtint::kRowV) {
        top += v < 0.15f ? 1 : 0;
        bottom += v > 0.85f ? 1 : 0;
    }
    Check("rows: dense at the edges", top == 4 && bottom == 4, static_cast<float>(top * 10 + bottom));
}

// ---------------------------------------------------------------- Guard

void TestGuard() {
    hudtint::Verdict tint;
    tint.tint = true;
    tint.colour[0] = 0.5f;
    hudtint::Verdict none;
    hudtint::Guard g;
    Check("guard: off at first", !g.on());
    Check("guard: a tint starts it", g.Update(tint, 1000) == hudtint::Change::Started && g.on());
    Check("guard: its colour", g.colour()[0] == 0.5f);
    Check("guard: again, no change", g.Update(tint, 1030) == hudtint::Change::None);
    // The vignette is drawn on about one image in three, and pulses: held over the gaps.
    Check("guard: held over a gap", g.Update(none, 1500) == hudtint::Change::None && g.on());
    Check("guard: held to the hold's end", g.Tick(1030 + hudtint::kHoldMs) == hudtint::Change::None && g.on());
    Check("guard: a tint again", g.Update(tint, 1700) == hudtint::Change::None);
    Check("guard: ends after the hold", g.Update(none, 1700 + hudtint::kHoldMs + 1) == hudtint::Change::Ended &&
                                            !g.on());
    Check("guard: held for its time", g.heldMs() == 700, static_cast<float>(g.heldMs()));
    Check("guard: ended once", g.Tick(9000) == hudtint::Change::None);
    // The log at most every kLogGapMs.
    hudtint::Guard r;
    Check("report: the first", r.Report(1000));
    Check("report: not soon after", !r.Report(1000 + hudtint::kLogGapMs - 1));
    Check("report: after the gap", r.Report(1000 + hudtint::kLogGapMs + 10));
    // The colour of the reading that covered the most of the screen.
    hudtint::Guard c;
    hudtint::Verdict weak = tint, strong = tint;
    weak.share = 0.12f, weak.colour[0] = 0.4f;
    strong.share = 0.30f, strong.colour[0] = 0.55f;
    c.Update(weak, 0);
    Check("colour: the first reading's", c.colour()[0] == 0.4f);
    c.Update(strong, 30);
    Check("colour: a stronger reading's", c.colour()[0] == 0.55f);
    c.Update(weak, 60);
    Check("colour: kept over a weaker one", c.colour()[0] == 0.55f);
    c.Update(none, 60 + hudtint::kHoldMs + 1);
    c.Update(weak, 5000);
    Check("colour: a new tint starts again", c.colour()[0] == 0.4f);
}

// ---------------------------------------------------------------- the pixels (TintKeep)

void TestPixels() {
    const float scene[3] = {0.35f, 0.45f, 0.25f};
    float tinted[3], text[3], soft[3], blood[3], goldOver[3];
    for (int i = 0; i < 3; ++i) {
        tinted[i] = scene[i] + 0.7f * (kRed[i] - scene[i]);
        text[i] = 1.0f;
        soft[i] = 0.5f * 1.0f + 0.5f * tinted[i];
    }
    const float gold[3] = {1.0f, 0.8f, 0.3f};
    for (int i = 0; i < 3; ++i) goldOver[i] = gold[i];
    blood[0] = 0.22f, blood[1] = 0.01f, blood[2] = 0.01f;
    Check("pixel: no guard keeps all", hud::TintKeep(tinted, scene, kRed, 0.0f) == 1.0f);
    Check("pixel: the vignette goes", hud::TintKeep(tinted, scene, kRed, 1.0f) < 0.02f,
          hud::TintKeep(tinted, scene, kRed, 1.0f));
    Check("pixel: white text stays", hud::TintKeep(text, scene, kRed, 1.0f) > 0.98f,
          hud::TintKeep(text, scene, kRed, 1.0f));
    Check("pixel: a soft white panel over it stays", hud::TintKeep(soft, scene, kRed, 1.0f) > 0.9f,
          hud::TintKeep(soft, scene, kRed, 1.0f));
    Check("pixel: a gold icon stays", hud::TintKeep(goldOver, scene, kRed, 1.0f) > 0.9f,
          hud::TintKeep(goldOver, scene, kRed, 1.0f));
    // The blood's darker drops: towards the red and towards black.
    Check("pixel: a blood drop goes", hud::TintKeep(blood, scene, kRed, 1.0f) < 0.05f,
          hud::TintKeep(blood, scene, kRed, 1.0f));
    Check("pixel: an untouched pixel stays", hud::TintKeep(scene, scene, kRed, 1.0f) == 1.0f);
    // A c measured short of the red (half way): the vignette that went past it still goes, and
    // gold, which is near that orange, stays.
    float shortOf[3];
    for (int i = 0; i < 3; ++i) shortOf[i] = scene[i] + 0.5f * (kRed[i] - scene[i]);
    Check("pixel: past a short c, the vignette goes", hud::TintKeep(tinted, scene, shortOf, 1.0f) < 0.02f,
          hud::TintKeep(tinted, scene, shortOf, 1.0f));
    Check("pixel: past a short c, gold stays", hud::TintKeep(goldOver, scene, shortOf, 1.0f) > 0.9f,
          hud::TintKeep(goldOver, scene, shortOf, 1.0f));
    // Over a grey scene too (white is then a brightening of the scene, not a move to the red).
    const float grey[3] = {0.4f, 0.4f, 0.4f};
    Check("pixel: white text over grey stays", hud::TintKeep(text, grey, kRed, 1.0f) > 0.98f,
          hud::TintKeep(text, grey, kRed, 1.0f));
}

// ---------------------------------------------------------------- the quads, end to end

// Red left on the quads: the premultiplied red over green and blue, where no red HUD is.
struct Quads {
    int red = 0;         // pixels outside the HUD with red over 0.03 more than green or blue
    float worst = 0.0f;  // the most
    // The most in the white HUD: a translucent white panel over the vignette keeps a little pink,
    // as the strength of the vignette under it is the probes' (within kWashTolerance).
    float worstHud = 0.0f;
    int hudKept = 0;     // HUD pixels whose alpha is over 0.8
    int hud = 0;         // HUD pixels with alpha 1 in the game
};

Quads Render(float level, bool guardOn, const hudtint::Verdict& v) {
    float pre[hud::kWashProbes][3], post[hud::kWashProbes][3];
    const hud::WashProbe* probes = hud::WashProbes();
    for (int p = 0; p < hud::kWashProbes; ++p) Pixel(probes[p].u, probes[p].v, level, true, pre[p], post[p]);
    const float mask = 0.03f;
    const hud::Wash wash = hud::FitWash(post, pre, mask, v.colour, guardOn ? 1.0f : 0.0f);
    Quads q;
    const hud::Part* parts = hud::Parts();
    for (int k = 0; k < hud::kParts; ++k) {
        for (float u = parts[k].u0 + 0.004f; u < parts[k].u1; u += 0.006f) {
            for (float vv = parts[k].v0 + 0.004f; vv < parts[k].v1; vv += 0.006f) {
                float a0[3], a1[3], out[3], c[3], alpha = 0.0f;
                Pixel(u, vv, level, true, a0, a1);
                const float a = hud::MaskPixelWash(a1, a0, mask, wash, u, vv, out);
                const bool isHud = Hud(u, vv, c, &alpha);
                if (isHud && alpha >= 1.0f) {
                    ++q.hud;
                    q.hudKept += a > 0.8f ? 1 : 0;
                }
                if (isHud && c[2] < 0.5f) continue;  // the gold icon is not red, but not grey either
                // As the shader gives it: times the part's soft rim.
                const float rim = hud::PartAlpha(u, vv, parts[k], hud::kPartFeather);
                const float excess = rim * (out[0] - std::fmax(out[1], out[2]));
                if (isHud) {
                    q.worstHud = std::fmax(q.worstHud, excess);
                    continue;
                }
                if (excess > 0.03f) ++q.red;
                q.worst = std::fmax(q.worst, excess);
            }
        }
    }
    return q;
}

void TestQuads() {
    // The guard holds the colour of its readings over the pulses (Guard): the strong one's.
    std::vector<hudtint::Sample> strong = Rows(1.0f, true);
    const hudtint::Verdict held = Read(strong);
    int bugs = 0;
    for (float level : {1.0f, 0.6f, 0.35f, 0.2f}) {
        std::vector<hudtint::Sample> rows = Rows(level, true);
        const hudtint::Verdict v = Read(rows);
        char label[96];
        std::snprintf(label, sizeof(label), "quads: the vignette at %.0f %% is read as a tint", level * 100.0f);
        if (level >= 0.35f) Check(label, v.tint, v.share);
        const Quads old = Render(level, false, held);
        const Quads now = Render(level, true, held);
        std::printf("  vignette %.0f %% (read: share %.2f, %s): without the guard %d red pixels (worst "
                    "%.3f), with it %d (worst %.3f; white HUD %.3f); the HUD kept %d of %d (was %d)\n",
                    level * 100.0f, v.share, v.tint ? "a tint" : "none", old.red, old.worst, now.red,
                    now.worst, now.worstHud, now.hudKept, now.hud, old.hudKept);
        bugs += old.red;
        std::snprintf(label, sizeof(label), "quads: no red with the guard at %.0f %%", level * 100.0f);
        Check(label, now.red == 0, now.worst);
        std::snprintf(label, sizeof(label), "quads: the white HUD at most a little pink at %.0f %%",
                      level * 100.0f);
        Check(label, now.worstHud < 0.08f, now.worstHud);
        std::snprintf(label, sizeof(label), "quads: the HUD stays at %.0f %%", level * 100.0f);
        Check(label, now.hud > 50 && now.hudKept >= now.hud * 95 / 100,
              static_cast<float>(now.hudKept) / static_cast<float>(now.hud > 0 ? now.hud : 1));
    }
    // The bug: the wash of bout 202 alone leaves red on the quads (most in the weak pulses).
    Check("quads: without the guard red is left (the bug)", bugs > 100, static_cast<float>(bugs));
    // A vignette at 35 % on its own (no strong reading before it) is still read as a tint.
    {
        std::vector<hudtint::Sample> rows = Rows(0.35f, true);
        const hudtint::Verdict v = Read(rows);
        Check("quads: a weak vignette's own colour is the red", std::fabs(v.colour[0] - kRed[0]) < 0.03f &&
                                                                 v.colour[1] < 0.08f && v.colour[2] < 0.06f,
              v.colour[1]);
        const Quads now = Render(0.35f, v.tint, v);
        Check("quads: a weak vignette alone, no red", now.red == 0, now.worst);
        Check("quads: a weak vignette alone, the HUD stays", now.hudKept >= now.hud * 95 / 100,
              static_cast<float>(now.hudKept));
    }
    // No vignette, guard off: the HUD exactly as before (no change from the guard's code).
    {
        hudtint::Verdict none;
        const Quads q = Render(0.0f, false, none);
        Check("quads: no vignette, no red", q.red == 0, q.worst);
        Check("quads: no vignette, the HUD all there", q.hudKept == q.hud && q.hud > 50);
    }
}

// ---------------------------------------------------------------- the shader and the pipeline

std::string ReadAll(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

void TestShader() {
    const std::string text = ReadAll(std::string(TSUSHIMAVR_SOURCE_DIR) + "/shaders/hud.hlsl");
    Check("shader: hud.hlsl is there", !text.empty());
    Check("shader: the tint's constants", text.find("float4 tint;") != std::string::npos);
    Check("shader: the guard's colour",
          text.find("colour = lerp(colour, saturate(tint.rgb), guard);") != std::string::npos);
    Check("shader: full under the guard", text.find("o.wash = float4(colour, max(full, guard));") != std::string::npos);
    Check("shader: never empty under the guard",
          text.find("o.keep = 1.0 - full * (1.0 - fit) * (1.0 - guard);") != std::string::npos);
    char line[128];
    std::snprintf(line, sizeof(line), "smoothstep(%.2f, %.2f, offShare)", hud::kTintOff0, hud::kTintOff1);
    Check("shader: TintKeep's line", text.find(line) != std::string::npos);
    std::snprintf(line, sizeof(line), "smoothstep(0.0, %.2f, towards)", hud::kTintToward);
    Check("shader: TintKeep's move towards c", text.find(line) != std::string::npos);
    Check("shader: towards c and black where both are 0 or more",
          text.find("float both = step(0.0, two) * step(0.0, black) * step(0.000001, det);") !=
              std::string::npos);
    Check("shader: c alone not held to 1", text.find("float one = max(da / max(aa, 0.0001), 0.0);") !=
                                               std::string::npos);
    Check("shader: what is left", text.find("float3 left = moved - towards * to - both * black * dark;") !=
                                      std::string::npos);
    Check("shader: kept by it", text.find("maskAlpha = maskAlpha * keepLight * input.keep * tintKeep;") !=
                                    std::string::npos);
    Check("shader: no branches", text.find("if (") == std::string::npos);
    const std::string layer = ReadAll(std::string(TSUSHIMAVR_SOURCE_DIR) + "/src/xr/HudLayer.cpp");
    Check("pipeline: 16 numbers for b0", layer.find("Num32BitValues = 16;") != std::string::npos);
    Check("pipeline: both draws give 16", layer.find("SetGraphicsRoot32BitConstants(1, 12") == std::string::npos &&
                                              layer.find("SetGraphicsRoot32BitConstants(1, 16") != std::string::npos);
}

}  // namespace

int main() {
    TestClassify();
    TestRows();
    TestGuard();
    TestPixels();
    TestQuads();
    TestShader();
    std::printf("hudtint: self-test %s checks=%d failures=%d\n", g_failures ? "FAILED" : "PASSED",
                g_checks, g_failures);
    return g_failures ? 1 : 0;
}
