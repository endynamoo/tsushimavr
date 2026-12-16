// Offline checks for native stereo's workstream B (src/game/StereoGeometry.h,
// docs/NATIVE-STEREO.md B12-B):
// 1. Its words in native_stereo.txt (off by default; the rest of the file read as before).
// 2. The sky query's places on a made image, refused on other bytes or a wrong call, and on
//    the game's exe when it is there (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's folder).
// 3. The sun's quad given back what the fold took: the right eye sees it where a far point in
//    that direction is.
// 4. Each eye's off-axis frustum made from slot 43's product, the jitter kept, with the fold.
// 5. The tangents an image is shown with.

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
#include "game/StereoGeometry.h"

using namespace tsv::syncstereo;
using namespace tsv::syncstereo::geometry;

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
    return std::fabs(a - b) <= tolerance * (1.0f + std::fabs(b));
}

// --- 1. The words --------------------------------------------------------------------------------

void TestWords() {
    Check("words: no file, all off", !ParseWords(false, "sky_query=1\neye_frustum=1").skyQuery);
    const Words none = ParseWords(true, "on fallback\n");
    Check("words: off by default", !none.skyQuery && !none.eyeFrustum);
    const Words both = ParseWords(true, "on fallback\r\nsky_query=1\r\nEYE_FRUSTUM on # yes\n");
    Check("words: sky_query=1", both.skyQuery);
    Check("words: eye_frustum on, any case, a comment after", both.eyeFrustum);
    const Words later = ParseWords(true, "sky_query=1\nsky_query=0\neye_frustum=yes\neye_frustum=x");
    Check("words: the last one wins, an odd value leaves it", !later.skyQuery && later.eyeFrustum);
    Check("words: a comment line is not a word", !ParseWords(true, "# sky_query=1").skyQuery);
    Check("words: a word without a value does nothing", !ParseWords(true, "sky_query").skyQuery);
    // The mode and B11's words read as before from the same text.
    const Settings s = ParseSwitch(true, "on fallback\nsky_query=1\neye_frustum=1\ngpu_wait=1\n");
    Check("words: the switch still reads `on fallback`", s.mode == Mode::On && s.fallback);
    Check("words: B11's words still read", s.gpuWait);
    Check("words: same words", SameWords(both, both) && !SameWords(both, none));
    const Words more = ParseWords(true, "on\nocclusion_own=1\nfade_keep on\n");
    Check("words: occlusion_own=1 and fade_keep on", more.occlusionOwn && more.fadeKeep &&
                                                       !more.skyQuery && !more.eyeFrustum);
    Check("words: occlusion_own and fade_keep off by default", !both.occlusionOwn && !both.fadeKeep);
    Check("words: a change of a new word is a change", !SameWords(more, none));
    // B12-E
    Check("words: occlusion_off off by default", !none.occlusionOff && !more.occlusionOff);
    const Words cut = ParseWords(true, "on fallback\nOCCLUSION_OFF = 1  # walk\n");
    Check("words: occlusion_off=1, any case, a comment after", cut.occlusionOff && !cut.occlusionOwn);
    Check("words: occlusion_off alone is a change", !SameWords(cut, ParseWords(true, "on fallback")));
    Check("words: occlusion_off off again", !ParseWords(true, "occlusion_off=1\nocclusion_off=0").occlusionOff);
    Check("words: occlusion_off with no file does nothing", !ParseWords(false, "occlusion_off=1").occlusionOff);
    // B12-F lod_eye=, lod_scale=.
    Check("words: lod_eye off and lod_scale 1 by default",
          none.lodEye == kLodEyeOff && none.lodScale == 1.0f);
    const Words lod = ParseWords(true, "on fallback\nLOD_EYE=Left # both\nlod_scale=2.5\n");
    Check("words: lod_eye=left, any case, a comment after", lod.lodEye == kLodEyeLeft);
    Check("words: lod_scale=2.5", lod.lodScale == 2.5f);
    Check("words: lod_eye alone is a change", !SameWords(none, ParseWords(true, "lod_eye=left")));
    Check("words: lod_scale alone is a change", !SameWords(none, ParseWords(true, "lod_scale=2")));
    Check("words: lod_eye=own", ParseWords(true, "lod_eye=own").lodEye == kLodEyeOwn);
    Check("words: lod_eye=right (B13)", ParseWords(true, "LOD_EYE=Right  # one verdict").lodEye == kLodEyeRight);
    Check("words: lod_eye=same is right", ParseWords(true, "lod_eye=same").lodEye == kLodEyeRight);
    Check("words: lod_eye=right off again",
          ParseWords(true, "lod_eye=right\nlod_eye=off").lodEye == kLodEyeOff);
    Check("words: lod_eye=right alone is a change",
          !SameWords(ParseWords(true, "lod_eye=left"), ParseWords(true, "lod_eye=right")));
    Check("words: lod_eye=right needs the file", ParseWords(false, "lod_eye=right").lodEye == kLodEyeOff);
    Check("words: lod_eye off again", ParseWords(true, "lod_eye=left\nlod_eye=0").lodEye == kLodEyeOff);
    Check("words: lod_eye odd value leaves it", ParseWords(true, "lod_eye=left\nlod_eye=x").lodEye == kLodEyeLeft);
    Check("words: lod_scale clamped to 8", ParseWords(true, "lod_scale=10").lodScale == kLodScaleMax &&
                                               kLodScaleMax == 8.0f);
    Check("words: lod_scale=6 kept (above the old 4)", ParseWords(true, "lod_scale=6").lodScale == 6.0f);
    // Far flicker (2026-12-15): lod_at=.
    Check("words: lod_at write by default (2026-12-16)", ParseWords(true, "on").lodAt == kLodAtWrite);
    Check("words: lod_at=occlusion", ParseWords(true, "lod_at=occlusion").lodAt == kLodAtOcclusion &&
                                         ParseWords(true, "lod_at 0").lodAt == kLodAtOcclusion);
    Check("words: lod_at=write", ParseWords(true, "LOD_AT=Write # A/B").lodAt == kLodAtWrite &&
                                     ParseWords(true, "lod_at game").lodAt == kLodAtWrite);
    Check("words: lod_at back to occlusion", ParseWords(true, "lod_at=write\nlod_at=occlusion").lodAt ==
                                                 kLodAtOcclusion);
    Check("words: lod_at unknown leaves it", ParseWords(true, "lod_at=write\nlod_at=maybe").lodAt == kLodAtWrite);
    Check("words: lod_at alone is a change", !SameWords(ParseWords(true, ""), ParseWords(true, "lod_at=occlusion")));
    Check("words: lod_at no file", ParseWords(false, "lod_at=occlusion").lodAt == kLodAtWrite);
    // lod_steady= (2026-12-16).
    Check("words: lod_steady on by default", ParseWords(true, "on").lodSteady && ParseWords(false, "").lodSteady);
    Check("words: lod_steady=0", !ParseWords(true, "LOD_STEADY=0 # A/B").lodSteady &&
                                     ParseWords(true, "lod_steady=0\nlod_steady=1").lodSteady);
    Check("words: lod_steady unknown leaves it", !ParseWords(true, "lod_steady=0\nlod_steady=maybe").lodSteady);
    Check("words: lod_steady alone is a change", !SameWords(ParseWords(true, ""), ParseWords(true, "lod_steady=0")));
    Check("words: lod_scale clamped to 0.5", ParseWords(true, "lod_scale=0.1").lodScale == kLodScaleMin);
    Check("words: lod_scale not a number leaves it",
          ParseWords(true, "lod_scale=2\nlod_scale=2x").lodScale == 2.0f &&
              ParseWords(true, "lod_scale=").lodScale == 1.0f);
    Check("words: lod_scale=off is 1", ParseWords(true, "lod_scale=3\nlod_scale=off").lodScale == 1.0f);
    Check("words: lod_ words with no file do nothing",
          ParseWords(false, "lod_eye=left\nlod_scale=2").lodEye == kLodEyeOff &&
              ParseWords(false, "lod_scale=2").lodScale == 1.0f);
}

// --- 2. The places -------------------------------------------------------------------------------

struct Image {
    uint32_t base = 0x500000;
    std::vector<uint8_t> bytes = std::vector<uint8_t>(0x600000, 0xCC);
    void Put(uint32_t rva, const char* pattern) {
        size_t i = rva - base;
        for (const char* p = pattern; *p;) {
            while (*p == ' ') ++p;
            if (!*p) break;
            if (p[0] == '?') {
                p += 2;
                ++i;
                continue;
            }
            bytes[i++] = static_cast<uint8_t>(std::strtoul(std::string(p, 2).c_str(), nullptr, 16));
            p += 2;
        }
    }
    void Call(uint32_t at, uint32_t target) {
        bytes[at - base] = 0xE8;
        const int32_t rel = static_cast<int32_t>(target) - static_cast<int32_t>(at + 5);
        std::memcpy(&bytes[at - base + 1], &rel, 4);
    }
    const uint8_t* Fetch(uint32_t rva, size_t size) const {
        if (rva < base || rva + size > base + bytes.size()) return nullptr;
        return bytes.data() + (rva - base);
    }
};

Image MadeImage() {
    Image m;
    for (const Piece& g : kSkyQueryPieces) m.Put(g.delta, g.pattern);
    for (const uint32_t call : kSkyQueryCalls) m.Call(call, kSkyQuery);
    m.Call(kSkyQueryHand, kSkyQueryHandTarget);
    return m;
}

void TestPlaces() {
    const Image m = MadeImage();
    const auto fetch = [&](uint32_t rva, size_t size) { return m.Fetch(rva, size); };
    Check("sky: found on a made image", CheckSkyQuery(fetch));
    Check("sky: the hand-on is the last piece's call", kSkyQueryHand == 0x797297 + 15);
    Image other = m;
    other.bytes[0x79714A + 3 - other.base] = 0x40;  // reads +0x440 there instead of +0x430
    const auto fetchOther = [&](uint32_t rva, size_t size) { return other.Fetch(rva, size); };
    Check("sky: other bytes refused", !CheckSkyQuery(fetchOther));
    Image moved = m;
    moved.Call(kSkyQueryCalls[1], kSkyQuery + 0x10);
    const auto fetchMoved = [&](uint32_t rva, size_t size) { return moved.Fetch(rva, size); };
    Check("sky: a call to elsewhere refused", !CheckSkyQuery(fetchMoved));
    Image hand = m;
    hand.Call(kSkyQueryHand, kSkyQueryHandTarget + 0x20);
    const auto fetchHand = [&](uint32_t rva, size_t size) { return hand.Fetch(rva, size); };
    Check("sky: a hand-on to elsewhere refused", !CheckSkyQuery(fetchHand));
    const auto none = [](uint32_t, size_t) -> const uint8_t* { return nullptr; };
    Check("sky: nothing to read refused", !CheckSkyQuery(none));
}

// The parity's rel32 at a `sub reg, [rip+...]` made to point at kParity.
void PointAt(Image& m, uint32_t at, uint32_t dispAt, uint32_t size, uint32_t target) {
    const int32_t rel = static_cast<int32_t>(target) - static_cast<int32_t>(at + size);
    std::memcpy(&m.bytes[at + dispAt - m.base], &rel, 4);
}

Image OcclusionImage() {
    Image m;
    for (const Piece& g : kOcclusionPieces) m.Put(g.delta, g.pattern);
    for (const ParityRead& r : kParityReads) PointAt(m, r.sub, r.dispAt, r.size, kParity);
    m.Call(0x5A0A10, kOcclusion);
    m.Call(0x5A0A28, kOcclusionJob);
    PointAt(m, kOcclusionCutPath, 2, 6, kOcclusionGeneration);  // B12-E
    return m;
}

Image FadeImage() {
    Image m;
    for (const Piece& g : kFadePieces) m.Put(g.delta, g.pattern);
    for (const uint32_t at : {0x785A22u, 0x785A34u, 0x785A4Bu}) PointAt(m, at, 2, 6, kFrameCounter);
    m.Call(0x784088, kFadeWalk);
    return m;
}

void TestOcclusionAndFades() {
    const Image o = OcclusionImage();
    const auto fo = [&](uint32_t rva, size_t size) { return o.Fetch(rva, size); };
    Check("occlusion: found on a made image", CheckOcclusion(fo));
    Check("occlusion: the parity is the render frame's +8", kParity == 0x149F3F8);
    for (const ParityRead& r : kParityReads) {
        Check("occlusion: each hook right after its read", r.hook == r.sub + r.size);
    }
    Image other = o;
    PointAt(other, kParityReads[2].sub, kParityReads[2].dispAt, kParityReads[2].size, kParity + 4);
    const auto fother = [&](uint32_t rva, size_t size) { return other.Fetch(rva, size); };
    Check("occlusion: a read of another word refused", !CheckOcclusion(fother));
    Image moved = o;
    moved.bytes[0x9E5897 + 2 - moved.base] = 0x02;  // r15d = 2, not 1
    const auto fmoved = [&](uint32_t rva, size_t size) { return moved.Fetch(rva, size); };
    Check("occlusion: other bytes refused", !CheckOcclusion(fmoved));
    Check("occlusion: pinned, 1 - p becomes p", PinnedIndex(1, true) == 0 && PinnedIndex(0, true) == 1);
    Check("occlusion: not pinned, the game's", PinnedIndex(1, false) == 1 && PinnedIndex(0, false) == 0);
    // Pairs every tick: tick 100's left render saw the second render of tick 99; its right render
    // (lastRight now 100) the one before, 99.
    Check("occlusion: left eye after a pair tick", OwnDepthReady(100, 99, 98, false));
    Check("occlusion: right eye after a pair tick", OwnDepthReady(100, 100, 99, true));
    Check("occlusion: left eye after a tick without one", !OwnDepthReady(100, 97, 96, false));
    Check("occlusion: right eye, the first pair", !OwnDepthReady(100, 100, 90, true));
    Check("occlusion: never a second render", !OwnDepthReady(100, 0, 0, false) &&
                                                  !OwnDepthReady(0, 0, 0, false));
    // B12-E occlusion_off=1: the cut path's place and the renders it takes.
    Check("occlusion cut: the path is the cut test's 9 bytes and its 2-byte je after it",
          kOcclusionCutPath == kOcclusionCutTest + 9 + 2);
    Image gen = o;
    PointAt(gen, kOcclusionCutPath, 2, 6, kOcclusionGeneration + 4);
    const auto fgen = [&](uint32_t rva, size_t size) { return gen.Fetch(rva, size); };
    Check("occlusion cut: another generation word refused", !CheckOcclusion(fgen));
    Image noCut = o;
    noCut.bytes[kOcclusionCutTest + 4 - noCut.base] = 0xDC;  // [r12+0x7DC], not the cut word
    const auto fnocut = [&](uint32_t rva, size_t size) { return noCut.Fetch(rva, size); };
    Check("occlusion cut: another camera word refused", !CheckOcclusion(fnocut));
    Image noWrite = o;
    noWrite.bytes[kOcclusionCutPath + 8 - noWrite.base] = 0x34;  // [rcx+0x34], not +0x30
    const auto fnowrite = [&](uint32_t rva, size_t size) { return noWrite.Fetch(rva, size); };
    Check("occlusion cut: a write elsewhere refused", !CheckOcclusion(fnowrite));
    Check("occlusion cut: off by the word, never", !CutOcclusion(false, true, 100, 99) &&
                                                     !CutOcclusion(false, false, 100, 99));
    Check("occlusion cut: the right eye's render", CutOcclusion(true, true, 100, 100));
    Check("occlusion cut: the left eye's render while pairs run", CutOcclusion(true, false, 100, 99));
    Check("occlusion cut: the left render after a tick without a pair keeps it",
          !CutOcclusion(true, false, 100, 97));
    Check("occlusion cut: no pair yet keeps it", !CutOcclusion(true, false, 100, 0) &&
                                                   !CutOcclusion(true, false, 0, 0));

    const Image f = FadeImage();
    const auto ff = [&](uint32_t rva, size_t size) { return f.Fetch(rva, size); };
    Check("fades: found on a made image", CheckFades(ff));
    Image fstamp = f;
    PointAt(fstamp, 0x785A34, 2, 6, kFrameCounter + 4);
    const auto ffo = [&](uint32_t rva, size_t size) { return fstamp.Fetch(rva, size); };
    Check("fades: a stamp of another word refused", !CheckFades(ffo));
    Image fcut = f;
    fcut.bytes[0x785793 + 3 - fcut.base] = 0xDD;  // another byte than the cut +0x7DC
    const auto ffc = [&](uint32_t rva, size_t size) { return fcut.Fetch(rva, size); };
    Check("fades: another camera byte refused", !CheckFades(ffc));
    Check("fades: our left cut seen by the left only", OwnCut(1, false) && !OwnCut(1, true));
    Check("fades: our right cut seen by the right only", OwnCut(2, true) && !OwnCut(2, false));
    Check("fades: no cut of ours", !OwnCut(0, false) && !OwnCut(0, true));
}

// --- B12-F: lod_eye=, lod_scale= ------------------------------------------------------------------

Image LodImage() {
    Image m;
    for (const Piece& g : kLodPieces) m.Put(g.delta, g.pattern);
    // lea rax, [rip + rel] at +0x801C15 handing out +0x808C90; the je at +0x9E5AC6 is in its piece.
    m.Put(0x801C15, "48 8D 05 00 00 00 00");
    PointAt(m, 0x801C15, 3, 7, kLodScales);
    return m;
}

LodCamera Cam(bool right, uint32_t counter, uint32_t parity, float mark) {
    LodCamera c;
    c.valid = true;
    c.right = right;
    c.counter = counter;
    c.parity = parity;
    c.vp[0] = mark;
    return c;
}

void TestLod() {
    const Image m = LodImage();
    const auto f = [&](uint32_t rva, size_t size) { return m.Fetch(rva, size); };
    Check("lod: found on a made image", CheckLod(f));
    Image noJump = m;
    noJump.bytes[0x9E5AC6 + 2 - noJump.base] = 0x73;  // the je to elsewhere
    const auto fj = [&](uint32_t rva, size_t size) { return noJump.Fetch(rva, size); };
    Check("lod: a je to elsewhere refused", !CheckLod(fj));
    Image other = m;
    other.bytes[0x9E5BCA + 5 - other.base] = 0x50;  // [r12+0x550] in the steady path, not +0x560
    const auto fo = [&](uint32_t rva, size_t size) { return other.Fetch(rva, size); };
    Check("lod: another origin word refused", !CheckLod(fo));
    Image scale = m;
    scale.bytes[0x808D47 + 4 - scale.base] = 0x84;  // the store to +0x684, not +0x688
    const auto fs = [&](uint32_t rva, size_t size) { return scale.Fetch(rva, size); };
    Check("lod: a scale store elsewhere refused", !CheckLod(fs));
    Image ctor = m;
    PointAt(ctor, 0x801C15, 3, 7, kLodScales + 0x10);
    const auto fc = [&](uint32_t rva, size_t size) { return ctor.Fetch(rva, size); };
    Check("lod: the constructor handing out another function refused", !CheckLod(fc));
    Check("lod: the hooks are 9-byte reads of r12", kLodSteady == 0x9E5AC6 + 6 &&
                                                       kLodCurrent == 0x9E5AC6 + 6 + 0x172);

    // Pairs every tick; parity flips each render: tick 100's left render has p = 0, its right
    // p = 1. Each eye's last camera: the left at tick 99 (p 0), the right at tick 99 (p 1).
    LodCamera cams[2] = {Cam(false, 99, 0, 1.0f), Cam(true, 99, 1, 2.0f)};
    LodChoice c = ChooseLod(kLodEyeLeft, false, 100, 99, 0, cams);
    Check("lod left, left render: the left eye's of a tick back, reading p",
          c.active && c.have && c.source == 0 && c.pin);
    cams[0] = Cam(false, 100, 0, 3.0f);  // the left render kept its own
    c = ChooseLod(kLodEyeLeft, true, 100, 100, 1, cams);
    Check("lod left, right render: this tick's left, reading 1 - p as the game",
          c.active && c.have && c.source == 0 && !c.pin);
    c = ChooseLod(kLodEyeOwn, true, 100, 100, 1, cams);
    Check("lod own, right render: the right eye's of a tick back, reading p",
          c.active && c.have && c.source == 1 && c.pin);
    LodCamera own[2] = {Cam(false, 99, 0, 1.0f), Cam(true, 99, 1, 2.0f)};
    c = ChooseLod(kLodEyeOwn, false, 100, 99, 0, own);
    Check("lod own, left render: the left eye's of a tick back, reading p",
          c.active && c.have && c.source == 0 && c.pin);
    c = ChooseLod(kLodEyeOff, true, 100, 100, 1, cams);
    Check("lod off: nothing", !c.active);
    c = ChooseLod(kLodEyeLeft, false, 100, 97, 0, own);
    Check("lod left: the left render without pairs: as before", !c.active);
    LodCamera stale[2] = {Cam(false, 95, 0, 1.0f), Cam(true, 99, 1, 2.0f)};
    c = ChooseLod(kLodEyeLeft, false, 100, 99, 0, stale);
    Check("lod left: an old left camera is not taken", c.active && !c.have);
    LodCamera swapped[2] = {Cam(true, 99, 0, 1.0f), Cam(true, 99, 1, 2.0f)};
    c = ChooseLod(kLodEyeLeft, false, 100, 99, 0, swapped);
    Check("lod left: a camera of the other eye is not taken", c.active && !c.have);
    LodCamera flipped[2] = {Cam(false, 99, 1, 1.0f), Cam(true, 99, 0, 2.0f)};
    c = ChooseLod(kLodEyeLeft, false, 100, 99, 0, flipped);
    Check("lod left: the read follows the source's parity (1 - p, not pinned)",
          c.active && c.have && !c.pin);

    // B13-radius, lod_eye=right: both renders of tick 100 take the right render of tick 99 (its
    // read-back at index 1, written with p = 1) and its camera: one input, one verdict.
    LodCamera r99[2] = {Cam(false, 99, 0, 1.0f), Cam(true, 99, 1, 2.0f)};
    c = ChooseLod(kLodEyeRight, false, 100, 99, 0, r99);
    Check("lod right, left render: the right eye's of a tick back, reading 1 - p as the game",
          c.active && c.have && c.source == 1 && !c.pin);
    const LodChoice leftR = c;
    r99[0] = Cam(false, 100, 0, 3.0f);  // the left render of tick 100 kept its own
    c = ChooseLod(kLodEyeRight, true, 100, 100, 1, r99);
    Check("lod right, right render: the same right render of a tick back, reading p",
          c.active && c.have && c.source == 1 && c.pin);
    // The same read-back index in both renders: the left reads 1 - 0 = 1, the right p = 1.
    const uint32_t leftIndex = leftR.pin ? 0u : 1u - 0u;
    const uint32_t rightIndex = c.pin ? 1u : 1u - 1u;
    Check("lod right: both renders of a tick read the same read-back index", leftIndex == rightIndex &&
                                                                              leftIndex == r99[1].parity);
    Check("lod right: and are tested with the same camera (the right render's of a tick back)",
          leftR.source == c.source && r99[c.source].vp[0] == 2.0f);
    c = ChooseLod(kLodEyeRight, false, 100, 97, 0, r99);
    Check("lod right: the left render without pairs: as before", !c.active);
    LodCamera oldRight[2] = {Cam(false, 100, 0, 3.0f), Cam(true, 98, 1, 2.0f)};
    c = ChooseLod(kLodEyeRight, true, 100, 100, 1, oldRight);
    Check("lod right: an old right camera is not taken", c.active && !c.have);
    LodCamera leftOnly[2] = {Cam(false, 99, 0, 1.0f), Cam(false, 99, 1, 2.0f)};
    c = ChooseLod(kLodEyeRight, false, 100, 99, 0, leftOnly);
    Check("lod right: a left camera in the right slot is not taken", c.active && !c.have);
    LodCamera rFlip[2] = {Cam(false, 99, 1, 1.0f), Cam(true, 99, 0, 2.0f)};
    c = ChooseLod(kLodEyeRight, false, 100, 99, 0, rFlip);
    Check("lod right: the read follows the source's parity (p pinned when it wrote p)",
          c.active && c.have && c.pin);
    LodCamera none[2];
    Check("lod right: no camera yet", !ChooseLod(kLodEyeRight, true, 100, 100, 1, none).have);
    Check("lod: no camera yet", !ChooseLod(kLodEyeLeft, true, 100, 100, 1, none).have);
    Check("lod: no counter", !ChooseLod(kLodEyeLeft, true, 0, 0, 1, cams).active);

    // lod_scale=: the game's value kept as the base; its own new value taken as the new base.
    ScaleTrack t;
    Check("scale: 1 leaves the game's", NextScale(&t, 1.5f, 1.0f) == 1.5f);
    Check("scale: 2 doubles it", NextScale(&t, 1.5f, 2.0f) == 3.0f);
    Check("scale: our own value is not a new base", NextScale(&t, 3.0f, 2.0f) == 3.0f && t.base == 1.5f);
    Check("scale: 3 from the same base", NextScale(&t, 3.0f, 3.0f) == 4.5f);
    Check("scale: the game's new value is the new base", NextScale(&t, 0.8f, 3.0f) == 2.4f &&
                                                             t.base == 0.8f);
    Check("scale: back to 1 gives the game's", NextScale(&t, 2.4f, 1.0f) == 0.8f);
    Check("scale: the fields", kLodScaleAt[0] == 0x688 && kLodScaleAt[1] == 0x68C &&
                                   kLodScaleAt[2] == 0x690);

    // Far flicker, lod_at=write: the callback writes ours, and the occlusion then leaves it.
    ScaleTrack w;
    Check("at write: ours written", AtWrite(&w, 1.055f, 4.0f) == 1.055f * 4.0f && w.base == 1.055f);
    Check("at write: the occlusion finds it ours", NextScale(&w, 1.055f * 4.0f, 4.0f) == 1.055f * 4.0f &&
                                                       w.base == 1.055f);
    Check("at write: a new game value at the callback", AtWrite(&w, 2.25f, 4.0f) == 9.0f && w.base == 2.25f);
    Check("at write: a live change at the occlusion", NextScale(&w, 9.0f, 2.0f) == 4.5f && w.base == 2.25f);
    Check("at write: scale 1 is the game's", AtWrite(&w, 1.055f, 1.0f) == 1.055f);
    // lod_steady=: the game's own value held from moving in while pairs run (the 08:38 log: 1.055,
    // then 1.572, 1.582; between them a blend).
    SteadyBase sb;
    Check("steady: the first value", Steady(&sb, 1.055f, true, true) == 1.055f);
    Check("steady: a higher one is taken", Steady(&sb, 1.582f, true, true) == 1.582f);
    Check("steady: a lower one is held up", Steady(&sb, 1.2f, true, true) == 1.582f &&
                                                Steady(&sb, 1.055f, true, true) == 1.582f);
    Check("steady: not pairs starts it over", Steady(&sb, 2.25f, false, true) == 2.25f && !sb.have &&
                                                  Steady(&sb, 1.055f, true, true) == 1.055f);
    Check("steady: never held above the flat game's", Steady(&sb, 3.0f, true, true) == 3.0f &&
                                                          Steady(&sb, 1.0f, true, true) == kSteadyMost);
    Check("steady: off is the game's", Steady(&sb, 1.0f, true, false) == 1.0f && !sb.have);
    Check("steady: a bad value passes through", Steady(&sb, -1.0f, true, true) == -1.0f && !sb.have);
    SteadyBase sb2;
    ScaleTrack st;
    Check("steady: NextScale scales the held base", NextScale(&st, 1.582f, 4.0f, &sb2, true) == 1.582f * 4.0f &&
                                                        NextScale(&st, 1.055f, 4.0f, &sb2, true) == 1.582f * 4.0f &&
                                                        st.base == 1.055f);
    Check("steady: the occlusion leaves its own write", NextScale(&st, 1.582f * 4.0f, 4.0f, &sb2, true) ==
                                                            1.582f * 4.0f);
    ScaleTrack aw;
    SteadyBase sb3;
    Check("steady: AtWrite too", AtWrite(&aw, 1.582f, 4.0f, &sb3, true) == 1.582f * 4.0f &&
                                     AtWrite(&aw, 1.055f, 4.0f, &sb3, true) == 1.582f * 4.0f && aw.base == 1.055f);
    Check("steady: no SteadyBase is as before", AtWrite(&aw, 1.055f, 4.0f) == 1.055f * 4.0f);
    // Both eyes alike: the right render of a tick gets the left render's scales.
    PairScales ps;
    bool pinned = false, differed = false;
    Check("pin: the left keeps its own", PinToLeft(&ps, 0, false, 100, 4.2f, &pinned, &differed) == 4.2f && !pinned);
    Check("pin: the right of the tick gets the left's", PinToLeft(&ps, 0, true, 100, 4.3f, &pinned, &differed) == 4.2f &&
                                                           pinned && differed);
    Check("pin: alike is not a difference", PinToLeft(&ps, 0, true, 100, 4.2f, &pinned, &differed) == 4.2f &&
                                                pinned && !differed);
    Check("pin: another tick's right keeps its own", PinToLeft(&ps, 0, true, 101, 4.4f, &pinned, &differed) == 4.4f &&
                                                         !pinned);
    Check("pin: a scale the left did not write", PinToLeft(&ps, 1, true, 100, 1.9f, &pinned, &differed) == 1.9f &&
                                                     !pinned);
    PinToLeft(&ps, 2, false, 102, 5.0f, &pinned, &differed);
    Check("pin: a new left tick forgets the old", PinToLeft(&ps, 0, true, 102, 4.4f, &pinned, &differed) == 4.4f &&
                                                      !pinned && PinToLeft(&ps, 2, true, 102, 4.0f, &pinned, &differed) ==
                                                                     5.0f);
    Check("pin: out of range", PinToLeft(&ps, 3, true, 102, 1.0f, &pinned, &differed) == 1.0f && !pinned);
    // The probe: what a reader saw.
    Check("seen: ours", Seen(4.22f, 1.055f, 4.22f) == ScaleSeen::Ours);
    Check("seen: the game's", Seen(1.055f, 1.055f, 4.22f) == ScaleSeen::Game);
    Check("seen: other", Seen(2.0f, 1.055f, 4.22f) == ScaleSeen::Other);
    Check("seen: scale 1 is ours", Seen(1.055f, 1.055f, 1.055f) == ScaleSeen::Ours);
    // The callback's end and the range reads, on a made image.
    Image far;
    for (const Piece& g : kFarPieces) far.Put(g.delta, g.pattern);
    const auto ff = [&](uint32_t rva, size_t size) { return far.Fetch(rva, size); };
    Check("far: found on a made image", CheckFarLod(ff));
    Image farBad = far;
    farBad.bytes[kLodScalesEnd + 4 - farBad.base] = 0x40;  // [rsp+0x40], not +0x30
    const auto fb = [&](uint32_t rva, size_t size) { return farBad.Fetch(rva, size); };
    Check("far: another callback end refused", !CheckFarLod(fb));
    Image farRead = far;
    farRead.bytes[kLodRangeRead2 + 4 - farRead.base] = 0x88;  // +0x688 at the +0x68C reader
    const auto fr = [&](uint32_t rva, size_t size) { return farRead.Fetch(rva, size); };
    Check("far: another range read refused", !CheckFarLod(fr));
    Check("far: the reads are the divss at +0xF", kLodRangeRead == 0x809FE0 + 0xF &&
                                                     kLodRangeRead2 == 0x80A020 + 0xF);
}

void TestGame(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<uint8_t> exe((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
    if (exe.empty()) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    FileText text;
    Check("the exe has a .text section", TextOfFile(exe.data(), exe.size(), &text));
    if (!text.data) return;
    if (exe.size() != tsv::modswitch::kPinnedSize) {
        std::printf("skipped: the exe is not the pinned build (%zu bytes)\n", exe.size());
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) { return FetchText(text, rva, size); };
    Check("the exe: the sky query's places as written", CheckSkyQuery(fetch));
    Check("the exe: the CPU occlusion's places as written", CheckOcclusion(fetch));
    Check("the exe: the object fades' places as written", CheckFades(fetch));
    Check("the exe: the occlusion camera's and the LOD scales' places as written", CheckLod(fetch));
    Check("the exe: the LOD scales' callback end and range reads as written (far flicker)", CheckFarLod(fetch));
}

// --- 3-5. The math ---------------------------------------------------------------------------------

// The game's projection as RebuildProjection makes it (reverse-Z, P23 = 1).
void GameProjection(float tanH, float tanV, float n, float f, float out[16]) {
    std::memset(out, 0, 16 * sizeof(float));
    out[0] = 1.0f / tanH;
    out[5] = 1.0f / tanV;
    out[10] = -n / (f - n);
    out[11] = 1.0f;
    out[14] = n * f / (f - n);
}

// A camera's world matrix (rows forward, left, up, position).
void World(float heading, float pitch, const float at[3], float out[16]) {
    const float ch = std::cos(heading), sh = std::sin(heading);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float forward[3] = {ch * cp, sh * cp, sp};
    const float left[3] = {-sh, ch, 0.0f};
    const float up[3] = {-ch * sp, -sh * sp, cp};
    std::memset(out, 0, 16 * sizeof(float));
    for (int i = 0; i < 3; ++i) {
        out[i] = forward[i];
        out[4 + i] = left[i];
        out[8 + i] = up[i];
        out[12 + i] = at[i];
    }
    out[15] = 1.0f;
}

// A row (4) times a matrix (rows).
void RowTimes(const float row[4], const float m[16], float out[4]) {
    for (int j = 0; j < 4; ++j) {
        out[j] = row[0] * m[j] + row[1] * m[4 + j] + row[2] * m[8 + j] + row[3] * m[12 + j];
    }
}

void TestSky() {
    const float at[3] = {1000.0f, -2000.0f, 150.0f};
    float world[16], p[16], vp[16];
    World(0.4f, 0.1f, at, world);
    GameProjection(1.1f, 1.2f, 10.0f, 1.0e7f, p);
    p[8] = 0.0015f;  // the jitter
    RelativeViewProj(world, p, vp);
    // The right eye 6.4 cm to the right (minus the left row): the fold.
    float d[3];
    for (int i = 0; i < 3; ++i) d[i] = -6.4f * world[4 + i];
    float folded[16];
    FoldOffset(vp, d, folded);
    // The sun a little up and right of ahead: a unit direction, its quad's centre row (w = 1)
    // and one axis row (w = 0).
    float dir[3] = {world[0] - 0.2f * world[4] + 0.15f * world[8],
                    world[1] - 0.2f * world[5] + 0.15f * world[9],
                    world[2] - 0.2f * world[6] + 0.15f * world[10]};
    const float len = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    for (float& x : dir) x /= len;
    const float centre[4] = {dir[0], dir[1], dir[2], 1.0f};
    const float axis[4] = {0.01f * world[4], 0.01f * world[5], 0.01f * world[6], 0.0f};
    float row[4], axisRow[4], want[4], axisWant[4];
    RowTimes(centre, folded, row);
    RowTimes(axis, folded, axisRow);
    RowTimes(centre, vp, want);
    RowTimes(axis, vp, axisWant);
    row[2] = want[2] = 0.0f;  // the game's far plane
    // The folded centre is far off: one unit from the left eye is 6 cm beside the right one.
    Check("sky: the fold moves the quad (the bug)", std::fabs(row[3] - want[3]) > 0.5f ||
                                                        std::fabs(row[0] - want[0]) > 0.5f);
    float c[4];
    FoldTaken(folded, d, c);
    UnfoldCentre(row, c);
    bool same = true;
    for (int j = 0; j < 4; ++j) same = same && Near(row[j], want[j], 1.0e-4f);
    Check("sky: the centre given back the fold", same);
    bool axisSame = true;
    for (int j = 0; j < 4; ++j) axisSame = axisSame && Near(axisRow[j], axisWant[j], 1.0e-4f);
    Check("sky: an axis row (w = 0) carries no fold", axisSame);
    Check("sky: z left at the far plane", row[2] == 0.0f);
    // Where the right eye sees a point far along that direction (its own origin, the folded VP).
    float far[3], clip[4];
    const float rightAt[3] = {at[0] + d[0], at[1] + d[1], at[2] + d[2]};
    for (int i = 0; i < 3; ++i) far[i] = rightAt[i] + 1.0e6f * dir[i];
    float rightVp[16];
    std::memcpy(rightVp, vp, sizeof(rightVp));  // the same rotation and projection
    Clip(rightVp, rightAt, far, clip);
    Check("sky: the right eye sees the quad where the far sun is (x)",
          Near(row[0] / row[3], clip[0] / clip[3], 1.0e-3f));
    Check("sky: the right eye sees the quad where the far sun is (y)",
          Near(row[1] / row[3], clip[1] / clip[3], 1.0e-3f));
    Check("sky: in front of the eye", row[3] > 0.0f);
    const float zero[3] = {};
    FoldTaken(vp, zero, c);
    Check("sky: no offset, nothing given back", c[0] == 0.0f && c[1] == 0.0f && c[3] == 0.0f);
}

void TestFrustum() {
    const float at[3] = {-500.0f, 300.0f, 80.0f};
    float world[16], game[16], vp[16];
    World(-1.2f, -0.05f, at, world);
    GameProjection(1.25f, 1.3f, 10.0f, 1.0e7f, game);  // the union of both eyes
    game[8] = -0.0021f;  // the jitter
    game[9] = 0.0013f;
    RelativeViewProj(world, game, vp);
    Check("frustum: slot 43's product is one", ProductError(vp, world, game) < 1.0e-6f);
    float off[16];
    std::memcpy(off, vp, sizeof(off));
    off[13] += 0.5f;
    Check("frustum: another VP is not", ProductError(off, world, game) > kProductTolerance);

    const float tanLeft[4] = {-1.25f, 0.95f, 1.3f, -1.2f};  // a left eye: wider outward
    float eyeP[16], want[16], mixed[16];
    Check("frustum: the eye's projection made", EyeProjection(game, tanLeft, eyeP));
    RelativeViewProj(world, eyeP, want);
    Check("frustum: mixed", MixEyeColumns(vp, game, eyeP, mixed));
    Check("frustum: the VP is the eye's own (V * Pe)", MaxDiff(mixed, want) < 1.0e-5f);
    Check("frustum: depth columns kept", mixed[2] == vp[2] && mixed[3] == vp[3] &&
                                             mixed[14] == vp[14] && mixed[15] == vp[15]);
    // The eye's edges at NDC +-1 (plus the jitter, unscaled).
    const float edgeL[3] = {at[0] + world[0] + 1.25f * world[4], at[1] + world[1] + 1.25f * world[5],
                            at[2] + world[2] + 1.25f * world[6]};
    float clip[4];
    Clip(mixed, at, edgeL, clip);
    Check("frustum: the left edge at -1 (+ jitter)", Near(clip[0] / clip[3], -1.0f - 0.0021f, 1.0e-3f));
    const float edgeR[3] = {at[0] + world[0] - 0.95f * world[4], at[1] + world[1] - 0.95f * world[5],
                            at[2] + world[2] - 0.95f * world[6]};
    Clip(mixed, at, edgeR, clip);
    Check("frustum: the right edge at +1 (+ jitter)", Near(clip[0] / clip[3], 1.0f - 0.0021f, 1.0e-3f));
    // The fold commutes with it.
    const float d[3] = {6.3f * world[4], 6.3f * world[5], 6.3f * world[6]};
    float foldThenMix[16], mixThenFold[16], folded[16];
    FoldOffset(vp, d, folded);
    MixEyeColumns(folded, game, eyeP, foldThenMix);
    FoldOffset(mixed, d, mixThenFold);
    Check("frustum: the fold and the mix commute", MaxDiff(foldThenMix, mixThenFold) < 1.0e-4f);
    // The union itself: no change.
    const float unionTan[4] = {-1.25f, 1.25f, 1.3f, -1.3f};
    float unionP[16], same[16];
    EyeProjection(game, unionTan, unionP);
    MixEyeColumns(vp, game, unionP, same);
    Check("frustum: the union's own tangents change nothing", MaxDiff(same, vp) < 1.0e-5f);
    // Refused.
    float odd[16], out[16] = {};
    std::memcpy(odd, game, sizeof(odd));
    odd[11] = 0.5f;
    Check("frustum: an odd game projection refused", !MixEyeColumns(vp, odd, eyeP, out) && out[0] == 0.0f);
    float flipped[16];
    std::memcpy(flipped, eyeP, sizeof(flipped));
    flipped[11] = -1.0f;
    Check("frustum: projections of other signs refused", !MixEyeColumns(vp, game, flipped, out));
}

void TestShown() {
    const float tan[4] = {-1.25f, 0.95f, 1.3f, -1.2f};
    float out[4];
    Check("shown: made", ShownTangents(tan, 1.25f, 1.3f, 1.25f, 1.3f, out));
    Check("shown: the image as drawn: the eye's own", Near(out[0], tan[0]) && Near(out[1], tan[1]) &&
                                                          Near(out[2], tan[2]) && Near(out[3], tan[3]));
    Check("shown: bars beside the 3D view widen it about its centre",
          ShownTangents(tan, 1.25f, 1.3f, 1.5f, 1.3f, out) && Near(out[0], -0.15f - 1.2f * 1.1f) &&
              Near(out[1], -0.15f + 1.2f * 1.1f) && Near(out[2], 1.3f) && Near(out[3], -1.2f));
    const float flipped[4] = {0.95f, -1.25f, 1.3f, -1.2f};
    Check("shown: no frustum refused", !ShownTangents(flipped, 1.25f, 1.3f, 1.25f, 1.3f, out));
    Check("shown: no image tangents refused", !ShownTangents(tan, 1.25f, 1.3f, 0.0f, 1.3f, out));
    Check("shown: no union refused", !ShownTangents(tan, 0.0f, 1.3f, 1.25f, 1.3f, out));
}

}  // namespace

int main(int argc, char** argv) {
    TestWords();
    TestPlaces();
    TestOcclusionAndFades();
    TestLod();
    TestSky();
    TestFrustum();
    TestShown();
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
