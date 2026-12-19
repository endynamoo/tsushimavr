// Offline checks for game_hud.txt `health` (src/xr/HudHealth.h): the keep and drop rectangles at
// the places measured on the HUD snapshots (2688 x 2880, native stereo) and on a 16:9 image, the
// eyes' share, the composite's rows, the map's kept shares and its text, the single quad keeping
// its bottom edge (src/xr/HudSingle.h keepBottom), and shaders/hud.hlsl's numbers against the
// header's.
//
//   build\bin\hud_health_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

#include "xr/HudHealth.h"
#include "xr/HudSingle.h"

using namespace tsv;
namespace hh = tsv::hudhealth;
namespace hs = tsv::hudsingle;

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

bool Near(float a, float b, float e) { return std::fabs(a - b) <= e; }

constexpr float kTall = 2688.0f / 2880.0f;  // native stereo's eye image
constexpr float kFlat = 16.0f / 9.0f;

// A place measured in widths up from the bottom edge, as v.
float FromBottom(float widths, float wh) { return 1.0f - widths * wh; }

void TestMeasured() {
    // [snap] hud_090600_187_0007_ui.png and hud_090640_190_0011_ui.png (docs/HUD-PERIPHERAL-CUES.md 1.1).
    const float wh = kTall;
    Check("bar: kept (its middle)", hh::QuadWhere(0.17f, 0.9745f, wh) > 0.99f);
    Check("bar: kept (its left end)", hh::QuadWhere(0.10f, 0.973f, wh) > 0.99f);
    Check("bar: kept (its right end)", hh::QuadWhere(0.245f, 0.976f, wh) > 0.99f);
    Check("bar: kept when longer (upgrades)", hh::QuadWhere(0.44f, 0.975f, wh) > 0.99f);
    Check("bar: not in the eyes", hh::EyesWhere(0.17f, 0.9745f, wh, true) < 0.01f);
    for (float u : {0.10f, 0.15f, 0.20f, 0.28f}) {
        for (float v : {0.943f, 0.952f, 0.961f}) {
            Check("pips: dropped", hh::Drop(u, v, wh) > 0.5f && hh::QuadWhere(u, v, wh) == 0.0f);
            Check("pips: not in the eyes, quad or not", hh::EyesWhere(u, v, wh, true) == 0.0f &&
                                                           hh::EyesWhere(u, v, wh, false) == 0.0f);
        }
    }
    for (float u : {0.915f, 0.94f, 0.963f}) {
        for (float v : {0.928f, 0.95f, 0.971f}) {
            Check("stance symbol and arc: dropped", hh::Drop(u, v, wh) > 0.5f && hh::EyesWhere(u, v, wh, false) == 0.0f);
        }
    }
    Check("low health line: kept", hh::QuadWhere(0.5f, 0.59f, wh) > 0.99f && hh::QuadWhere(0.34f, 0.57f, wh) > 0.99f &&
                                       hh::QuadWhere(0.66f, 0.61f, wh) > 0.99f);
    Check("standoff: kept", hh::QuadWhere(0.42f, 0.86f, wh) > 0.99f && hh::QuadWhere(0.58f, 0.88f, wh) > 0.99f);
    Check("the middle of the view: the world's (eyes out of a fight)",
          hh::QuadWhere(0.5f, 0.3f, wh) == 0.0f && hh::EyesWhere(0.5f, 0.3f, wh, true) == 1.0f);
    Check("a top corner: the world's", hh::QuadWhere(0.05f, 0.05f, wh) == 0.0f &&
                                          hh::EyesWhere(0.05f, 0.05f, wh, true) == 1.0f);
    Check("no quad: the eyes all but the drops", hh::EyesWhere(0.17f, 0.9745f, wh, false) == 1.0f);
    // The keep rectangles fade out over their margin; the drops are hard.
    Check("keep: soft edge outside", hh::Keep(0.5f, 0.55f - 0.003f, wh) > 0.0f && hh::Keep(0.5f, 0.55f - 0.003f, wh) < 1.0f);
    Check("keep: none past the margin", hh::Keep(0.5f, 0.5f, wh) == 0.0f);
    // Between the bar and the pips (28 rows apart): the bar's rectangle stops under the pips.
    float barTop = 0.0f, barBottom = 0.0f, pipTop = 0.0f, pipBottom = 0.0f;
    hh::Rows(hh::kKeep[0], wh, &barTop, &barBottom);
    hh::Rows(hh::kDrop[0], wh, &pipTop, &pipBottom);
    Check("rows: the bar's rectangle stops under the pips", barTop >= pipBottom - 1e-5f);
    Check("rows: the bar inside its rectangle", barTop < 2799.0f / 2880.0f && barBottom > 2814.0f / 2880.0f);
    Check("rows: the pips inside theirs", pipTop < 2713.0f / 2880.0f && pipBottom > 2771.0f / 2880.0f);
}

void TestFlat() {
    // 16:9: the bottom HUD laid out by the width (VR-UI-SINGLE-QUAD.md 3): the same widths up.
    const float wh = kFlat;
    Check("16:9: the bar kept", hh::QuadWhere(0.17f, FromBottom(0.0275f, wh), wh) > 0.99f);
    Check("16:9: the pips dropped", hh::Drop(0.15f, FromBottom(0.05f, wh), wh) > 0.5f);
    Check("16:9: the stance symbol dropped", hh::Drop(0.94f, FromBottom(0.05f, wh), wh) > 0.5f);
    Check("16:9: the low health line kept", hh::QuadWhere(0.5f, 0.59f, wh) > 0.99f);
    Check("16:9: the subtitles' band kept", hh::QuadWhere(0.5f, 0.9f, wh) > 0.99f);
    Check("wh: not known is 16:9", Near(hh::WidthOverHeight(0, 0), kFlat, 1e-6f) &&
                                      Near(hh::WidthOverHeight(2688, 2880), kTall, 1e-6f));
}

bool InRun(const hs::Run* runs, int n, float v) {
    for (int i = 0; i < n; ++i) {
        if (v > runs[i].v0 && v < runs[i].v1) return true;
    }
    return false;
}

void TestRuns() {
    hs::Run runs[hs::kMostCuts];
    const int n = hh::Runs(kTall, runs, hs::kMostCuts);
    Check("runs (tall): two left out", n == 2);
    Check("runs (tall): the top, to the prompt line", n >= 1 && runs[0].v0 == 0.0f && Near(runs[0].v1, 0.522f, 0.003f));
    Check("runs (tall): between the prompt line and the bottom prompts",
          n >= 2 && Near(runs[1].v0, 0.658f, 0.003f) && Near(runs[1].v1, 0.795f, 0.003f));
    for (const hh::Rect& r : hh::kKeep) {
        float v0 = 0.0f, v1 = 0.0f;
        hh::Rows(r, kTall, &v0, &v1);
        bool kept = true;
        for (float v = v0; v <= v1; v += 0.002f) kept = kept && !InRun(runs, n, v);
        Check("runs (tall): every keep rectangle's rows stay", kept);
    }
    const hs::Compose c = hs::MakeCompose(runs, n);
    Check("runs (tall): the composite about a third of the image", c.on && c.height > 0.3f && c.height < 0.4f);
    Check("runs (tall): the composite's last rows are the image's (the bar)", hs::ComposeV(c, 0.99f) > 0.96f);
    Check("runs (tall): its first rows are the prompt line's", Near(hs::ComposeV(c, 0.0f), runs[0].v1, 1e-4f));
    const int flat = hh::Runs(kFlat, runs, hs::kMostCuts);
    Check("runs (16:9): the top only", flat == 1 && runs[0].v0 == 0.0f && Near(runs[0].v1, 0.522f, 0.003f));
    Check("runs: none asked", hh::Runs(kTall, nullptr, 4) == 0 && hh::Runs(kTall, runs, 0) == 0);
}

hs::Headset Quest3() {
    const float eye0[4] = {-0.942f, 0.698f, 0.768f, -0.960f};
    const float eye1[4] = {-0.698f, 0.942f, 0.768f, -0.960f};
    return hs::FromViews(2688, 2880, eye0, eye1);
}

void TestPlan() {
    hs::Input whole;
    whole.gameWidth = 2688;
    whole.gameHeight = 2880;
    whole.headset = Quest3();
    whole.tiltDeg = -3.0f;
    const hs::Plan a = hs::Make(whole);
    hs::Input health = whole;
    health.runCount = hh::Runs(kTall, health.runs, hs::kMostCuts);
    health.keepBottom = true;
    const hs::Plan b = hs::Make(health);
    std::printf("whole:  %.1f x %.1f deg, tilt %.1f, bottom %.1f, top %.1f, corner %.1f, image %ux%u\n", a.widthDeg,
                a.heightDeg, a.tiltDeg, a.bottomDeg, a.topDeg, a.cornerDeg, a.image.swapWidth, a.image.swapHeight);
    std::printf("health: %.1f x %.1f deg, tilt %.1f, bottom %.1f, top %.1f, corner %.1f, image %ux%u\n", b.widthDeg,
                b.heightDeg, b.tiltDeg, b.bottomDeg, b.topDeg, b.cornerDeg, b.image.swapWidth, b.image.swapHeight);
    Check("plan: both made", a.ok && b.ok);
    Check("plan: the same width (the kept rows keep their size)", Near(a.widthDeg, b.widthDeg, 0.05f));
    Check("plan: the bottom edge about where it was (the bar does not move; raised for the corners only)",
          b.bottomDeg <= a.bottomDeg + 0.01f && b.bottomDeg > a.bottomDeg - 2.0f);
    Check("plan: shorter by the rows left out", b.heightDeg < 0.5f * a.heightDeg && b.compose.on);
    Check("plan: its middle lowered (the rows left out come off the top)",
          b.tiltDeg < a.tiltDeg - 5.0f && b.keptBottom && !a.keptBottom);
    Check("plan: the whole quad under the horizon (the middle of the view clear)", b.tiltDeg + 0.5f * b.heightDeg < 0.0f);
    Check("plan: every edge and corner still within the limit", b.edgesOk);
    Check("plan: a smaller image", b.image.swapHeight < a.image.swapHeight && b.image.swapWidth <= a.image.swapWidth);
    // Sized by hand (hud_width_deg): never narrowed, the bottom kept all the same.
    hs::Input byHand = health;
    byHand.widthDeg = 40.0f;
    hs::Input byHandWhole = whole;
    byHandWhole.widthDeg = 40.0f;
    const hs::Plan d = hs::Make(byHand), e = hs::Make(byHandWhole);
    Check("plan: by hand: its width, its bottom", Near(d.widthDeg, 40.0f, 0.01f) && Near(d.bottomDeg, e.bottomDeg, 0.1f) &&
                                                      d.keptBottom);
    hs::Input noRuns = whole;
    noRuns.keepBottom = true;
    const hs::Plan c = hs::Make(noRuns);
    Check("plan: keepBottom without a composite changes nothing", Near(c.tiltDeg, a.tiltDeg, 1e-4f) &&
                                                                     Near(c.widthDeg, a.widthDeg, 1e-4f) && !c.keptBottom);
    Check("plan: a different plan for the log", !hs::SamePlan(a, b));
}

void TestMap() {
    const float wh = kTall;
    Check("cell: the bar's row kept in part", hh::CellKeep(35, 5, wh) > 0.2f);
    Check("cell: the view's middle not kept", hh::CellKeep(10, 16, wh) == 0.0f);
    Check("cell: the prompt line's middle kept", hh::CellKeep(20, 16, wh) > 0.9f);
    Check("cell kind: a pip's cell dropped", hh::CellKind(34, 5, wh) == 2);
    Check("cell kind: the stance corner dropped", hh::CellKind(34, 30, wh) == 2);
    Check("cell kind: the prompt line kept", hh::CellKind(20, 16, wh) == 1);
    Check("cell kind: the sky the world's", hh::CellKind(3, 16, wh) == 0);
    hud::UiMap m;
    float cells[hud::kMapRows * hud::kMapCols] = {};
    cells[34 * hud::kMapCols + 5] = 1.0f;   // a pip
    cells[20 * hud::kMapCols + 16] = 1.0f;  // the prompt line
    m.Add(cells, hud::kMapCols);
    char text[hud::kMapRows * (hud::kMapCols + 1) + 1];
    int first = -1, last = -1;
    const int n = hh::MapRectsText(m, wh, text, sizeof(text), &first, &last);
    std::printf("rects on the map (rows %d-%d): %s\n", first, last, text);
    Check("map text: written", n > 0 && first >= 19 && first <= 20 && last == 35);
    Check("map text: the pip with UI dropped", std::strchr(text, 'X') != nullptr);
    Check("map text: the prompt line with UI kept", std::strchr(text, '#') != nullptr);
    Check("map text: the sky left out", std::strlen(text) < static_cast<size_t>(hud::kMapRows * (hud::kMapCols + 1)) / 2);
}

// Tight cutouts (fix/hud-cutouts): the rectangles fit what was measured, and the gates keep the
// element's own pixels and drop the world the low-health look changed under them.
void TestTight() {
    const float wh = kTall;
    float v0 = 0.0f, v1 = 0.0f;
    // The bar [snap hud_092312_688_0194_ui.png]: red at u 0.095-0.251, 0.024-0.031 widths up.
    hh::Rows(hh::kKeep[0], wh, &v0, &v1);
    // Measured rows 2798 to 2815 of 2880: a margin of 4 to 20 rows each side.
    Check("tight: the bar's rows round it, a few rows of margin", v0 * 2880.0f <= 2798.0f - 4.0f &&
                                                                     v0 * 2880.0f >= 2798.0f - 20.0f &&
                                                                     v1 * 2880.0f >= 2815.0f + 4.0f &&
                                                                     v1 * 2880.0f <= 2815.0f + 20.0f);
    Check("tight: the bar measured inside", hh::kKeep[0].u0 <= 0.095f && hh::kKeep[0].a <= 0.024f && hh::kKeep[0].b >= 0.031f);
    Check("tight: the bar's rectangle at most 0.016 widths tall (was 0.021)", hh::kKeep[0].b - hh::kKeep[0].a <= 0.016f);
    Check("tight: the bar's rectangle starts just left of it (was u 0.03)", hh::kKeep[0].u0 >= 0.07f);
    Check("tight: the bar grown by upgrades still inside", hh::kKeep[0].u1 >= 0.45f);
    // The prompt line ["LOW HEALTH! PRESS (+) TO HEAL." in hud_092402_686_0199_swap.png: u 0.34-0.69].
    Check("tight: the low health line inside, whole", hh::kKeep[2].u0 <= 0.31f && hh::kKeep[2].u1 >= 0.72f &&
                                                          hh::kKeep[2].a <= 0.56f && hh::kKeep[2].b >= 0.62f);
    Check("tight: the prompt line's rectangle smaller than before (0.50 x 0.10)",
          (hh::kKeep[2].u1 - hh::kKeep[2].u0) * (hh::kKeep[2].b - hh::kKeep[2].a) < 0.5f * 0.10f - 0.01f);
    Check("tight: each keep rectangle has a gate", hh::kKeep[0].gate == hh::Gate::Cover && hh::kKeep[1].gate == hh::Gate::Ink &&
                                                       hh::kKeep[2].gate == hh::Gate::Ink);
    // The gates on colours (straight alpha over the scene).
    const hh::Rgb grass = {0.55f, 0.52f, 0.30f}, sky = {0.30f, 0.50f, 0.85f}, sand = {0.85f, 0.80f, 0.65f};
    const auto over = [](const hh::Rgb& pre, const hh::Rgb& ui, float a) {
        return hh::Rgb{pre.r + a * (ui.r - pre.r), pre.g + a * (ui.g - pre.g), pre.b + a * (ui.b - pre.b)};
    };
    const hh::Rgb white = {0.97f, 0.97f, 0.97f}, barRed = {0.75f, 0.12f, 0.10f}, vignette = {0.55f, 0.02f, 0.02f};
    for (const hh::Rgb& pre : {grass, sky, sand}) {
        Check("ink: white text kept (opaque)", hh::InkGate(pre, over(pre, white, 1.0f), hh::kCutInk) > 0.99f);
        Check("ink: white text's anti-aliased edge kept (a 0.3)", hh::InkGate(pre, over(pre, white, 0.3f), hh::kCutInk) > 0.99f);
        const float lum = 0.3f * pre.r + 0.59f * pre.g + 0.11f * pre.b;
        const hh::Rgb grey = {0.8f * (pre.r + 0.5f * (lum - pre.r)), 0.8f * (pre.g + 0.5f * (lum - pre.g)),
                              0.8f * (pre.b + 0.5f * (lum - pre.b))};
        Check("ink: the world greyed and darkened (the low-health look) dropped", hh::InkGate(pre, grey, hh::kCutInk) < 0.01f);
        Check("ink: the world tinted red dropped", hh::InkGate(pre, over(pre, vignette, 0.3f), hh::kCutInk) < 0.01f);
        Check("ink: the world darkened dropped", hh::InkGate(pre, hh::Rgb{pre.r * 0.7f, pre.g * 0.7f, pre.b * 0.7f}, hh::kCutInk) < 0.01f);
        Check("cover: the bar's red kept", hh::CoverGate(pre, over(pre, barRed, 1.0f), hh::kCutBar) > 0.99f);
        Check("cover: the red look at 0.3 dropped", hh::CoverGate(pre, over(pre, vignette, 0.3f), hh::kCutBar) < 0.01f);
        Check("cover: the bar's white trim kept", hh::CoverGate(pre, over(pre, white, 1.0f), hh::kCutBar) > 0.99f);
    }
    Check("gates: level 0 lets everything through", hh::GateAt(0.0f, 0.0f) == 1.0f &&
                                                       hh::InkGate(grass, sky, 0.0f) == 1.0f && hh::CoverGate(grass, sky, 0.0f) == 1.0f);
    // Where: the prompt line's world goes, its text stays; the bar's rectangle by its own gate; outside
    // the rectangles nothing changes (the eyes' share is decided as before).
    const float lum = 0.3f * grass.r + 0.59f * grass.g + 0.11f * grass.b;
    const hh::Rgb grey = {grass.r + 0.5f * (lum - grass.r), grass.g + 0.5f * (lum - grass.g), grass.b + 0.5f * (lum - grass.b)};
    Check("share: the prompt line's greyed grass cut", hh::GateShare(0.6f, 0.59f, wh, grass, grey, hh::kCutInk, hh::kCutBar) < 0.01f);
    Check("share: the prompt line's text kept",
          hh::GateShare(0.6f, 0.59f, wh, grass, over(grass, white, 1.0f), hh::kCutInk, hh::kCutBar) > 0.99f);
    Check("share: the bar kept in its rectangle",
          hh::GateShare(0.17f, 0.9745f, wh, grass, over(grass, barRed, 1.0f), hh::kCutInk, hh::kCutBar) > 0.99f);
    Check("share: the red look in the bar's rectangle cut",
          hh::GateShare(0.35f, 0.9745f, wh, grass, over(grass, vignette, 0.3f), hh::kCutInk, hh::kCutBar) < 0.01f);
    Check("share: outside the rectangles untouched", hh::GateShare(0.5f, 0.3f, wh, grass, grey, hh::kCutInk, hh::kCutBar) == 1.0f);
    Check("share: no gates, as before", hh::GateShare(0.6f, 0.59f, wh, grass, grey, 0.0f, 0.0f) == 1.0f);
    Check("levels: 0 none, held, not a number the default", hh::CutLevel(-1.0f, 0.6f) == 0.0f &&
                                                              Near(hh::CutLevel(2.0f, 0.6f), hh::kMostCut, 1e-6f) &&
                                                              Near(hh::CutLevel(NAN, 0.6f), 0.6f, 1e-6f));
}

std::string ReadShader() {
    std::ifstream file(std::string(TSUSHIMAVR_SOURCE_DIR) + "/shaders/hud.hlsl", std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

void TestShader() {
    const std::string text = ReadShader();
    Check("shader: hud.hlsl is there", !text.empty());
    char want[128];
    for (const hh::Rect& r : hh::kKeep) {
        if (r.bottom) {
            std::snprintf(want, sizeof(want), "KeepIn(uv, Bottom(float4(%.2f, %.3f, %.2f, %.3f), wh))", r.u0, r.a, r.u1, r.b);
        } else {
            std::snprintf(want, sizeof(want), "KeepIn(uv, float4(%.2f, %.2f, %.2f, %.2f))", r.u0, r.a, r.u1, r.b);
        }
        if (text.find(want) == std::string::npos) std::printf("  not in hud.hlsl: %s\n", want);
        Check("shader: each keep rectangle as in HudHealth.h", text.find(want) != std::string::npos);
    }
    for (const hh::Rect& r : hh::kDrop) {
        std::snprintf(want, sizeof(want), "DropIn(uv, Bottom(float4(%.2f, %.3f, %.2f, %.3f), wh))", r.u0, r.a, r.u1, r.b);
        if (text.find(want) == std::string::npos) std::printf("  not in hud.hlsl: %s\n", want);
        Check("shader: each drop rectangle as in HudHealth.h", r.bottom && text.find(want) != std::string::npos);
    }
    std::snprintf(want, sizeof(want), "smoothstep(0.0, %.3f, Outside(uv, rect))", hh::kKeepFeather);
    Check("shader: the keep margin", text.find(want) != std::string::npos);
    Check("shader: the drops hard", text.find("1.0 - step(0.0, Outside(uv, rect))") != std::string::npos);
    Check("shader: the bottom rows in widths", text.find("float4(r.x, 1.0 - r.w * wh, r.z, 1.0 - r.y * wh)") != std::string::npos);
    const size_t cutAdd = text.find("float4 cutAdd;");
    const size_t health = text.find("float4 health;");
    Check("shader: health after cutAdd (constants 36 to 39)", cutAdd != std::string::npos && health != std::string::npos &&
                                                                  health > cutAdd && text.find("float4", cutAdd + 6) == health);
    Check("shader: the drops out of every pass", text.find("where = where * (1.0 - dropH);") != std::string::npos);
    Check("shader: the keep only for the single quad", text.find("where = lerp(where, keepH, healthOn * step(1.5, info.w));") !=
                                                           std::string::npos);
    Check("shader: the gates as in HudHealth.h (kCutSoft 0.2)",
          std::fabs(hh::kCutSoft - 0.2f) < 1e-6f &&
              text.find("smoothstep(health.z, health.z + 0.2, ownMin)") != std::string::npos &&
              text.find("smoothstep(health.w, health.w + 0.2, least)") != std::string::npos);
    Check("shader: the gates by rectangle, over the keep",
          text.find("float gated = saturate(max(keepBar * coverGate, keepText * inkGate) / max(keepH, 0.0001));") !=
              std::string::npos);
    Check("shader: the gates on the single quad's pass only (not the eyes, the probe, the map)",
          text.find("float quadCut = healthOn * step(1.5, info.w) * (1.0 - step(0.5, mask.w)) * step(0.0001, keepH) * useMask;") !=
              std::string::npos &&
              text.find("keep = keep * lerp(1.0, gated, quadCut);") != std::string::npos);
    Check("shader: the bar's rectangle is the cover one",
          text.find("float keepBar = KeepIn(uv, Bottom(float4(0.08, 0.020, 0.45, 0.035), wh));") != std::string::npos);
    Check("shader: the keep before the eyes take the rest",
          text.find("where = lerp(where, keepH") < text.find("where = lerp(where, 1.0 - where, saturate(mask.w));"));
}

}  // namespace

int main() {
    TestMeasured();
    TestFlat();
    TestRuns();
    TestPlan();
    TestMap();
    TestTight();
    TestShader();
    std::printf("hud_health_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
