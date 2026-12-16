// Offline checks for the debug panel in the headset (src/debug/DebugPanel.h): debug_panel.txt's
// words, the lines it shows, the font, the frame-time ring, the graph's scale and where the
// panel floats.
//
//   build\bin\debug_panel_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "debug/DebugPanel.h"
#include "xr/StickChord.h"

using namespace tsv;
namespace dp = tsv::debugpanel;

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

bool Near(float a, float b, float e = 1.0e-3f) { return std::fabs(a - b) <= e; }
bool Has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

void Switch() {
    dp::Settings s = dp::Parse(false, "");
    Check("switch: no file is off", !s.on && !s.there);
    s = dp::Parse(true, "");
    Check("switch: an empty file is on, lower left", s.on && s.yawDeg > 0.0f && s.pitchDeg < 0.0f &&
                                                         s.understood);
    Check("switch: see-through by default", s.alpha > 0.4f && s.alpha < 0.7f);
    Check("switch: 0.8 m", Near(s.distance, 0.8f));
    s = dp::Parse(true, "off\n");
    Check("switch: off", s.there && !s.on && s.understood);
    s = dp::Parse(true, "on right high");
    Check("switch: right high", s.on && s.yawDeg < 0.0f && s.pitchDeg > 0.0f);
    s = dp::Parse(true, "ON Left Low alpha 0.3 scale 1.5\r\ndistance 1.2");
    Check("switch: words in any case, numbers", s.on && s.yawDeg > 0.0f && s.pitchDeg < 0.0f &&
                                                    Near(s.alpha, 0.3f) && Near(s.scale, 1.5f) &&
                                                    Near(s.distance, 1.2f) && s.understood);
    s = dp::Parse(true, "alpha 7 scale 0.01 distance 99");
    Check("switch: numbers clamped", Near(s.alpha, 1.0f) && Near(s.scale, 0.5f) && Near(s.distance, 3.0f));
    s = dp::Parse(true, "yaw 10 pitch -5 follow 0");
    Check("switch: exact angles, locked", Near(s.yawDeg, 10.0f) && Near(s.pitchDeg, -5.0f) && Near(s.follow, 0.0f));
    s = dp::Parse(true, "on sideways");
    Check("switch: an unknown word is not understood, still on", s.on && !s.understood);
    s = dp::Parse(true, "alpha off");
    Check("switch: a number missing is not understood, the word still read", !s.understood && !s.on);
    s = dp::Parse(true, "centre low");
    Check("switch: centre", Near(s.yawDeg, 0.0f) && s.pitchDeg < 0.0f);
}

void Lines() {
    dp::Status s;
    s.stereo = dp::Stereo::Native;
    s.pairsPerSecond = 36.4f;
    Check("lines: native pairs", dp::StereoLine(s).text == "Stereo: native, 36 pairs/s");
    s.stereo = dp::Stereo::Alternating;
    Check("lines: AER", Has(dp::StereoLine(s).text, "alternating eyes (AER)"));
    s.stereo = dp::Stereo::Mono;
    Check("lines: mono", dp::StereoLine(s).text == "Stereo: mono");
    s.stereo = dp::Stereo::NativePaused;
    s.pauseLeftS = 12;
    s.why = "too few pairs";
    Check("lines: paused", Has(dp::StereoLine(s).text, "paused 12s") && Has(dp::WhyLine(s).text, "too few pairs"));
    s.stereo = dp::Stereo::NativeOff;
    Check("lines: off for the run", Has(dp::StereoLine(s).text, "native off") && !dp::WhyLine(s).text.empty());
    s.stereo = dp::Stereo::Native;
    Check("lines: no reason while it runs", dp::WhyLine(s).text.empty());

    s = dp::Status{};
    Check("lines: settings not read", Has(dp::FrameGenLine(s).text, "?") && Has(dp::UpscaleLine(s).text, "?"));
    s.gameRead = true;
    s.repeatedPerSecond = 27.0f;
    Check("lines: frame gen off, the mod's repeats", dp::FrameGenLine(s).text == "Frame gen: off, reproj 27/s");
    s.frameGen = true;
    Check("lines: FSR frame gen", Has(dp::FrameGenLine(s).text, "ON (FSR FG)"));
    s.frameGenHeld = true;
    Check("lines: FSR frame gen held off in VR", dp::FrameGenLine(s).text == "Frame gen: game ON, held off in VR, reproj 27/s" &&
                                                     dp::FrameGenLine(s).colour.r == dp::kYellow.r);
    s.frameGenPerEye = true;  // game-fg
    Check("lines: the game's frame gen per eye is green", dp::FrameGenLine(s).text == "Frame gen: game ON, per eye, reproj 27/s" &&
                                                              dp::FrameGenLine(s).colour.g == dp::kGreen.g);
    s.frameGenPerEye = false;
    s.frameGenLeftAlone = true;
    Check("lines: FSR frame gen not read is red", Has(dp::FrameGenLine(s).text, "not read (dropped)") &&
                                                        dp::FrameGenLine(s).colour.r == dp::kRed.r);
    s.frameGenHeld = s.frameGenLeftAlone = false;
    s.dlssg = true;
    Check("lines: DLSS frame gen", Has(dp::FrameGenLine(s).text, "ON (DLSS FG)"));
    s.dlssgHeld = true;  // its options came through the mod and went out off (PerEyeUpscaleGame.h)
    Check("lines: DLSS frame gen held off in VR is yellow",
          dp::FrameGenLine(s).text == "Frame gen: DLSS FG ON, held off in VR, reproj 27/s" &&
              dp::FrameGenLine(s).colour.r == dp::kYellow.r);
    s.dlssgHeld = false;

    s.aa = 1;
    s.method = 0;
    Check("lines: SMAA, upscaler off", dp::UpscaleLine(s).text == "Upscale: SMAA, upscaler off");
    s.method = 2;
    s.quality = 3;
    Check("lines: FSR Quality", dp::UpscaleLine(s).text == "Upscale: FSR Quality");
    s.provider = "4.0.2";
    Check("lines: the driver's FSR 4", dp::UpscaleLine(s).text == "Upscale: FSR Quality (FSR 4)");
    s.provider = "3.1.4";
    Check("lines: FSR 3.1", dp::UpscaleLine(s).text == "Upscale: FSR Quality (FSR 3.1)");
    s.method = 1;
    s.quality = 2;
    Check("lines: DLSS Balanced (no FSR name)", dp::UpscaleLine(s).text == "Upscale: DLSS Balanced");
    s.method = 3;
    s.quality = 0;
    Check("lines: XeSS Ultra Performance", dp::UpscaleLine(s).text == "Upscale: XeSS Ultra Performance");
    s.method = 0;
    s.aa = 5;
    s.provider = "4.0.0";
    Check("lines: FSR native AA with FSR 4", dp::UpscaleLine(s).text == "Upscale: FSR native AA, upscaler off (FSR 4)");
    s.stereo = dp::Stereo::Native;
    Check("lines: temporal in stereo is yellow", dp::UpscaleLine(s).colour.r == dp::kYellow.r &&
                                                     dp::UpscaleLine(s).colour.b == dp::kYellow.b);
    s.aa = 1;
    Check("lines: SMAA in stereo is white", dp::UpscaleLine(s).colour.b == dp::kWhite.b);

    s.gameWidth = 2064;
    s.gameHeight = 2208;
    s.eyeWidth = 2064;
    s.eyeHeight = 2208;
    Check("lines: sizes", dp::SizeLine(s).text == "Game 2064x2208  eye 2064x2208");
    s.renderWidth = 1376;
    s.renderHeight = 1472;
    Check("lines: the upscaler's input", dp::SizeLine(s).text == "Game 1376x1472>2064x2208 eye 2064x2208");

    s.gameFps = 45.2f;
    s.headsetFps = 72.0f;
    s.refreshHz = 72.0f;
    Check("lines: fps", dp::FpsLine(s).text == "FPS game 45  headset 72/72");
    Check("lines: full rate is green", dp::FpsLine(s).colour.g == dp::kGreen.g && dp::FpsLine(s).colour.r == dp::kGreen.r);
    s.headsetFps = 50.0f;
    Check("lines: short of the refresh is yellow", dp::FpsLine(s).colour.r == dp::kYellow.r);
    s.newPerSecond = 45.0f;
    s.repeatedPerSecond = 27.0f;
    Check("lines: new and repeated", dp::NewLine(s).text == "New 45/s  repeated 27/s");

    dp::Line all[dp::kLines];
    dp::Lines(s, all);
    // Every line fits the panel at the text's scale (one cut short only loses its end).
    const int fits = (dp::kWidth - 2 * dp::kMargin) / (dp::kCellW * dp::kTextScale);
    Check("lines: 40 or more letters a line", fits >= 40);
    for (const dp::Line& l : all) {
        if (static_cast<int>(l.text.size()) > fits) std::printf("  long line: %s\n", l.text.c_str());
    }
    s.stereo = dp::Stereo::Native;
    s.pairsPerSecond = 120.0f;
    s.gameFps = 144.0f;
    s.headsetFps = 120.0f;
    s.refreshHz = 120.0f;
    s.frameGen = true;
    s.dlssg = true;
    s.repeatedPerSecond = 100.0f;
    s.gameWidth = s.eyeWidth = 4096;
    s.gameHeight = s.eyeHeight = 4096;
    s.renderWidth = s.renderHeight = 0;
    dp::Lines(s, all);
    bool fit = true;
    for (int i = 0; i < dp::kLines; ++i) {
        if (i == 1 || i == 3) continue;  // the reason and the upscaler's name may run long
        if (static_cast<int>(all[i].text.size()) > fits) {
            std::printf("  too long: %s\n", all[i].text.c_str());
            fit = false;
        }
    }
    Check("lines: the numbers' lines fit at their widest", fit);
}

void FontAndCanvas() {
    const dp::Font& font = dp::TheFont();
    Check("font: every glyph is 8 rows of 5", font.valid);
    const uint8_t* space = font.Glyph(' ');
    bool blank = true;
    for (int r = 0; r < dp::kGlyphH; ++r) blank = blank && space[r] == 0;
    Check("font: space is blank", blank);
    int distinct = 0;
    for (char c = '!'; c <= '~'; ++c) {
        bool any = false;
        for (int r = 0; r < dp::kGlyphH; ++r) any = any || font.Glyph(c)[r] != 0;
        distinct += any ? 1 : 0;
    }
    Check("font: every printable letter has dots", distinct == 94);
    Check("font: outside ASCII draws '?'", font.Glyph('\x01') == font.Glyph('?'));
    Check("font: A's top is .###.", font.Glyph('A')[0] == 0x0E);
    Check("font: g has a descender", font.Glyph('g')[7] != 0 && font.Glyph('a')[7] == 0);
    // Letters are told apart.
    bool unique = true;
    for (char a = '!'; a <= '~'; ++a) {
        for (char b = static_cast<char>(a + 1); b <= '~' && b > a; ++b) {
            bool same = true;
            for (int r = 0; r < dp::kGlyphH; ++r) same = same && font.Glyph(a)[r] == font.Glyph(b)[r];
            if (same) {
                std::printf("  the same glyph: %c %c\n", a, b);
                unique = false;
            }
        }
    }
    Check("font: no two glyphs alike", unique);

    dp::Canvas rgba(16, 16, false);
    dp::Canvas bgra(16, 16, true);
    const uint32_t red = rgba.Pack({200, 10, 20, 255});
    Check("canvas: RGBA bytes", (red & 0xFF) == 200 && ((red >> 16) & 0xFF) == 20 && (red >> 24) == 255);
    const uint32_t red2 = bgra.Pack({200, 10, 20, 255});
    Check("canvas: BGRA bytes", (red2 & 0xFF) == 20 && ((red2 >> 16) & 0xFF) == 200);
    const uint32_t half = rgba.Pack({200, 100, 0, 255}, 0.5f);
    Check("canvas: premultiplied", (half & 0xFF) == 100 && ((half >> 8) & 0xFF) == 50 && (half >> 24) == 128);
    Check("canvas: clear is see-through", rgba.Pack({255, 255, 255, 255}, 0.0f) == 0u);
    rgba.Fill(-5, -5, 3, 3, red);
    Check("canvas: fill clipped", rgba.At(0, 0) == red && rgba.At(2, 2) == red && rgba.At(3, 3) == 0u);
    dp::Canvas text(64, 20, false);
    const int end = text.Text(0, 0, "Hi", 0xFFFFFFFFu, 2, 64);
    Check("canvas: text advances 6 a letter at scale 1 (12 at 2)", end == 24);
    Check("canvas: H's left column lit", text.At(0, 0) == 0xFFFFFFFFu && text.At(1, 1) == 0xFFFFFFFFu);
    Check("canvas: H's middle at the top dark", text.At(4, 0) == 0u);
    const int stopped = text.Text(0, 0, "abcdefgh", 0xFFFFFFFFu, 2, 30);
    Check("canvas: text stops at its edge", stopped == 24);
    dp::Canvas line(32, 32, false);
    line.LineTo(0, 10, 31, 10, 1u, 2);
    Check("canvas: a line, 2 high", line.At(0, 10) == 1u && line.At(31, 11) == 1u && line.At(15, 12) == 0u);
    line.LineTo(0, 0, 31, 31, 2u, 1);
    Check("canvas: a diagonal reaches its end", line.At(31, 31) == 2u && line.At(16, 16) == 2u);
    line.LineTo(-50, 5, 100, 5, 3u, 1);
    Check("canvas: a line off the canvas is clipped", line.At(0, 5) == 3u && line.At(31, 5) == 3u);
}

void Ring() {
    static dp::TimeRing ring;
    std::vector<dp::TimeRing::Sample> out;
    ring.Recent(1000000, 3.0f, &out);
    Check("ring: empty", out.empty());
    // 90 Hz for 5 s.
    uint64_t t = 1000000;
    for (int i = 0; i < 450; ++i) {
        t += 11111;
        ring.Push(t, 11111);
    }
    ring.Recent(t, 3.0f, &out);
    Check("ring: 3 s of 90 Hz", out.size() >= 268 && out.size() <= 271);
    Check("ring: oldest first", out.front().ageS > out.back().ageS && out.back().ageS < 0.001f);
    Check("ring: the time kept", Near(out.back().ms, 11.11f, 0.01f));
    Check("ring: within the window", out.front().ageS <= 3.0f);
    // More than it holds.
    for (int i = 0; i < 5000; ++i) {
        t += 1000;
        ring.Push(t, 1000);
    }
    ring.Recent(t, 3.0f, &out);
    Check("ring: never more than it holds", out.size() < static_cast<size_t>(dp::TimeRing::kSize));
    Check("ring: 1 ms frames", Near(out.back().ms, 1.0f, 0.01f));
    // A long stall is kept whole.
    t += 250000;
    ring.Push(t, 250000);
    ring.Recent(t, 3.0f, &out);
    Check("ring: a 250 ms stall", Near(out.back().ms, 250.0f, 0.01f));
    // Time wraps (the 0.1 ms count past 32 bits): ages stay right.
    static dp::TimeRing wrap;
    const uint64_t edge = (uint64_t(1) << 32) * 100 - 500000;  // 0.5 s before the wrap
    uint64_t w = edge;
    for (int i = 0; i < 100; ++i) {
        w += 10000;
        wrap.Push(w, 10000);
    }
    wrap.Recent(w, 3.0f, &out);
    Check("ring: across the wrap", out.size() == 100 && Near(out.front().ageS, 0.99f, 0.002f));
}

void Graph() {
    Check("graph: 72 Hz, smooth: 33 ms top", Near(dp::GraphTopMs(13.9f, 13.9f), 33.3f));
    Check("graph: 90 Hz, smooth: 25 ms", Near(dp::GraphTopMs(11.1f, 11.1f), 25.0f));
    Check("graph: 120 Hz, smooth: 20 ms", Near(dp::GraphTopMs(8.3f, 8.33f), 20.0f));
    Check("graph: a 45 ms game frame: 50", Near(dp::GraphTopMs(45.0f, 13.9f), 50.0f));
    Check("graph: a hitch of 90 ms: 100", Near(dp::GraphTopMs(90.0f, 13.9f), 100.0f));
    Check("graph: a stall past 200 is cut at 200", Near(dp::GraphTopMs(900.0f, 13.9f), 200.0f));
    Check("graph: no refresh known", Near(dp::GraphTopMs(5.0f, 0.0f), 20.0f));
    Check("graph: 0 ms at the bottom", dp::GraphY(0.0f, 33.3f, 100, 50) == 149);
    Check("graph: the top at the top", dp::GraphY(33.3f, 33.3f, 100, 50) == 100);
    Check("graph: above the top clamped", dp::GraphY(500.0f, 33.3f, 100, 50) == 100);
    Check("graph: below 0 clamped", dp::GraphY(-1.0f, 33.3f, 100, 50) == 149);
    Check("graph: half way", dp::GraphY(16.65f, 33.3f, 0, 101) == 50);
    Check("graph: the newest at the right", dp::GraphX(0.0f, 3.0f, 8, 496) == 503);
    Check("graph: 3 s ago at the left", dp::GraphX(3.0f, 3.0f, 8, 496) == 8);
    Check("graph: older than the window clamped", dp::GraphX(9.0f, 3.0f, 8, 496) == 8);
    // The graph and the text keep to their parts of the panel.
    Check("layout: the graph below the text", dp::kGraphY >= dp::kTextBottom && dp::kGraphH >= 150);
    Check("layout: the panel's shape is 25 x 18 cm",
          std::fabs(static_cast<float>(dp::kWidth) / dp::kHeight - dp::kWidthM / dp::kHeightM) < 0.01f);
    dp::Canvas c(dp::kWidth, dp::kHeight, false);
    dp::Status s;
    dp::DrawText(&c, s, 0.55f);
    const uint32_t bg = c.Pack({12, 14, 20, 255}, 0.55f);
    Check("draw: text background see-through", c.At(dp::kWidth - 2, 2) == bg && (bg >> 24) == 140);
    Check("draw: the graph's part untouched by the text", c.At(dp::kWidth / 2, dp::kGraphY + 10) == 0u);
    std::vector<dp::TimeRing::Sample> game, xr;
    for (int i = 0; i < 135; ++i) game.push_back({3.0f - i * (3.0f / 135), 22.2f});
    for (int i = 0; i < 216; ++i) xr.push_back({3.0f - i * (3.0f / 216), 13.9f});
    dp::DrawGraph(&c, game, xr, 13.9f, 40.0f, 0.55f);
    // The orange line at 22.2 ms (one row above its y: lines are drawn 2 high from y - 1).
    const int gy = dp::GraphY(22.2f, 33.3f, dp::kGraphY, dp::kGraphH) - 1;
    Check("draw: the game's line where 22 ms is", c.At(dp::kGraphX + dp::kGraphW / 2, gy) == c.Pack(dp::kOrange));
    const int xy = dp::GraphY(13.9f, 33.3f, dp::kGraphY, dp::kGraphH) - 1;
    Check("draw: the headset's line where 13.9 ms is", c.At(dp::kGraphX + dp::kGraphW / 2, xy) == c.Pack(dp::kCyan));
    Check("draw: the text's part untouched by the graph", c.At(dp::kWidth - 2, 2) == bg);
}

void Placement() {
    const float identity[4] = {0, 0, 0, 1};
    float yaw = 1, pitch = 1;
    dp::HeadYawPitch(identity, &yaw, &pitch);
    Check("place: identity looks ahead", Near(yaw, 0.0f) && Near(pitch, 0.0f));
    // Turned 90 degrees left (about +Y).
    const float left[4] = {0, std::sin(dp::kPi / 4), 0, std::cos(dp::kPi / 4)};
    dp::HeadYawPitch(left, &yaw, &pitch);
    Check("place: turned left is +90", Near(yaw, dp::kPi / 2));
    // Looking 30 degrees up (about +X).
    const float up[4] = {std::sin(dp::kPi / 12), 0, 0, std::cos(dp::kPi / 12)};
    dp::HeadYawPitch(up, &yaw, &pitch);
    Check("place: looking up is +30", Near(pitch, dp::kPi / 6) && Near(yaw, 0.0f));

    dp::Settings s = dp::Parse(true, "");
    dp::Follow f;
    f.Update(0.0f, 0.0f, s, 0.0f);
    Check("place: placed at once", f.placed && Near(f.yaw, 35.0f * dp::kDeg) && Near(f.pitch, -20.0f * dp::kDeg));
    const float head[3] = {0.0f, 1.6f, 0.0f};
    const dp::Pose p = dp::Place(head, f.yaw, f.pitch, s);
    Check("place: to the left", p.position[0] < -0.3f);
    Check("place: below the eyes", p.position[1] < 1.6f - 0.2f);
    Check("place: ahead", p.position[2] < -0.5f);
    const float dist = std::sqrt(p.position[0] * p.position[0] + (p.position[1] - 1.6f) * (p.position[1] - 1.6f) +
                                 p.position[2] * p.position[2]);
    Check("place: 0.8 m away", Near(dist, 0.8f));
    Check("place: 25 x 18 cm", Near(p.width, 0.25f) && Near(p.height, 0.18f));
    // The quad's face (+Z) points back at the head.
    const float x = p.orientation[0], y = p.orientation[1], z = p.orientation[2], w = p.orientation[3];
    const float nx = 2.0f * (x * z + w * y), ny = 2.0f * (y * z - w * x), nz = 1.0f - 2.0f * (x * x + y * y);
    const float tx = (head[0] - p.position[0]) / dist, ty = (head[1] - p.position[1]) / dist,
                tz = (head[2] - p.position[2]) / dist;
    Check("place: faces the head", Near(nx * tx + ny * ty + nz * tz, 1.0f, 1.0e-3f));
    Check("place: a unit quaternion", Near(x * x + y * y + z * z + w * w, 1.0f));

    // Lazy: a quick turn is followed over time, not at once.
    f.Update(1.0f, 0.0f, s, 1.0f / 72.0f);
    const float want = 1.0f + 35.0f * dp::kDeg;
    Check("follow: a frame later, still behind", f.yaw < want - 0.5f);
    for (int i = 0; i < 72 * 3; ++i) f.Update(1.0f, 0.0f, s, 1.0f / 72.0f);
    Check("follow: there after 3 s", Near(f.yaw, want, 1.0e-3f));
    // Across +-180 degrees it goes the short way.
    dp::Follow g;
    dp::Settings centre = dp::Parse(true, "centre pitch 0");
    g.Update(3.1f, 0.0f, centre, 0.0f);
    g.Update(-3.1f, 0.0f, centre, 1.0f / 72.0f);
    Check("follow: the short way round", std::fabs(g.yaw) > 3.0f);
    dp::Settings locked = dp::Parse(true, "follow 0");
    dp::Follow h;
    h.Update(0.0f, 0.0f, locked, 0.0f);
    h.Update(1.0f, 0.2f, locked, 1.0f / 72.0f);
    Check("follow: 0 locks it to the head", Near(h.yaw, 1.0f + 35.0f * dp::kDeg) && Near(h.pitch, 0.2f - 20.0f * dp::kDeg));
}

void Hidden() {
    dp::Settings s = dp::Parse(true, "on hidden");
    Check("hidden: on but not shown", s.on && s.hidden && !dp::Shown(s) && s.understood);
    Check("hidden: an empty file is shown", dp::Shown(dp::Parse(true, "")));
    Check("hidden: no file is not shown", !dp::Shown(dp::Parse(false, "")));
    Check("toggle: an empty file hidden", dp::ToggledText("", true) == "on hidden\n");
    Check("toggle: shown again", dp::ToggledText("on hidden\n", false) == "on\n");
    Check("toggle: the other words kept",
          dp::ToggledText("right high\r\nalpha 0.3 Hidden\n", false) == "right high alpha 0.3\n");
    Check("toggle: hiding keeps them too", dp::ToggledText("left alpha 0.4\n", true) == "left alpha 0.4 hidden\n");
    Check("toggle: off becomes shown", dp::Shown(dp::Parse(true, dp::ToggledText("off\n", false))));
    Check("toggle: hidden parses hidden", !dp::Shown(dp::Parse(true, dp::ToggledText("scale 2", true))) &&
                                              dp::Parse(true, dp::ToggledText("scale 2", true)).scale == 2.0f);
}

void Chord() {
    namespace sc = tsv::xr::stickchord;
    // One poll every 11 ms (90 Hz).
    {
        sc::Chord c;
        int toggles = 0;
        bool l3Seen = false, r3Seen = false;
        uint64_t t = 1000;
        for (int i = 0; i < 100; ++i, t += 11) {  // L3 down, R3 down 33 ms later, held 1 s
            const sc::Output o = c.Update(true, t >= 1033, t);
            toggles += o.toggle ? 1 : 0;
            l3Seen |= o.l3;
            r3Seen |= o.r3;
        }
        Check("chord: within 50 ms toggles", toggles == 1);
        Check("chord: held, it toggles once", toggles == 1);
        Check("chord: neither click goes through", !l3Seen && !r3Seen);
        // Let go of both, then L3 alone: it goes through again.
        for (int i = 0; i < 5; ++i, t += 11) c.Update(false, false, t);
        bool through = false;
        for (int i = 0; i < 30; ++i, t += 11) through |= c.Update(true, false, t).l3;
        Check("chord: after it, L3 alone goes through", through);
    }
    {
        sc::Chord c;  // both on the same poll
        Check("chord: both at once toggles", c.Update(true, true, 5000).toggle);
        Check("chord: and only once", !c.Update(true, true, 5011).toggle);
    }
    {
        sc::Chord c;  // L3 alone, held: held back up to 50 ms, then through while held
        uint64_t t = 1000;
        bool early = false, late = false, toggled = false;
        for (int i = 0; i < 40; ++i, t += 11) {
            const sc::Output o = c.Update(true, false, t);
            toggled |= o.toggle;
            if (t - 1000 < sc::kWindowMs) early |= o.l3;
            else late |= o.l3;
        }
        Check("single: no toggle", !toggled);
        Check("single: held back inside the window", !early);
        Check("single: then through", late);
        Check("single: let go, gone", !c.Update(false, false, t).l3);
    }
    {
        sc::Chord c;  // R3 then L3 200 ms later: not a chord, R3 goes through, L3 too
        uint64_t t = 1000;
        bool toggled = false, r3 = false, l3 = false;
        for (int i = 0; i < 60; ++i, t += 11) {
            const sc::Output o = c.Update(t >= 1200, true, t);
            toggled |= o.toggle;
            r3 |= o.r3;
            l3 |= o.l3;
        }
        Check("late: 200 ms apart is no chord", !toggled && r3 && l3);
    }
    {
        sc::Chord c;  // the window's edges: 50 ms apart is a chord, 60 ms is not
        c.Update(false, true, 1000);
        Check("edge: 50 ms apart toggles", c.Update(true, true, 1050).toggle);
        sc::Chord d;
        d.Update(false, true, 1000);
        bool toggled = d.Update(true, true, 1060).toggle;
        bool l3 = false, r3 = false;
        for (uint64_t t = 1071; t < 1300; t += 11) {
            const sc::Output o = d.Update(true, true, t);
            toggled |= o.toggle;
            l3 |= o.l3;
            r3 |= o.r3;
        }
        Check("edge: 60 ms apart is no chord, both go through", !toggled && l3 && r3);
        sc::Chord e;  // R3 alone: through after 50 ms
        e.Update(false, true, 1000);
        Check("edge: held back at 40 ms", !e.Update(false, true, 1040).r3);
        Check("edge: through at 50 ms", e.Update(false, true, 1050).r3);
        sc::Chord f;  // a 30 ms click, let go inside the window: a tap
        f.Update(true, false, 1000);
        f.Update(true, false, 1030);
        Check("edge: a 30 ms click goes through as a tap", f.Update(false, false, 1040).l3);
    }
    {
        sc::Chord c;  // a quick tap of R3 (50 ms): not lost
        uint64_t t = 1000;
        bool r3 = false;
        for (int i = 0; i < 5; ++i, t += 11) r3 |= c.Update(false, true, t).r3;
        for (int i = 0; i < 20; ++i, t += 11) r3 |= c.Update(false, false, t).r3;
        Check("tap: a quick click still goes through", r3);
        Check("tap: and ends", !c.Update(false, false, t).r3);
    }
    {
        sc::Chord c;  // a second chord after letting go toggles again
        int toggles = 0;
        uint64_t t = 1000;
        for (int i = 0; i < 10; ++i, t += 11) toggles += c.Update(true, true, t).toggle;
        for (int i = 0; i < 10; ++i, t += 11) toggles += c.Update(false, false, t).toggle;
        for (int i = 0; i < 10; ++i, t += 11) toggles += c.Update(true, true, t).toggle;
        Check("chord: twice, two toggles", toggles == 2);
    }
}

}  // namespace

// The alert (native stereo failed): its words wrapped onto the panel, larger, straight ahead.
void Alert() {
    const std::vector<std::string> w = dp::Wrap("one two three four", 10);
    Check("alert: wrapped at spaces", w.size() == 2 && w[0] == "one two" && w[1] == "three four");
    const std::vector<std::string> narrow = dp::Wrap("one two three four", 9);
    Check("alert: a word that does not fit goes down", narrow.size() == 3 && narrow[1] == "three");
    const std::vector<std::string> cut = dp::Wrap("abcdefghijkl x", 5);
    Check("alert: a long word is cut", cut.size() == 3 && cut[0] == "abcde" && cut[1] == "fghij" && cut[2] == "kl x");
    Check("alert: spaces in a row", dp::Wrap("a  b", 10).size() == 1 && dp::Wrap("a  b", 10)[0] == "a b");
    Check("alert: empty", dp::Wrap("", 10).empty() && dp::Wrap("x", 0).empty());
    const std::string message =
        "Native stereo failed: the pairs stopped for 30 s in play (the second render skipped). The "
        "game will close. Start again to retry, or set Native stereo off in the launcher.";
    const std::vector<std::string> lines = dp::Wrap(message, dp::kAlertColumns - 1);
    bool fits = static_cast<int>(lines.size()) <= dp::kAlertLines;
    for (const std::string& l : lines) fits = fits && static_cast<int>(l.size()) < dp::kAlertColumns;
    Check("alert: the failure's message fits the panel", fits && dp::kAlertColumns >= 40);
    dp::Canvas c(dp::kWidth, dp::kHeight, false);
    dp::DrawAlert(&c, "NATIVE STEREO FAILED", message);
    Check("alert: drawn solid", (c.At(dp::kWidth / 2, dp::kHeight - 10) >> 24) > 200 &&
                                    c.At(1, 1) == c.Pack(dp::kRed));
    const dp::Settings a = dp::AlertSettings();
    Check("alert: ahead and larger", a.yawDeg == 0.0f && a.scale > 1.5f && a.on && !a.hidden);
}

int main() {
    Hidden();
    Chord();
    Switch();
    Lines();
    FontAndCanvas();
    Ring();
    Graph();
    Placement();
    Alert();
    std::printf("debug_panel_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
