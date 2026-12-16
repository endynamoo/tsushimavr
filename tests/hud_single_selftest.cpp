// Offline checks for the single flat HUD quad (src/xr/HudSingle.h; vr_ui.txt hud_layout single):
// the headset's numbers, the comfort limit, the quad's size and angles, the texture's size, for
// Quest 3 (Virtual Desktop, native stereo), a 16:9 source, a 0.93:1 source, a band, other FOVs;
// and vr_ui.txt's new words.
//
//   build\bin\hud_single_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>

#include "xr/HudLayout.h"
#include "xr/HudSingle.h"
#include "xr/VrUi.h"

using namespace tsv;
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

// Quest 3 through Virtual Desktop (tsushimavr.log 2026-12-15 15:43:12: views' fov, the eye
// swapchains 2688 x 2880).
hs::Headset Quest3() {
    const float eye0[4] = {-0.942f, 0.698f, 0.768f, -0.960f};
    const float eye1[4] = {-0.698f, 0.942f, 0.768f, -0.960f};
    return hs::FromViews(2688, 2880, eye0, eye1);
}

void Print(const char* name, const hs::Plan& p) {
    std::printf("%-26s src %4.0fx%4.0f  %5.1f x %5.1f deg  %.2f x %.2f m  side %.1f top %.1f bottom %.1f corner %.1f "
                "(limit %.1f)  text %.2f deg  image %ux%u (drawn %ux%u, %u mips, lod %.2f)\n",
                name, p.srcWidthPx, p.srcHeightPx, p.widthDeg, p.heightDeg, p.widthM, p.heightM, p.sideDeg, p.topDeg,
                p.bottomDeg, p.cornerDeg, p.edgeLimitDeg, p.textDeg, p.image.swapWidth, p.image.swapHeight,
                p.image.width, p.image.height, p.image.mips, p.image.lod);
}

void HeadsetNumbers() {
    const hs::Headset q = Quest3();
    Check("quest3 known", hs::Known(q));
    // The narrowest half-view both eyes see: 0.698 rad (40 deg) inward.
    Check("quest3 left (both eyes)", Near(q.tanLeft, std::tan(0.698f), 1e-4f));
    Check("quest3 right (both eyes)", Near(q.tanRight, std::tan(0.698f), 1e-4f));
    Check("quest3 span x", Near(q.spanX, std::tan(0.942f) + std::tan(0.698f), 1e-4f));
    // 2688 / (1.369 + 0.839) = 1217 px a radian = 21.2 px a degree (the research's number).
    Check("quest3 px per deg", Near(hs::PxPerRad(q) * hs::kDeg, 21.2f, 0.15f));
    // 40 deg - 5 margin = 35: the owner's limit.
    Check("quest3 edge limit", Near(hs::EdgeLimitDeg(q), 35.0f, 0.1f));
    // A narrower headset (half-views of 35 deg) brings the limit in to 30.
    const float n[4] = {-35.0f * hs::kDeg, 35.0f * hs::kDeg, 35.0f * hs::kDeg, -35.0f * hs::kDeg};
    const hs::Headset narrow = hs::FromViews(1832, 1920, n, n);
    Check("narrow edge limit", Near(hs::EdgeLimitDeg(narrow), 30.0f, 0.1f));
    // A wide one never past 35; an unknown one 35.
    const float w[4] = {-60.0f * hs::kDeg, 60.0f * hs::kDeg, 55.0f * hs::kDeg, -55.0f * hs::kDeg};
    Check("wide edge limit", Near(hs::EdgeLimitDeg(hs::FromViews(2448, 2448, w, w)), 35.0f, 0.01f));
    Check("unknown edge limit", Near(hs::EdgeLimitDeg(hs::Headset{}), 35.0f, 0.01f));
    Check("unknown px", hs::PxPerRad(hs::Headset{}) == 0.0f);
}

// Every plan: corners and edges in the limit (auto), the right shape, the texture within the
// source's pixels and kMostSwap, never empty.
void Sound(const char* name, const hs::Plan& p, const hs::Input& in) {
    std::string n(name);
    Check((n + " ok").c_str(), p.ok);
    if (p.autoSize) Check((n + " corners in the limit").c_str(), p.edgesOk && p.cornerDeg <= p.edgeLimitDeg + 0.01f);
    Check((n + " shape").c_str(), Near(p.heightM / p.widthM, p.srcHeightPx / p.srcWidthPx, 1e-3f));
    Check((n + " image shape").c_str(),
          Near(static_cast<float>(p.image.swapHeight) / p.image.swapWidth, p.aspect, 2.0f / p.image.swapWidth + 1e-3f));
    Check((n + " image within source").c_str(), p.image.swapWidth <= static_cast<uint32_t>(p.srcWidthPx + 0.5f));
    Check((n + " image within most").c_str(), p.image.swapWidth <= hs::kMostSwap && p.image.swapHeight <= hs::kMostSwap);
    Check((n + " drawn at least shown").c_str(),
          p.image.width >= p.image.swapWidth && p.image.height + 1 >= p.image.swapHeight);
    if (!in.sharp) Check((n + " old: one level").c_str(), p.image.mips == 1 && p.image.width == p.image.swapWidth);
}

void Quest3Tall() {
    // Native stereo's UI target, the whole image (the default hud_src).
    hs::Input in;
    in.gameWidth = 2688;
    in.gameHeight = 2880;
    in.headset = Quest3();
    in.sharp = true;
    const hs::Plan p = hs::Make(in);
    Print("quest3 0.93:1 whole", p);
    Sound("tall", p, in);
    Check("tall aspect", Near(p.aspect, 2880.0f / 2688.0f, 1e-4f));
    Check("tall auto", p.autoSize);
    // The farthest corner is at the limit (the widest that fits).
    Check("tall corner at the limit", Near(p.cornerDeg, 35.0f, 0.05f));
    // The tilt puts the bottom further than the top.
    Check("tall bottom past top", p.bottomDeg > p.topDeg);
    // The texture: the quad's own eye pixels (2 tan(w/2) x 1217), far under the 2688 source.
    const float want = 2.0f * std::tan(0.5f * p.widthDeg * hs::kDeg) * hs::PxPerRad(in.headset);
    Check("tall image = eye pixels", Near(static_cast<float>(p.image.swapWidth), std::ceil(want), 1.0f));
    Check("tall drawn at source", p.image.width == 2688 && p.image.height == 2880);
    Check("tall lod > 1", p.image.lod > 1.0f && p.image.mips > 2);
    // A band of it (hud_src 0 0.24 1 0.76): 16:9-ish, wider, bigger text.
    in.src[1] = 0.2375f;
    in.src[3] = 0.7625f;
    const hs::Plan b = hs::Make(in);
    Print("quest3 band v .24-.76", b);
    Sound("band", b, in);
    Check("band aspect 16:9", Near(b.aspect, 0.5625f, 0.002f));
    Check("band wider", b.widthDeg > p.widthDeg + 5.0f);
    Check("band text bigger", b.textDeg > p.textDeg);
}

void Flat16x9() {
    hs::Input in;
    in.gameWidth = 2560;
    in.gameHeight = 1440;
    in.headset = Quest3();
    const hs::Plan p = hs::Make(in);
    Print("quest3 16:9 old", p);
    Sound("16:9", p, in);
    Check("16:9 aspect", Near(p.aspect, 0.5625f, 1e-4f));
    // Wide but in the limit: about 60 deg (the research's ~60 to 63).
    Check("16:9 width", p.widthDeg > 55.0f && p.widthDeg < 66.0f);
    // Text: 18 px of 1440 at ~60 deg: about half a degree (the research's 0.44 to 0.54).
    Check("16:9 text", p.textDeg > 0.4f && p.textDeg < 0.6f && !p.textOk);
    // Old texture: drawn straight at the runtime's size.
    Check("16:9 old single level", p.image.mips == 1);
    // A 1280 x 720 flat game: the texture never more than its 1280 px.
    in.gameWidth = 1280;
    in.gameHeight = 720;
    in.sharp = true;
    const hs::Plan s = hs::Make(in);
    Print("quest3 720p sharp", s);
    Sound("720p", s, in);
    Check("720p capped at source", s.image.swapWidth == 1280 && s.image.lod == 0.0f);
}

void Overrides() {
    hs::Input in;
    in.gameWidth = 2688;
    in.gameHeight = 2880;
    in.headset = Quest3();
    in.widthDeg = 40.0f;
    hs::Plan p = hs::Make(in);
    Check("width word", Near(p.widthDeg, 40.0f, 0.01f) && !p.autoSize);
    Check("width 1.4 m", Near(p.widthM, 2.0f * 1.4f * std::tan(20.0f * hs::kDeg), 1e-3f));
    in.widthDeg = 0.0f;
    in.heightDeg = 50.0f;
    p = hs::Make(in);
    Check("height word", Near(p.heightDeg, 50.0f, 0.01f));
    // Too wide by hand: kept, but logged as past the limit.
    in.heightDeg = 0.0f;
    in.widthDeg = 100.0f;
    p = hs::Make(in);
    Check("too wide by hand flagged", !p.edgesOk);
    // A distance changes metres, not angles.
    in.widthDeg = 0.0f;
    in.distance = 2.0f;
    const hs::Plan far = hs::Make(in);
    in.distance = 1.0f;
    const hs::Plan nearP = hs::Make(in);
    Check("distance keeps angles", Near(far.widthDeg, nearP.widthDeg, 0.01f) && Near(far.widthM, 2.0f * nearP.widthM, 1e-3f));
    // A tilt of 0: top and bottom alike, a little wider allowed.
    in.distance = 1.4f;
    in.tiltDeg = 0.0f;
    const hs::Plan level = hs::Make(in);
    Check("level top = bottom", Near(level.topDeg, level.bottomDeg, 0.01f));
    in.tiltDeg = -6.0f;
    Check("tilt costs size", hs::Make(in).widthDeg < level.widthDeg);
    // A bad source rect: all of it.
    in.src[0] = 0.6f;
    in.src[2] = 0.5f;
    p = hs::Make(in);
    Check("bad rect: whole", p.src[0] == 0.0f && p.src[2] == 1.0f);
    // No game image yet: no plan.
    hs::Input none;
    Check("no game: no plan", !hs::Make(none).ok);
    // No headset yet: 1600 wide, the limit 35.
    hs::Input noHead;
    noHead.gameWidth = 2560;
    noHead.gameHeight = 1440;
    p = hs::Make(noHead);
    Check("no headset: 1600", p.ok && p.image.swapWidth == 1600 && Near(p.edgeLimitDeg, 35.0f, 0.01f));
}

void OtherFovs() {
    // Index-like (wide, 1:1 eyes) and a narrow headset: always in the limit, the texture by its pixels.
    const float wide[4] = {-54.0f * hs::kDeg, 50.0f * hs::kDeg, 52.0f * hs::kDeg, -55.0f * hs::kDeg};
    const float narrow[4] = {-35.0f * hs::kDeg, 35.0f * hs::kDeg, 35.0f * hs::kDeg, -35.0f * hs::kDeg};
    const struct {
        const char* name;
        const float* fov;
        uint32_t w, h;
    } cases[] = {{"wide 2016x2224", wide, 2016, 2224}, {"narrow 1832x1920", narrow, 1832, 1920}};
    for (const auto& c : cases) {
        for (int tall = 0; tall < 2; ++tall) {
            hs::Input in;
            in.gameWidth = tall ? 2688 : 2560;
            in.gameHeight = tall ? 2880 : 1440;
            in.headset = hs::FromViews(c.w, c.h, c.fov, c.fov);
            in.sharp = tall != 0;
            const hs::Plan p = hs::Make(in);
            Print(c.name, p);
            Sound(c.name, p, in);
        }
    }
    // The narrow one: a smaller quad than Quest 3's for the same source.
    hs::Input a, b;
    a.gameWidth = b.gameWidth = 2560;
    a.gameHeight = b.gameHeight = 1440;
    a.headset = Quest3();
    b.headset = hs::FromViews(1832, 1920, narrow, narrow);
    Check("narrow smaller", hs::Make(b).widthDeg < hs::Make(a).widthDeg);
}

void Words() {
    vrui::Settings s = vrui::Parse(true, "on\n");
    Check("default single", s.hudSingle && s.hudWidthDeg == 0.0f && s.hudTilt == -3.0f && s.hudDistance == 1.4f);
    Check("default compose auto, no gaps", s.hudComposeAuto && s.hudGaps[1] <= s.hudGaps[0]);
    Check("default src whole", s.hudSrc[0] == 0.0f && s.hudSrc[1] == 0.0f && s.hudSrc[2] == 1.0f && s.hudSrc[3] == 1.0f);
    Check("base single layout", vrui::HudBase(s).layout == hud::kLayoutSingle);
    s = vrui::Parse(true, "hud_layout parts\n");
    Check("parts word", !s.hudSingle && s.understood && vrui::HudBase(s).layout == 1);
    s = vrui::Parse(true, "hud_layout single hud_distance 2 hud_width_deg 55 hud_tilt -10 hud_src 0 0.25 1 0.75\n");
    Check("words understood", s.understood);
    Check("distance word", s.hudDistance == 2.0f && vrui::HudBase(s).distance == 2.0f);
    Check("width word", s.hudWidthDeg == 55.0f);
    Check("tilt word", s.hudTilt == -10.0f && vrui::HudBase(s).tilt == -10.0f);
    Check("src word", s.hudSrc[1] == 0.25f && s.hudSrc[3] == 0.75f);
    s = vrui::Parse(true, "hud_src 0 0.8 1 0.7\n");
    Check("bad src not understood", !s.understood && s.hudSrc[1] == 0.0f && s.hudSrc[3] == 1.0f);
    s = vrui::Parse(true, "hud_height_deg 40 hud_texture sharp\n");
    Check("height word", s.hudHeightDeg == 40.0f && s.understood && vrui::SharpHud(s));
    // Without vr_ui.txt the HUD is as before (hud.txt's parts).
    Check("no file: parts", vrui::HudBase(vrui::Parse(false, "")).layout == 1);
    // hud.txt layout = 2 is the single quad too; Valid keeps it.
    Check("hud.txt layout 2", hud::Parse("layout = 2\n").layout == hud::kLayoutSingle);
    Check("hud.txt layout 0", hud::Parse("layout = 0\n").layout == 0);
    hud::Settings h;
    h.layout = 7;
    Check("valid clamps", hud::Valid(h).layout == hud::kLayoutSingle);
    // hud_gaps, hud_compose, and FromSettings carrying the words.
    s = vrui::Parse(true, "hud_gaps 0.15 0.8\n");
    Check("gaps word", s.understood && s.hudGaps[0] == 0.15f && s.hudGaps[1] == 0.8f);
    {
        const hs::Input g = hs::FromSettings(s, 2688, 2880, Quest3());
        Check("gaps carried", g.runCount == 1 && g.runs[0].v0 == 0.15f && g.runs[0].v1 == 0.8f);
    }
    s = vrui::Parse(true, "hud_gaps 0.15 0.8 hud_compose whole\n");
    Check("whole drops gaps", !s.hudComposeAuto && hs::FromSettings(s, 2688, 2880, Quest3()).runCount == 0);
    Check("linger default", Near(vrui::Parse(true, "on\n").hudLinger, 2.5f, 1e-6f));
    Check("linger word", Near(vrui::Parse(true, "hud_linger 4\n").hudLinger, 4.0f, 1e-6f) &&
                             Near(vrui::Parse(true, "hud_linger 40\n").hudLinger, 10.0f, 1e-6f));
    Check("follow defaults (the owner, 08:40)", Near(s.hudTurn, 20.0f, 1e-6f) && Near(s.hudSettle, 1.5f, 1e-6f));
    Check("bad gaps", !vrui::Parse(true, "hud_gaps 0.8 0.15\n").understood);
    s = vrui::Parse(true, "hud_width_deg 50 hud_src 0.1 0.2 0.9 0.8\n");
    const hs::Input in = hs::FromSettings(s, 2688, 2880, Quest3());
    Check("from settings", in.widthDeg == 50.0f && in.src[0] == 0.1f && in.src[3] == 0.8f && in.sharp);  // sharp: vr_ui.txt's default
}

// A reading of the UI's map with UI in `rows` [r0, r1) at the right side (the meter), the rest empty.
struct Cells {
    float v[hud::kMapRows * hud::kMapCols] = {};
    void Rows(int r0, int r1, float value = 0.5f) {
        for (int r = r0; r < r1; ++r)
            for (int c = 24; c < 30; ++c) v[r * hud::kMapCols + c] = value;
    }
};

void Composite() {
    // Two runs left out of the tall image: the top third (the 08:22 run had no UI above v 0.36)
    // and a band in the middle.
    const hs::Run runs[] = {{0.0f, 0.36f}, {0.50f, 0.64f}};
    const hs::Compose c = hs::MakeCompose(runs, 2);
    Check("compose on", c.on && c.cuts == 2);
    Check("compose height", Near(c.height, 1.0f - 0.36f - 0.14f, 1e-5f));
    // The first kept row is the run's end; 1:1 inside each piece; the last is 1.
    Check("compose starts after the top run", Near(hs::ComposeV(c, 0.0f), 0.36f, 1e-5f));
    Check("compose ends at 1", Near(hs::ComposeV(c, 1.0f), 1.0f, 1e-5f));
    const float d = 1e-3f;
    Check("compose 1:1", Near((hs::ComposeV(c, 0.1f + d) - hs::ComposeV(c, 0.1f)) / (d * c.height), 1.0f, 1e-3f) &&
                             Near((hs::ComposeV(c, 0.9f + d) - hs::ComposeV(c, 0.9f)) / (d * c.height), 1.0f, 1e-3f));
    // Just under and at the middle cut: 0.50 then 0.64.
    const float cut = c.cutAt[1] / c.height;
    Check("compose middle seam", Near(hs::ComposeV(c, cut - 1e-4f), 0.50f, 1e-3f) &&
                                     Near(hs::ComposeV(c, cut), 0.64f, 1e-4f));
    // Never a left-out row; never back up (no swap).
    float last = -1.0f;
    bool ordered = true, inside = true;
    for (int i = 0; i <= 2000; ++i) {
        const float v = hs::ComposeV(c, i / 2000.0f);
        ordered = ordered && v >= last;
        inside = inside && !(v > 0.0f + 1e-4f && v < 0.36f - 1e-4f) && !(v > 0.50f + 1e-4f && v < 0.64f - 1e-4f);
        last = v;
    }
    Check("compose never swaps", ordered);
    Check("compose never shows a left-out row", inside);
    // Small runs stay; overlaps are one; at most kMostCuts, the tallest.
    const hs::Run small[] = {{0.40f, 0.45f}};
    Check("small run stays", !hs::MakeCompose(small, 1).on);
    const hs::Run many[] = {{0.0f, 0.1f}, {0.2f, 0.32f}, {0.4f, 0.55f}, {0.6f, 0.72f}, {0.8f, 0.95f}, {0.2f, 0.3f}};
    const hs::Compose m = hs::MakeCompose(many, 6);
    Check("at most four cuts", m.cuts == hs::kMostCuts);
    Check("the shortest dropped", m.left[0].v0 > 0.1f && Near(m.left[0].v0, 0.2f, 1e-6f));
    Check("cuts top to bottom", m.left[0].v0 < m.left[1].v0 && m.left[1].v0 < m.left[2].v0 && m.left[2].v0 < m.left[3].v0);
    // Identity when off.
    const hs::Compose off;
    Check("off identity", !off.on && Near(hs::ComposeV(off, 0.37f), 0.37f, 1e-6f));
    // A run at the bottom edge.
    const hs::Run bottom[] = {{0.8f, 1.0f}};
    const hs::Compose cb = hs::MakeCompose(bottom, 1);
    Check("bottom run", cb.on && Near(cb.height, 0.8f, 1e-6f) && Near(hs::ComposeV(cb, 1.0f), 1.0f, 1e-5f) &&
                            Near(hs::ComposeV(cb, 0.999f), 0.7992f, 1e-3f));
    // The plan with the top third left out: wider than the whole tall image, and 1:1 (the shape).
    hs::Input in;
    in.gameWidth = 2688;
    in.gameHeight = 2880;
    in.headset = Quest3();
    in.sharp = true;
    const hs::Plan whole = hs::Make(in);
    in.runs[0] = {0.0f, 0.36f};
    in.runCount = 1;
    const hs::Plan p = hs::Make(in);
    Print("quest3 top third out", p);
    Sound("composite", p, in);
    Check("composite height px", Near(p.srcHeightPx, 2880.0f * 0.64f, 0.5f));
    Check("composite wider", p.widthDeg > whole.widthDeg + 3.0f);
    Check("composite drawn 1:1", p.image.width == 2688 && p.image.height == static_cast<uint32_t>(2880 * 0.64f + 0.5f));
}

void Rows() {
    // The 08:22 run: UI at the bottom (rows 30-36: the meter) and a prompt (row 27); never above.
    hs::RowsSeen seen;
    Cells meter;
    meter.Rows(30, 36);
    meter.Rows(27, 28);
    hs::Run runs[hs::kMostCuts];
    for (int i = 0; i < hs::kLeastReadings - 1; ++i) seen.Add(meter.v, hud::kMapCols);
    Check("rows: none before enough readings", hs::EmptyRuns(seen, runs, hs::kMostCuts) == 0);
    seen.Add(meter.v, hud::kMapCols);
    int n = hs::EmptyRuns(seen, runs, hs::kMostCuts);
    // Kept: 26-28 and 29-36 with the margin (26..36): left out 0..26.
    Check("rows: the top left out", n == 1 && Near(runs[0].v0, 0.0f, 1e-6f) && Near(runs[0].v1, 26.0f / hud::kMapRows, 1e-5f));
    // A wash (a menu: UI everywhere) is skipped and keeps nothing.
    Cells wash;
    wash.Rows(0, 36);
    for (int r = 0; r < hud::kMapRows; ++r)
        for (int c = 0; c < hud::kMapCols; ++c) wash.v[r * hud::kMapCols + c] = 0.5f;
    Check("rows: a wash adds nothing", !seen.Add(wash.v, hud::kMapCols) && seen.skipped == 1);
    Check("rows: a wash changes nothing", hs::EmptyRuns(seen, runs, hs::kMostCuts) == 1);
    // The objective at the top (rows 1-3) once: kept from then on; the run left out shrinks to 5..26.
    Cells top;
    top.Rows(1, 4);
    Check("rows: new UI added", seen.Add(top.v, hud::kMapCols));
    n = hs::EmptyRuns(seen, runs, hs::kMostCuts);
    Check("rows: the top kept once seen", n == 1 && Near(runs[0].v0, 5.0f / hud::kMapRows, 1e-5f) &&
                                              Near(runs[0].v1, 26.0f / hud::kMapRows, 1e-5f));
    // Gone again: still kept (a row once seen stays).
    seen.Add(meter.v, hud::kMapCols);
    Check("rows: stays kept", hs::EmptyRuns(seen, runs, hs::kMostCuts) == 1 && Near(runs[0].v0, 5.0f / hud::kMapRows, 1e-5f));
    // No UI at all: nothing left out.
    hs::RowsSeen none;
    Cells empty;
    for (int i = 0; i < hs::kLeastReadings; ++i) none.Add(empty.v, hud::kMapCols);
    Check("rows: no UI, nothing left out", hs::EmptyRuns(none, runs, hs::kMostCuts) == 0);
    // The intensity and the wash.
    int lit = 0;
    bool isWash = false;
    const float sum = hs::Intensity(meter.v, hud::kMapCols, &lit, &isWash);
    Check("intensity", lit == 7 * 6 && Near(sum, 0.5f * 7 * 6, 1e-4f) && !isWash);
    hs::Intensity(wash.v, hud::kMapCols, &lit, &isWash);
    Check("intensity: wash", isWash);
}

void Presence() {
    const float step = hs::kMapEverSingleS, linger = 2.5f;
    hs::Presence p;
    // The HUD up for 2 s: whole images held.
    bool held = false;
    for (int i = 0; i < 8; ++i) held = p.Reading(20.0f, step, linger).hold || held;
    Check("presence: held while up", held && p.present && p.armed && !p.lingering);
    // The game fades it: under half the peak, the linger starts.
    hs::Presence::Step st = p.Reading(14.0f, step, linger);
    Check("presence: a small dip is no fade", !st.lingerStart && !p.lingering);
    st = p.Reading(8.0f, step, linger);
    Check("presence: the fade lingers", st.lingerStart && p.lingering && Near(p.Fade(linger), 1.0f, 1e-6f));
    // The clock: whole until 1.9 s, then fading, out at 2.5 s.
    p.Reading(0.0f, step, linger);
    p.Advance(1.0f, linger);
    Check("presence: whole at 1 s", Near(p.Fade(linger), 1.0f, 1e-6f));
    p.Advance(1.2f, linger);
    Check("presence: fading at 2.2 s", p.Fade(linger) > 0.0f && p.Fade(linger) < 1.0f);
    Check("presence: over at 2.5 s", p.Advance(0.4f, linger) && !p.lingering && p.Fade(linger) == 0.0f);
    // Nothing on the quad for 1 s, then the HUD back: it comes round.
    p.Advance(1.2f, linger);
    st = p.Reading(20.0f, step, linger);
    Check("presence: comes round", st.comeRound && p.rounds == 1);
    // Back during a linger: the linger ends at once, no come round (the quad was showing).
    for (int i = 0; i < 8; ++i) p.Reading(20.0f, step, linger);
    p.Reading(5.0f, step, linger);
    Check("presence: lingering again", p.lingering);
    p.Advance(0.5f, linger);
    st = p.Reading(19.0f, step, linger);
    Check("presence: back ends the linger", st.lingerBack && !p.lingering && !st.comeRound);
    // A menu (the HUD not drawn): no linger.
    p.Reading(4.0f, step, linger);
    p.Away(0.6f);
    Check("presence: away ends it", !p.lingering && !p.armed);
    // hud_linger 0: never lingers.
    hs::Presence q;
    for (int i = 0; i < 8; ++i) q.Reading(20.0f, step, 0.0f);
    Check("presence: linger 0", !q.Reading(1.0f, step, 0.0f).lingerStart && !q.lingering);
}

void Lead() {
    const float d = hs::kDeg;
    // The head 20 deg left of the anchor: a third of it, 7 deg.
    Check("lead: a share of the turn", Near(hs::LeadTarget(0.0f, 20.0f * d, 0.35f, 25.0f), 7.0f * d, 1e-4f));
    Check("lead: the other way", Near(hs::LeadTarget(0.0f, -20.0f * d, 0.35f, 25.0f), -7.0f * d, 1e-4f));
    // Clamped at hud_head_max.
    Check("lead: at most 25", Near(hs::LeadTarget(0.0f, 170.0f * d, 0.35f, 25.0f), 25.0f * d, 1e-4f));
    // Across the -180/180 seam: the short way.
    Check("lead: across the seam", Near(hs::LeadTarget(175.0f * d, -175.0f * d, 0.5f, 25.0f), 5.0f * d, 1e-3f));
    // 0: the body follow alone.
    Check("lead: share 0", hs::LeadTarget(0.0f, 30.0f * d, 0.0f, 25.0f) == 0.0f);
    // Eased: after 0.3 s about 63 %, after 2 s all of it; never past the target.
    hs::HeadLead lead;
    float l = 0.0f;
    for (int i = 0; i < 30; ++i) l = lead.Update(0.0f, 20.0f * d, 0.01f, 0.35f, 25.0f);
    Check("lead: eased (0.3 s)", Near(l / (7.0f * d), 0.63f, 0.02f));
    for (int i = 0; i < 200; ++i) l = lead.Update(0.0f, 20.0f * d, 0.01f, 0.35f, 25.0f);
    Check("lead: settled", Near(l, 7.0f * d, 1e-4f));
    // In a fight (0.15): smaller; the head back on the anchor: back to 0.
    for (int i = 0; i < 300; ++i) l = lead.Update(0.0f, 20.0f * d, 0.01f, 0.15f, 25.0f);
    Check("lead: in a fight", Near(l, 3.0f * d, 1e-4f));
    for (int i = 0; i < 300; ++i) l = lead.Update(0.0f, 0.0f, 0.01f, 0.35f, 25.0f);
    Check("lead: back to the anchor", std::fabs(l) < 1e-4f);
    // A long frame does not overshoot.
    hs::HeadLead jump;
    Check("lead: a long frame", jump.Update(0.0f, 20.0f * d, 5.0f, 0.35f, 25.0f) <= 7.0f * d + 1e-5f);
    // The words.
    vrui::Settings v = vrui::Parse(true, "on\n");
    Check("lead: defaults", Near(v.hudHeadFollow, 0.35f, 1e-6f) && Near(v.hudHeadFollowFight, 0.15f, 1e-6f) &&
                                Near(v.hudHeadMax, 25.0f, 1e-6f));
    v = vrui::Parse(true, "hud_head_follow 0.5 hud_head_follow_fight 0 hud_head_max 90\n");
    Check("lead: words", v.understood && Near(v.hudHeadFollow, 0.5f, 1e-6f) && v.hudHeadFollowFight == 0.0f &&
                             Near(v.hudHeadMax, 60.0f, 1e-6f));
    Check("lead: prompts game by default", !vrui::VrPrompts(vrui::Parse(true, "on\n")));
}

}  // namespace

int main() {
    HeadsetNumbers();
    Quest3Tall();
    Flat16x9();
    Overrides();
    OtherFovs();
    Words();
    Composite();
    Rows();
    Presence();
    Lead();
    std::printf("hud_single_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
