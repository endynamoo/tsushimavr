// Offline checks for the loading circle over the mod's black (src/xr/FadeSpinner.h): when it
// comes in (the black held long enough), when it goes (the black lifting, the switch), its own
// fades, the turn and the pulse, one start and one end a showing, the tiles of the atlas, its
// pose, and the image itself (clear in the middle and at the tile's edges, the head bright, the
// tail fading, premultiplied at every strength).
//
//   build\bin\fade_spinner_selftest.exe

#include <cmath>
#include <cstdio>
#include <vector>

#include "xr/FadeSpinner.h"

using namespace tsv::fadespinner;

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

bool Near(float a, float b, float e = 0.01f) { return std::fabs(a - b) <= e; }

// Steps every 11 ms (a 90 Hz loop) from `from` to `to`, at `black`; returns the last frame and
// counts starts and ends.
Frame Run(Spinner& s, uint64_t from, uint64_t to, float black, bool enabled, int* starts, int* ends) {
    Frame f;
    for (uint64_t t = from; t <= to; t += 11) {
        f = s.Step(t, black, enabled);
        if (f.started && starts) ++*starts;
        if (f.ended && ends) ++*ends;
    }
    return f;
}

void TestTiming() {
    Spinner s;
    int starts = 0, ends = 0;
    Frame f = Run(s, 1000, 5000, 0.0f, true, &starts, &ends);
    Check("clear: nothing", !f.shown && f.alpha == 0.0f && starts == 0 && ends == 0);
    f = Run(s, 5011, 5200, 1.0f, true, &starts, &ends);
    Check("black: not before the delay", !f.shown && starts == 0);
    f = Run(s, 5211, 5400, 1.0f, true, &starts, &ends);
    Check("black: in after the delay", starts == 1 && s.Up());
    f = Run(s, 5411, 6500, 1.0f, true, &starts, &ends);
    Check("black: full after its fade in", f.shown && Near(f.alpha, 1.0f) && starts == 1);
    f = Run(s, 6511, 20000, 1.0f, true, &starts, &ends);
    Check("black: stays, one start", f.shown && Near(f.alpha, 1.0f) && starts == 1 && ends == 0);
    // The black lifting below kShowLevel: out over kOutSeconds.
    f = s.Step(20011, 0.7f, true);
    Check("lifting: going", f.shown && f.alpha < 1.0f && !f.ended);
    f = Run(s, 20022, 20400, 0.5f, true, &starts, &ends);
    Check("lifting: gone, one end", !f.shown && f.alpha == 0.0f && ends == 1);
    f = Run(s, 20411, 30000, 0.0f, true, &starts, &ends);
    Check("clear again: no more ends", ends == 1 && starts == 1 && !f.shown);
}

void TestShortBlack() {
    Spinner s;
    int starts = 0, ends = 0;
    Run(s, 1000, 1200, 1.0f, true, &starts, &ends);  // a blink shorter than the delay
    Frame f = Run(s, 1211, 3000, 0.0f, true, &starts, &ends);
    Check("short black: never shown", starts == 0 && ends == 0 && !f.shown);
    // Mostly black, under the level: not shown.
    f = Run(s, 3011, 9000, kShowLevel - 0.05f, true, &starts, &ends);
    Check("under the level: never shown", starts == 0 && !f.shown);
    // A black that flickers below the level starts the delay again.
    Run(s, 9011, 9200, 1.0f, true, &starts, &ends);
    s.Step(9211, 0.0f, true);
    f = Run(s, 9222, 9450, 1.0f, true, &starts, &ends);
    Check("flicker: the delay again", starts == 0 && !f.shown);
}

void TestSwitch() {
    Spinner s;
    int starts = 0, ends = 0;
    Frame f = Run(s, 1000, 4000, 1.0f, false, &starts, &ends);
    Check("left out: never shown", starts == 0 && !f.shown);
    f = Run(s, 4011, 6000, 1.0f, true, &starts, &ends);
    Check("let in: shown", starts == 1 && f.shown);
    f = s.Step(6011, 1.0f, false);
    Check("left out while up: gone at once", !f.shown && f.alpha == 0.0f && f.ended);
}

void TestStall() {
    // The XR loop held up (a long gap): the fade moves at most kMostStepMs a step.
    Spinner s;
    const Frame before = Run(s, 1000, 1400, 1.0f, true, nullptr, nullptr);
    Frame f = s.Step(60000, 1.0f, true);
    Check("gap: the fade in moves at most one capped step",
          before.alpha > 0.0f && f.alpha - before.alpha <= kMostStepMs / 1000.0f / kInSeconds + 1e-4f);
    f = s.Step(60011, 1.0f, true);
    Check("gap: still turning", f.shown);
}

void TestTurn() {
    Spinner s;
    Run(s, 1000, 1500, 1.0f, true, nullptr, nullptr);
    Frame a = s.Step(2000, 1.0f, true);
    Frame b = s.Step(2000 + kPeriodMs / 4, 1.0f, true);
    float d = a.angle - b.angle;  // clockwise: the angle falls
    while (d < 0.0f) d += 2.0f * kPi;
    Check("turn: a quarter in a quarter period, clockwise", Near(d, kPi * 0.5f, 0.05f));
    Frame c = s.Step(2000 + kPeriodMs, 1.0f, true);
    float e = std::fabs(a.angle - c.angle);
    Check("turn: whole in a period", e < 0.05f || Near(e, 2.0f * kPi, 0.05f));
    Check("pulse: within its bounds", a.scale >= 1.0f - kBreath - 1e-4f && a.scale <= 1.0f + kBreath + 1e-4f);
    bool moved = false;
    for (uint64_t t = 0; t < kBreathMs; t += 100) {
        if (std::fabs(s.Step(3000 + t, 1.0f, true).scale - 1.0f) > kBreath * 0.5f) moved = true;
    }
    Check("pulse: breathes", moved);
    Check("angle: finite", std::isfinite(a.angle) && std::isfinite(a.scale));
    Check("nan black: clear", !Spinner{}.Step(5, NAN, true).shown);
}

void TestLevels() {
    Check("level: none at 0", LevelFor(0.0f) == 0 && LevelFor(-1.0f) == 0 && LevelFor(NAN) == 0);
    Check("level: full at 1", LevelFor(1.0f) == kLevels && LevelFor(2.0f) == kLevels);
    Check("level: half", LevelFor(0.5f) == kLevels / 2);
    Check("level: tiny is none", LevelFor(0.01f) == 0);
    bool inside = true, distinct = true;
    std::vector<int> seen;
    for (int l = 1; l <= kLevels; ++l) {
        int x = -1, y = -1;
        TileAt(l, &x, &y);
        if (x < 0 || y < 0 || x + kTile > kAtlas || y + kTile > kAtlas) inside = false;
        const int key = y * kAtlas + x;
        for (int k : seen) distinct = distinct && k != key;
        seen.push_back(key);
    }
    Check("tiles: in the atlas", inside);
    Check("tiles: one each", distinct);
}

void TestPose() {
    float p[3], q[4];
    Pose(0.0f, p, q);
    Check("pose: ahead", Near(p[2], -kDistance) && Near(p[0], 0.0f));
    Check("pose: below the eyes", p[1] < -0.1f && p[1] > -0.4f);
    Check("pose: a unit turn", Near(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3], 1.0f, 1e-4f));
    // Its face (+z turned by q) points back toward the eyes: up and toward +z.
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float nz[3] = {2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y)};
    const float toEye[3] = {-p[0], -p[1], -p[2]};
    const float len = std::sqrt(toEye[0] * toEye[0] + toEye[1] * toEye[1] + toEye[2] * toEye[2]);
    const float dot = (nz[0] * toEye[0] + nz[1] * toEye[1] + nz[2] * toEye[2]) / len;
    Check("pose: faces the eyes", dot > 0.9999f);
    Pose(1.3f, p, q);
    const float x2 = q[0], y2 = q[1], z2 = q[2], w2 = q[3];
    const float n2[3] = {2 * (x2 * z2 + w2 * y2), 2 * (y2 * z2 - w2 * x2), 1 - 2 * (x2 * x2 + y2 * y2)};
    Check("pose: rolled, still facing the eyes",
          (n2[0] * toEye[0] + n2[1] * toEye[1] + n2[2] * toEye[2]) / len > 0.9999f);
    const float degrees = 2.0f * std::atan(kQuadMetres * 0.8f * 0.5f / kDistance) * 180.0f / kPi;
    Check("size: the ring 10-15 degrees across", degrees >= 10.0f && degrees <= 15.0f);
}

void TestImage() {
    const float c = kTile * 0.5f;
    Check("image: clear in the middle", Pixel(c, c).a == 0.0f);
    Check("image: clear at the corner", Pixel(0.5f, 0.5f).a < 0.002f);
    bool edges = true;
    for (int i = 0; i < kTile; ++i) {
        const float e = 0.5f + i;
        edges = edges && Pixel(e, 0.5f).a < 0.003f && Pixel(0.5f, e).a < 0.003f &&
                Pixel(e, kTile - 0.5f).a < 0.003f && Pixel(kTile - 0.5f, e).a < 0.003f;
    }
    Check("image: clear at the tile's edges (no bleed between tiles)", edges);
    const Rgba head = Pixel(c, c - kRadius);
    Check("image: the head solid and bright", head.a > 0.95f && head.g > 0.6f);
    // Just behind the head (counter-clockwise: to the left of the top), red.
    const float behind = 0.25f;
    const Rgba red = Pixel(c - kRadius * std::sin(behind * kSpan), c - kRadius * std::cos(behind * kSpan));
    Check("image: the arc red behind the head", red.a > 0.5f && red.r > red.g * 2.0f);
    const Rgba ahead = Pixel(c + kRadius * std::sin(0.3f), c - kRadius * std::cos(0.3f));
    Check("image: only the track ahead of the head", ahead.a > 0.05f && ahead.a <= kTrackAlpha + 0.01f);
    const Rgba nearTail = Pixel(c - kRadius * std::sin(0.9f * kSpan), c - kRadius * std::cos(0.9f * kSpan));
    Check("image: the tail fades", nearTail.a < red.a);
    bool premul = true;
    for (int y = 0; y < kTile; y += 3) {
        for (int x = 0; x < kTile; x += 3) {
            const Rgba p = Pixel(x + 0.5f, y + 0.5f);
            premul = premul && p.r <= p.a + 1e-5f && p.g <= p.a + 1e-5f && p.b <= p.a + 1e-5f && p.a <= 1.0f;
        }
    }
    Check("image: premultiplied", premul);
}

void TestAtlas() {
    const size_t pitch = static_cast<size_t>(kAtlas) * 4;
    std::vector<uint8_t> atlas(pitch * kAtlas, 0xCD);
    PaintAtlas(atlas.data(), pitch, true, false);
    bool written = true, premul = true;
    for (size_t i = 0; i < atlas.size(); i += 4) {
        premul = premul && atlas[i + 3] <= 255;
    }
    // Every pixel written (the 0xCD fill gone from the alpha of the corners).
    for (int l = 1; l <= kLevels; ++l) {
        int x, y;
        TileAt(l, &x, &y);
        written = written && atlas[static_cast<size_t>(y) * pitch + static_cast<size_t>(x) * 4 + 3] == 0;
    }
    Check("atlas: every tile written", written && premul);
    // The head's alpha grows with the level.
    int last = -1;
    bool grows = true;
    const int hx = kTile / 2, hy = kTile / 2 - static_cast<int>(kRadius);
    for (int l = 1; l <= kLevels; ++l) {
        int x, y;
        TileAt(l, &x, &y);
        const int a = atlas[static_cast<size_t>(y + hy) * pitch + static_cast<size_t>(x + hx) * 4 + 3];
        grows = grows && a > last;
        last = a;
    }
    Check("atlas: stronger with each level", grows && last >= 250);
    // Blue first: the red of the arc lands in the third byte.
    std::vector<uint8_t> bgra(pitch * kAtlas, 0);
    PaintAtlas(bgra.data(), pitch, false, true);
    int tx, ty;
    TileAt(kLevels, &tx, &ty);
    const float behind = 0.25f;
    const int rx = tx + static_cast<int>(kTile / 2 - kRadius * std::sin(behind * kSpan));
    const int ry = ty + static_cast<int>(kTile / 2 - kRadius * std::cos(behind * kSpan));
    const uint8_t* px = &bgra[static_cast<size_t>(ry) * pitch + static_cast<size_t>(rx) * 4];
    Check("atlas: bgra order", px[2] > px[0] * 2 && px[3] > 100);
    Check("srgb: encodes", Near(SrgbEncode(0.0f), 0.0f) && Near(SrgbEncode(1.0f), 1.0f) &&
                               Near(SrgbEncode(0.214f), 0.5f, 0.01f));
}

}  // namespace

int main() {
    TestTiming();
    TestShortBlack();
    TestSwitch();
    TestStall();
    TestTurn();
    TestLevels();
    TestPose();
    TestImage();
    TestAtlas();
    std::printf("fade_spinner_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
