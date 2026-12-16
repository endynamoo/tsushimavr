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
    Check("gaps carried", hs::FromSettings(s, 2688, 2880, Quest3()).gapTop == 0.15f);
    s = vrui::Parse(true, "hud_gaps 0.15 0.8 hud_compose whole\n");
    Check("whole drops gaps", !s.hudComposeAuto && hs::FromSettings(s, 2688, 2880, Quest3()).gapTop < 0.0f);
    Check("bad gaps", !vrui::Parse(true, "hud_gaps 0.8 0.15\n").understood);
    s = vrui::Parse(true, "hud_width_deg 50 hud_src 0.1 0.2 0.9 0.8\n");
    const hs::Input in = hs::FromSettings(s, 2688, 2880, Quest3());
    Check("from settings", in.widthDeg == 50.0f && in.src[0] == 0.1f && in.src[3] == 0.8f && in.sharp);  // sharp: vr_ui.txt's default
}

void Composite() {
    // The tall image (2688 x 2880) with the hollow rows 0.15..0.80 (the game's fit-width HUD: the
    // corners at the top and bottom edges): a 16:9 composite, 2688 x 1512, nothing squeezed.
    const hs::Compose c = hs::MakeCompose(2688.0f, 2880.0f, 0.15f, 0.80f);
    Check("compose on", c.on);
    Check("compose 16:9", Near(c.height * 2880.0f, 1512.0f, 0.5f));
    // 1:1: one composite row a source row, each piece.
    const float d = 1.0f / 1512.0f;
    Check("compose top 1:1", Near(hs::ComposeV(c, 0.0f), 0.0f, 1e-6f) &&
                                 Near((hs::ComposeV(c, 0.05f + d) - hs::ComposeV(c, 0.05f)) * 2880.0f, 1.0f, 0.01f));
    Check("compose bottom 1:1", Near(hs::ComposeV(c, 1.0f), 1.0f, 1e-5f) &&
                                    Near((hs::ComposeV(c, 0.95f + d) - hs::ComposeV(c, 0.95f)) * 2880.0f, 1.0f, 0.01f));
    // The top band ends at the hollow's top, the bottom band starts at its bottom.
    Check("compose top band", Near(hs::ComposeV(c, (0.15f - 1e-4f) / c.height), 0.15f, 1e-3f));
    Check("compose bottom band", Near(hs::ComposeV(c, (c.bottom + 1e-4f) / c.height), 0.80f, 1e-3f));
    // The middle: rows around 0.5, inside the hollow, 1:1.
    const float mid = hs::ComposeV(c, (0.5f * (c.top + c.bottom)) / c.height);
    Check("compose middle around 0.5", Near(mid, 0.5f, 0.002f));
    Check("compose middle in the hollow", c.top + c.middleAdd >= 0.15f - 1e-5f && c.bottom + c.middleAdd <= 0.80f + 1e-5f);
    // Monotonic (no swap): each piece's rows in order.
    float last = -1.0f;
    bool ordered = true;
    for (int i = 0; i <= 1000; ++i) {
        const float v = hs::ComposeV(c, i / 1000.0f);
        ordered = ordered && v >= last;
        last = v;
    }
    Check("compose never swaps", ordered);
    // None: a 16:9 image, a tiny hollow, a hollow that fits whole.
    Check("16:9: no compose", !hs::MakeCompose(2560.0f, 1440.0f, 0.3f, 0.6f).on);
    Check("tiny hollow: no compose", !hs::MakeCompose(2688.0f, 2880.0f, 0.5f, 0.52f).on);
    Check("no hollow: no compose", !hs::MakeCompose(2688.0f, 2880.0f, -1.0f, -1.0f).on);
    // Bands taller than the box: no middle, taller than 16:9, still 1:1.
    const hs::Compose tall = hs::MakeCompose(2688.0f, 2880.0f, 0.40f, 0.55f);
    Check("tall bands: no middle", tall.on && Near(tall.top, tall.bottom, 1e-6f) && Near(tall.height, 0.85f, 1e-5f));
    // Identity numbers when off.
    const hs::Compose off;
    Check("off identity", Near(hs::ComposeV(off, 0.37f), 0.37f, 1e-6f));
    // The plan with the hollow: the quad 16:9, wider than the whole tall image, text bigger.
    hs::Input in;
    in.gameWidth = 2688;
    in.gameHeight = 2880;
    in.headset = Quest3();
    in.sharp = true;
    const hs::Plan whole = hs::Make(in);
    in.gapTop = 0.15f;
    in.gapBottom = 0.80f;
    const hs::Plan p = hs::Make(in);
    Print("quest3 composite", p);
    Sound("composite", p, in);
    Check("composite 16:9", p.compose.on && Near(p.aspect, 0.5625f, 0.001f));
    Check("composite ~60 deg", p.widthDeg > 57.0f && p.widthDeg < 63.0f);
    Check("composite wider", p.widthDeg > whole.widthDeg + 10.0f);
    Check("composite drawn 2688x1512", p.image.width == 2688 && p.image.height == 1512);
}

void Map() {
    hud::UiMap m;
    float cells[hud::kMapRows * hud::kMapCols] = {};
    // UI in the top 5 rows and the bottom 7 (a fit-width HUD), at both sides.
    for (int r = 0; r < hud::kMapRows; ++r) {
        for (int c = 0; c < hud::kMapCols; ++c) {
            const bool ui = (r < 5 || r >= hud::kMapRows - 7) && (c < 8 || c >= 24);
            cells[r * hud::kMapCols + c] = ui ? 0.5f : 0.0f;
        }
    }
    m.Add(cells, hud::kMapCols);
    hs::MapRead r = hs::ReadMap(m);
    Check("map box", Near(r.u0, 0.0f, 1e-6f) && Near(r.u1, 1.0f, 1e-6f) && Near(r.v0, 0.0f, 1e-6f) && Near(r.v1, 1.0f, 1e-6f));
    Check("map hollow", Near(r.gapTop, 5.0f / hud::kMapRows, 1e-5f) && Near(r.gapBottom, 29.0f / hud::kMapRows, 1e-5f));
    // A pop-up in the middle splits the hollow: the longer run is kept.
    for (int c = 12; c < 20; ++c) cells[12 * hud::kMapCols + c] = 0.5f;
    m.Reset();
    m.Add(cells, hud::kMapCols);
    r = hs::ReadMap(m);
    Check("map hollow split", Near(r.gapTop, 13.0f / hud::kMapRows, 1e-5f) && Near(r.gapBottom, 29.0f / hud::kMapRows, 1e-5f));
    // Empty rows only at an edge: no hollow. No readings: nothing.
    hud::UiMap edge;
    float top[hud::kMapRows * hud::kMapCols] = {};
    for (int c = 0; c < hud::kMapCols; ++c) top[c] = 0.5f;
    edge.Add(top, hud::kMapCols);
    Check("edge run: no hollow", hs::ReadMap(edge).gapTop < 0.0f);
    Check("no readings", hs::ReadMap(hud::UiMap{}).u1 < 0.0f);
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
    Map();
    std::printf("hud_single_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
