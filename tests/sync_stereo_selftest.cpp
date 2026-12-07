// Offline checks for native stereo by rendering twice per tick (src/game/SyncStereo.h,
// docs/NATIVE-STEREO.md part B):
// 1. native_stereo.txt's words, and that a file with only them leaves the depth path alone.
// 2. Every place's bytes on a made image, on a moved copy, and refused on other bytes or a
//    wrong link.
// 3. The camera math: slot 43's product, the right eye's offset folded at the left's origin,
//    each eye's off-axis projection with the game's jitter kept.
// 4. With the game's exe (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's default folder): every
//    place at its pinned offset on the pinned build, what the code says (frame counter, render
//    frame, the game, the world's mode), and each generated signature once, at its place.
//    Skipped without the exe.

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "core/Signatures.h"
#include "game/SyncStereo.h"

using namespace tsv::syncstereo;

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

bool Near(float a, float b, float tolerance = 1.0e-4f) {
    return std::fabs(a - b) <= tolerance;
}

// --- 1. The switch ------------------------------------------------------------------------------

void TestSwitch() {
    Check("no file: off", ParseSwitch(false, "probe").mode == Mode::Off);
    Check("empty file: off", ParseSwitch(true, "").mode == Mode::Off);
    Check("probe", ParseSwitch(true, "probe").mode == Mode::Probe);
    Check("on, with spaces and CRLF", ParseSwitch(true, "  on  \r\n").mode == Mode::On);
    Check("upper case", ParseSwitch(true, "PROBE\n").mode == Mode::Probe);
    Check("sync=on", ParseSwitch(true, "sync=on").mode == Mode::On);
    Check("sync probe", ParseSwitch(true, "sync probe").mode == Mode::Probe);
    Check("the last word wins", ParseSwitch(true, "probe\noff\n").mode == Mode::Off);
    Check("a comment is not a word", ParseSwitch(true, "# probe\n").mode == Mode::Off);
    Check("a word after a comment's line", ParseSwitch(true, "# hi\nprobe # read only\n").mode ==
                                               Mode::Probe);
    Check("depth lines are not words",
          ParseSwitch(true, "depth_state=0x20\ngrid=2\n").mode == Mode::Off);
    Check("other words are not words", ParseSwitch(true, "probes\nonly\n").mode == Mode::Off);
    const Settings s = ParseSwitch(true, "on\nprobe_frames=60\nprobe_every=5\neyes=1\n"
                                         "particles=yes\n");
    Check("keys", s.mode == Mode::On && s.probeFrames == 60 && s.probeEvery == 5 && s.eyes &&
                      s.particles);
    const Settings d = ParseSwitch(true, "probe\nprobe_frames=0\nprobe_every=-3\n");
    Check("out of range keeps the defaults", d.probeFrames == 300 && d.probeEvery == 1 &&
                                                 !d.eyes && !d.particles);
    Check("sync only: a word alone", SyncOnly("probe\n"));
    Check("sync only: not with depth_state", !SyncOnly("probe\ndepth_state=0x20\n"));
    Check("sync only: not without a word", !SyncOnly("depth_state=0x20\n"));
    Check("sync only: not off", !SyncOnly("off\n"));
}

// --- 2. The places ------------------------------------------------------------------------------

struct Image {
    std::vector<uint8_t> bytes;
    const uint8_t* Fetch(uint32_t rva, size_t size) const {
        if (static_cast<size_t>(rva) + size > bytes.size()) return nullptr;
        return bytes.data() + rva;
    }
    void Put(uint32_t rva, const char* pattern) {
        tsv::sigs::Pattern p;
        tsv::sigs::Parse(pattern, p);
        for (size_t i = 0; i < p.bytes.size(); ++i) {
            bytes[rva + i] = p.keep[i] ? p.bytes[i] : 0x90;
        }
    }
    void Rel(uint32_t insn, uint32_t dispAt, uint32_t size, uint32_t target) {
        const int32_t disp = static_cast<int32_t>(static_cast<int64_t>(target) - insn - size);
        std::memcpy(&bytes[insn + dispAt], &disp, 4);
    }
};

// Every piece of every target written at `places`, and the links between them.
Image Made(const uint32_t (&places)[kTargets], uint32_t dataShift) {
    Image img;
    img.bytes.assign(0x900000, 0xCC);
    for (int i = 0; i < kTargets; ++i) {
        const TargetInfo& t = kTargetInfo[i];
        for (size_t j = 0; j < t.count; ++j) img.Put(places[i] + t.pieces[j].delta, t.pieces[j].pattern);
    }
    img.Rel(places[kTFrustum] + kFrustumCall, 1, 5, places[kTSetViewProj]);
    img.Rel(places[kTRebuild] + kRebuildWindowCall, 1, 5, places[kTWindowMatrix]);
    const uint32_t tick = places[kTGameTick];
    img.Rel(tick + kTickCounterInc, 2, 6, kFrameCounter + dataShift);
    img.Rel(tick + kTickBeginLea, 3, 7, kRenderFrame + dataShift);
    img.Rel(tick + kTickBeginCall, 1, 5, places[kTFrameBegin]);
    img.Rel(tick + kTickModeLea, 3, 7, kGameObject + dataShift);
    img.Rel(tick + kTickModeCall, 1, 5, places[kTWorldMode]);
    img.Rel(tick + kTickEndLea, 3, 7, kRenderFrame + dataShift);
    img.Rel(tick + kTickEndCall, 1, 5, places[kTFrameEnd]);
    img.Rel(tick + kTickAfterEndLea, 3, 7, kGameObject + dataShift);
    const int32_t mode = 0x80F09;
    std::memcpy(&img.bytes[places[kTWorldMode] + 3], &mode, 4);
    return img;
}

void Pinned(uint32_t (&places)[kTargets], uint32_t shift = 0) {
    for (int i = 0; i < kTargets; ++i) places[i] = kTargetInfo[i].rva + shift;
}

void TestPlaces() {
    uint32_t places[kTargets];
    Pinned(places);
    const Image img = Made(places, 0);
    const auto fetch = [&](uint32_t rva, size_t size) { return img.Fetch(rva, size); };
    const Found f = Follow(places, fetch);
    Check("made image: every place", f.AllOk() && f.ProbeOk());
    Check("made image: the code's globals", f.frameCounter == kFrameCounter &&
                                                f.renderFrame == kRenderFrame &&
                                                f.gameObject == kGameObject &&
                                                f.worldModeAt == 0x80F09);
    Check("made image: the returns", f.frameEndReturn == kFrameEndReturn &&
                                         f.frameBeginReturn == kFrameBeginReturn &&
                                         f.viewProjReturn == kViewProjReturn);

    // Moved: every function 0x1230 further, the globals 0x40 further.
    uint32_t moved[kTargets];
    Pinned(moved, 0x1230);
    const Image other = Made(moved, 0x40);
    const auto fetchMoved = [&](uint32_t rva, size_t size) { return other.Fetch(rva, size); };
    const Found m = Follow(moved, fetchMoved);
    Check("moved copy: every place", m.AllOk());
    Check("moved copy: the globals moved", m.frameCounter == kFrameCounter + 0x40 &&
                                               m.renderFrame == kRenderFrame + 0x40 &&
                                               m.gameObject == kGameObject + 0x40);
    Check("moved copy: the returns moved", m.frameEndReturn == kFrameEndReturn + 0x1230 &&
                                               m.viewProjReturn == kViewProjReturn + 0x1230);
    const Found wrong = Follow(places, fetchMoved);
    Check("moved copy, old places: nothing", !wrong.ProbeOk());

    // Other bytes: SetViewProj storing the VP at +0x431 instead of +0x430.
    Image bad = img;
    bad.bytes[kSetViewProj + 0x42 + 0x1E] = 0x31;
    const auto fetchBad = [&](uint32_t rva, size_t size) { return bad.Fetch(rva, size); };
    const Found b = Follow(places, fetchBad);
    Check("other bytes: that place refused", !b.ok[kTSetViewProj] && b.at[kTSetViewProj] == 0);
    Check("other bytes: the probe refused", !b.CameraOk() && !b.ProbeOk());
    Check("other bytes: the rest still found", b.ok[kTGameTick] && b.ok[kTFrustum]);

    // A wrong link: frame end's call goes elsewhere.
    Image link = img;
    link.Rel(kGameTick + kTickEndCall, 1, 5, kFrameEnd + 0x10);
    const auto fetchLink = [&](uint32_t rva, size_t size) { return link.Fetch(rva, size); };
    const Found l = Follow(places, fetchLink);
    Check("wrong link: refused", !l.tickCallsFrameEnd && l.frameEndReturn == 0 && !l.TickOk());
    // Frame begin and frame end on different objects.
    Image args = img;
    args.Rel(kGameTick + kTickEndLea, 3, 7, kRenderFrame + 8);
    const auto fetchArgs = [&](uint32_t rva, size_t size) { return args.Fetch(rva, size); };
    Check("different objects: refused", !Follow(places, fetchArgs).TickOk());
    // A place outside the image.
    uint32_t outside[kTargets];
    Pinned(outside);
    outside[kTFrameEnd] = 0x8FFFF0;
    Check("outside the image: refused", !Follow(outside, fetch).ok[kTFrameEnd]);
    uint32_t none[kTargets];
    Pinned(none);
    none[kTStorePrev] = 0;
    Check("no place: refused", !Follow(none, fetch).ok[kTStorePrev]);
}

// --- 3. The math --------------------------------------------------------------------------------

// The game's projection as RebuildProjection makes it, before its window.
void GameProjection(float tanH, float tanV, float n, float f, float out[16]) {
    std::memset(out, 0, 16 * sizeof(float));
    out[0] = 1.0f / tanH;
    out[5] = 1.0f / tanV;
    out[10] = -n / (f - n);
    out[11] = 1.0f;
    out[14] = n * f / (f - n);
}

void Ndc(const float clip[4], float* x, float* y, float* z) {
    *x = clip[0] / clip[3];
    *y = clip[1] / clip[3];
    *z = clip[2] / clip[3];
}

// A camera's world matrix: heading and pitch (radians), at a position.
void World(float heading, float pitch, const float at[3], float out[16]) {
    const float ch = std::cos(heading), sh = std::sin(heading);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float forward[3] = {ch * cp, sh * cp, sp};
    const float left[3] = {-sh, ch, 0.0f};
    const float up[3] = {-ch * sp, -sh * sp, cp};  // forward x left
    std::memset(out, 0, 16 * sizeof(float));
    for (int i = 0; i < 3; ++i) {
        out[i] = forward[i];
        out[4 + i] = left[i];
        out[8 + i] = up[i];
        out[12 + i] = at[i];
    }
    out[15] = 1.0f;
}

void TestMath() {
    float p[16];
    GameProjection(1.0f, 0.5f, 10.0f, 1.0e7f, p);
    Check("the game's projection is as expected", ProjectionAsExpected(p));
    const float at[3] = {100.0f, 200.0f, 50.0f};
    float w[16], vp[16], clip[4], x, y, z;
    World(0.0f, 0.0f, at, w);
    RelativeViewProj(w, p, vp);
    const float ahead[3] = {1100.0f, 200.0f, 50.0f};
    Clip(vp, at, ahead, clip);
    Ndc(clip, &x, &y, &z);
    Check("slot 43: straight ahead is the centre", Near(x, 0.0f) && Near(y, 0.0f));
    const float right[3] = {1100.0f, 200.0f - 1000.0f, 50.0f};  // -left is right
    Clip(vp, at, right, clip);
    Ndc(clip, &x, &y, &z);
    Check("slot 43: the right edge at tanH", Near(x, 1.0f) && Near(y, 0.0f));
    const float up[3] = {1100.0f, 200.0f, 550.0f};
    Clip(vp, at, up, clip);
    Ndc(clip, &x, &y, &z);
    Check("slot 43: the top edge at tanV", Near(x, 0.0f) && Near(y, 1.0f));
    const float nearPoint[3] = {110.0f, 200.0f, 50.0f};
    Clip(vp, at, nearPoint, clip);
    Ndc(clip, &x, &y, &z);
    Check("slot 43: reverse-Z, 1 at the near plane", Near(z, 1.0f, 1.0e-3f));

    // Turned and pitched: a point along each of its axes.
    World(0.7f, -0.3f, at, w);
    RelativeViewProj(w, p, vp);
    const float d = 800.0f;
    const float q[3] = {at[0] + d * w[0] - 0.5f * d * w[4] + 0.25f * d * w[8],
                        at[1] + d * w[1] - 0.5f * d * w[5] + 0.25f * d * w[9],
                        at[2] + d * w[2] - 0.5f * d * w[6] + 0.25f * d * w[10]};
    Clip(vp, at, q, clip);
    Ndc(clip, &x, &y, &z);
    Check("slot 43, turned: right and up by their tangents", Near(x, 0.5f) && Near(y, 0.5f));

    // The right eye at the left's origin, its offset folded in.
    float left[16], rightEye[16], vpRight[16], folded[16];
    World(0.7f, -0.3f, at, w);
    EyeWorld(w, 0, 3.2f, left);
    EyeWorld(w, 1, 3.2f, rightEye);
    Check("eyes: the left eye along +left",
          Near(left[12] - at[0], 3.2f * w[4]) && Near(left[13] - at[1], 3.2f * w[5]));
    Check("eyes: 6.4 cm apart", Near(std::sqrt((rightEye[12] - left[12]) * (rightEye[12] - left[12]) +
                                               (rightEye[13] - left[13]) * (rightEye[13] - left[13]) +
                                               (rightEye[14] - left[14]) * (rightEye[14] - left[14])),
                                     6.4f, 1.0e-3f));
    const float offset[3] = {rightEye[12] - left[12], rightEye[13] - left[13],
                             rightEye[14] - left[14]};
    RelativeViewProj(rightEye, p, vpRight);
    FoldOffset(vpRight, offset, folded);
    float worst = 0.0f;
    const float points[4][3] = {{at[0] + 30.0f, at[1] - 4.0f, at[2] + 2.0f},
                                {at[0] + 500.0f, at[1] + 300.0f, at[2] - 80.0f},
                                {at[0] - 200.0f, at[1] + 900.0f, at[2] + 40.0f},
                                {at[0] + 9000.0f, at[1] - 7000.0f, at[2] + 100.0f}};
    for (const auto& pt : points) {
        float a[4], b[4];
        Clip(vpRight, rightEye + 12, pt, a);
        Clip(folded, left + 12, pt, b);
        for (int j = 0; j < 4; ++j) worst = std::fmax(worst, std::fabs(a[j] - b[j]) / (1.0f + std::fabs(a[j])));
    }
    Check("fold: the left origin and the folded VP are the right eye", worst < 1.0e-4f);
    float unfolded[16];
    const float zero[3] = {};
    FoldOffset(vpRight, zero, unfolded);
    Check("fold: no offset, no change", MaxDiff(unfolded, vpRight) == 0.0f);

    // Each eye's own frustum, the game's jitter kept.
    const float tan[4] = {-1.0f, 0.8f, 0.9f, -1.1f};
    float game[16], eye[16];
    GameProjection(1.0f, 1.1f, 10.0f, 1.0e7f, game);
    game[8] = 0.002f;   // the game's jitter
    game[9] = -0.001f;
    Check("eye projection: made", EyeProjection(game, tan, eye));
    World(0.0f, 0.0f, at, w);
    RelativeViewProj(w, eye, vp);
    const float edges[4][3] = {{1100.0f, 200.0f + 1000.0f, 50.0f},   // x/z = -1 (left)
                               {1100.0f, 200.0f - 800.0f, 50.0f},    // x/z = 0.8
                               {1100.0f, 200.0f, 50.0f + 900.0f},    // y/z = 0.9
                               {1100.0f, 200.0f, 50.0f - 1100.0f}};  // y/z = -1.1
    float e[4][3];
    for (int i = 0; i < 4; ++i) {
        Clip(vp, at, edges[i], clip);
        Ndc(clip, &e[i][0], &e[i][1], &e[i][2]);
    }
    Check("eye projection: left edge -1 (+ jitter)", Near(e[0][0], -1.0f + 0.002f));
    Check("eye projection: right edge +1 (+ jitter)", Near(e[1][0], 1.0f + 0.002f));
    Check("eye projection: top edge +1 (+ jitter)", Near(e[2][1], 1.0f - 0.001f));
    Check("eye projection: bottom edge -1 (+ jitter)", Near(e[3][1], -1.0f - 0.001f));
    Check("eye projection: depth rows kept", eye[10] == game[10] && eye[14] == game[14] &&
                                                 eye[11] == game[11] && eye[15] == game[15]);
    // P23 = -1 (the other sign): the same edges with the camera looking down -z.
    float neg[16], negEye[16];
    std::memcpy(neg, game, sizeof(neg));
    neg[8] = 0.0f;
    neg[9] = 0.0f;
    neg[10] = -neg[10];
    neg[11] = -1.0f;
    Check("eye projection, s = -1: made", EyeProjection(neg, tan, negEye));
    const float tx = -1.0f, tz = -1.0f;  // x/(-z) = tan left
    const float cx = tx * negEye[0] + tz * negEye[8], cw = tz * negEye[11];
    Check("eye projection, s = -1: left edge -1", Near(cx / cw, -1.0f));
    // Refused.
    float out[16] = {};
    float oddSign[16];
    std::memcpy(oddSign, game, sizeof(oddSign));
    oddSign[11] = 0.5f;
    Check("eye projection: an odd P23 refused", !EyeProjection(oddSign, tan, out) && out[0] == 0.0f);
    const float flipped[4] = {0.8f, -1.0f, 0.9f, -1.1f};
    Check("eye projection: no frustum refused", !EyeProjection(game, flipped, out));
    const float tinyGame[16] = {};
    Check("eye projection: an empty projection refused", !EyeProjection(tinyGame, tan, out));

    float tanH = 0.0f, tanV = 0.0f;
    const float other[4] = {-0.8f, 1.0f, 0.9f, -1.1f};
    UnionTangents(tan, other, &tanH, &tanV);
    Check("union tangents", Near(tanH, 1.0f) && Near(tanV, 1.1f));
}

// --- Phase 2's pure parts -------------------------------------------------------------------

void TestSecondRender() {
    float c[kClockFloats];
    for (int i = 0; i < kClockFloats; ++i) c[i] = 1.0f + i;
    c[0] = 0.011f;
    c[12] = 0.5f;
    c[20] = 2.0f;
    FreezeClock(c);
    Check("clock: real dt tiny", Near(c[0], 1.0e-4f, 1.0e-9f));
    Check("clock: game dts zero", c[2] == 0.0f && c[6] == 0.0f && c[14] == 0.0f);
    Check("clock: the tick's test still sees time move", c[10] != 0.0f &&
                                                              Near(c[10], 0.5e-4f, 1.0e-9f));
    Check("clock: the particles' step tiny", Near(c[18], 2.0e-4f, 1.0e-9f));
    Check("clock: the rest untouched", c[1] == 2.0f && c[12] == 0.5f && c[20] == 2.0f);
    bool frozenOnly = true;
    for (int i = 0; i < kClockFloats; ++i) {
        bool listed = false;
        for (const int k : kFrozenIndices) listed = listed || k == i;
        const bool changed = !(i == 0 || i == 2 || i == 6 || i == 10 || i == 14 || i == 18);
        frozenOnly = frozenOnly && (listed != changed);
    }
    Check("clock: the restored indices are the frozen ones", frozenOnly);
    Check("stamp: this frame back to the last", RewoundStamp(500, 500) == 499);
    Check("stamp: older ones left", RewoundStamp(498, 500) == 498 && RewoundStamp(0, 500) == 0);
    int steps = 0, timed = 0, particles = 0, audio = 0, loaded = 0, context = 0;
    for (const Step& st : kRenderSteps) {
        ++steps;
        timed += (st.flags & kTimeMoves) ? 1 : 0;
        particles += (st.flags & kParticles) ? 1 : 0;
        loaded += (st.flags & kLoadArg) ? 1 : 0;
        context += st.ctxAt ? 1 : 0;
    }
    for (const Step& st : kPrepSteps) audio += (st.flags & kAudio) ? 1 : 0;
    Check("steps: 53 in the render half", steps == 53);
    Check("steps: 7 only while time moves", timed == 7);
    Check("steps: one particle step, one audio call", particles == 1 && audio == 1);
    Check("steps: one loaded argument, five contexts", loaded == 1 && context == 5);
    Check("steps: frame view and frame end there",
          std::strcmp(kRenderSteps[33].name, "36 frame view") == 0 &&
              kRenderSteps[std::size(kRenderSteps) - 1].target == kFrameEnd);
    bool ordered = true;
    for (size_t i = 1; i < std::size(kRenderSteps); ++i) {
        ordered = ordered && kRenderSteps[i].call > kRenderSteps[i - 1].call;
    }
    for (size_t i = 1; i < std::size(kPrepSteps); ++i) {
        ordered = ordered && kPrepSteps[i].call > kPrepSteps[i - 1].call;
    }
    Check("steps: in the tick's order", ordered && kPrepSteps[9].call < kRenderSteps[0].call);
}

// --- 4. The game's exe --------------------------------------------------------------------------

struct Text {
    const uint8_t* data = nullptr;
    size_t size = 0;
    uint32_t rva = 0;
};

bool FindText(const std::vector<uint8_t>& exe, Text& t) {
    auto u16 = [&](size_t o) { uint16_t v; std::memcpy(&v, &exe[o], 2); return v; };
    auto u32 = [&](size_t o) { uint32_t v; std::memcpy(&v, &exe[o], 4); return v; };
    if (exe.size() < 0x400 || exe[0] != 'M' || exe[1] != 'Z') return false;
    const size_t pe = u32(0x3C);
    if (pe + 24 > exe.size() || u32(pe) != 0x00004550) return false;
    const uint16_t count = u16(pe + 6);
    const size_t first = pe + 24 + u16(pe + 20);
    for (uint16_t i = 0; i < count; ++i) {
        const size_t s = first + i * 40;
        if (s + 40 > exe.size()) return false;
        if (std::memcmp(&exe[s], ".text\0\0\0", 8) == 0) {
            const uint32_t virt = u32(s + 8), rva = u32(s + 12), raw = u32(s + 16), at = u32(s + 20);
            const size_t n = virt < raw ? virt : raw;
            if (static_cast<size_t>(at) + n > exe.size()) return false;
            t = {exe.data() + at, n, rva};
            return true;
        }
    }
    return false;
}

void TestGame(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<uint8_t> exe((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
    if (exe.empty()) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    Text text;
    Check("the exe has a .text section", FindText(exe, text));
    if (!text.data) return;
    const bool pinned = exe.size() == tsv::modswitch::kPinnedSize;
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (rva < text.rva || rva + size > text.rva + text.size) return nullptr;
        return text.data + (rva - text.rva);
    };
    uint32_t places[kTargets];
    Pinned(places);
    const Found f = Follow(places, fetch);
    int found = 0;
    for (int i = 0; i < kTargets; ++i) found += f.ok[i] ? 1 : 0;
    // Each target's generated signature: once, at its place.
    int signatures = 0, atPlace = 0;
    const char* names[] = {"CameraFrustum", "SetViewProjFrustum", "CameraTemporal",
                           "CameraStorePrev", "CameraUpdateWorld", "RebuildProjection",
                           "WindowMatrix", "CameraSetCut", "GameTick", "FrameBegin", "FrameEnd",
                           "WorldMode", "FrameEndReturn", "FrameBeginReturn", "ViewProjReturn"};
    for (const char* name : names) {
        for (const tsv::sigs::Signature& sig : tsv::sigs::kSignatures) {
            if (std::strcmp(sig.name, name) != 0) continue;
            ++signatures;
            tsv::sigs::Pattern p;
            size_t where[2] = {};
            if (tsv::sigs::Parse(sig.pattern, p) &&
                tsv::sigs::FindAll(text.data, text.size, p, where, 1) == 1 &&
                text.rva + where[0] + sig.at == sig.rva) {
                ++atPlace;
            }
        }
    }
    const Plan plan = CheckPlan(f, fetch);
    // The same with one call's target moved: the plan names that step.
    std::vector<uint8_t> copy(text.data, text.data + text.size);
    const auto fetchCopy = [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (rva < text.rva || rva + size > text.rva + text.size) return nullptr;
        return copy.data() + (rva - text.rva);
    };
    const uint32_t frameView = kRenderSteps[33].call;
    if (frameView + 5 <= text.rva + text.size && frameView >= text.rva) copy[frameView - text.rva + 1] ^= 0x10;
    const Plan broken = CheckPlan(f, fetchCopy);
    if (pinned) {
        Check("pinned exe: the second render's plan", plan.ok && plan.steps == 67);
        Check("pinned exe: a moved call refused by name",
              !broken.ok && std::strcmp(broken.failed, "36 frame view") == 0 &&
                  std::strcmp(broken.why, "the call") == 0);
        Check("pinned exe: every place at its offset", f.AllOk() && found == kTargets);
        Check("pinned exe: the code's globals", f.frameCounter == kFrameCounter &&
                                                    f.renderFrame == kRenderFrame &&
                                                    f.gameObject == kGameObject &&
                                                    f.worldModeAt == 0x80F09);
        Check("pinned exe: the returns", f.frameEndReturn == kFrameEndReturn &&
                                             f.frameBeginReturn == kFrameBeginReturn &&
                                             f.viewProjReturn == kViewProjReturn);
        Check("pinned exe: each signature once, at its place",
              signatures == static_cast<int>(std::size(names)) && atPlace == signatures);
    }
    std::printf("game exe: the second render's plan %s (%d steps%s%s)\n", plan.ok ? "ok" : "NOT ok",
                plan.steps, plan.ok ? "" : ", failed at ", plan.ok ? "" : plan.failed);
    std::printf("game exe (%s build): %d of %d places at their offsets, links %s, frame counter "
                "+0x%X, render frame +0x%X, the game +0x%X, world mode +0x%X; %d of %d "
                "signatures once at their place\n",
                pinned ? "the pinned" : "another", found, static_cast<int>(kTargets),
                f.ProbeOk() && f.rebuildCallsWindow ? "all" : "NOT all", f.frameCounter,
                f.renderFrame, f.gameObject, f.worldModeAt, atPlace, signatures);
}

}  // namespace

int main(int argc, char** argv) {
    TestSwitch();
    TestPlaces();
    TestMath();
    TestSecondRender();
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        const char* env = std::getenv("TSUSHIMAVR_GAME_EXE");
        exe = env ? env
                  : "C:\\Program Files (x86)\\Steam\\steamapps\\common\\"
                    "Ghost of Tsushima DIRECTOR'S CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
