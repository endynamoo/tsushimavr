// Offline checks for game-fg, the game's own frame generation per eye in VR (game_fg.txt,
// render/GameFrameGen.h, docs/UPSCALE.md "The game's frame generation per eye"): the mode and its
// reasons, the configure copies for the game's context and the twin, the pairing of the game's
// present-time generation with its prepare, each eye's ring, and a native-stereo session where
// every prepare and generation lands on its own eye's context.
//   build\bin\game_fg_selftest.exe

#include <cstdio>
#include <cstring>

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

int main() {
    TestWords();
    TestMode();
    TestConfigure();
    TestFifo();
    TestRing();
    TestSession();
    TestEyeIds();
    TestLifecycle();
    std::printf("game_fg_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
