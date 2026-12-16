// Offline checks for XeSS and DLSS per eye (render/PerEyeUpscale.h, render/Upscale.h,
// docs/XESS-DLSS-RESEARCH.md): upscale.txt's words, the XeSS twin's init and execute copies, the
// Streamline rewrites (viewport by GUID, viewport 1, constants' reset by version), a fake
// Streamline fed the game's call order for native stereo's ticks (constants L, evaluate L,
// constants R, evaluate R, with pauses and cuts), the DLSS-G hold-off, and giving up after
// failures. No game, no GPU.
//
//   build\bin\pereye_upscale_selftest.exe

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "render/PerEyeUpscale.h"
#include "render/Upscale.h"

using namespace tsv::upscale;
using namespace tsv::upscale::pereye;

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

bool Has(const std::string& text, const char* word) { return text.find(word) != std::string::npos; }

void TestWords() {
    const Settings x = Parse("xess per_eye sharpen 0.3\n");
    Check("words: xess per_eye", x.mode == Mode::Xess && x.perEye && x.understood && x.sharpen > 0.29f);
    const Settings d = Parse("DLSS PER-EYE");
    Check("words: dlss per-eye", d.mode == Mode::Dlss && d.perEye && d.understood && d.sharpen == 0.0f);
    Check("words: xess alone is watched, not per eye", Parse("xess").mode == Mode::Xess && !Parse("xess").perEye);
    Check("words: game_sharpen is FSR's only", !Parse("dlss per_eye game_sharpen 0").understood &&
                                                   !Parse("xess game_sharpen 0.2").understood &&
                                                   Parse("fsr per_eye game_sharpen 0").understood);
    Check("words: junk after xess", !Parse("xess per_eye blur").understood && !Parse("dlss sharpen 0.3 per_eye").understood);
    Check("words: names", std::strcmp(ModeName(Mode::Xess), "xess") == 0 && std::strcmp(ModeName(Mode::Dlss), "dlss") == 0 &&
                              std::strcmp(UpscalerOf(Mode::Dlss), "DLSS") == 0);
    // Which game settings run which upscaler (AA 4 DLAA, 5 FSR native AA, 6 XeAA; methods 1 DLSS, 2 FSR, 3 XeSS).
    Check("game runs: XeSS", GameRuns(Mode::Xess, 6, 0) && GameRuns(Mode::Xess, 1, 3) && !GameRuns(Mode::Xess, 5, 0) &&
                                 !GameRuns(Mode::Xess, 6, 2));
    Check("game runs: DLSS", GameRuns(Mode::Dlss, 4, 0) && GameRuns(Mode::Dlss, 4, 1) && !GameRuns(Mode::Dlss, 1, 0));
    Check("game runs: FSR", GameRuns(Mode::Fsr, 5, 0) && GameRuns(Mode::Fsr, 1, 2) && !GameRuns(Mode::Fsr, 6, 0));
    Check("mode line: XeSS per eye", Has(ModeLine(6, 0, true, false, true, Mode::Xess), "each eye its own XeSS context"));
    Check("mode line: DLSS per eye", Has(ModeLine(4, 0, true, false, true, Mode::Dlss), "viewport 1"));
    Check("mode line: DLSS per eye needs DLSS in the game",
          Has(ModeLine(5, 0, true, false, true, Mode::Dlss), "see the warning"));
    Check("mode line: FSR unchanged", Has(ModeLine(5, 0, true, false, true), "each eye its own FSR context"));
    Check("advice: xess per eye", Has(Advice(6, 0, false, true, Mode::Xess, true), "xess per eye: the right eye's context made"));
    Check("advice: dlss per eye without native stereo",
          Has(Advice(4, 0, false, false, Mode::Dlss, true), "native stereo is not on"));
    Check("advice: xess asked, the game has FSR", Has(Advice(5, 0, false, true, Mode::Xess), "does not use XeSS"));
}

void TestXess() {
    XessInitParams game;
    game.outputWidth = 2688;
    game.outputHeight = 2880;
    game.quality = 106;
    game.initFlags = 0x143;
    int heapA = 0, heapB = 0;
    TwinInit t = XessTwinInit(game);
    Check("xess init: the game's settings, no heaps given", !t.heapsDropped && t.params.outputWidth == 2688 &&
                                                                t.params.quality == 106 && t.params.initFlags == 0x143);
    game.tempBufferHeap = &heapA;
    game.bufferHeapOffset = 64;
    game.tempTextureHeap = &heapB;
    t = XessTwinInit(game);
    Check("xess init: the game's heaps are never shared with the twin",
          t.heapsDropped && !t.params.tempBufferHeap && !t.params.tempTextureHeap && t.params.bufferHeapOffset == 0 &&
              game.tempBufferHeap == &heapA);
    XessExecuteParams e;
    int color = 0, out = 0;
    e.color = &color;
    e.output = &out;
    e.inputWidth = 2688;
    e.inputHeight = 2880;
    e.jitterX = 0.25f;
    e.resetHistory = 0;
    Check("xess execute: plausible", XessPlausible(e));
    const XessExecuteParams r = XessExecuteFor(e, true);
    Check("xess execute: the router's reset in a copy", r.resetHistory == 1 && e.resetHistory == 0 &&
                                                            r.jitterX == 0.25f && r.color == &color && r.output == &out);
    Check("xess execute: reset taken back", XessExecuteFor(r, false).resetHistory == 0);
    XessExecuteParams bad = e;
    bad.output = nullptr;
    Check("xess execute: no output does not read right", !XessPlausible(bad));
    bad = e;
    bad.inputWidth = 0;
    Check("xess execute: no size does not read right", !XessPlausible(bad));
}

// Streamline's structs as the game fills them.
SlViewport GameViewport(uint32_t id) {
    SlViewport v{};
    v.base.type = kViewportGuid;
    v.base.version = 1;
    v.value = id;
    return v;
}

struct Tag {
    SlBase base{};
    uint32_t type = 0;
};

struct FakeConstants {
    ConstantsCopy bytes;
    FakeConstants(size_t version, bool reset) {
        SlBase b{};
        b.type = kConstantsGuid;
        b.version = version;
        std::memcpy(bytes.bytes, &b, sizeof(b));
        bytes.bytes[kConstantsResetOffset] = reset ? kSlTrue : kSlFalse;
        bytes.bytes[0x160] = 0x42;  // jitter's first byte
    }
};

void TestStreamlineRewrites() {
    const SlViewport vp0 = GameViewport(0);
    const SlViewport right = RightViewport(vp0);
    Check("viewport: right is id 1, the game's GUID, alone", right.value == 1 && IsViewport(&right.base) &&
                                                                 !right.base.next && vp0.value == 0);
    Tag tags[4];
    for (Tag& t : tags) t.base.type = SlGuid{0x4C6A5AAD, 0xB445, 0x496C, {0x87, 0xFF, 0x1A, 0xF3, 0x84, 0x5B, 0xE6, 0x53}};
    // The game's evaluate inputs: the viewport handle first, then four local tags; found by GUID anywhere.
    const SlBase* inputs[5] = {&vp0.base, &tags[0].base, &tags[1].base, &tags[2].base, &tags[3].base};
    Check("inputs: viewport found by GUID", FindViewport(inputs, 5) == 0);
    const SlBase* moved[5] = {&tags[0].base, &tags[1].base, &vp0.base, &tags[2].base, &tags[3].base};
    Check("inputs: viewport found anywhere", FindViewport(moved, 5) == 2);
    const SlBase* none[2] = {&tags[0].base, &tags[1].base};
    Check("inputs: no viewport", FindViewport(none, 2) == -1 && FindViewport(nullptr, 3) == -1);
    const SlBase* out[kMaxInputs] = {};
    Check("inputs: right eye's copy", InputsForRight(moved, 5, &right, out) && out[2] == &right.base &&
                                          out[0] == &tags[0].base && out[4] == &tags[3].base && moved[2] == &vp0.base);
    Check("inputs: no viewport handle, not rewritten", !InputsForRight(none, 2, &right, out));
    const SlViewport vp3 = GameViewport(3);
    const SlBase* other[2] = {&vp3.base, &tags[0].base};
    Check("inputs: a viewport other than 0 is left alone", !InputsForRight(other, 2, &right, out));
    Check("inputs: too many", !InputsForRight(inputs, kMaxInputs + 1, &right, out));

    // Constants: the reset byte at 0x1BF, versions 1 and 2 only.
    Check("constants: sizes", ConstantsSize(1) == 0x1C3 && ConstantsSize(2) == 0x1C8 && ConstantsSize(3) == 0 &&
                                  ConstantsSize(0) == 0);
    FakeConstants c2(2, false);
    ConstantsCopy copy;
    Check("constants: v2 copied with the reset", ConstantsKnown(c2.bytes.Data()) &&
                                                     ConstantsWithReset(c2.bytes.Data(), true, &copy) &&
                                                     ConstantsReset(copy.Data()) == kSlTrue && copy.bytes[0x160] == 0x42 &&
                                                     ConstantsReset(c2.bytes.Data()) == kSlFalse);
    FakeConstants c1(1, true);
    Check("constants: v1, the game's reset taken back (ns-pairs-drop)",
          ConstantsWithReset(c1.bytes.Data(), false, &copy) && ConstantsReset(copy.Data()) == kSlFalse);
    FakeConstants c9(9, false);
    Check("constants: an unknown version is not copied", !ConstantsKnown(c9.bytes.Data()) &&
                                                             !ConstantsWithReset(c9.bytes.Data(), true, &copy));
    Check("constants: not Constants", !ConstantsKnown(&vp0) && !ConstantsWithReset(&vp0, true, &copy) &&
                                          !ConstantsKnown(nullptr));
    FakeConstants invalid(2, false);
    invalid.bytes.bytes[kConstantsResetOffset] = 2;  // eInvalid stays when no reset is asked
    Check("constants: invalid reset kept without a reset", ConstantsWithReset(invalid.bytes.Data(), false, &copy) &&
                                                               ConstantsReset(copy.Data()) == 2);
}

void TestDlssg() {
    struct Options {
        SlBase base;
        uint32_t mode;
        uint32_t frames;
    };
    Options on{};
    on.base.type = kDlssgOptionsGuid;
    on.base.version = 3;
    on.mode = 1;
    Check("dlssg: flat is the game's", DecideDlssg(false, &on).verdict == DlssgVerdict::Flat);
    const DlssgDecision d = DecideDlssg(true, &on);
    Check("dlssg: on in VR is held off", d.verdict == DlssgVerdict::HoldOff && d.mode == 1);
    on.mode = 2;
    Check("dlssg: auto in VR is held off", DecideDlssg(true, &on).verdict == DlssgVerdict::HoldOff);
    on.mode = 0;
    Check("dlssg: off goes on as it is", DecideDlssg(true, &on).verdict == DlssgVerdict::AlreadyOff);
    on.mode = 9;
    Check("dlssg: a mode that does not read right is not sent on", DecideDlssg(true, &on).verdict == DlssgVerdict::Unknown);
    on.mode = 1;
    on.base.version = 0;
    Check("dlssg: version 0 is not read", DecideDlssg(true, &on).verdict == DlssgVerdict::Unknown);
    on.base.version = 1;
    on.base.type = kConstantsGuid;
    Check("dlssg: another struct is not read", DecideDlssg(true, &on).verdict == DlssgVerdict::Unknown &&
                                                   DecideDlssg(true, nullptr).verdict == DlssgVerdict::Unknown);
    const DlssgOffOptions off = MakeDlssgOff();
    Check("dlssg: the options sent instead read as off", DecideDlssg(true, &off).verdict == DlssgVerdict::AlreadyOff &&
                                                             off.numFramesToGenerate == 1 && off.base.version == 1 &&
                                                             !off.base.next);
}

// A fake Streamline: one DLSS instance per viewport id, each with the constants it was last given
// and the history it was fed (the eye of every frame it evaluated).
struct FakeStreamline {
    struct Instance {
        bool options = false;
        int constantsEye = -1;       // the eye whose constants it has now
        bool constantsReset = false;
        std::vector<int> history;    // the eyes it evaluated, in order
        int resets = 0;
        bool freed = false;
    };
    std::map<uint32_t, Instance> vp;
    int evaluateErrors = 0;

    void SetOptions(uint32_t id) { vp[id].options = true; }
    void SetConstants(uint32_t id, int eye, bool reset) {
        vp[id].constantsEye = eye;
        vp[id].constantsReset = reset;
    }
    bool Evaluate(uint32_t id, int eye) {
        Instance& i = vp[id];
        if (!i.options || i.constantsEye != eye) {
            ++evaluateErrors;
            return false;
        }
        if (i.constantsReset) {
            ++i.resets;
            i.history.clear();
        }
        i.history.push_back(eye);
        return true;
    }
};

// The mod's DLSS per eye as PerEyeUpscaleGame.cpp runs it, on the fake: the constants router (eye
// and reset at slSetConstants), the evaluate router (eye at slEvaluateFeature), viewport 1.
struct DlssModel {
    FakeStreamline sl;
    EyeRouter constantsRouter, evaluateRouter;
    PairCheck check;
    uint64_t rightRenders = 0;
    bool pairs = true;

    void Options() {
        sl.SetOptions(0);
        sl.SetOptions(1);  // mirrored
    }
    void Constants(bool gameReset, uint64_t now, const void* token, bool rightOwnCut = false) {
        RouteIn in;
        in.twin = true;
        in.pairs = pairs;
        in.rightRenders = rightRenders;
        in.gameReset = gameReset;
        in.rightOwnCut = rightOwnCut;
        in.gameFrameMs = 11.1f;
        in.nowMs = now;
        const Route r = constantsRouter.Next(in);
        if (r.routed) check.NoteConstants(r.eye, token);
        sl.SetConstants(r.eye == 1 ? 1 : 0, r.routed ? r.eye : 0, r.reset);
    }
    bool Evaluate(uint64_t now) {
        RouteIn in;
        in.twin = true;
        in.pairs = pairs;
        in.rightRenders = rightRenders;
        in.gameFrameMs = 11.1f;
        in.nowMs = now;
        const Route r = evaluateRouter.Next(in);
        if (r.routed) check.NoteEvaluate(r.eye);
        return sl.Evaluate(r.eye == 1 ? 1 : 0, r.routed ? r.eye : 0);
    }
    // One tick of native stereo: the left render (constants, evaluate), then the right (its count
    // moves just before it starts, SyncStereoGame.cpp), one frame token for both.
    void Tick(uint64_t now, const void* token, bool gameReset = false, bool rightGameReset = false) {
        Constants(gameReset, now, token);
        Evaluate(now);
        if (!pairs) return;
        ++rightRenders;
        Constants(rightGameReset, now, token);
        Evaluate(now);
    }
};

void TestFakeStreamline() {
    DlssModel m;
    m.Options();
    int tokens[3];
    uint64_t now = 1000;
    for (int i = 0; i < 300; ++i, now += 11) m.Tick(now, &tokens[i % 3]);
    const auto onlyEye = [](const std::vector<int>& h, int eye) {
        for (int e : h) {
            if (e != eye) return false;
        }
        return !h.empty();
    };
    Check("fake sl: viewport 0 holds only the left eye's frames", onlyEye(m.sl.vp[0].history, 0));
    Check("fake sl: viewport 1 holds only the right eye's frames", onlyEye(m.sl.vp[1].history, 1));
    Check("fake sl: every evaluate had its eye's constants", m.sl.evaluateErrors == 0 && m.check.mismatched == 0 &&
                                                                 m.check.noConstants == 0 && m.check.matched == 600);
    Check("fake sl: one fresh history per viewport at the start", m.sl.vp[0].resets == 1 && m.sl.vp[1].resets == 1);
    Check("fake sl: the right eye shares the left's frame token", m.check.rightSameToken == 300 && m.check.rightOwnToken == 0);

    // A camera cut from the game: both viewports start over.
    m.Tick(now, &tokens[0], true, true);
    now += 11;
    Check("fake sl: the game's cut resets both", m.sl.vp[0].resets == 2 && m.sl.vp[1].resets == 2);
    // ns-pairs-drop: native stereo's own cut on the right render only: viewport 1 keeps its history.
    m.Constants(false, now, &tokens[1]);
    m.Evaluate(now);
    ++m.rightRenders;
    m.Constants(true, now, &tokens[1], true);
    m.Evaluate(now);
    now += 11;
    Check("fake sl: native stereo's own cut is not the right eye's reset", m.sl.vp[1].resets == 2);

    // A pause (no pairs: the menu): the left eye alone on viewport 0; when pairs come back, each
    // viewport starts over (fresh), and nothing is mixed.
    const size_t leftBefore = m.sl.vp[0].history.size();
    m.pairs = false;
    for (int i = 0; i < 20; ++i, now += 11) m.Tick(now, &tokens[i % 3]);
    Check("fake sl: paused, viewport 0 only", m.sl.vp[0].history.size() > 0 && m.sl.vp[1].resets == 2 &&
                                                   m.sl.evaluateErrors == 0);
    (void)leftBefore;
    m.pairs = true;
    m.Tick(now, &tokens[0]);
    now += 11;
    Check("fake sl: back from the pause, both start over", m.sl.vp[1].resets == 3 && m.sl.vp[0].resets >= 3 &&
                                                               onlyEye(m.sl.vp[1].history, 1) && m.sl.evaluateErrors == 0);
    // Stale: a stall over 250 ms resets the eye.
    now += 400;
    const int before = m.sl.vp[1].resets;
    m.Tick(now, &tokens[1]);
    Check("fake sl: a stall over 250 ms starts each history over", m.sl.vp[1].resets == before + 1);

    // A right render whose count moved before the left's evaluate (out of step): counted, never silent.
    DlssModel o;
    o.Options();
    o.Constants(false, 10, &tokens[0]);
    ++o.rightRenders;
    o.Evaluate(10);  // the router takes it as the right eye's, but the constants were the left's
    Check("fake sl: an evaluate without its eye's constants is counted", o.check.mismatched == 1);

    // Without viewport 1's options the right eye could not be drawn: the mod routes only once they
    // are mirrored (here: the fake errors without them).
    DlssModel n;
    n.sl.SetOptions(0);
    n.Tick(10, &tokens[0]);
    Check("fake sl: viewport 1 without options fails (why the mod waits for them)", n.sl.evaluateErrors == 1);
}

void TestPairCheckTokens() {
    PairCheck p;
    int a = 0, b = 0;
    p.NoteConstants(0, &a);
    p.NoteConstants(1, &b);  // the right render with its own token
    Check("pair check: a right render with its own token", p.rightOwnToken == 1 && p.rightSameToken == 0);
    p.NoteConstants(0, &a);
    p.NoteConstants(1, &a);
    Check("pair check: with the left's token", p.rightSameToken == 1);
    Check("pair check: evaluate matches", p.NoteEvaluate(1) && !p.NoteEvaluate(0) && p.matched == 1 && p.mismatched == 1);
    p.ClearCounts();
    Check("pair check: cleared", p.matched == 0 && p.rightSameToken == 0 && p.constantsEye == 1);
}

void TestFailRun() {
    FailRun f;
    bool gave = false;
    for (int i = 0; i < kFailLimit - 1; ++i) gave = gave || f.Note(false);
    Check("fail run: not yet", !gave && !f.gaveUp);
    Check("fail run: a success starts the count over", !f.Note(true) && f.inRow == 0);
    for (int i = 0; i < kFailLimit - 1; ++i) f.Note(false);
    Check("fail run: the limit gives up once", f.Note(false) && f.gaveUp && !f.Note(false));
    Check("fail run: markers", std::string(kFailedMarkerXess) == "upscale: PER-EYE FAILED: xess" &&
                                   std::string(kFailedMarkerDlss) == "upscale: PER-EYE FAILED: dlss");
}

}  // namespace

int main() {
    TestWords();
    TestXess();
    TestStreamlineRewrites();
    TestDlssg();
    TestFakeStreamline();
    TestPairCheckTokens();
    TestFailRun();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
