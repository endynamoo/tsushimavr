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
                                                 d.eyes && !d.particles && !d.eyeHistory &&
                                                 d.waitMs == 3);
    // 2026-12-08: `on` is both eyes unless eyes=0 (the first gate).
    Check("on: both eyes by default", ParseSwitch(true, "on\n").eyes);
    Check("eyes=0: the first gate", !ParseSwitch(true, "on\neyes=0\n").eyes &&
                                        !ParseSwitch(true, "on\neyes off\n").eyes &&
                                        !ParseSwitch(true, "on\neyes=no\n").eyes);
    Check("eyes=1 still both", ParseSwitch(true, "on\neyes=1\n").eyes);
    const Settings h = ParseSwitch(true, "on\neye_history=1\nwait_ms=6\n");
    Check("eye_history and wait_ms", h.eyeHistory && h.waitMs == 6);
    Check("wait_ms out of range keeps 3", ParseSwitch(true, "on\nwait_ms=9\n").waitMs == 3 &&
                                              ParseSwitch(true, "on\nwait_ms=-1\n").waitMs == 3);
    Check("wait_ms=0: no wait", ParseSwitch(true, "on\nwait_ms=0\n").waitMs == 0);
    // 2026-12-09: the shadow frame (kShadowFrameSite): the left eye's for both by default.
    Check("shadow_frame: left by default", ParseSwitch(true, "on\n").shadowFrameLeft &&
                                               ParseSwitch(false, "").shadowFrameLeft);
    Check("shadow_frame=each: the old way",
          !ParseSwitch(true, "on\nshadow_frame=each\n").shadowFrameLeft &&
              !ParseSwitch(true, "on\nshadow_frame 0\n").shadowFrameLeft &&
              !ParseSwitch(true, "on\nSHADOW_FRAME=Off\n").shadowFrameLeft);
    // 2026-12-11 (B11): gpu_wait=, skin_wait=, history_cut=, all off by default.
    {
        const Settings d = ParseSwitch(true, "on\n");
        Check("B11: all off by default", !d.gpuWait && !d.skinWait &&
                                             d.historyCut == static_cast<uint8_t>(HistoryCut::None));
        const Settings a = ParseSwitch(true, "on\ngpu_wait=1\nskin_wait on\nhistory_cut=right\n");
        Check("B11: the words", a.gpuWait && a.skinWait &&
                                    a.historyCut == static_cast<uint8_t>(HistoryCut::Right) &&
                                    a.mode == Mode::On && a.eyes && a.shadowFrameLeft);
        Check("B11: history_cut both, then none; a bad word keeps the last",
              ParseSwitch(true, "on\nhistory_cut both\n").historyCut ==
                      static_cast<uint8_t>(HistoryCut::Both) &&
                  ParseSwitch(true, "on\nhistory_cut=both\nhistory_cut=none\n").historyCut ==
                      static_cast<uint8_t>(HistoryCut::None) &&
                  ParseSwitch(true, "on\nhistory_cut=right\nhistory_cut=maybe\n").historyCut ==
                      static_cast<uint8_t>(HistoryCut::Right));
        Check("B11: gpu_wait=0 and a comment's word",
              !ParseSwitch(true, "on\ngpu_wait=0\n").gpuWait &&
                  !ParseSwitch(true, "on\n# gpu_wait=1\n").gpuWait);
        Check("B11: CutsBefore", !CutsBefore(0, 0) && !CutsBefore(0, 1) && !CutsBefore(1, 0) &&
                                     CutsBefore(1, 1) && CutsBefore(2, 0) && CutsBefore(2, 1));
        Check("B11: names", std::strcmp(HistoryCutName(0), "none") == 0 &&
                                std::strcmp(HistoryCutName(1), "right") == 0 &&
                                std::strcmp(HistoryCutName(2), "both") == 0);
        // The bone job's list on made memory: three objects, their ready bytes.
        uint8_t objects[3][0x40] = {};
        uintptr_t list[3] = {reinterpret_cast<uintptr_t>(objects[0]),
                             reinterpret_cast<uintptr_t>(objects[1]),
                             reinterpret_cast<uintptr_t>(objects[2])};
        const auto readPtr = [](uintptr_t at, uintptr_t* v) {
            if (!at) return false;
            std::memcpy(v, reinterpret_cast<const void*>(at), sizeof(*v));
            return true;
        };
        const auto readByte = [](uintptr_t at, uint8_t* v) {
            *v = *reinterpret_cast<const uint8_t*>(at);
            return true;
        };
        const uintptr_t l = reinterpret_cast<uintptr_t>(list);
        int n = -1;
        Check("B11 skin: an empty list is ready",
              SkinState(0, 0, readPtr, readByte, &n) == Skin::Ready && n == 0);
        Check("B11 skin: none ready", SkinState(3, l, readPtr, readByte, &n) == Skin::NotReady && n == 3);
        objects[0][kSkinReadyAt] = 1;
        objects[2][kSkinReadyAt] = 1;
        Check("B11 skin: one not ready", SkinState(3, l, readPtr, readByte, &n) == Skin::NotReady && n == 1);
        objects[1][kSkinReadyAt] = 1;
        Check("B11 skin: all ready", SkinState(3, l, readPtr, readByte, &n) == Skin::Ready && n == 0);
        list[1] = 0;
        Check("B11 skin: a null entry is unread", SkinState(3, l, readPtr, readByte, &n) == Skin::Unread);
        Check("B11 skin: a bad count is unread",
              SkinState(-1, l, readPtr, readByte, &n) == Skin::Unread &&
                  SkinState(kSkinMost + 1, l, readPtr, readByte, &n) == Skin::Unread &&
                  SkinState(2, 0, readPtr, readByte, &n) == Skin::Unread);
        Check("B11 skin: only skin_wait skips, and only not ready",
              SkinAllows(Skin::NotReady, false) && !SkinAllows(Skin::NotReady, true) &&
                  SkinAllows(Skin::Ready, true) && SkinAllows(Skin::Unread, true));
        Check("B11: the GPU wait is bounded", kGpuWaitMostMs > 0 && kGpuWaitMostMs <= 50);
    }
    Check("shadow_frame=left, and a bad word keeps left",
          ParseSwitch(true, "on\nshadow_frame=each\nshadow_frame=left\n").shadowFrameLeft &&
              ParseSwitch(true, "on\nshadow_frame=maybe\n").shadowFrameLeft);
    // The shadow mask's stamp is kept when the second render skips the shadow frame; every other
    // stamp is rewound either way.
    {
        int rewound = 0, kept = 0, shadowKept = 0;
        for (const Stamp& st : kStamps) {
            if (RewindsStamp(st, true)) ++rewound;
            else ++kept;
            if (!RewindsStamp(st, true) && st.stampAt && st.stamp == kShadowFrameStamp) {
                ++shadowKept;
            }
        }
        bool allWithout = true;
        for (const Stamp& st : kStamps) allWithout = allWithout && RewindsStamp(st, false);
        Check("stamps: only the shadow mask's kept with the skip",
              kept == 1 && shadowKept == 1 && rewound == static_cast<int>(std::size(kStamps)) - 1);
        Check("stamps: all rewound without the skip", allWithout);
        Check("stamps: the shadow mask's is the shadow frame's",
              std::strcmp(kStamps[1].name, "shadow mask") == 0 &&
                  kStamps[1].stamp == kShadowFrameStamp);
    }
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
    // Another hook's jump over a function's first bytes (the camera's RebuildProjection hook,
    // in memory): that place is refused there, so the second render's plan is checked in the
    // exe file's own bytes (FileText) instead.
    Image hooked = Made(places, 0);
    hooked.Put(places[kTRebuild], "E9 00 00 00 00 90 90 90 90 90 90");
    const auto fetchHooked = [&](uint32_t rva, size_t size) { return hooked.Fetch(rva, size); };
    const Found fh = Follow(places, fetchHooked);
    Check("a hooked first instruction: refused in memory", !fh.ok[kTRebuild] && !fh.AllOk() &&
                                                               fh.ProbeOk());
    Check("a hooked first instruction: the plan refused in memory",
          !CheckPlan(fh, fetchHooked).ok &&
              std::strcmp(CheckPlan(fh, fetchHooked).failed, "the places") == 0);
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

// --- `on`'s health, its fall-back and the frame rate ----------------------------------------

void TestHealth() {
    HealthWindow w;
    w.ticks = 100;
    w.ran = 100;
    w.presents = 200;
    Check("health: too few ticks waits", Judge(w, true) == Verdict::Wait);
    w.ticks = 300;
    w.ran = 300;
    w.presents = 600;
    w.headsetFrames = 280;
    w.headsetPairs = 270;
    Check("health: two presents a tick, pairs shown: good", Judge(w, true) == Verdict::Good);
    HealthWindow edge = w;
    edge.presents = 300 + 150;
    Check("health: half the second renders presented: still good",
          Judge(edge, true) == Verdict::Good);
    edge.presents = 300 + 149;
    Check("health: fewer: no present of its own", Judge(edge, true) == Verdict::NoPresent);
    HealthWindow none = w;
    none.presents = 300;
    Check("health: one present a tick: no present of its own",
          Judge(none, true) == Verdict::NoPresent);
    HealthWindow extra = w;
    extra.presents = 751;
    Check("health: over 1.25x the renders: extra presents",
          Judge(extra, true) == Verdict::ExtraPresents);
    extra.presents = 750;
    Check("health: 1.25x: still good", Judge(extra, true) == Verdict::Good);
    HealthWindow busy = w;
    busy.ran = 149;
    busy.busy = 151;
    busy.presents = 449;
    Check("health: under half ran: busy", Judge(busy, true) == Verdict::Busy);
    busy.ran = 150;
    busy.presents = 450;
    Check("health: half ran: not busy", Judge(busy, true) == Verdict::Good);
    HealthWindow nopairs = w;
    nopairs.headsetPairs = 139;
    Check("health: under half the headset's frames pairs: no pairs",
          Judge(nopairs, true) == Verdict::NoPairs);
    Check("health: the first gate (no eyes) does not ask for pairs",
          Judge(nopairs, false) == Verdict::Good);
    HealthWindow fewHeadset = nopairs;
    fewHeadset.headsetFrames = 100;
    fewHeadset.headsetPairs = 0;
    Check("health: too few headset frames: not judged on pairs",
          Judge(fewHeadset, true) == Verdict::Good);
    // Twice in a row falls back; a good window in between forgives.
    HealthJudge j;
    Check("judge: one bad window: not yet", !j.Add(Verdict::Busy));
    Check("judge: a wait changes nothing", !j.Add(Verdict::Wait) && j.bad == 1);
    Check("judge: a good one forgives", !j.Add(Verdict::Good) && j.bad == 0);
    Check("judge: bad again: not yet", !j.Add(Verdict::NoPresent));
    Check("judge: twice in a row: falls back", j.Add(Verdict::NoPairs) &&
                                                   j.last == Verdict::NoPairs);
    bool named = true;
    for (int v = 0; v <= static_cast<int>(Verdict::NoPairs); ++v) {
        named = named && std::strcmp(VerdictName(static_cast<Verdict>(v)), "?") != 0;
    }
    Check("judge: every verdict has a name", named);
    Check("rate: per second", PerSecond(450, 10000) == 45.0 && PerSecond(7, 0) == 0.0);

    // The jobs after frame end: the flip set jobs made to 0 and jobs done is the frame's count,
    // which the old `made == done` test never saw as finished (the bug: ran 0 in every run).
    Check("jobs: after the flip, all closed: done", JobsAfterFlip(true, 42, 0, 42) == Jobs::Done);
    Check("jobs: a frame without jobs: done", JobsAfterFlip(true, 0, 0, 0) == Jobs::Done);
    Check("jobs: closed past the flip's count: done", JobsAfterFlip(true, 40, 0, 42) == Jobs::Done);
    Check("jobs: still closing: running", JobsAfterFlip(true, 42, 0, 41) == Jobs::Running);
    Check("jobs: one opened after the flip: open", JobsAfterFlip(true, 42, 1, 42) == Jobs::Open);
    Check("jobs: no flip: not this frame's", JobsAfterFlip(false, 42, 0, 42) == Jobs::NoFlip);
    bool jobsNamed = true;
    for (int v = 0; v <= static_cast<int>(Jobs::NoFlip); ++v) {
        jobsNamed = jobsNamed && std::strcmp(JobsName(static_cast<Jobs>(v)), "?") != 0;
    }
    Check("jobs: every reason has a name", jobsNamed);

    // The backoff: a fall pauses and then retries, each pause twice as long, up to 160 s.
    Backoff b;
    Check("backoff: running at first", !b.Paused(0));
    Check("backoff: first fall pauses 10 s", b.Fall(Verdict::Busy, 1000) == 10000);
    Check("backoff: paused inside the pause", b.Paused(5000) && !b.Resume(10999));
    Check("backoff: resumes once when it runs out", b.Resume(11000) && !b.Resume(11001) &&
                                                        !b.Paused(11000));
    Check("backoff: second fall pauses 20 s", b.Fall(Verdict::Busy, 20000) == 20000);
    Check("backoff: third 40 s", b.Fall(Verdict::Busy, 50000) == 40000);
    Check("backoff: fourth 80 s", b.Fall(Verdict::Busy, 100000) == 80000);
    Check("backoff: fifth 160 s", b.Fall(Verdict::Busy, 200000) == 160000);
    Check("backoff: capped at 160 s, busy never gives up",
          b.Fall(Verdict::Busy, 400000) == 160000 && b.Fall(Verdict::Busy, 600000) == 160000);
    b.Good();
    Check("backoff: a good window starts over at 10 s", b.Fall(Verdict::Busy, 800000) == 10000);
    Backoff wrong;
    Check("backoff: a wrong render pauses too", wrong.Fall(Verdict::NoPresent, 0) == 10000);
    wrong.Fall(Verdict::NoPairs, 20000);
    wrong.Fall(Verdict::ExtraPresents, 50000);
    Check("backoff: a wrong render gives up after the last pause",
          wrong.Fall(Verdict::NoPresent, 100000) == 0 && !wrong.Paused(100000));
    Check("backoff: busy still retries after wrong renders' pauses",
          wrong.Fall(Verdict::Busy, 100000) > 0);
}

// --- The exe file's .text (FileText) -----------------------------------------------------------

// The camera hook's eyes (PairEyes) and the ticks without a pair (bout 244, 2026-12-09: the
// pairs stopped when the game was paused, and the log called those ticks "not a pair's left eye").
void TestPairs() {
    bool fresh = false;
    {
        PairEyes e;
        bool allLeft = true, allFresh = true, allSecond = true;
        for (uint64_t t = 0; t < 1000; ++t) {
            const int eye = e.Step(true, 1000 + t * 7, &fresh);
            allLeft = allLeft && eye == 0;
            allFresh = allFresh && fresh;
            allSecond = allSecond && SecondEyeFor(true, e.pair, eye, true);
        }
        Check("pairs: native, every tick a pair's left eye", allLeft && allFresh && e.pair == 1000);
        Check("pairs: native, every tick leaves a right eye", allSecond);
    }
    {
        // A tick whose second render was skipped, and two poses in one tick: still left eyes.
        PairEyes e;
        e.Step(true, 100, &fresh);
        const int skipped = e.Step(true, 107, &fresh);
        const int twice = e.Step(true, 107, &fresh);
        Check("pairs: native, no parity carried across ticks", skipped == 0 && twice == 0 && fresh);
    }
    {
        PairEyes e;
        int eyes[6];
        bool freshes[6];
        for (int i = 0; i < 6; ++i) eyes[i] = e.Step(false, 100 + i * 14, &freshes[i]);
        Check("pairs: alternating, left right left right",
              eyes[0] == 0 && eyes[1] == 1 && eyes[2] == 0 && eyes[3] == 1 && eyes[4] == 0 &&
                  eyes[5] == 1 && freshes[0] && !freshes[1] && freshes[2] && e.pair == 3);
        Check("pairs: alternating leaves no right eye to a second render",
              !SecondEyeFor(true, e.pair, 0, false));
    }
    {
        PairEyes e;
        e.Step(false, 100, &fresh);
        const int late = e.Step(false, 100 + kPairGapMs + 1, &fresh);
        Check("pairs: a late right eye starts a pair", late == 0 && fresh && e.pair == 2);
    }
    {
        // Native, then paused (the eyes alternate), then native again mid-pair.
        PairEyes e;
        e.Step(true, 100, &fresh);
        e.Step(true, 107, &fresh);
        const int a = e.Step(false, 114, &fresh);
        const bool aFresh = fresh;
        const int b = e.Step(false, 121, &fresh);
        const int c = e.Step(false, 128, &fresh);
        const int back = e.Step(true, 135, &fresh);
        Check("pairs: native to alternating starts with the left eye", a == 0 && aFresh && b == 1 && c == 0);
        Check("pairs: alternating mid-pair back to native is a left eye", back == 0 && fresh);
    }
    {
        PairEyes e;
        e.Step(false, 100, &fresh);
        e.Reset();
        Check("pairs: a reset starts a pair", e.Step(false, 110, &fresh) == 0 && fresh);
    }
    Check("pairs: no right eye without VR, a pair, the left eye or native pairs",
          !SecondEyeFor(false, 5, 0, true) && !SecondEyeFor(true, 0, 0, true) &&
              !SecondEyeFor(true, 5, 1, true) && !SecondEyeFor(true, 5, 0, false) &&
              SecondEyeFor(true, 5, 0, true));

    // The warning's window.
    {
        NoPairWatch w;
        Check("no pair: nothing before the first tick", !w.Due(50000, true));
        w.Add(NoPair::None, 1000);
        w.Add(NoPair::NotPosed, 1010);
        w.Add(NoPair::NotPosed, 1020);
        w.Add(NoPair::Paused, 1030);
        Check("no pair: not before 10 s", !w.Due(1000 + kNoPairWarnMs - 1, true));
        Check("no pair: the counts", w.ticks == 4 && w.Missing() == 3 &&
                                         w.counts[static_cast<int>(NoPair::NotPosed)] == 2 &&
                                         w.counts[static_cast<int>(NoPair::Paused)] == 1);
        Check("no pair: due after 10 s with a temporal AA", w.Due(1000 + kNoPairWarnMs, true));
        w.Clear(11000);
        Check("no pair: cleared", w.ticks == 0 && w.Missing() == 0 && w.since == 11000);
    }
    {
        NoPairWatch w;
        w.Add(NoPair::Off, 1000);
        Check("no pair: never with SMAA (the window starts over)",
              !w.Due(1000 + kNoPairWarnMs, false) && w.ticks == 0 && w.since == 1000 + kNoPairWarnMs);
        for (int i = 0; i < 100; ++i) w.Add(NoPair::None, 12000 + i);
        Check("no pair: never when every tick was a pair", !w.Due(30000, true) && w.ticks == 0);
    }
    Check("no pair: every reason has a name",
          std::strcmp(NoPairName(NoPair::NotPosed), "?") != 0 &&
              std::strstr(NoPairName(NoPair::NotPosed), "pause") != nullptr &&
              std::strcmp(NoPairName(NoPair::Off), "?") != 0);
    // ns-pairs-drop: "the camera not posed" split by why.
    {
        MainSkips before;
        before.menu = 5, before.cutscene = 7, before.unreadable = 1, before.warp = 2;
        MainSkips now = before;
        Check("unposed: nothing counted, the VR menu up", UnposedWhy(now, before, true) == Unposed::VrMenu);
        Check("unposed: nothing counted, no VR menu", UnposedWhy(now, before, false) == Unposed::NoSetPose);
        now.warp = 3;
        Check("unposed: a warp only", UnposedWhy(now, before, true) == Unposed::Warp);
        now.unreadable = 2;
        Check("unposed: unreadable before a warp", UnposedWhy(now, before, false) == Unposed::Unreadable);
        now.cutscene = 8;
        Check("unposed: a scripted camera", UnposedWhy(now, before, false) == Unposed::Cutscene);
        now.menu = 6;
        Check("unposed: the menu camera first", UnposedWhy(now, before, true) == Unposed::GameMenu);
        bool named = true;
        for (int i = 0; i < kUnposedCount; ++i) {
            named = named && std::strcmp(UnposedName(static_cast<Unposed>(i)), "?") != 0;
        }
        Check("unposed: every reason has a name", named);
    }
}

void TestFileText() {
    // A made PE: one section before .text, .text's raw size smaller than its virtual size.
    std::vector<uint8_t> pe(0x2000, 0);
    pe[0] = 'M';
    pe[1] = 'Z';
    const uint32_t at = 0x80;
    std::memcpy(&pe[0x3C], &at, 4);
    const uint32_t sig = 0x00004550;
    std::memcpy(&pe[at], &sig, 4);
    const uint16_t sections = 2, optional = 0xF0;
    std::memcpy(&pe[at + 6], &sections, 2);
    std::memcpy(&pe[at + 20], &optional, 2);
    const size_t first = at + 24 + optional;
    const auto section = [&](size_t s, const char* name, uint32_t virt, uint32_t rva, uint32_t raw,
                             uint32_t ptr) {
        std::memcpy(&pe[s], name, std::strlen(name));
        std::memcpy(&pe[s + 8], &virt, 4);
        std::memcpy(&pe[s + 12], &rva, 4);
        std::memcpy(&pe[s + 16], &raw, 4);
        std::memcpy(&pe[s + 20], &ptr, 4);
    };
    section(first, ".rdata", 0x100, 0x1000, 0x200, 0x400);
    section(first + 40, ".text", 0x900, 0x3000, 0x800, 0x600);
    pe[0x600 + 0x10] = 0xAB;
    FileText t;
    Check("file text: found", TextOfFile(pe.data(), pe.size(), &t) && t.rva == 0x3000 &&
                                  t.size == 0x800 && t.virtualSize == 0x900 &&
                                  t.data == pe.data() + 0x600);
    const uint8_t* b = FetchText(t, 0x3010, 1);
    Check("file text: an RVA's byte", b && *b == 0xAB);
    Check("file text: before it refused", FetchText(t, 0x2FFF, 2) == nullptr);
    Check("file text: past its raw end refused", FetchText(t, 0x37FF, 2) == nullptr &&
                                                     FetchText(t, 0x37FF, 1) != nullptr);
    Check("file text: none refused", FetchText(FileText{}, 0x3010, 1) == nullptr);
    std::vector<uint8_t> bad = pe;
    bad[0] = 'X';
    Check("file text: not a PE refused", !TextOfFile(bad.data(), bad.size(), &t));
    std::vector<uint8_t> cut(pe.begin(), pe.begin() + 0x700);
    Check("file text: a cut file refused", !TextOfFile(cut.data(), cut.size(), &t));
    Check("file text: too small refused", !TextOfFile(pe.data(), 0x100, &t));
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
    FileText ft;
    Check("the exe: TextOfFile finds the same .text", TextOfFile(exe.data(), exe.size(), &ft) &&
                                                          ft.data == text.data &&
                                                          ft.size == text.size &&
                                                          ft.rva == text.rva);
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
    const bool shadowFrame = CheckShadowFrame(fetch);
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
        Check("pinned exe: the shadow frame's call", shadowFrame);
        {
            std::vector<uint8_t> moved(text.data, text.data + text.size);
            const auto fetchMoved = [&](uint32_t rva, size_t size) -> const uint8_t* {
                if (rva < text.rva || rva + size > text.rva + text.size) return nullptr;
                return moved.data() + (rva - text.rva);
            };
            moved[kShadowFrameSite + 8 - text.rva] ^= 0x10;  // the call's target moved
            Check("pinned exe: a moved shadow frame call refused", !CheckShadowFrame(fetchMoved));
        }
        Check("pinned exe: the bone job's list (B11)", CheckSkinList(fetch));
        Check("pinned exe: the sun's cascade fits and list", CheckCascades(fetch));
        {
            std::vector<uint8_t> moved(text.data, text.data + text.size);
            const auto fetchMoved = [&](uint32_t rva, size_t size) -> const uint8_t* {
                if (rva < text.rva || rva + size > text.rva + text.size) return nullptr;
                return moved.data() + (rva - text.rva);
            };
            moved[kSkinListLoad + 3 - text.rva] ^= 0x08;  // the list's global moved
            Check("pinned exe: a moved bone job list refused (B11)", !CheckSkinList(fetchMoved));
            moved[kSkinListLoad + 3 - text.rva] ^= 0x08;
            moved[kFitCalls + 15 + 6 - text.rva] ^= 0x01;  // the second view's lea moved
            Check("pinned exe: a moved shadow view refused", !CheckCascades(fetchMoved));
            moved[kFitCalls + 15 + 6 - text.rva] ^= 0x01;
            moved[kCascadeListLoop + 12 - text.rva] ^= 0x10;  // +0x64CB50's call moved
            Check("pinned exe: a moved cascade test refused", !CheckCascades(fetchMoved));
            moved[kCascadeListLoop + 12 - text.rva] ^= 0x10;
            moved[kCascadeDrawCallers[2] + 1 - text.rva] ^= 0x10;  // fix/ns-hang-jobs
            Check("pinned exe: a moved cascade draw call refused", !CheckCascades(fetchMoved));
            moved[kCascadeDrawCallers[2] + 1 - text.rva] ^= 0x10;
            moved[kCascadeDrawRet - text.rva] = 0xCC;  // its ret gone
            Check("pinned exe: a cascade draw without its ret refused", !CheckCascades(fetchMoved));
        }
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

// --- No silent fall-back (the owner, 2026-12-09) ------------------------------------------------

void TestNoSilentFallback() {
    // The word.
    Check("fallback: off by default", !ParseSwitch(true, "on\n").fallback);
    Check("fallback: `on fallback`", ParseSwitch(true, "on fallback\n").mode == Mode::On &&
                                         ParseSwitch(true, "on fallback\n").fallback);
    Check("fallback: `sync on fallback`", ParseSwitch(true, "sync on fallback\n").mode == Mode::On &&
                                              ParseSwitch(true, "sync on fallback\n").fallback);
    Check("fallback: alone on its line", ParseSwitch(true, "on\nFALLBACK\n").fallback &&
                                             ParseSwitch(true, "on\nfallback\n").mode == Mode::On);
    Check("fallback: `quit` after it turns it off", !ParseSwitch(true, "on fallback\nquit\n").fallback);
    Check("fallback: not a mode word", ParseSwitch(true, "fallback\n").mode == Mode::Off);
    Check("fallback: `on fallbacks` is no word", ParseSwitch(true, "on fallbacks\n").mode == Mode::Off);
    Check("fallback: still sync only", SyncOnly("on fallback\n"));
    Check("fail: quit by default", StepOnFail(false) == FailStep::Quit);
    Check("fail: fall back with the word", StepOnFail(true) == FailStep::FallBack);

    // The guard's file.
    const Guard g = ParseGuard(true, GuardText(2, "2026-12-09 14:31:35"));
    Check("guard: its text read back", g.there && g.tries == 2 && g.started == "2026-12-09 14:31:35");
    const Guard old = ParseGuard(true, "native_stereo.txt `on`: the second render is in its first "
                                       "minute. If the game stops now, ...\r\n");
    Check("guard: an old build's text has no start", old.there && old.tries == 0 && old.started.empty());

    // The guard's decision.
    GuardInput in;
    Check("guard: none: run", DecideGuard(in) == GuardCall::Run);
    in.guard = ParseGuard(true, GuardText(1, "2026-12-09 11:08:13"));
    in.lastFound = true;
    in.lastStarted = "2026-12-09 14:11:33";  // bout 249: two flat starts came between
    Check("guard: an older start's (flat starts between): stale", DecideGuard(in) == GuardCall::Stale);
    in.guard = old;
    in.lastStarted = "";
    Check("guard: an old build's guard: stale", DecideGuard(in) == GuardCall::Stale);
    in.guard = ParseGuard(true, GuardText(1, "2026-12-09 11:08:13"));
    in.lastFound = false;
    Check("guard: no record of the last start: stale", DecideGuard(in) == GuardCall::Stale);
    in.lastFound = true;
    in.lastStarted = "2026-12-09 11:08:13";
    in.lastExited = true;
    Check("guard: the last start closed normally: not counted", DecideGuard(in) == GuardCall::Closed);
    in.lastExited = false;
    Check("guard: a forced close or a hang: retry once", DecideGuard(in) == GuardCall::Retry);
    Check("guard: the retry writes tries=2", NextTries(GuardCall::Retry, 1) == 2);
    in.lastCrashed = true;
    Check("guard: a crash: retry once", DecideGuard(in) == GuardCall::Retry);
    in.lastExited = true;
    Check("guard: closed after a crash: still counted", DecideGuard(in) == GuardCall::Retry);
    in.guard.tries = 2;
    Check("guard: the second start in a row: fail", DecideGuard(in) == GuardCall::Fail);
    Check("guard: a fresh start writes tries=1", NextTries(GuardCall::Run, 5) == 1 &&
                                                     NextTries(GuardCall::Stale, 2) == 1 &&
                                                     NextTries(GuardCall::Closed, 2) == 1);

    // The pairs stopping in play.
    PairStall st;
    uint64_t t = 1000;
    bool stopped = false;
    for (int i = 0; i < 100; ++i, t += 16) stopped = stopped || st.Add(NoPair::None, t);
    Check("stall: pairs: none", !stopped && st.ms == 0);
    for (int i = 0; i < 1000; ++i, t += 16) stopped = stopped || st.Add(NoPair::NotPosed, t);
    Check("stall: menus and cutscenes do not count", !stopped && st.ms == 0);
    for (int i = 0; i < 1000; ++i, t += 16) stopped = stopped || st.Add(NoPair::Paused, t);
    Check("stall: the health's pauses do not count", !stopped && st.ms == 0);
    int ticks = 0;
    while (!st.Add(NoPair::Skipped, t) && ticks < 100000) {
        t += 16;
        ++ticks;
    }
    Check("stall: 30 s of skipped ticks: stopped", ticks >= 1870 && ticks <= 1880);
    st.Reset();
    st.Add(NoPair::Off, t);
    Check("stall: a 10 s gap (a load) adds at most a step", !st.Add(NoPair::Off, t + 10000) &&
                                                                st.ms == kStallStepMs);
    for (int i = 0; i < 1000; ++i, t += 16) st.Add(NoPair::Skipped, t);
    st.Add(NoPair::None, t);
    Check("stall: a pair starts it over", st.ms == 0);
    for (int i = 0; i < 1000; ++i, t += 16) st.Add(NoPair::Skipped, t);
    for (int i = 0; i < 500; ++i, t += 16) st.Add(NoPair::NotPosed, t);
    const uint64_t before = st.ms;
    st.Add(NoPair::Skipped, t);
    Check("stall: a menu between keeps the count", before > 15000 && st.ms > before);

    // The close.
    Check("close: not before the message was seen", !QuitDue(0, 1000) && !QuitDue(7999, 7999));
    Check("close: after 8 s in the headset", QuitDue(8000, 8100));
    Check("close: without a headset, after the grace", !QuitDue(0, 19999) && QuitDue(0, 20000));
    const std::string quit = FailMessage("its calls were not all found", false);
    Check("message: quit", quit == "Native stereo failed: its calls were not all found. The game will "
                                   "close. Start again to retry, or set Native stereo off in the launcher.");
    Check("message: fall back", FailMessage("x", true).find("alternate") != std::string::npos);

    // The launcher's file.
    Failure f;
    f.there = true;
    f.when = "2026-12-09 14:31:35";
    f.reason = "the pairs stopped\r\nfor 30 s";
    f.fallback = false;
    Failure back = ParseFailure(true, FailureText(f));
    Check("failure file: read back", back.there && back.when == f.when &&
                                         back.reason == "the pairs stopped  for 30 s" && !back.fallback &&
                                         !back.seen);
    f.fallback = true;
    f.seen = true;
    back = ParseFailure(true, FailureText(f));
    Check("failure file: fallback and seen", back.fallback && back.seen);
    Check("failure file: none", !ParseFailure(false, "reason=x\n").there);
}

// --- The sun's cascades (SyncStereo.h kCascadeFitDone, B10) ----------------------------------

// A made memory: the four shadow views at their places from `base`, their cascades and cameras.
struct FakeMemory {
    struct Region {
        uintptr_t from;
        std::vector<uint8_t> bytes;
    };
    uintptr_t base = 0x140000000ull;
    std::vector<Region> regions;
    bool failReads = false;
    uint8_t* At(uintptr_t a, size_t n) {
        for (Region& r : regions) {
            if (a >= r.from && a + n <= r.from + r.bytes.size()) return r.bytes.data() + (a - r.from);
        }
        return nullptr;
    }
    bool Read(uintptr_t a, void* out, size_t n) {
        uint8_t* p = At(a, n);
        if (!p || failReads) return false;
        std::memcpy(out, p, n);
        return true;
    }
    bool Write(uintptr_t a, const void* in, size_t n) {
        uint8_t* p = At(a, n);
        if (!p) return false;
        std::memcpy(p, in, n);
        return true;
    }
    void Put(uintptr_t a, const void* in, size_t n) { Write(a, in, n); }
    template <typename T>
    void PutValue(uintptr_t a, T v) { Put(a, &v, sizeof(v)); }
    float FloatAt(uintptr_t a) {
        float f = 0.0f;
        Read(a, &f, sizeof(f));
        return f;
    }
};

// Views 0 (the sun) with 4 cascades and 2 with 2; views 1 and 3 empty. Each cascade's camera
// holds floats that depend on where they are.
uintptr_t CascadeList(int v) { return 0x150000000ull + static_cast<uintptr_t>(v) * 0x10000; }
uintptr_t CascadeCamera(int v, int c) {
    return 0x150100000ull + static_cast<uintptr_t>(v) * 0x10000 + static_cast<uintptr_t>(c) * 0x1000;
}

FakeMemory MakeCascades() {
    FakeMemory m;
    m.regions.push_back({m.base + 0x33B0000, std::vector<uint8_t>(0x20000, 0)});
    m.regions.push_back({CascadeList(0), std::vector<uint8_t>(0x40000, 0)});
    m.regions.push_back({CascadeCamera(0, 0), std::vector<uint8_t>(0x40000, 0)});
    const int counts[kShadowViewCount] = {4, 0, 2, 0};
    for (int v = 0; v < kShadowViewCount; ++v) {
        const uintptr_t view = m.base + kShadowViews[v];
        m.PutValue<uintptr_t>(view + kViewCascades, counts[v] ? CascadeList(v) : 0);
        m.PutValue<int32_t>(view + kViewCascadeCount, counts[v]);
        for (int c = 0; c < counts[v]; ++c) {
            const uintptr_t entry = CascadeList(v) + static_cast<uintptr_t>(c) * kCascadeStride;
            m.PutValue<uintptr_t>(entry + kCascadeCamera, CascadeCamera(v, c));
            m.PutValue<uintptr_t>(entry + kCascadeView, view);
            for (uint32_t i = 0x10; i < 0x90; i += 4) {
                m.PutValue<float>(entry + i, static_cast<float>(v * 1000 + c * 100) + i * 0.5f);
            }
            for (uint32_t i = 0x100; i < 0x980; i += 4) {
                m.PutValue<float>(CascadeCamera(v, c) + i, static_cast<float>(c) * 0.25f + i);
            }
        }
    }
    return m;
}

void TestCascades() {
    // The words.
    const Settings d = ParseSwitch(true, "on\n");
    Check("cascades: left by default", d.cascadesLeft && ParseSwitch(false, "").cascadesLeft);
    Check("shadow_maps: each by default", !d.shadowMapsLeft && !ParseSwitch(false, "").shadowMapsLeft);
    Check("cascades=each, cascades 0, CASCADES=Off",
          !ParseSwitch(true, "on\ncascades=each\n").cascadesLeft &&
              !ParseSwitch(true, "on\ncascades 0\n").cascadesLeft &&
              !ParseSwitch(true, "on\nCASCADES=Off\n").cascadesLeft);
    Check("cascades: a bad word keeps left", ParseSwitch(true, "on\ncascades=maybe\n").cascadesLeft);
    Check("shadow_maps=left, shadow_maps 1, then each",
          ParseSwitch(true, "on\nshadow_maps=left\n").shadowMapsLeft &&
              ParseSwitch(true, "on\nshadow_maps 1\n").shadowMapsLeft &&
              !ParseSwitch(true, "on\nshadow_maps=left\nshadow_maps=each\n").shadowMapsLeft);
    Check("the words do not touch the shadow frame",
          ParseSwitch(true, "on\ncascades=each\nshadow_maps=left\n").shadowFrameLeft);

    // The layout.
    Check("cascade shot: 0x68 of the cascade and 0x640 of its camera",
          kCascadeBytes == 0x68 && kCascadeCameraBytes == 0x640 &&
              kCascadeShotBytes == 0x6A8);
    uint32_t at = 0;
    Check("shot offset: the cascade's first float", !ShotOffset(0, &at) && at == 0x10);
    Check("shot offset: the cascade's distances", !ShotOffset(0x48, &at) && at == 0x70);
    Check("shot offset: the camera's first", ShotOffset(0x68, &at) && at == 0x100);
    Check("shot offset: the camera's VP (+0x430)", ShotOffset(0x68 + 0x330, &at) && at == 0x430);
    Check("shot offset: the camera's near (+0x664)", ShotOffset(0x68 + 0x5A0 + 4, &at) && at == 0x664);
    Check("shot offset: the camera's box (+0x920)", ShotOffset(0x68 + 0x5E0, &at) && at == 0x920);

    // The gap of two floats.
    Check("gap: equal 0", FloatGap(1.5f, 1.5f) == 0.0f);
    Check("gap: a NaN against itself 0", FloatGap(NAN, NAN) == 0.0f);
    Check("gap: a NaN against a number", std::isinf(FloatGap(NAN, 1.0f)));
    Check("gap: an infinity against a number", std::isinf(FloatGap(INFINITY, 1.0f)));
    Check("gap: 0.25", Near(FloatGap(1.0f, 1.25f), 0.25f));
    Check("gap: -0 and +0 differ by 0", FloatGap(-0.0f, 0.0f) == 0.0f);

    // Two takes of the same memory: nothing differs, nothing put back.
    FakeMemory m = MakeCascades();
    const auto read = [&m](uintptr_t a, void* out, size_t n) { return m.Read(a, out, n); };
    const auto write = [&m](uintptr_t a, const void* in, size_t n) { return m.Write(a, in, n); };
    static CascadeShot left, right;
    TakeCascades(m.base, 77, read, &left);
    Check("take: the views' counts", left.valid && left.counter == 77 && left.count[0] == 4 &&
                                         left.count[1] == 0 && left.count[2] == 2 &&
                                         left.count[3] == 0);
    Check("take: the sun's cameras", left.camera[0][3] == CascadeCamera(0, 3) &&
                                         left.entry[0][1] == CascadeList(0) + kCascadeStride);
    TakeCascades(m.base, 77, read, &right);
    CascadeDiff same = CompareCascades(left, right);
    Check("compare: the same fit", same.compared == 6 && same.differing == 0 && same.worst == 0.0f &&
                                       same.unmatched == 0 && same.view < 0);
    Check("restore: nothing to put back", RestoreCascades(left, right, write) == 0);

    // The right eye's fit moved one cascade's VP by 0.5 and another's distance by 2.
    const uintptr_t vp = CascadeCamera(0, 2) + 0x430 + 12;
    const float vpLeft = m.FloatAt(vp);
    m.PutValue<float>(vp, vpLeft + 0.5f);
    const uintptr_t dist = CascadeList(2) + kCascadeStride + 0x74;
    const float distLeft = m.FloatAt(dist);
    m.PutValue<float>(dist, distLeft - 2.0f);
    TakeCascades(m.base, 77, read, &right);
    const CascadeDiff d2 = CompareCascades(left, right);
    Check("compare: two cascades differ", d2.compared == 6 && d2.differing == 2);
    Check("compare: the worst is the distance, in view 2's cascade 1",
          Near(d2.worst, 2.0f) && d2.view == 2 && d2.cascade == 1 && !d2.inCamera &&
              d2.offset == 0x74);
    Check("restore: both put back", RestoreCascades(left, right, write) == 2);
    Check("restore: the values are the left's", m.FloatAt(vp) == vpLeft && m.FloatAt(dist) == distLeft);
    Check("restore: the pointers kept", [&] {
        uintptr_t cam = 0;
        m.Read(CascadeList(0) + 2 * kCascadeStride + kCascadeCamera, &cam, sizeof(cam));
        return cam == CascadeCamera(0, 2);
    }());
    TakeCascades(m.base, 77, read, &right);
    Check("restore: then the same", CompareCascades(left, right).differing == 0);

    // Only the camera's VP: found in its camera, at +0x43C.
    m.PutValue<float>(vp, vpLeft + 0.125f);
    TakeCascades(m.base, 77, read, &right);
    const CascadeDiff d3 = CompareCascades(left, right);
    Check("compare: the camera's VP", d3.differing == 1 && d3.view == 0 && d3.cascade == 2 &&
                                          d3.inCamera && d3.offset == 0x43C &&
                                          Near(d3.worst, 0.125f));
    RestoreCascades(left, right, write);

    // Another count: that view is not compared and not put back.
    m.PutValue<int32_t>(m.base + kShadowViews[2] + kViewCascadeCount, 1);
    m.PutValue<float>(dist, distLeft + 9.0f);
    TakeCascades(m.base, 77, read, &right);
    const CascadeDiff d4 = CompareCascades(left, right);
    Check("another count: unmatched, the rest compared", d4.unmatched == 1 && d4.compared == 4);
    Check("another count: nothing of it put back",
          RestoreCascades(left, right, write) == 0 && m.FloatAt(dist) == distLeft + 9.0f);
    m.PutValue<int32_t>(m.base + kShadowViews[2] + kViewCascadeCount, 2);
    m.PutValue<float>(dist, distLeft);

    // Another camera object: not put back over it.
    m.PutValue<uintptr_t>(CascadeList(0) + kCascadeCamera, CascadeCamera(1, 0));
    TakeCascades(m.base, 77, read, &right);
    Check("another camera: the view unmatched", CompareCascades(left, right).unmatched == 1 &&
                                                    !SameCascades(left, right, 0));
    m.PutValue<uintptr_t>(CascadeList(0) + kCascadeCamera, CascadeCamera(0, 0));

    // A count out of range, and unreadable memory: not read.
    m.PutValue<int32_t>(m.base + kShadowViews[0] + kViewCascadeCount, 40);
    TakeCascades(m.base, 77, read, &right);
    Check("a count of 40: not read", right.count[0] == -1 && CompareCascades(left, right).unmatched == 1);
    m.PutValue<int32_t>(m.base + kShadowViews[0] + kViewCascadeCount, 4);
    m.failReads = true;
    TakeCascades(m.base, 77, read, &right);
    Check("unreadable: nothing read", right.count[0] == -1 && right.count[2] == -1);
    m.failReads = false;
    Check("unreadable: nothing put back", RestoreCascades(left, right, write) == 0);

    // A cascade without a camera: its camera's part is zeros and never written.
    m.PutValue<uintptr_t>(CascadeList(2) + kCascadeCamera, 0);
    TakeCascades(m.base, 78, read, &left);
    m.PutValue<float>(CascadeList(2) + 0x10, -5.0f);
    TakeCascades(m.base, 78, read, &right);
    Check("no camera: compared, the cascade put back",
          CompareCascades(left, right).differing == 1 && RestoreCascades(left, right, write) == 1 &&
              m.FloatAt(CascadeList(2) + 0x10) != -5.0f);

    // shadow_maps=left keeps only the sun's.
    Check("maps: the sun's view kept", KeepsLeftMap(m.base, m.base + kSunView));
    Check("maps: the other views drawn", !KeepsLeftMap(m.base, m.base + kShadowViews[1]) &&
                                             !KeepsLeftMap(m.base, m.base + kShadowViews[2]) &&
                                             !KeepsLeftMap(m.base, m.base + kShadowViews[3]) &&
                                             !KeepsLeftMap(m.base, 0));
    Check("maps: the sun is the first view fitted", kShadowViews[0] == kSunView);
    // fix/ns-shadowmaps-2: leaving cascades out of the second render is refused for now.
    Check("maps: shadow_maps=left / shadow_all=1 refused", !LeavesCascadesOut(true) &&
                                                               !LeavesCascadesOut(false));

    // fix/ns-hang-jobs: a cascade left off the list is remembered for its draw's skip.
    KeptCascades kept;
    Check("kept: none at first", !kept.Has(0x1000) && kept.count == 0);
    Check("kept: added and found", kept.Add(0x1000) && kept.Has(0x1000) && !kept.Has(0x1100));
    Check("kept: twice is once", kept.Add(0x1000) && kept.count == 1);
    Check("kept: no null cascade", !kept.Add(0) && !kept.Has(0));
    for (int i = 1; i < KeptCascades::kMost; ++i) kept.Add(0x1000 + 0x100 * static_cast<uintptr_t>(i));
    Check("kept: full refuses (the cascade is then drawn, not left off)",
          kept.count == KeptCascades::kMost && !kept.Add(0x900000) && !kept.Has(0x900000) &&
              kept.Has(0x1000));
    kept.Clear();
    Check("kept: cleared for the next render", !kept.Has(0x1000) && kept.count == 0);
}

int main(int argc, char** argv) {
    TestSwitch();
    TestCascades();
    TestPlaces();
    TestMath();
    TestSecondRender();
    TestHealth();
    TestPairs();
    TestFileText();
    TestNoSilentFallback();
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
