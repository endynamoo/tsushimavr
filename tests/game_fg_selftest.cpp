// Offline checks for game-fg, the game's own frame generation per eye in VR (game_fg.txt,
// render/GameFrameGen.h, docs/UPSCALE.md "The game's frame generation per eye"): the mode and its
// reasons, the configure copies for the game's context and the twin, the pairing of the game's
// present-time generation with its prepare, each eye's ring, and a native-stereo session where
// every prepare and generation lands on its own eye's context.
//   build\bin\game_fg_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "render/FgOverlayHold.h"
#include "render/GameFrameGen.h"
#include "render/Upscale.h"

using namespace tsv;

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

void TestWords() {
    using namespace gamefg;
    Check("words: no file", !Parse(false, "debug=1").there && !Parse(false, "debug=1").debug);
    Check("words: empty file is per eye, no marks", Parse(true, "").there && !Parse(true, "").debug);
    Check("words: debug", Parse(true, "debug=1\n").debug && !Parse(true, "debug=1\n").debugView);
    Check("words: debug_view", Parse(true, "debug_view=1").debugView);
    // Far flicker A/B (2026-12-15): real_only=.
    Check("real_only: none by default", Parse(true, "debug=1").realOnly == 0);
    Check("real_only=1 is both", Parse(true, "real_only=1\n").realOnly == kRealOnlyBoth);
    Check("real_only both / left / right", Parse(true, "REAL_ONLY both").realOnly == kRealOnlyBoth &&
                                               Parse(true, "real_only=left").realOnly == kRealOnlyLeft &&
                                               Parse(true, "real_only = right # A/B").realOnly == kRealOnlyRight);
    Check("real_only: the last wins, 0 clears", Parse(true, "real_only=1\nreal_only=0\n").realOnly == 0);
    Check("real_only: a commented line does nothing", Parse(true, "# real_only=1\n").realOnly == 0);
    Check("real_only: an unknown value leaves it", Parse(true, "real_only=left\nreal_only=maybe").realOnly ==
                                                        kRealOnlyLeft);
    Check("real_only: another word is not it", Parse(true, "real_only_x=1\nnot_real_only=1").realOnly == 0);
    Check("real_only: no file", Parse(false, "real_only=1").realOnly == 0);
    Check("real_only: only=1 is not real_only", Parse(true, "only=1").realOnly == 0);
    Check("real_only: shown per eye", ShowMade(0, 0) && ShowMade(0, 1) && !ShowMade(kRealOnlyBoth, 0) &&
                                          !ShowMade(kRealOnlyBoth, 1) && !ShowMade(kRealOnlyLeft, 0) &&
                                          ShowMade(kRealOnlyLeft, 1) && ShowMade(kRealOnlyRight, 0) &&
                                          !ShowMade(kRealOnlyRight, 1));
    Check("real_only: names", std::string(RealOnlyName(kRealOnlyBoth)) == "both" &&
                                  std::string(RealOnlyName(0)) == "none");
}

void TestMode() {
    using namespace gamefg;
    ModeIn in;
    HoldWhy why = HoldWhy::None;
    Check("mode: flat is the game's own", Choose(in, &why) == Mode::Flat && why == HoldWhy::None);
    in.vr = true;
    Check("mode: no switch holds off", Choose(in, &why) == Mode::HoldOff && why == HoldWhy::NoSwitch);
    in.switchOn = true;
    Check("mode: alternating eyes hold off", Choose(in, &why) == Mode::HoldOff && why == HoldWhy::NotNative);
    in.native = true;
    Check("mode: no FSR per eye holds off", Choose(in, &why) == Mode::HoldOff && why == HoldWhy::NoPerEye);
    in.perEye = true;
    Check("mode: no game context yet holds off", Choose(in, &why) == Mode::HoldOff && why == HoldWhy::NoGameContext);
    in.gameContext = true;
    Check("mode: no twin holds off", Choose(in, &why) == Mode::HoldOff && why == HoldWhy::NoTwin);
    in.twin = true;
    Check("mode: all there routes per eye", Choose(in, &why) == Mode::Route && why == HoldWhy::None);
    for (HoldWhy w : {HoldWhy::NoSwitch, HoldWhy::NotNative, HoldWhy::NoPerEye, HoldWhy::NoTwin, HoldWhy::NoGameContext}) {
        Check("mode: each reason has words", std::strlen(HoldText(w)) > 10);
    }
}

framegen::ConfigureDescFrameGen GameConfigure() {
    framegen::ConfigureDescFrameGen d{};
    d.header.type = framegen::kConfigureFrameGen;
    d.swapChain = reinterpret_cast<void*>(0x1234);
    d.presentCallback = reinterpret_cast<void*>(0x5678);
    d.frameGenerationEnabled = 1;
    d.hudLessColor.resource = reinterpret_cast<void*>(0x9abc);
    d.generationRect = {0, 96, 0, 0};  // the game's odd rectangle (2026-12-14 log)
    d.frameID = 42;
    return d;
}

void TestConfigure() {
    using namespace gamefg;
    const framegen::ConfigureDescFrameGen d = GameConfigure();
    Settings s;
    s.there = true;
    const framegen::ConfigureDescFrameGen game = GameCopy(d, s);
    Check("configure: the game's context keeps the proxy", game.swapChain == d.swapChain);
    Check("configure: the proxy in passthrough", game.frameGenerationEnabled == 0);
    Check("configure: the game's present callback kept", game.presentCallback == d.presentCallback);
    Check("configure: no HUD-less colour (the eye's own image is used)", game.hudLessColor.resource == nullptr);
    Check("configure: the odd rectangle sent empty", framegen::RectEmpty(game.generationRect));
    Check("configure: the game's frame ID", game.frameID == 42);
    const framegen::ConfigureDescFrameGen twin = TwinCopy(d, s);
    Check("configure: the twin has no swapchain or callbacks",
          twin.swapChain == nullptr && twin.presentCallback == nullptr && twin.frameGenerationCallback == nullptr);
    Check("configure: the twin generates", twin.frameGenerationEnabled == 1);
    Check("configure: the twin never tells a swapchain", (twin.flags & fsrfg::kFlagNoSwapchainNotify) != 0);
    Check("configure: the twin has no HUD-less colour", twin.hudLessColor.resource == nullptr);
    Check("configure: the twin's type and frame ID", twin.header.type == framegen::kConfigureFrameGen &&
                                                         twin.header.next == nullptr && twin.frameID == 42);
    s.debug = true;
    s.debugView = true;
    const uint32_t marks = fsrfg::kFlagDebugTearLines | fsrfg::kFlagDebugResetIndicators | fsrfg::kFlagDebugView;
    Check("configure: debug marks on both eyes", (GameCopy(d, s).flags & marks) == marks &&
                                                     (TwinCopy(d, s).flags & marks) == marks);
    Check("configure: the game's context never gets no-swapchain", (GameCopy(d, s).flags & fsrfg::kFlagNoSwapchainNotify) == 0);
    const framegen::ConfigureDescFrameGen again = GameCopy(d, s);
    Check("configure: the copies still read as AMD's layout",
          framegen::Decide(true, &again.header, &again).verdict == framegen::Verdict::AlreadyOff);
}

void TestFifo() {
    using namespace gamefg;
    PrepareFifo f;
    Prepared p;
    Check("fifo: empty has nothing", !f.Pop(1, &p));
    f.Push({0, 10, true});
    f.Push({1, 11, false});
    Check("fifo: the left prepare's generation", f.Pop(10, &p) && p.eye == 0 && p.reset && f.Size() == 1);
    Check("fifo: the right prepare's generation", f.Pop(11, &p) && p.eye == 1 && !p.reset && f.Size() == 0);
    f.Push({0, 12, false});
    f.Push({1, 13, false});
    f.Push({0, 14, false});
    Check("fifo: a later frame ID drops the older ones", f.Pop(14, &p) && p.eye == 0 && f.Size() == 0 &&
                                                             f.TakeDropped() == 2);
    Check("fifo: an unknown frame ID takes nothing", !f.Pop(99, &p));
    for (uint64_t i = 0; i < PrepareFifo::kMax + 3; ++i) f.Push({static_cast<int>(i & 1), 100 + i, false});
    Check("fifo: bounded", f.Size() == PrepareFifo::kMax && f.TakeDropped() == 3);
    Check("fifo: the oldest kept is the fourth", f.Pop(103, &p) && p.frameId == 103);
}

void TestRing() {
    using namespace gamefg;
    RingState r;
    bool all[kRing] = {true, true, true, true};
    const int a = PickFree(r, all);
    Check("ring: a free entry", a >= 0);
    r.state[a] = EntryState::Recorded;
    r.ticket[a] = ++r.next;
    uint32_t stale = 0;
    Check("ring: the capture takes it", TakeForCapture(r, &stale) == a && stale == 0 && r.state[a] == EntryState::Submitted);
    Check("ring: found by its ticket", FindSubmitted(r, r.ticket[a]) == a && FindSubmitted(r, 0) == -1);
    // Two recorded before one capture: the newest is taken, the older freed (never run).
    const int b = PickFree(r, all);
    r.state[b] = EntryState::Recorded;
    r.ticket[b] = ++r.next;
    const int c = PickFree(r, all);
    Check("ring: not an entry waiting for its capture", c >= 0 && c != b && c != a);
    r.state[c] = EntryState::Recorded;
    r.ticket[c] = ++r.next;
    Check("ring: the newest recorded is captured", TakeForCapture(r, &stale) == c && stale == 1 &&
                                                       r.state[b] == EntryState::Free);
    // The two newest submitted (a, c) are kept for the headset; the GPU's busy ones too.
    bool usable[kRing] = {false, false, false, false};  // the free ones only: the rest still on the GPU
    for (uint32_t i = 0; i < kRing; ++i) usable[i] = r.state[i] == EntryState::Free;
    const int d = PickFree(r, usable);
    Check("ring: the two newest shown are kept even when done", PickFree(r, all) != a && PickFree(r, all) != c);
    Check("ring: not the two newest shown, not the GPU's", d >= 0 && d != a && d != c && r.state[d] == EntryState::Free);
    bool none[kRing] = {false, false, false, false};
    Check("ring: none usable is -1", PickFree(r, none) == -1);
    Check("ring: no capture without a recording", TakeForCapture(r, &stale) == -1);
}

// A native-stereo session: each tick the left render's prepare, then the right's (a right-eye
// render started), each followed by its present-time generation; menus between. Every routed
// prepare and generation is the eye's own, and the generation's eye always matches the prepare's.
void TestSession() {
    using namespace gamefg;
    upscale::EyeRouter router;
    PrepareFifo fifo;
    uint64_t frameId = 0, rightRenders = 0, now = 1000;
    int wrong = 0, routed[2] = {0, 0}, generated[2] = {0, 0}, unpaired = 0, firstResets[2] = {0, 0};
    bool seen[2] = {false, false};
    // The eyes' own frame IDs, and AMD's cut rule at each context's dispatch (ffx_frameinterpolation.cpp:
    // an ID that is not one up from the context's last is a reset, the made frame a copy).
    uint64_t lastEyeId[2] = {0, 0}, lastSent[2] = {0, 0}, gameLast[2] = {0, 0};
    bool fresh[2] = {true, true};
    int amdResets[2] = {0, 0}, gameIdResets = 0, decreased = 0;
    for (int tick = 0; tick < 2000; ++tick) {
        const bool pairs = (tick / 300) % 3 != 2;  // a menu every third stretch
        now += 33;
        for (int render = 0; render < (pairs ? 2 : 1); ++render) {
            const int eye = render;
            if (eye == 1) ++rightRenders;
            ++frameId;  // the game's frame ID: + 1 at each prepare (its +0x78)
            upscale::RouteIn in;
            in.twin = true;
            in.pairs = pairs;
            in.rightRenders = rightRenders;
            in.gameFrameMs = eye ? 0.1f : 33.0f;
            in.nowMs = now + static_cast<uint64_t>(render);
            const upscale::Route r = router.Next(in);
            if (!r.routed) {
                fifo.Clear();
                fresh[0] = fresh[1] = true;
                continue;  // the game's own calls (the proxy in passthrough)
            }
            if (r.eye != eye) ++wrong;
            ++routed[r.eye];
            if (r.reset && !seen[r.eye]) ++firstResets[r.eye];
            seen[r.eye] = true;
            const uint64_t eyeId = EyeFrameId(lastEyeId[r.eye], frameId, fresh[r.eye]);
            if (eyeId <= lastEyeId[r.eye]) ++decreased;
            lastEyeId[r.eye] = eyeId;
            fresh[r.eye] = false;
            fifo.Push({r.eye, frameId, r.reset, eyeId});
            // The present-time generation carries the frame ID of its prepare.
            Prepared p;
            if (!fifo.Pop(frameId, &p)) {
                ++unpaired;
                continue;
            }
            if (p.eye != eye) ++wrong;
            ++generated[p.eye];
            if (lastSent[p.eye] && p.eyeId != lastSent[p.eye] + 1) ++amdResets[p.eye];
            lastSent[p.eye] = p.eyeId;
            if (gameLast[p.eye] && frameId != gameLast[p.eye] + 1) ++gameIdResets;
            gameLast[p.eye] = frameId;
        }
    }
    Check("session: no prepare or generation on the other eye's context", wrong == 0);
    Check("session: both eyes routed", routed[0] > 1000 && routed[1] > 1000 && routed[0] == routed[1]);
    Check("session: every generation paired", unpaired == 0 && generated[0] == routed[0] && generated[1] == routed[1]);
    Check("session: each eye starts with a fresh history", firstResets[0] == 1 && firstResets[1] == 1);
    // The ping pong: the game's own IDs jump by 2 per eye, so AMD would reset at every dispatch.
    Check("session: the game's IDs per eye would make AMD reset every dispatch", gameIdResets > 2000);
    // The eye's own IDs: one up at every dispatch except after a menu (a real cut, one each).
    Check("session: the eyes' own IDs reset AMD only after a menu", amdResets[0] <= 3 && amdResets[1] <= 3 &&
                                                                      amdResets[0] >= 1);
    Check("session: the eyes' own IDs never go down", decreased == 0);
}

void TestEyeIds() {
    using namespace gamefg;
    Check("eye id: the first is the game's", EyeFrameId(0, 101, true) == 101);
    Check("eye id: then one up, whatever the game's", EyeFrameId(101, 103, false) == 102);
    Check("eye id: fresh jumps to the game's", EyeFrameId(102, 500, true) == 500);
    Check("eye id: fresh never goes down", EyeFrameId(600, 500, true) == 601);
}

// fix/fg-aa-switch-crash: the contexts' lifetime. One eye's ring through the owner's crash: FG on in
// Quality, a menu (recorded, never captured: no eye image), the switch to Native AA (FG off, the
// game's contexts end and are made again, FG on), then back to Quality, and FG off and on. An entry
// recorded on a context must never be captured or run after that context ended or changed.
struct Sim {
    gamefg::RingState ring;
    gamefg::Lifecycle life;
    bool usable[gamefg::kRing] = {true, true, true, true};
    int runOnOldContext = 0, ran = 0, busy = 0, notRun = 0;

    // The game's present-time generation: an entry recorded in this epoch (Generate).
    int Record() {
        using namespace gamefg;
        if (!life.Open()) return -1;
        DropOtherEpochs(ring, life.epoch);
        const int k = PickFree(ring, usable);
        if (k < 0) {
            ++busy;
            return -1;
        }
        ring.state[k] = EntryState::Recorded;
        ring.ticket[k] = ++ring.next;
        ring.epoch[k] = life.epoch;
        return k;
    }
    // The eye's capture (AtCapture) and its list's run (AfterCapture), `between` in the middle.
    template <typename F>
    int CaptureAndRun(F between) {
        using namespace gamefg;
        if (!life.fgOn || !life.Open()) return -1;
        uint32_t stale = 0;
        const int k = TakeForCapture(ring, life.epoch, &stale);
        if (k < 0) return -1;
        const uint64_t ticket = ring.ticket[k];
        const uint32_t epoch = life.epoch;
        const uint32_t recordedIn = ring.epoch[k];
        between();
        if (!MayRun(ring, k, ticket, epoch, life)) {
            if (ring.state[k] == EntryState::Submitted && ring.ticket[k] == ticket) ring.state[k] = EntryState::Free;
            ++notRun;
            return -1;
        }
        if (recordedIn != life.epoch) ++runOnOldContext;
        ++ran;
        return k;
    }
    int CaptureAndRun() {
        return CaptureAndRun([] {});
    }
    void Pairs(int n) {
        for (int i = 0; i < n; ++i) {
            Record();
            CaptureAndRun();
        }
    }
    void Menu(int n) {
        for (int i = 0; i < n; ++i) Record();  // routed to this eye, never captured
    }
    // A quality-mode change: the game turns FG off, ends its contexts, makes them again, turns FG on.
    void QualityChange() {
        life.Configure(false);
        life.Ending();
        DropOtherEpochs(ring, life.epoch);
        life.Made();
        DropOtherEpochs(ring, life.epoch);
        life.Configure(true);
    }
    int Recorded() const {
        int n = 0;
        for (uint32_t i = 0; i < gamefg::kRing; ++i) n += ring.state[i] == gamefg::EntryState::Recorded ? 1 : 0;
        return n;
    }
};

void TestLifecycle() {
    using namespace gamefg;
    {
        Lifecycle l;
        const uint32_t e0 = l.epoch;
        Check("life: FG on is a new epoch", l.Configure(true) && l.epoch != e0 && l.fgOn);
        Check("life: the same configure again is not", !l.Configure(true));
        const uint32_t e1 = l.epoch;
        l.Ending();
        Check("life: the end closes, FG off, a new epoch", !l.Open() && !l.fgOn && l.epoch != e1);
        const uint32_t e2 = l.epoch;
        l.Made();
        Check("life: made again opens, a new epoch", l.Open() && l.epoch != e2);
    }
    // The owner's crash, 2026-12-15 08:06: the menu filled the left ring with recordings never
    // captured; after Native AA the first capture took one recorded on the ENDED context.
    {
        Sim s;
        s.life.Made();
        s.life.Configure(true);
        s.Pairs(50);
        s.Menu(30);
        Check("crash: the menu leaves recordings never captured", s.Recorded() > 0 && s.busy > 0);
        s.QualityChange();  // Quality -> Native AA
        Check("crash: the end drops every recording on the old contexts", s.Recorded() == 0);
        Check("crash: no capture right after (nothing of this epoch)", s.CaptureAndRun() == -1);
        const int busyBefore = s.busy;
        s.Pairs(50);
        Check("crash: the new contexts record at once (the ring not busy)", s.busy == busyBefore && s.ran >= 100);
        s.Menu(30);
        s.QualityChange();  // Native AA -> Quality
        s.Pairs(50);
        Check("crash: nothing recorded on an old context ever ran", s.runOnOldContext == 0);
    }
    // FG off and on without new contexts: the recordings from before are dropped too.
    {
        Sim s;
        s.life.Made();
        s.life.Configure(true);
        s.Pairs(10);
        s.Menu(2);
        s.life.Configure(false);
        Check("fg off: no capture while off", s.CaptureAndRun() == -1);
        s.life.Configure(true);
        DropOtherEpochs(s.ring, s.life.epoch);
        Check("fg off/on: the recordings from before are dropped", s.Recorded() == 0);
        s.Pairs(10);
        Check("fg off/on: generation resumes, nothing old run", s.ran == 20 && s.runOnOldContext == 0);
    }
    // The end of the contexts between a capture and its list's run (other threads): not run.
    {
        Sim s;
        s.life.Made();
        s.life.Configure(true);
        s.Record();
        const int k = s.CaptureAndRun([&] { s.life.Ending(); });
        Check("race: a capture whose contexts ended before its run is not run", k == -1 && s.notRun == 1);
        Check("race: its entry is freed", s.ring.state[0] == EntryState::Free && s.ring.state[1] == EntryState::Free &&
                                              s.ring.state[2] == EntryState::Free && s.ring.state[3] == EntryState::Free);
        s.life.Made();
        s.life.Configure(true);
        s.Record();
        const int k2 = s.CaptureAndRun([&] { s.life.Configure(false); });
        Check("race: FG off between the capture and its run: not run", k2 == -1 && s.notRun == 2);
    }
    // A recording that finished after the epoch moved is never offered to a capture.
    {
        RingState r;
        r.state[0] = EntryState::Recorded;
        r.ticket[0] = ++r.next;
        r.epoch[0] = 3;
        uint32_t stale = 0;
        Check("epoch: another epoch's recording is not captured", TakeForCapture(r, 4u, &stale) == -1 && stale == 1 &&
                                                                    r.state[0] == EntryState::Free);
        r.state[1] = EntryState::Submitted;
        r.ticket[1] = ++r.next;
        r.epoch[1] = 3;
        Check("epoch: a shown entry of an older epoch stays for the headset",
              DropOtherEpochs(r, 4u) == 0 && FindSubmitted(r, r.ticket[1]) == 1);
        Lifecycle l;
        Check("epoch: MayRun needs its ticket", !MayRun(r, 1, 0, r.epoch[1], l) && !MayRun(r, -1, 1, 1, l));
    }
}

}  // namespace

// shadow_hold= (render/FgShadowHold.h): his shadow's patch in the made frames.
fgshadow::Camera LookDown(float x, float y, float z, float yaw) {
    // Forward 45 degrees down toward +X turned by `yaw`; left; up; position.
    fgshadow::Camera c;
    const float s = std::sqrt(0.5f), cy = std::cos(yaw), sy = std::sin(yaw);
    const float f[3] = {s * cy, s * sy, -s};
    const float l[3] = {-sy, cy, 0.0f};
    const float u[3] = {f[1] * l[2] - f[2] * l[1], f[2] * l[0] - f[0] * l[2], f[0] * l[1] - f[1] * l[0]};
    for (int i = 0; i < 3; ++i) {
        c.m[i] = f[i];
        c.m[4 + i] = l[i];
        c.m[8 + i] = u[i];
    }
    c.m[12] = x, c.m[13] = y, c.m[14] = z, c.m[15] = 1.0f;
    return c;
}

// Where a world point lands in a camera's image (u, v in 0..1), as glow::Project.
bool ToImage(const fgshadow::Camera& c, const float p[3], float tanH, float tanV, float* u, float* v) {
    float a[3] = {};
    for (int row = 0; row < 3; ++row) {
        for (int k = 0; k < 3; ++k) a[row] += (p[k] - c.m[12 + k]) * c.m[row * 4 + k];
    }
    if (a[0] < 1.0f) return false;
    *u = 0.5f + 0.5f * (-a[1] / a[0]) / tanH;
    *v = 0.5f - 0.5f * (a[2] / a[0]) / tanV;
    return true;
}

void TestShadowHold() {
    using namespace gamefg;
    Check("shadow_hold: on by default", Parse(true, "").shadowHold && Parse(true, "debug=1").shadowHold);
    Check("shadow_hold=0 turns it away", !Parse(true, "shadow_hold=0\n").shadowHold &&
                                             !Parse(true, "SHADOW_HOLD off").shadowHold);
    Check("shadow_hold: the last wins", Parse(true, "shadow_hold=0\nshadow_hold=1").shadowHold);
    Check("shadow_hold: a comment or another word does nothing",
          Parse(true, "# shadow_hold=0\nshadow_holdx=0\n").shadowHold);
    Check("shadow_hold: an unknown value leaves it", Parse(true, "shadow_hold=maybe").shadowHold);
    // fix/fg-pingpong-all: in the saddle too, unless shadow_hold=foot.
    Check("shadow_hold: riding by default", Parse(true, "").shadowRide && Parse(false, "").shadowRide &&
                                                Parse(true, "shadow_hold=1").shadowRide);
    Check("shadow_hold=foot: on foot only", Parse(true, "shadow_hold=foot").shadowHold &&
                                                !Parse(true, "Shadow_Hold FOOT").shadowRide);
    Check("shadow_hold=0: neither", !Parse(true, "shadow_hold=0").shadowHold && !Parse(true, "shadow_hold=0").shadowRide);
    Check("overlay_hold: on by default", Parse(true, "").overlayHold && Parse(false, "overlay_hold=0").overlayHold);
    Check("overlay_hold=0", !Parse(true, "overlay_hold=0").overlayHold && !Parse(true, "OVERLAY_HOLD off # A/B").overlayHold &&
                                Parse(true, "overlay_hold=0\noverlay_hold=1").overlayHold);
    Check("overlay_hold: a comment or another word does nothing",
          Parse(true, "# overlay_hold=0\noverlay_holdx=0").overlayHold);

    using namespace fgshadow;
    Caster c;
    c.known = true;
    c.sunKnown = true;
    const float root[3] = {1000.0f, 2000.0f, 500.0f};
    for (int i = 0; i < 3; ++i) c.root[i] = root[i];
    c.head[0] = 1000.0f, c.head[1] = 2000.0f, c.head[2] = 665.0f;
    // The sun 45 degrees up from +Y: the head's shadow 165 cm toward -Y.
    c.sun[0] = 0.0f, c.sun[1] = std::sqrt(0.5f), c.sun[2] = std::sqrt(0.5f);
    Footprint f = Make(c);
    Check("footprint: from his feet", f.ok && std::fabs(f.a[0] - 1000.0f) < 0.01f && std::fabs(f.a[1] - 2000.0f) < 0.01f);
    Check("footprint: his head's shadow away from the sun",
          std::fabs(f.b[0] - 1000.0f) < 0.1f && std::fabs(f.b[1] - (2000.0f - 165.0f)) < 0.5f);
    Check("footprint: the body's radius without hands", std::fabs(f.radius - kBodyRadius) < 0.01f);
    c.handKnown[0] = true;
    c.hand[0][0] = 1080.0f, c.hand[0][1] = 2000.0f, c.hand[0][2] = 600.0f;  // 80 cm to the side
    f = Make(c);
    Check("footprint: wide enough for a hand's shadow", f.ok && std::fabs(f.radius - (80.0f + kHandMargin)) < 0.5f);
    c.hand[0][0] = 1900.0f;  // not his (a bad read): ignored
    Check("footprint: a hand far off is not his", std::fabs(Make(c).radius - kBodyRadius) < 0.01f);
    c.handKnown[0] = false;
    // A low sun: the shadow as long as kLowestSun's, not longer.
    Caster low = c;
    low.sun[0] = 0.0f, low.sun[1] = 0.995f, low.sun[2] = 0.0998f;
    const Footprint lf = Make(low);
    const float longest = 165.0f * std::sqrt(1.0f - kLowestSun * kLowestSun) / kLowestSun;
    Check("footprint: a low sun's shadow capped", lf.ok && std::fabs((2000.0f - lf.b[1]) - longest) < 1.0f);
    Caster air = c;
    air.root[2] = 200.0f;  // the head 465 cm over his feet: not standing (the saddle, a jump)
    Check("footprint: not standing gives none", !Make(air).ok);
    Caster dark = c;
    dark.sunKnown = false;
    Check("footprint: no sun gives none", !Make(dark).ok);
    Check("footprint: not known gives none", !Make(Caster()).ok);
    Caster moved = c;
    moved.head[0] += 6.0f;
    Check("footprint: the shadow's move", std::fabs(Moved(f, Make(moved)) - 6.0f) < 0.05f && Moved(Footprint(), f) == 0.0f);

    // A camera 2 m behind him, 165 cm up, looking down toward his shadow: the patch is there.
    const float tanH = 1.2f, tanV = 1.2f;
    const Camera cam = LookDown(1000.0f, 2150.0f, 665.0f, -1.5707963f);  // facing -Y
    Constants k;
    Check("constants: built", Build(Footprint(), cam, f, cam, tanH, tanV, 1.0f, &k));
    const float mid[3] = {(f.a[0] + f.b[0]) * 0.5f, (f.a[1] + f.b[1]) * 0.5f, 500.0f};
    float u = 0, v = 0, su = 0, sv = 0;
    Check("patch: his shadow is in the image", ToImage(cam, mid, tanH, tanV, &u, &v) && u > 0 && u < 1 && v > 0 && v < 1);
    Check("patch: full over his shadow", Weight(k, u, v, &su, &sv) > 0.99f);
    Check("patch: the same camera reads the same pixel", std::fabs(su - u) < 1e-3f && std::fabs(sv - v) < 1e-3f);
    const float away[3] = {mid[0] + 150.0f, mid[1], 500.0f};
    Check("patch: none 1.5 m beside it", ToImage(cam, away, tanH, tanV, &u, &v) && Weight(k, u, v, &su, &sv) == 0.0f);
    Check("patch: none above the horizon", Weight(k, 0.5f, 0.02f, &su, &sv) == 0.0f);
    Constants off;
    Check("constants: strength 0 builds none", !Build(Footprint(), cam, f, cam, tanH, tanV, 0.0f, &off));
    Check("constants: no footprint builds none", !Build(f, cam, Footprint(), cam, tanH, tanV, 1.0f, &off));

    // The made frame between two images: the earlier shadow's place is in the patch too, and a
    // pixel is read from the newer image where the same ground is.
    Caster later = c;
    later.root[0] += 30.0f;
    later.head[0] += 30.0f;
    const Footprint f2 = Make(later);
    const Camera cam2 = LookDown(1030.0f, 2150.0f, 665.0f, -1.5707963f + 0.05f);
    Check("constants: two images", Build(f, cam, f2, cam2, tanH, tanV, 1.0f, &k));
    const Camera made = Halfway(cam, cam2);
    Check("halfway: position", std::fabs(made.m[12] - 1015.0f) < 0.01f && std::fabs(made.m[14] - 665.0f) < 0.01f);
    float dotFL = 0, upZ = 0, n = 0;
    for (int i = 0; i < 3; ++i) {
        dotFL += made.m[i] * made.m[4 + i];
        n += made.m[8 + i] * made.m[8 + i];
    }
    upZ = made.m[10];
    Check("halfway: square, up stays up", std::fabs(dotFL) < 1e-4f && std::fabs(n - 1.0f) < 1e-4f && upZ > 0.0f);
    Check("patch: the earlier shadow too", ToImage(made, mid, tanH, tanV, &u, &v) && Weight(k, u, v, &su, &sv) > 0.99f);
    const float mid2[3] = {(f2.a[0] + f2.b[0]) * 0.5f, (f2.a[1] + f2.b[1]) * 0.5f, 500.0f};
    float nu = 0, nv = 0;
    Check("patch: the newer shadow", ToImage(made, mid2, tanH, tanV, &u, &v) && Weight(k, u, v, &su, &sv) > 0.99f &&
                                         ToImage(cam2, mid2, tanH, tanV, &nu, &nv));
    // Turned only (no move between the cameras' rotation part): the read lands within a pixel's
    // reach of where the newer image has that ground, give or take the half step moved.
    // The half step moved (15 cm at about 2.5 m) is not turned out: within 0.03 of the image.
    // fix/fg-pingpong-all: the camera's move is turned out too: the ground reads exactly.
    Check("patch: read from the newer image at the same ground", std::fabs(su - nu) < 2e-3f && std::fabs(sv - nv) < 2e-3f);
    // Turned only (both images from one place): the read lands exactly where the newer image has it.
    const Camera turned = LookDown(1000.0f, 2150.0f, 665.0f, -1.5707963f + 0.1f);
    Check("constants: turned only", Build(f, cam, f, turned, tanH, tanV, 1.0f, &k));
    const Camera madeTurn = Halfway(cam, turned);
    Check("patch: turned only reads the same ground", ToImage(madeTurn, mid, tanH, tanV, &u, &v) &&
                                                          Weight(k, u, v, &su, &sv) > 0.99f &&
                                                          ToImage(turned, mid, tanH, tanV, &nu, &nv) &&
                                                          std::fabs(su - nu) < 1e-3f && std::fabs(sv - nv) < 1e-3f);
    // Moved only (a gallop's half step, 15 cm sideways, no turn): the same ground still.
    const Camera slid = LookDown(1015.0f, 2150.0f, 665.0f, -1.5707963f);
    Check("constants: moved only", Build(f, cam, f2, slid, tanH, tanV, 1.0f, &k));
    const Camera madeSlid = Halfway(cam, slid);
    Check("patch: moved only reads the same ground", ToImage(madeSlid, mid2, tanH, tanV, &u, &v) &&
                                                         Weight(k, u, v, &su, &sv) > 0.99f &&
                                                         ToImage(slid, mid2, tanH, tanV, &nu, &nv) &&
                                                         std::fabs(su - nu) < 2e-3f && std::fabs(sv - nv) < 2e-3f);
    // In the saddle: the horse's feet on the ground, the rider's head 250 cm up.
    Caster ride = c;
    ride.riding = true;
    ride.head[2] = 800.0f;  // 300 cm: too tall for on foot
    const Footprint rf = Make(ride);
    Check("riding: a footprint from the horse's feet", rf.ok && std::fabs(rf.radius - kRideRadius) < 0.01f &&
                                                           std::fabs(rf.groundZ - 500.0f) < 0.01f);
    Check("riding: on foot rules refuse that height", [&] {
        Caster foot = ride;
        foot.riding = false;
        return !Make(foot).ok;
    }());
    Caster flying = ride;
    flying.root[2] = 300.0f;  // 500 cm over the horse's feet: in the air
    Check("riding: the horse in the air gives none", !Make(flying).ok);
    ride.handKnown[1] = true;
    ride.hand[1][0] = 1180.0f, ride.hand[1][1] = 2000.0f, ride.hand[1][2] = 650.0f;  // a sword held out
    Check("riding: wide enough for a held-out hand", Make(ride).radius > kRideRadius && Make(ride).radius <= kRideMost);
    // fix/fg-riding: the depth gate. The ground point's distance along the newer camera's forward,
    // and the newer image's depth there decide: the ground keeps the patch, the horse does not.
    Check("depth: in the saddle only with the game's depth", gamefg::MayHold(false, false) && gamefg::MayHold(false, true) &&
                                                             gamefg::MayHold(true, true) && !gamefg::MayHold(true, false));
    DepthGate gate;
    gate.on = true;
    gate.x = 10.0f, gate.y = 1.0f - 10.0f / 1.0e7f, gate.z = 10.0f / 1.0e7f;  // GameDepth.h MakeParams(near 10, far 1e7)
    const auto raw = [&](float cm) { return (gate.x / cm - gate.z) / gate.y; };  // the game's depth for cm
    Constants kd;
    Check("depth: built with the gate", Build(f, cam, f2, slid, tanH, tanV, 1.0f, &kd, gate) &&
                                            kd.v[47] == kDepthSlackCm && std::fabs(kd.v[44] - 10.0f) < 1e-6f);
    float ahead = 0.0f;
    Check("depth: the plane's point", ToImage(madeSlid, mid2, tanH, tanV, &u, &v) && Weight(kd, u, v, &su, &sv, &ahead) > 0.99f);
    float fwd = 0.0f;
    for (int i = 0; i < 3; ++i) fwd += slid.m[i] * (mid2[i] - slid.m[12 + i]);
    Check("depth: its distance along the newer forward", std::fabs(ahead - fwd) < 0.5f);
    Check("depth: the ground there keeps the patch", DepthKeep(kd, ahead, raw(ahead)) > 0.999f &&
                                                       DepthKeep(kd, ahead, raw(ahead + 20.0f)) > 0.999f);
    Check("depth: the horse's neck in front of it drops it", DepthKeep(kd, ahead, raw(ahead * 0.5f)) < 1e-3f);
    Check("depth: far behind it drops it too", DepthKeep(kd, ahead, raw(ahead * 2.0f)) < 1e-3f);
    const float edge = DepthKeep(kd, ahead, raw(ahead - 1.5f * std::fmax(kDepthSlackCm, kDepthShare * ahead)));
    Check("depth: soft between", edge > 0.05f && edge < 0.95f);
    Check("depth: no gate keeps it", DepthKeep(k, ahead, raw(ahead * 0.5f)) == 1.0f && k.v[47] == 0.0f);
}

// body_hold= (render/FgBodyHold.h): what is near and not the ground, from the newer image.
void TestBodyHold() {
    using namespace fgshadow;
    Check("body_hold: on by default", gamefg::Parse(true, "").bodyHold && gamefg::Parse(false, "body_hold=0").bodyHold);
    Check("body_hold=0", !gamefg::Parse(true, "body_hold=0").bodyHold && !gamefg::Parse(true, "BODY_HOLD off").bodyHold &&
                             gamefg::Parse(true, "body_hold=0\nbody_hold=1").bodyHold);
    const float tanH = 1.2f, tanV = 1.2f;
    const Camera a = LookDown(1000.0f, 2000.0f, 665.0f, -1.5707963f);
    const Camera b = LookDown(1010.0f, 2000.0f, 665.0f, -1.5707963f + 0.08f);  // a step and a turn
    DepthGate gate;
    gate.on = true;
    gate.x = 10.0f, gate.y = 1.0f - 10.0f / 1.0e7f, gate.z = 10.0f / 1.0e7f;
    const auto raw = [&](float cm) { return (gate.x / cm - gate.z) / gate.y; };
    fgbody::Constants k;
    Check("body: no depth builds none", !fgbody::Build(a, b, tanH, tanV, 1.0f, false, true, 500.0f, true, DepthGate(), &k));
    Check("body: built", fgbody::Build(a, b, tanH, tanV, 1.0f, false, true, 500.0f, true, gate, &k) &&
                             k.v[3] == fgbody::kNearCm && k.v[15] == 1.0f && k.v[47] == 1.0f);
    fgbody::Constants kr;
    Check("body: riding reaches the horse's head", fgbody::Build(a, b, tanH, tanV, 1.0f, true, true, 400.0f, false, gate, &kr) &&
                                                       kr.v[3] == fgbody::kRideNearCm && kr.v[47] == 0.0f);
    Check("body: depth to cm", std::fabs(fgbody::DepthCm(k, raw(150.0f)) - 150.0f) < 0.1f);
    // A thing fixed in the newer camera's view (a hand 60 cm ahead, on its axis): its made-frame pixel
    // is where the turn only puts the newer camera's middle, and that reads the newer image's middle.
    const Camera made = Halfway(a, b);
    float u = 0, v = 0, su = 0, sv = 0;
    const float hand[3] = {b.m[12] + b.m[0] * 1.0e4f, b.m[13] + b.m[1] * 1.0e4f, b.m[14] + b.m[2] * 1.0e4f};
    Check("body: the turn only reads the newer middle", ToImage(made, hand, tanH, tanV, &u, &v) &&
                                                         fgbody::Turned(k, 16, u, v, &su, &sv) &&
                                                         std::fabs(su - 0.5f) < 1e-3f && std::fabs(sv - 0.5f) < 1e-3f);
    // The plane's point along the newer forward (its move turned out), against the real geometry.
    const float ground[3] = {1000.0f, 1800.0f, 500.0f};
    float ahead = 0.0f;
    Check("body: the plane's point", ToImage(made, ground, tanH, tanV, &u, &v) &&
                                         fgbody::PlaneAhead(k, 16, 28, u, v, &ahead));
    float fwd = 0.0f;
    for (int i = 0; i < 3; ++i) fwd += b.m[i] * (ground[i] - b.m[12 + i]);
    Check("body: its distance along the newer forward", std::fabs(ahead - fwd) < 0.5f);
    // Near and not the ground: him; the ground near his feet: not; far: not.
    Check("body: a hand 60 cm away is him", fgbody::Body(k, 60.0f, ahead, true) > 0.999f);
    Check("body: the ground at his feet is not", fgbody::Body(k, ahead, ahead, true) < 1e-3f);
    Check("body: far is not", fgbody::Body(k, 400.0f, 400.0f + 300.0f, true) < 1e-3f &&
                                  fgbody::Body(k, 400.0f, 0.0f, false) < 1e-3f);
    Check("body: near without a plane is him", fgbody::Body(k, 100.0f, 0.0f, false) > 0.999f);
    // fix/fg-holds-cuts: the road under him (his eyes 165 cm over it) is never near, on a slope too.
    Check("body: the road 160 cm away is not him", fgbody::Body(k, 160.0f, 0.0f, false) < 1e-3f);
    Check("body: soft at the edge", fgbody::Body(k, fgbody::kNearCm * 1.125f, 0.0f, false) > 0.05f &&
                                        fgbody::Body(k, fgbody::kNearCm * 1.125f, 0.0f, false) < 0.95f);
    Check("body: in the saddle the horse's neck at 2 m is it", fgbody::Body(kr, 200.0f, 420.0f, true) > 0.999f);
    Check("body: in the saddle the road 3 m away is not", fgbody::Body(kr, 300.0f, 0.0f, false) < 1e-3f);
    // far_hold= (fix/fg-distant-shadows): far in both images is the newer one's; not with the word off.
    Check("far_hold: on by default", gamefg::Parse(true, "").farHold && !gamefg::Parse(true, "far_hold=0").farHold);
    Check("far: off without the word", fgbody::Far(k, 1.0e5f, 1.0e5f, true) == 0.0f && k.v[51] == 0.0f);
    fgbody::Constants kf;
    Check("far: built with it", fgbody::Build(a, b, tanH, tanV, 1.0f, false, true, 500.0f, true, gate, &kf, true, true) &&
                                    kf.v[51] == fgbody::kFarCm);
    Check("far: far in both", fgbody::Far(kf, 20000.0f, 30000.0f, true) > 0.999f);
    Check("far: near in one is left", fgbody::Far(kf, 20000.0f, 900.0f, true) < 1e-3f &&
                                         fgbody::Far(kf, 900.0f, 20000.0f, true) < 1e-3f);
    Check("far: the newer alone without the earlier depth", fgbody::Far(kf, 20000.0f, 0.0f, false) > 0.999f);
    fgbody::Constants kn;
    Check("far only: nothing near", fgbody::Build(a, b, tanH, tanV, 1.0f, false, true, 500.0f, true, gate, &kn, false, true) &&
                                        fgbody::Body(kn, 60.0f, 0.0f, false) < 1e-3f);
    Check("neither builds none", !fgbody::Build(a, b, tanH, tanV, 1.0f, false, true, 500.0f, true, gate, &kn, false, false));
    // fix/fg-holds-cuts: Genjutsu's swap (1.8 m), a blink, a fast turn: the newer image whole.
    const Camera swapped = LookDown(1000.0f + 180.0f, 2000.0f, 665.0f, -1.5707963f);
    const Camera whipped = LookDown(1000.0f, 2000.0f, 665.0f, -1.5707963f + 0.9f);  // about 37 degrees
    Check("cut: a swap and a whip are cuts", IsCut(a.m, swapped.m) && IsCut(a.m, whipped.m));
    Check("cut: a step and a turn are not", !IsCut(a.m, b.m) && !IsCut(a.m, a.m) &&
                                                !IsCut(a.m, LookDown(1060.0f, 2000.0f, 665.0f, -1.5707963f).m));
    fgbody::Constants kc;
    Check("cut: built without a depth", fgbody::Build(a, swapped, tanH, tanV, 1.0f, false, true, 500.0f, false, DepthGate(),
                                                      &kc, true, true, true) &&
                                            kc.v[11] == 1.0f && kc.v[51] == 0.0f && kc.v[3] == fgbody::kNoNearCm);
    Check("cut: none without one and no depth", !fgbody::Build(a, b, tanH, tanV, 1.0f, false, true, 500.0f, false,
                                                               DepthGate(), &kc, true, true, false));
}

// overlay_hold= (render/FgOverlayHold.h): the mod's overlays over a made frame.
struct FakeView {
    float tanH = 1.2f, tanV = 1.4f;
    bool cameraKnown = true;
    float camera[16] = {};
    bool vr = true;
    uint64_t pair = 0;
    glow::Glow scabbard, gadget, mount;
    glow::Glow dropped[3], markers[3];
    glow::Glow kiMarks[2], kiDigits[3];  // Ki sense's marks and the Ki over them (game/KiSense.h)
    gadgetmesh::Shown meshes;
    sparks::Shown sparks;
    flame::Shown flame;
    flame::Shown spirit[2];
    paper::Shown paper;
    flame::Shown jutsuFire, jutsuSpirit;  // the onryō's arts (Onibi, Tsukumo)
    realm::Shown realm;
    bolt::Shown bolt;
};

void Facing(float yaw, float x, float camera[16]) {
    // Level, forward toward +X turned by `yaw`; left; up; position.
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const float m[16] = {cy, sy, 0, 0, -sy, cy, 0, 0, 0, 0, 1, 0, x, 0, 0, 1};
    std::memcpy(camera, m, sizeof(m));
}

void TestOverlayHold() {
    using namespace fgoverlay;
    Check("made at: halfway", MadeAt(10, 11) == 0.5f);
    Check("made at: a missed pair", std::fabs(MadeAt(10, 12) - 0.75f) < 1e-6f);
    Check("made at: none", MadeAt(0, 5) < 0.0f && MadeAt(5, 5) < 0.0f && MadeAt(5, 4) < 0.0f && MadeAt(1, 1 + kMostGap + 1) < 0.0f);
    float a[16], b[16], m[16];
    Facing(0.0f, 0.0f, a);
    Facing(0.2f, 10.0f, b);
    Between(a, b, 0.5f, m);
    Check("between: halfway turn and place", std::fabs(std::atan2(m[1], m[0]) - 0.1f) < 1e-4f && std::fabs(m[12] - 5.0f) < 1e-4f);
    const float tanH = 1.2f, tanV = 1.4f;
    const Shift s = CameraShift(a, b, 0.5f, tanH, tanV);
    // The newer forward (0.2 rad left of the earlier) is 0.1 rad left of the made frame's.
    Check("shift: the turn's half", s.ok && std::fabs(s.x - (-std::tan(0.1f) / tanH)) < 1e-4f && std::fabs(s.y) < 1e-5f);
    Check("shift: none turned", [&] {
        const Shift z = CameraShift(a, a, 0.5f, tanH, tanV);
        return z.ok && std::fabs(z.x) < 1e-6f && std::fabs(z.y) < 1e-6f;
    }());
    Check("shift: out of range t", !CameraShift(a, b, 1.5f, tanH, tanV).ok && !CameraShift(a, b, -0.1f, tanH, tanV).ok);
    float dx = 0, dy = 0;
    ShiftPixels(s, 2000.0f, 1000.0f, &dx, &dy);
    Check("shift: pixels", std::fabs(dx - s.x * 1000.0f) < 1e-3f && std::fabs(dy) < 1e-3f);

    // A highlight that moved from x 0.1 to x 0.2: halfway at 0.15; one new: moved by the turn.
    glow::Glow g0, g1, out;
    g0.strength = g1.strength = 1.0f;
    g0.point[0][0] = 0.1f, g0.point[0][2] = 0.01f, g0.point[0][3] = 1.0f;
    g1.point[0][0] = 0.2f, g1.point[0][1] = 0.05f, g1.point[0][2] = 0.02f, g1.point[0][3] = 1.0f;
    Counts n;
    HoldGlow(g0, g1, 0.5f, s, tanH, tanV, &out, &n);
    Check("glow: held halfway", n.held == 1 && std::fabs(out.point[0][0] - 0.15f) < 1e-6f &&
                                    std::fabs(out.point[0][1] - 0.025f) < 1e-6f && std::fabs(out.point[0][2] - 0.015f) < 1e-6f &&
                                    out.point[0][3] == 1.0f);
    HoldGlow(glow::Glow(), g1, 0.5f, s, tanH, tanV, &out, &n);
    Check("glow: new is moved by the turn", n.shifted == 1 && std::fabs(out.point[0][0] - (0.2f + s.x * tanH / tanV)) < 1e-6f);
    glow::Glow far0 = g0;
    far0.point[0][0] = -0.5f;  // another thing in the slot
    HoldGlow(far0, g1, 0.5f, s, tanH, tanV, &out, &n);
    Check("glow: too far is another thing", n.shifted == 2 && std::fabs(out.point[0][0] - (0.2f + s.x * tanH / tanV)) < 1e-6f);
    Counts none;
    HoldGlow(g0, glow::Glow(), 0.5f, s, tanH, tanV, &out, &none);
    Check("glow: nothing shown counts nothing", none.held == 0 && none.shifted == 0 && !(out.strength > 0.0f));

    // A gadget mesh: its rows halfway, its light as the newer image's.
    gadgetmesh::Shown m0, m1, mo;
    m0.count = m1.count = 1;
    m0.item[0].shape = m1.item[0].shape = 0;
    for (int r = 0; r < 4; ++r) {
        m0.item[0].row[r][3] = r == 0 ? 10.0f : r == 3 ? 100.0f : 0.0f;
        m1.item[0].row[r][3] = r == 0 ? 20.0f : r == 3 ? 100.0f : 0.0f;
    }
    m0.item[0].spot[0] = 0.3f, m1.item[0].spot[0] = 0.6f;
    Counts mn;
    HoldMeshes(m0, m1, 0.5f, s, tanH, tanV, &mo, &mn);
    Check("mesh: rows halfway, light the newer's", mn.held == 1 && std::fabs(mo.item[0].row[0][3] - 15.0f) < 1e-5f &&
                                                       mo.item[0].spot[0] == 0.6f);
    m0.item[0].shape = 1;  // another shape in the slot: moved by the turn
    HoldMeshes(m0, m1, 0.5f, s, tanH, tanV, &mo, &mn);
    Check("mesh: another shape moved by the turn", mn.shifted == 1 &&
                                                       std::fabs(mo.item[0].row[0][3] - (20.0f + s.x * 100.0f)) < 1e-4f);

    // Sparks: a spark both images have halfway, a new one moved.
    sparks::Shown p0, p1, po;
    p0.strength = p1.strength = 1.0f;
    p0.look[0][1] = p1.look[0][1] = 1.0f;
    p0.streak[0][2] = 0.0f, p1.streak[0][2] = 0.1f;
    p1.look[1][1] = 1.0f;
    p1.streak[1][2] = 0.3f;
    Counts sn;
    HoldSparks(p0, p1, 0.5f, s, tanH, tanV, &po, &sn);
    Check("sparks: halfway and moved", std::fabs(po.streak[0][2] - 0.05f) < 1e-6f &&
                                           std::fabs(po.streak[1][2] - (0.3f + s.x * tanH / tanV)) < 1e-6f &&
                                           sn.held + sn.shifted == 1);
    // Fire: its tongues halfway.
    flame::Shown f0, f1, fo;
    f0.strength = f1.strength = 1.0f;
    f0.tongue[0][0] = 0.0f, f1.tongue[0][0] = 0.2f;
    Counts fn;
    HoldFlame(f0, f1, 0.5f, s, tanH, tanV, &fo, &fn);
    Check("fire: halfway", std::fabs(fo.tongue[0][0] - 0.1f) < 1e-6f && fn.held == 1);
    // Ikazuchi's bolt: a piece both images have halfway, a new jag's moved by the turn (however
    // near the old one it is: both eyes must choose the same).
    bolt::Shown b0, b1, bo;
    b0.strength = b1.strength = 1.0f;
    b0.look[0][1] = b1.look[0][1] = 1.0f;
    b0.seg[0][0] = 0.0f, b1.seg[0][0] = 0.2f;
    b1.look[1][1] = 1.0f;
    b1.seg[1][2] = 0.4f;
    b0.key[0] = b1.key[0] = 7;
    b0.look[2][1] = b1.look[2][1] = 1.0f;
    b0.seg[2][0] = 0.10f, b1.seg[2][0] = 0.11f;
    b0.key[2] = 8, b1.key[2] = 9;
    Counts bn;
    HoldBolt(b0, b1, 0.5f, s, tanH, tanV, &bo, &bn);
    Check("bolt: halfway and moved", std::fabs(bo.seg[0][0] - 0.1f) < 1e-6f &&
                                         std::fabs(bo.seg[1][2] - (0.4f + s.x * tanH / tanV)) < 1e-6f &&
                                         std::fabs(bo.seg[2][0] - (0.11f + s.x * tanH / tanV)) < 1e-6f &&
                                         bn.held + bn.shifted == 1);

    // A whole view: two images with other frusta are not mixed (moved by the turn only).
    FakeView v0, v1, vo;
    std::memcpy(v0.camera, a, sizeof(a));
    std::memcpy(v1.camera, b, sizeof(b));
    v0.dropped[1] = g0;
    v1.dropped[1] = g1;
    // The Spirit school's lights (the jutsu's talismans, soul flames): held as the fire is.
    v0.spirit[1] = f0;
    v1.spirit[1] = f1;
    ViewCounts vc;
    const Shift vs = HoldView(v0, v1, 0.5f, &vo, &vc);
    Check("view: a dropped weapon's highlight held", vs.ok && vc.glows.held == 1 && std::fabs(vo.dropped[1].point[0][0] - 0.15f) < 1e-6f);
    Check("view: the jutsu's lights held halfway", vc.flame.held == 1 && std::fabs(vo.spirit[1].tongue[0][0] - 0.1f) < 1e-6f &&
                                                       vo.spirit[0].strength == 0.0f);
    // Gofu's papers: four clip vectors a sheet, found by its seed whatever its place in the order.
    {
        using tsv::paper::Scene;
        Scene p0, p1;
        p0.count = p1.count = 2;
        for (int i = 0; i < 2; ++i) {
            Scene* p = i == 0 ? &p0 : &p1;
            p->sheet[0].center[0] = i == 0 ? 60.0f : 70.0f;  // the order turns: nearer, then farther
            p->sheet[0].center[1] = i == 0 ? 10.0f : 12.0f;
            p->sheet[0].seed = 0.3f;
            p->sheet[1].center[0] = 65.0f;
            p->sheet[1].center[1] = -10.0f;
            p->sheet[1].seed = 0.9f;
        }
        const float eye[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        tsv::paper::Shown s0, s1, held;
        tsv::paper::Project(p0, 1.0f, eye, 1.0f, 1.0f, &s0);
        tsv::paper::Project(p1, 1.0f, eye, 1.0f, 1.0f, &s1);
        Counts n;
        HoldPaper(s0, s1, 0.5f, Shift(), 1.0f, 1.0f, &held, &n);
        Check("papers: held halfway, the same sheet by its seed",
              n.held == 1 && held.item[0].look[2] == 0.3f && std::fabs(held.item[0].at[0][2] - 65.0f) < 1e-4f &&
                  std::fabs(held.item[0].at[0][0] + 11.0f) < 1e-4f && std::fabs(held.item[1].at[0][2] - 65.0f) < 1e-4f);
        Shift turn;
        turn.ok = true;
        turn.x = 0.1f;
        Counts m;
        HoldPaper(tsv::paper::Shown(), s1, 0.5f, turn, 1.0f, 1.0f, &held, &m);
        Check("papers: a new one moved by the camera's turn",
              m.shifted == 1 && std::fabs(held.item[0].at[0][0] - (s1.item[0].at[0][0] + 7.0f)) < 1e-4f);
    }
    // The arts' fire (Onibi's ball, Tsukumo's wisps) is held as Chi-Homura's.
    {
        FakeView a0 = v0, a1 = v1, ao;
        a0.jutsuFire = f0, a1.jutsuFire = f1;
        a0.jutsuSpirit = f0, a1.jutsuSpirit = f1;
        ViewCounts ac;
        HoldView(a0, a1, 0.5f, &ao, &ac);
        Check("view: the arts' fire and spirit light held halfway",
              std::fabs(ao.jutsuFire.tongue[0][0] - 0.1f) < 1e-6f && std::fabs(ao.jutsuSpirit.tongue[0][0] - 0.1f) < 1e-6f &&
                  ac.flame.held == 3);  // and the Spirit school's light that v0 and v1 carry
    }
    // fix/ki-marks: Ki sense's marks and their digits are held as the finder's markers are.
    {
        FakeView k0 = v0, k1 = v1, ko;
        k0.kiMarks[1] = g0, k1.kiMarks[1] = g1;
        k0.kiDigits[2] = g0, k1.kiDigits[2] = g1;
        ViewCounts kc;
        HoldView(k0, k1, 0.5f, &ko, &kc);
        Check("view: Ki sense's marks and their digits held halfway",
              std::fabs(ko.kiMarks[1].point[0][0] - 0.15f) < 1e-6f && std::fabs(ko.kiDigits[2].point[0][0] - 0.15f) < 1e-6f &&
                  kc.glows.held == 3);  // and the dropped weapon's that v0 and v1 carry
        FakeView z0 = k0;
        z0.tanH = 1.0f;  // another frustum: not mixed
        ViewCounts zc;
        HoldView(z0, k1, 0.5f, &ko, &zc);
        Check("view: Ki marks of another frustum are moved by the turn only", zc.glows.held == 0 && zc.glows.shifted == 3);
    }
    v0.tanH = 1.0f;
    ViewCounts vc2;
    HoldView(v0, v1, 0.5f, &vo, &vc2);
    Check("view: another frustum is not mixed", vc2.glows.held == 0 && vc2.glows.shifted == 1);
    // fix/fg-holds-cuts: across a cut (a 2 m jump) the overlays are the newer image's.
    {
        FakeView c0 = v1, c1 = v1;
        float jumped[16];
        Facing(0.0f, 200.0f, jumped);
        std::memcpy(c0.camera, a, sizeof(a));
        std::memcpy(c1.camera, jumped, sizeof(jumped));
        c0.dropped[1] = g0;
        c0.tanH = c1.tanH;
        ViewCounts cc;
        FakeView co;
        const Shift cs = HoldView(c0, c1, 0.5f, &co, &cc);
        Check("view: a cut holds nothing", !cs.ok && cc.cuts == 1 && cc.glows.held == 0 &&
                                               co.dropped[1].point[0][0] == c1.dropped[1].point[0][0]);
    }
    ViewCounts vc3;
    Check("view: a bad t holds nothing", !HoldView(v0, v1, -1.0f, &vo, &vc3).ok && vc3.glows.held == 0 &&
                                             vo.dropped[1].point[0][0] == g1.point[0][0]);

    // The made frame's pose between the heads, at the same t (FsrFrameGen.h Toward).
    cameramath::HeadSample h0, h1;
    h0.orientation[3] = 1.0f;
    h1.orientation[1] = std::sin(0.1f), h1.orientation[3] = std::cos(0.1f);
    h1.position[0] = 4.0f;
    const cameramath::HeadSample hm = fsrfg::Toward(h0, h1, 0.75f);
    Check("toward: the place 3/4 of the way", std::fabs(hm.position[0] - 3.0f) < 1e-5f);
    const cameramath::HeadSample hh = fsrfg::Toward(h0, h1, 0.5f), mw = fsrfg::Midway(h0, h1);
    Check("toward: 0.5 is Midway", std::fabs(hh.orientation[1] - mw.orientation[1]) < 1e-6f &&
                                       std::fabs(hh.orientation[3] - mw.orientation[3]) < 1e-6f);
}

int main() {
    TestWords();
    TestMode();
    TestConfigure();
    TestFifo();
    TestRing();
    TestSession();
    TestEyeIds();
    TestLifecycle();
    TestShadowHold();
    TestOverlayHold();
    TestBodyHold();
    std::printf("game_fg_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
