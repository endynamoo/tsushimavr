// Offline checks for game_hud.txt top_band_down and top_right_in (src/xr/HudMoves.h): the area's name
// and the pick-ups drawn lower and further in by the eyes, their rectangles at the places measured or
// worked out for the 2688 x 2880 image, the words (src/xr/GameHud.h), the viewports of the moved
// draws, what the eyes show at a point once moved, the UI's map over a rectangle, and that
// shaders/hud.hlsl and src/xr/HudLayer.cpp agree on the constants.
//
//   build\bin\hud_moves_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

#include "xr/GameHud.h"
#include "xr/HudHealth.h"
#include "xr/HudMoves.h"

using namespace tsv;
namespace hm = tsv::hudmoves;
namespace hh = tsv::hudhealth;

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

constexpr float kTall = 2688.0f / 2880.0f;
// Quest 3 (the log, 2026-12-16: "fov tangents both eyes see left 0.839 right 0.839 up 0.966 down
// 1.428"): the image spans tan 0.966 up to 1.428 down, so the view's middle row is v 0.4035.
constexpr float kTanUp = 0.966f, kTanDown = 1.428f;
float DegUnderEyeLine(float v) {
    const float tan = v * (kTanUp + kTanDown) - kTanUp;
    return std::atan(tan) * 57.29578f;
}

bool InRect(const hm::Rect& r, float u0, float v0, float u1, float v1) {
    return u0 >= r.u0 && u1 <= r.u1 && v0 >= r.v0 && v1 <= r.v1;
}

bool Overlap(const hm::Rect& a, const hm::Rect& b) {
    return a.u0 < b.u1 && b.u0 < a.u1 && a.v0 < b.v1 && b.v0 < a.v1;
}

// Where a point of the game's image (inside m.src) shows once moved and scaled.
float MovedU(const hm::Move& m, float u) {
    const float cs = 0.5f * (m.src.u0 + m.src.u1);
    return cs + m.du + (u - cs) * m.scale;
}
float MovedV(const hm::Move& m, float v) {
    const float cs = 0.5f * (m.src.v0 + m.src.v1);
    return cs + m.dv + (v - cs) * m.scale;
}

void TestPlaces() {
    // The pick-ups [snap 14:36:20-14:37:10]: "26x Supplies" u 0.74-0.85, its ring u 0.87-0.97, v 0.30-0.40;
    // the UI's map at 14:31:16: u 0.69-1.00 (cells), v 0.28-0.39.
    Check("pick-ups: the text and the ring inside the rectangle", InRect(hm::kTopRight, 0.74f, 0.30f, 0.97f, 0.40f));
    Check("pick-ups: the map's cells inside it", InRect(hm::kTopRight, 0.69f, 0.28f, 1.00f, 0.39f));
    // The area's name, measured [snap 2026-12-17 08:22:00, "KASHINE BAMBOO STRIKE", 2688x2880]: the text and
    // its diamonds u 0.238-0.762, its rule u 0.055-0.945, v 0.223-0.247. (It was worked out at v 0.12-0.14
    // from the 16:9 layout before that, and the first rectangle, v 0.00-0.20, never reached it.)
    Check("area name: the title and its rule inside the band", InRect(hm::kTopBand, 0.055f, 0.223f, 0.945f, 0.247f));
    Check("area name: too high where the game draws it (over 20 deg up)", DegUnderEyeLine(0.235f) < -20.0f);
    // 2026-12-18: the quest tracker at the top left reaches u 0.47 and v 0.17 with its objectives (the UI's
    // map, 09:30: '#' rows 0-4 cols 0-14, row 5 in part; the old band lit at u 0.03-0.44 v 0.17-0.25 with a
    // spill of 30 cells): it moves whole with the band, never cut in two. "Saving..." (u 0.93-0.99, v 0.03)
    // goes with it. Every health rectangle stays.
    Check("the quest tracker inside the band, whole", InRect(hm::kTopBand, 0.0f, 0.0f, 0.47f, 0.17f) &&
                                                          !Overlap(hm::kTopRight, {0.0f, 0.0f, 0.47f, 0.17f}));
    Check("the old band cut the tracker (so the test means something)",
          Overlap(hm::Rect{0.04f, 0.155f, 0.96f, 0.25f}, {0.0f, 0.0f, 0.47f, 0.17f}) &&
              !InRect(hm::Rect{0.04f, 0.155f, 0.96f, 0.25f}, 0.0f, 0.0f, 0.47f, 0.17f));
    Check("Saving... inside the band", InRect(hm::kTopBand, 0.93f, 0.02f, 0.99f, 0.05f));
    Check("the two rectangles apart", !Overlap(hm::kTopBand, hm::kTopRight));
    for (const hh::Rect& k : hh::kKeep) {
        float v0 = 0.0f, v1 = 0.0f;
        hh::Rows(k, kTall, &v0, &v1);
        const hm::Rect kr = {k.u0, v0, k.u1, v1};
        Check("no health keep rectangle is moved", !Overlap(hm::kTopBand, kr) && !Overlap(hm::kTopRight, kr));
    }
    Check("both valid", hm::Valid(hm::kTopBand) && hm::Valid(hm::kTopRight));
}

void TestDefaults() {
    const hm::Moves ms = hm::Make(hm::Settings{});
    const hm::Move& band = ms.m[0];
    const hm::Move& right = ms.m[1];
    Check("defaults: both moved", band.on && right.on && ms.Any());
    // The band: its middle straight down, at title_scale of its size.
    Check("band: 0.29 lower, 0.75 of its size", Near(band.dv, 0.29f, 1e-6f) && band.du == 0.0f && Near(band.scale, 0.75f, 1e-6f));
    Check("band: to v 0.32-0.51", Near(band.dst.v0, 0.415f - 0.09375f, 1e-5f) && Near(band.dst.v1, 0.415f + 0.09375f, 1e-5f));
    Check("band: above the prompt line's keep rectangle (v 0.55)", band.dst.v1 < 0.55f);
    const float n0 = MovedV(band, 0.223f), n1 = MovedV(band, 0.247f);
    std::printf("the area's name in the eyes: %.1f to %.1f deg under the eye line (was %.1f to %.1f; 0.22 with no scale: "
                "%.1f to %.1f)\n",
                DegUnderEyeLine(n0), DegUnderEyeLine(n1), DegUnderEyeLine(0.223f), DegUnderEyeLine(0.247f),
                DegUnderEyeLine(0.443f), DegUnderEyeLine(0.467f));
    Check("band: the name lower than before (7 to 9 deg), 10 to 16 deg under the eye line",
          DegUnderEyeLine(n0) > 10.0f && DegUnderEyeLine(n1) < 16.0f && DegUnderEyeLine(n0) > DegUnderEyeLine(0.467f));
    Check("band: the name smaller", (n1 - n0) < 0.8f * (0.247f - 0.223f));
    // The quest tracker (u 0.00-0.47, v 0.00-0.17): in the lenses, no longer at their top rim.
    const float t0 = MovedV(band, 0.0f), t1 = MovedV(band, 0.17f);
    std::printf("the quest tracker in the eyes: u %.3f-%.3f, %.1f to %.1f deg under the eye line (was %.1f to %.1f)\n",
                MovedU(band, 0.0f), MovedU(band, 0.47f), DegUnderEyeLine(t0), DegUnderEyeLine(t1), DegUnderEyeLine(0.0f),
                DegUnderEyeLine(0.17f));
    Check("band: the tracker's top within 15 deg over the eye line (was 44)", DegUnderEyeLine(t0) > -15.0f);
    Check("band: the tracker in from the left edge", MovedU(band, 0.0f) > 0.12f);
    Check("band: the tracker over the area's name", t1 < n0);
    // The pick-ups: their middle 3 times nearer the view's middle (the middle column, the eye line).
    const float eyeLine = 0.966f / (0.966f + 1.428f);
    Check("the eye line: Quest 3's row", Near(hm::kEyeLineV, eyeLine, 1e-6f) && Near(hm::EyeLineV(0.966f, 1.428f), eyeLine, 1e-6f));
    Check("the eye line: another headset's", Near(hm::EyeLineV(1.0f, 1.0f), 0.5f, 1e-6f));
    Check("the eye line: not known is Quest 3's", Near(hm::EyeLineV(0.0f, 1.0f), eyeLine, 1e-6f) &&
                                                      Near(hm::EyeLineV(NAN, 1.0f), eyeLine, 1e-6f));
    const float cu = 0.5f * (right.src.u0 + right.src.u1), cv = 0.5f * (right.src.v0 + right.src.v1);
    const float nu = 0.5f * (right.dst.u0 + right.dst.u1), nv = 0.5f * (right.dst.v0 + right.dst.v1);
    Check("pick-ups: the middle a third as far from the view's middle",
          Near(nu - 0.5f, (cu - 0.5f) / 3.0f, 1e-5f) && Near(nv - eyeLine, (cv - eyeLine) / 3.0f, 1e-5f));
    Check("pick-ups: lowered and moved left", right.du < -0.15f && right.dv > 0.03f);
    // Another headset's eye line moves them to its own middle row.
    hm::Settings other;
    other.eyeLineV = 0.5f;
    const hm::Move level = hm::Make(other).m[1];
    Check("pick-ups: to the headset's own eye line", Near(0.5f * (level.dst.v0 + level.dst.v1) - 0.5f, (cv - 0.5f) / 3.0f, 1e-5f));
    Check("pick-ups: at title_scale of their size", Near(right.dst.u1 - right.dst.u0, 0.75f * (right.src.u1 - right.src.u0), 1e-5f) &&
                                                        Near(right.dst.v1 - right.dst.v0, 0.75f * (right.src.v1 - right.src.v0), 1e-5f));
    // The measured ring's right end (u 0.97: 53 deg right of the image's middle column, eye 0 spanning
    // tan 2.215) comes within about 30 deg of it.
    const auto degRight = [](float u) { return std::atan((u - 0.5f) * 2.215f) * 57.29578f; };
    const float ring = 0.97f + right.du;
    std::printf("the ring's right end: u %.3f, %.1f deg right of the middle (was %.1f); the pick-up (text and ring) v "
                "%.3f-%.3f, %.1f to %.1f deg under the eye line\n",
                ring, degRight(ring), degRight(0.97f), 0.30f + right.dv, 0.40f + right.dv,
                DegUnderEyeLine(0.30f + right.dv), DegUnderEyeLine(0.40f + right.dv));
    Check("pick-ups: the ring within 31 deg of the middle", degRight(ring) < 31.0f && degRight(0.97f) > 45.0f);
    Check("pick-ups: the text within 3 deg of the eye line (was 6 to 9 over it)",
          DegUnderEyeLine(0.34f + right.dv) > -3.5f && DegUnderEyeLine(0.36f + right.dv) < 3.0f &&
              DegUnderEyeLine(0.34f) < -8.0f);
    Check("pick-ups: still right of the middle", 0.74f + right.du > 0.5f);
    // Both up at once (an area's name on a ride while looting): the moved name (u 0.39-0.61) and the
    // moved pick-up (its text u 0.74-0.85 v 0.34-0.36, its ring u 0.87-0.97 v 0.30-0.40) apart; the moved
    // tracker (u 0.00-0.47 v 0.00-0.17) and the pick-up too.
    const hm::Rect name = {MovedU(band, 0.39f), n0, MovedU(band, 0.61f), n1};
    const hm::Rect text = {MovedU(right, 0.74f), MovedV(right, 0.34f), MovedU(right, 0.85f), MovedV(right, 0.36f)};
    const hm::Rect ringBox = {MovedU(right, 0.87f), MovedV(right, 0.30f), MovedU(right, 0.97f), MovedV(right, 0.40f)};
    const hm::Rect tracker = {MovedU(band, 0.0f), t0, MovedU(band, 0.47f), t1};
    Check("both up: the moved name and the moved pick-up apart", !Overlap(name, text) && !Overlap(name, ringBox));
    Check("both up: the moved tracker and the moved pick-up apart", !Overlap(tracker, text) && !Overlap(tracker, ringBox));
    // title_scale 1: the game's size, as before.
    hm::Settings whole;
    whole.titleScale = 1.0f;
    const hm::Moves w = hm::Make(whole);
    Check("title_scale 1: the source's own size", Near(w.m[0].dst.v1 - w.m[0].dst.v0, 0.25f, 1e-6f) && w.m[0].scale == 1.0f);
    Check("title_scale: held to 0.4..1", hm::TitleScale(0.1f) == hm::kLeastScale && hm::TitleScale(3.0f) == 1.0f &&
                                             Near(hm::TitleScale(NAN), hm::kTitleScale, 1e-6f));
    hm::Settings still;
    still.topBandDown = 0.0f;
    still.topRightIn = 1.0f;
    Check("title_scale alone moves (smaller in place)", hm::Make(still).m[0].on && hm::Make(still).m[1].on);
    still.titleScale = 1.0f;
    Check("title_scale 1 and no moves: nothing", !hm::Make(still).Any());
}

void TestNumbers() {
    hm::Settings s;
    s.topBandDown = 0.0f;
    s.topRightIn = 1.0f;
    s.titleScale = 1.0f;
    Check("0 and 1: nothing moved", !hm::Make(s).Any());
    Check("down: held to the most", Near(hm::BandDown(0.9f), hm::kMostDown, 1e-6f) && hm::BandDown(-1.0f) == 0.0f);
    Check("down: not a number is the default", Near(hm::BandDown(NAN), hm::kBandDown, 1e-6f));
    Check("in: held to 1 to the most", hm::RightIn(0.2f) == 1.0f && hm::RightIn(50.0f) == hm::kMostIn);
    // A tall band moved past the bottom stops at the bottom edge.
    const hm::Move tall = hm::Down({0.3f, 0.0f, 0.7f, 0.6f}, 0.6f);
    Check("down: stays inside the image", tall.on && Near(tall.dst.v1, 1.0f, 1e-6f) && Near(tall.dv, 0.4f, 1e-6f));
    // A rectangle at the middle does not move.
    Check("in: a rectangle round the view's middle stays",
          !hm::TowardMiddle({0.4f, hm::kEyeLineV - 0.1f, 0.6f, hm::kEyeLineV + 0.1f}, 3.0f).on &&
              !hm::TowardMiddle({0.4f, 0.4f, 0.6f, 0.6f}, 3.0f, 0.5f).on);
    Check("an empty rectangle moves nothing", !hm::Down({0.5f, 0.5f, 0.5f, 0.6f}, 0.3f).on &&
                                                  !hm::TowardMiddle({0.2f, 0.2f, 0.1f, 0.3f}, 3.0f).on);
}

void TestPlace() {
    hm::Settings sharp;
    sharp.titleScale = 1.0f;  // whole pixels: the checks below are for the game's size
    const hm::Moves ms = hm::Make(sharp);
    const hm::Viewport eye{0.0f, 0.0f, 2688.0f, 2880.0f};
    for (const hm::Move& m : ms.m) {
        const hm::Viewport p = hm::Place(m, eye);
        const float sx = m.src.u0 * eye.w, sy = m.src.v0 * eye.h;
        Check("place: moved by whole pixels", Near(p.x - sx, std::round(p.x - sx), 1e-3f) &&
                                                  Near(p.y - sy, std::round(p.y - sy), 1e-3f));
        Check("place: the source's own size (nothing scaled)",
              Near(p.w, (m.src.u1 - m.src.u0) * eye.w, 1e-3f) && Near(p.h, (m.src.v1 - m.src.v0) * eye.h, 1e-3f));
        Check("place: within a pixel of the new place", Near(p.x, m.dst.u0 * eye.w, 0.51f) && Near(p.y, m.dst.v0 * eye.h, 0.51f));
        Check("place: inside the image", p.x >= -0.5f && p.y >= -0.5f && p.x + p.w <= eye.w + 0.5f && p.y + p.h <= eye.h + 0.5f);
    }
    // At title_scale (the default): the viewport is the shown rectangle, within a pixel, and its middle
    // samples the source's middle.
    const hm::Moves small = hm::Make(hm::Settings{});
    for (const hm::Move& m : small.m) {
        const hm::Viewport p = hm::Place(m, eye);
        Check("place scaled: the shown rectangle", Near(p.x, m.dst.u0 * eye.w, 0.51f) && Near(p.y, m.dst.v0 * eye.h, 0.51f) &&
                                                       Near(p.w, (m.dst.u1 - m.dst.u0) * eye.w, 0.01f) &&
                                                       Near(p.h, (m.dst.v1 - m.dst.v0) * eye.h, 0.01f));
        const float mid = 0.5f;  // the viewport's middle maps to src's middle (shaders/hud.hlsl)
        Check("place scaled: its middle is the source's", Near(m.src.u0 + mid * (m.src.u1 - m.src.u0), MovedU(m, 0.5f * (m.src.u0 + m.src.u1)) - m.du, 1e-5f));
        Check("place scaled: inside the image", p.x >= -0.5f && p.y >= -0.5f && p.x + p.w <= eye.w + 0.5f && p.y + p.h <= eye.h + 0.5f);
    }
    const hm::Move region = hm::RegionMove(hm::kRegionU, hm::kRegionV, hm::kTitleScale);
    const hm::Viewport rp = hm::Place(region, eye);
    Check("place scaled: a place's name too", Near(rp.w, (region.src.u1 - region.src.u0) * eye.w * 0.75f, 0.01f) &&
                                                  Near(rp.x, region.dst.u0 * eye.w, 0.51f));
    // Native stereo moves the eyes' viewport (NativeStereo.h FixedDepthShiftPx); the moved draws go with it.
    const hm::Viewport shifted{7.25f, -3.0f, 2688.0f, 2880.0f};
    const hm::Viewport a = hm::Place(ms.m[0], eye), b = hm::Place(ms.m[0], shifted);
    Check("place: goes with the eyes' moved viewport", Near(b.x - a.x, 7.25f, 1e-3f) && Near(b.y - a.y, -3.0f, 1e-3f));
    // The shader maps the viewport's 0..1 to src: a target pixel of the moved draw samples the image at
    // its own place less the whole-pixel shift, a pixel's middle (sharp at title_scale 1; the UI image is
    // the eye's size).
    for (const hm::Move& m : ms.m) {
        const hm::Viewport p = hm::Place(m, eye);
        const float px = std::floor(p.x) + 100.5f, py = std::floor(p.y) + 40.5f;  // target pixels' middles
        const float su = m.src.u0 + (px - p.x) / p.w * (m.src.u1 - m.src.u0);
        const float sv = m.src.v0 + (py - p.y) / p.h * (m.src.v1 - m.src.v0);
        Check("place: the source column is the pixel's less the shift", Near(su * eye.w, px - std::round(m.du * eye.w), 0.01f));
        Check("place: the source row is the pixel's less the shift", Near(sv * eye.h, py - std::round(m.dv * eye.h), 0.01f));
        Check("place: a source pixel's middle", Near(su * eye.w - std::floor(su * eye.w), 0.5f, 0.01f) &&
                                                   Near(sv * eye.h - std::floor(sv * eye.h), 0.5f, 0.01f));
    }
}

void TestShown() {
    const hm::Moves ms = hm::Make(hm::Settings{});
    hm::Settings bandOnly, rightOnly;
    bandOnly.topRightIn = 1.0f;
    rightOnly.topBandDown = 0.0f;
    bandOnly.titleScale = rightOnly.titleScale = 1.0f;  // one at a time: nothing scaled in place
    const hm::Moves band = hm::Make(bandOnly), right = hm::Make(rightOnly);
    Check("shown: one at a time", band.m[0].on && !band.m[1].on && !right.m[0].on && right.m[1].on);
    bool own = true;
    float su = -1.0f, sv = -1.0f;
    // The name where the game drew it: left out, nothing moved over it.
    int over = hm::ShownAt(ms, 0.5f, 0.235f, &own, &su, &sv);
    Check("shown: the name's own place is left out", !own && over == 0);
    // Its new place shows it.
    over = hm::ShownAt(band, 0.5f, MovedV(band.m[0], 0.235f), &own, &su, &sv);
    Check("shown: the new place shows the name", over == 1 && Near(su, 0.5f, 1e-5f) && Near(sv, 0.235f, 1e-5f));
    over = hm::ShownAt(band, MovedU(band.m[0], 0.2f), MovedV(band.m[0], 0.05f), &own, &su, &sv);
    Check("shown: the new place shows the tracker, through the scale", over == 1 && Near(su, 0.2f, 1e-5f) && Near(sv, 0.05f, 1e-5f));
    Check("shown: the world's UI there stays under it", own);
    // The ring: left out where it was, shown lower and further left.
    over = hm::ShownAt(ms, 0.92f, 0.35f, &own, &su, &sv);
    Check("shown: the ring's own place is left out", !own);
    over = hm::ShownAt(right, MovedU(right.m[1], 0.92f), MovedV(right.m[1], 0.35f), &own, &su, &sv);
    Check("shown: the ring's new place shows it", over == 1 && Near(su, 0.92f, 1e-5f) && Near(sv, 0.35f, 1e-5f));
    // The two new places may share rows (empty pixels draw nothing): both draws there.
    over = hm::ShownAt(ms, 0.65f, 0.40f, &own, &su, &sv);
    Check("shown: where the new places meet, both draw", over == 2);
    // Elsewhere: as the game drew it.
    over = hm::ShownAt(ms, 0.1f, 0.8f, &own, &su, &sv);
    Check("shown: elsewhere as before", own && over == 0);
    over = hm::ShownAt(ms, 0.05f, 0.05f, &own, &su, &sv);
    Check("shown: the quest tracker left out where the game drew it (moved with the band)", !own && over == 0);
    // Nothing moved: everything as before.
    hm::Settings none;
    none.topBandDown = 0.0f;
    none.topRightIn = 1.0f;
    none.titleScale = 1.0f;
    over = hm::ShownAt(hm::Make(none), 0.5f, 0.235f, &own, &su, &sv);
    Check("shown: with nothing moved, as before", own && over == 0);
}

void TestMap() {
    hud::UiMap map;
    float cells[hud::kMapRows * hud::kMapCols] = {};
    // UI in the band at v 0.222-0.25 (row 8 of 36), cols 13-18; and one cell just under the
    // pick-ups' rectangle (v 0.43-0.46: row 15), col 28.
    for (int c = 13; c <= 18; ++c) cells[8 * hud::kMapCols + c] = 0.5f;
    cells[15 * hud::kMapCols + 28] = 0.5f;
    map.Add(cells, hud::kMapCols);
    const hm::MapFit band = hm::MapOver(map, hm::kTopBand);
    Check("map: the band's lit cells", band.lit == 6 && band.cells > 0 && band.spill == 0);
    Check("map: the band's lit box", Near(band.u0, 13.0f / 32.0f, 1e-5f) && Near(band.u1, 19.0f / 32.0f, 1e-5f) &&
                                         Near(band.v0, 8.0f / 36.0f, 1e-5f) && Near(band.v1, 9.0f / 36.0f, 1e-5f));
    const hm::MapFit right = hm::MapOver(map, hm::kTopRight);
    Check("map: UI just outside the pick-ups' rectangle is spill", right.lit == 0 && right.spill == 1 && right.ring > 0);
    Check("map: the spill's side (under)", right.side[1] == 1 && right.side[0] == 0 && right.side[2] == 0 && right.side[3] == 0);
    char sides[80];
    hm::SpillSides(right, sides, sizeof(sides));
    Check("map: the sides said", std::strcmp(sides, "under 1") == 0);
    hm::SpillSides(band, sides, sizeof(sides));
    Check("map: no spill said", std::strcmp(sides, "none") == 0);
    // The old band (u 0.04-0.96 v 0.155-0.25) with the tracker over its top edge: spill above.
    hud::UiMap tracker;
    float t[hud::kMapRows * hud::kMapCols] = {};
    for (int r = 0; r <= 6; ++r) {  // its bonus lines into the old band's rows (lit at v 0.17-0.25 that day)
        for (int c = 0; c <= 14; ++c) t[r * hud::kMapCols + c] = 1.0f;
    }
    tracker.Add(t, hud::kMapCols);
    const hm::MapFit old = hm::MapOver(tracker, {0.04f, 0.155f, 0.96f, 0.25f});
    const hm::MapFit now = hm::MapOver(tracker, hm::kTopBand);
    Check("map: the tracker spilled over the old band's edge", old.spill > 0 && old.lit > 0);
    Check("map: the tracker inside the new band", now.spill == 0 && now.lit == 7 * 15);
    Check("map: no UI, no box", right.u0 < 0.0f && right.v1 < 0.0f);
}

void TestWords() {
    using gamehud::Mode;
    const gamehud::Config none = gamehud::Parse("");
    Check("words: none: the defaults", Near(none.moves.topBandDown, hm::kBandDown, 1e-6f) &&
                                           Near(none.moves.topRightIn, hm::kRightIn, 1e-6f) && !none.unknown);
    const gamehud::Config a = gamehud::Parse("health\ntop_band_down 0.25\ntop_right_in 2\n");
    Check("words: both read", a.mode == Mode::Health && Near(a.moves.topBandDown, 0.25f, 1e-6f) &&
                                  Near(a.moves.topRightIn, 2.0f, 1e-6f) && !a.unknown);
    const gamehud::Config b = gamehud::Parse("top_band_down 0 # where the game draws it\n");
    Check("words: 0 is a number, not the mode off", b.mode == Mode::Health && b.moves.topBandDown == 0.0f && !b.unknown);
    Check("words: the mode off still", gamehud::Parse("0\n").mode == Mode::Off && gamehud::Parse("off top_right_in 1").mode == Mode::Off);
    const gamehud::Config c = gamehud::Parse("TOP_BAND_DOWN\nminimal\n");
    Check("words: a number missing: flagged, the default kept, the next word read",
          c.unknown && Near(c.moves.topBandDown, hm::kBandDown, 1e-6f) && c.mode == Mode::Minimal);
    const gamehud::Config d = gamehud::Parse("top_right_in");
    Check("words: a number missing at the end: flagged", d.unknown && Near(d.moves.topRightIn, hm::kRightIn, 1e-6f));
    const gamehud::Config e = gamehud::Parse("top_band_down 5, top_right_in 0.5");
    Check("words: held to their ranges", Near(e.moves.topBandDown, hm::kMostDown, 1e-6f) && e.moves.topRightIn == 1.0f);
    const gamehud::Config f = gamehud::Parse("top_band_rect 0.3 0.0 0.7 0.25\ntop_right_rect 0.6 0.2 1 0.45\n");
    Check("words: the rectangles", !f.unknown && Near(f.moves.topBand.u0, 0.3f, 1e-6f) && Near(f.moves.topBand.v1, 0.25f, 1e-6f) &&
                                       Near(f.moves.topRight.u0, 0.6f, 1e-6f) && Near(f.moves.topRight.v1, 0.45f, 1e-6f));
    const gamehud::Config g = gamehud::Parse("top_band_rect 0.7 0 0.3 0.2\n");
    Check("words: a rectangle the wrong way round: flagged, kept", g.unknown && Near(g.moves.topBand.u0, hm::kTopBand.u0, 1e-6f));
    const gamehud::Config h = gamehud::Parse("top_band_rect 0.3 0 0.7\n");
    Check("words: a rectangle short of numbers: flagged, kept", h.unknown && Near(h.moves.topBand.v1, hm::kTopBand.v1, 1e-6f));
    const gamehud::Config i = gamehud::Parse("top_band_down 0.4x\n");
    Check("words: not a number: flagged", i.unknown && Near(i.moves.topBandDown, hm::kBandDown, 1e-6f));
    Check("words: the cut and scale defaults", Near(none.moves.titleScale, hm::kTitleScale, 1e-6f) &&
                                                   Near(none.cutInk, hh::kCutInk, 1e-6f) && Near(none.cutBar, hh::kCutBar, 1e-6f));
    const gamehud::Config j = gamehud::Parse("title_scale 0.6\ncut_ink 0.5 cut_bar 0\n");
    Check("words: title_scale, cut_ink, cut_bar", !j.unknown && Near(j.moves.titleScale, 0.6f, 1e-6f) &&
                                                      Near(j.cutInk, 0.5f, 1e-6f) && j.cutBar == 0.0f);
    const gamehud::Config k = gamehud::Parse("title_scale 9 cut_ink 3 cut_bar -1\n");
    Check("words: held to their ranges (0 or under: no gate)", !k.unknown && k.moves.titleScale == 1.0f &&
                                                                   Near(k.cutInk, hh::kMostCut, 1e-6f) && k.cutBar == 0.0f);
    const gamehud::Config l = gamehud::Parse("cut_ink\nhealth\n");
    Check("words: cut_ink's number missing: flagged, kept", l.unknown && Near(l.cutInk, hh::kCutInk, 1e-6f) && l.mode == gamehud::Mode::Health);
}

std::string ReadFile(const char* rel) {
    std::ifstream file(std::string(TSUSHIMAVR_SOURCE_DIR) + rel, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

// A place's name (bout 369): whole, in view, its longest name's middle at the view's.
void TestRegion() {
    const hudmoves::Move m = hudmoves::RegionMove(hudmoves::kRegionU, hudmoves::kRegionV);
    Check("region: moved", m.on && m.src.u0 < 0.445f && m.src.u1 > 0.843f && m.src.v0 < 0.926f && m.src.v1 > 0.956f);
    Check("region: clear of the pips, the health bar and the corner", m.src.u0 > 0.21f && m.src.v1 < 0.972f && m.src.u1 < 0.85f);
    Check("region: room for a name longer than the four seen (from u 0.445)", m.src.u0 <= 0.25f);
    Check("region: to the titles' rows", m.dst.v0 > 0.45f && m.dst.v1 < 0.55f && m.dst.u0 > 0.1f && m.dst.u1 < 0.8f);
    const hm::Move scaled = hudmoves::RegionMove(hudmoves::kRegionU, hudmoves::kRegionV, hudmoves::kTitleScale);
    const hm::Move band = hm::Make(hm::Settings{}).m[0];
    const float name = 0.5f * (MovedV(band, 0.223f) + MovedV(band, 0.247f));
    Check("region: at title_scale, on the area name's rows", Near(0.5f * (scaled.dst.v0 + scaled.dst.v1), name, 0.02f) &&
                                                                 Near(scaled.scale, 0.75f, 1e-6f));
    Check("region: at title_scale, in the middle of the view", scaled.dst.u0 > 0.2f && scaled.dst.u1 < 0.7f);
    std::printf("a place's name in the eyes: u %.3f-%.3f v %.3f-%.3f (%.1f deg under the eye line)\n", scaled.dst.u0,
                scaled.dst.u1, scaled.dst.v0, scaled.dst.v1, DegUnderEyeLine(0.5f * (scaled.dst.v0 + scaled.dst.v1)));
    Check("region: 0 0 leaves it", !hudmoves::RegionMove(0.0f, 0.0f).on && !hudmoves::RegionMove(NAN, 0.4f).on);
}

void TestShaderAndLayer() {
    const std::string hlsl = ReadFile("/shaders/hud.hlsl");
    Check("shader: hud.hlsl is there", !hlsl.empty());
    // The cbuffer's members in order: moveOut, moveA and moveB come after health, the 11th to 13th.
    const size_t start = hlsl.find("cbuffer Hud");
    const size_t end = hlsl.find("};", start);
    const std::string cb = start == std::string::npos || end == std::string::npos ? "" : hlsl.substr(start, end - start);
    int members = 0;
    int at[3] = {-1, -1, -1};
    const char* names[3] = {"float4 moveOut;", "float4 moveA;", "float4 moveB;"};
    for (size_t pos = cb.find("float4 "); pos != std::string::npos; pos = cb.find("float4 ", pos + 1)) {
        for (int k = 0; k < 3; ++k) {
            if (cb.compare(pos, std::strlen(names[k]), names[k]) == 0) at[k] = members;
        }
        ++members;
    }
    Check("shader: 14 numbers of four", members == 14);
    Check("shader: the place's name", cb.find("float4 moveC;") != std::string::npos &&
                                          hlsl.find("where = where * (1.0 - DropIn(uv, moveC) * step(0.5, moveOut.y));") != std::string::npos);
    Check("shader: moveOut, moveA, moveB at 40, 44, 48", at[0] == 10 && at[1] == 11 && at[2] == 12);
    Check("shader: the eyes' own draw leaves the moved rectangles out",
          hlsl.find("float movedOut = max(DropIn(uv, moveA), DropIn(uv, moveB)) * step(0.5, moveOut.x);") != std::string::npos &&
              hlsl.find("where = where * (1.0 - movedOut);") != std::string::npos);
    Check("shader: DropIn is strict (an edge is not inside), as hudmoves::Inside",
          hlsl.find("return 1.0 - step(0.0, Outside(uv, rect));") != std::string::npos);
    const std::string layer = ReadFile("/src/xr/HudLayer.cpp");
    Check("layer: the same offsets", layer.find("constexpr UINT kConstants = 56;") != std::string::npos &&
                                         layer.find("constexpr int kMoveOut = 40;") != std::string::npos &&
                                         layer.find("constexpr int kMoveA = 44;") != std::string::npos &&
                                         layer.find("constexpr int kMoveB = 48;") != std::string::npos &&
                                         layer.find("constexpr int kMoveC = 52;") != std::string::npos);
    // In the eyes' pass the moved draw maps the viewport to src as the quad's pass does.
    Check("shader: src maps the target to the image",
          hlsl.find("float2 uv = src.xy + float2(input.uv.x, rows) * (src.zw - src.xy);") != std::string::npos);
}

}  // namespace

int main() {
    TestPlaces();
    TestDefaults();
    TestNumbers();
    TestPlace();
    TestShown();
    TestMap();
    TestWords();
    TestRegion();
    TestShaderAndLayer();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
