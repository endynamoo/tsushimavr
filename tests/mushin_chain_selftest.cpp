// Offline checks for Mushin's chain pace (src/game/Mushin.h Focus's settle, PlanDash's gaze; the
// owner, 2026-12-07, after four dashes in 1.3 s: "you jump around too fast to even react. It
// should be like you jump, you slice, you give it a second, you look to the next guy, and you
// slice. The slice should make you jump, but the first entry should jump you in after that"):
// the first draw-cut dashes in; after each strike a settle with no dash; then only a new slice
// (the hand at rest first), to the one the player looks at.
//
//   build\bin\mushin_chain_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/Mushin.h"

using namespace tsv::mushin;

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

constexpr uint64_t kStep = 14;

struct Run {
    Settings s = Parse(true, "");
    Focus f;
    FocusInput in;
    uint64_t busyUntil = 0;  // the strike's dash and hit (RealHit's MushinStrikeBusy)
    int dashes = 0;
    int refused = 0;
    int followThrough = 0;
    uint64_t lastLeft = 0;

    explicit Run(const char* words = "") {
        s = Parse(true, words);
        in.on = true;
        in.scabbard = true;
        in.stored = true;
        in.now = 1000;
        f.Update(in, s);
        in.now += kStep;
        in.click = true;
        f.Update(in, s);
        in.click = false;
        in.stored = false;
        in.held = true;
    }

    // One image with the hand at `speed`; a draw-cut is a dash: struck next image, busy 300 ms.
    void Once(float speed) {
        in.now += kStep;
        in.handSpeed = speed;
        in.strikeBusy = in.now < busyUntil;
        const FocusOutput out = f.Update(in, s);
        in.struck = false;
        if (out.drawCut) {
            ++dashes;
            in.struck = true;  // RealHit's NoteStrike, seen next image
            busyUntil = in.now + 300;
        }
        if (out.settleRefused) {
            ++refused;
            followThrough += out.followThrough ? 1 : 0;
            if (!out.followThrough) lastLeft = out.settleLeft;
        }
    }
    void For(uint64_t ms, float speed) {
        for (uint64_t t = 0; t < ms; t += kStep) Once(speed);
    }
    // A swing: up to `peak` for 150 ms, then a follow-through at `after` for 150 ms.
    void Swing(float peak, float after) {
        For(150, peak);
        For(150, after);
    }
};

void TestOwnersCase() {
    // Bout of 12:58:25: swings 0.43 s apart, each over 350 cm/s; four dashes in 1.3 s.
    Run r;
    for (int i = 0; i < 4; ++i) {
        r.For(130, 500.0f);
        r.For(300, 200.0f);  // never at rest between them
    }
    Check("owner's case: one dash in 1.7 s of swinging, not four", r.dashes == 1);
    Check("owner's case: the others refused (and said)", r.refused > 0);
}

void TestFirstEntry() {
    Run r;
    r.Once(500.0f);
    Check("first: the first draw-cut dashes at once (no rest needed)", r.dashes == 1);
}

void TestSettle() {
    Run r;
    r.Once(500.0f);  // the entry
    r.For(400, 20.0f);  // the strike's dash and hit, then at rest
    // 0.4 s after the strike, 0.1 s after it was over: a slice is refused, 0.9 s left or so.
    r.For(100, 20.0f);
    r.Once(600.0f);
    Check("settle: a slice in the settle is no dash", r.dashes == 1);
    Check("settle: it says how long is left", r.lastLeft > 700 && r.lastLeft <= kSettleDefaultMs);
    r.For(1000, 20.0f);  // the settle over, the hand at rest
    r.Once(600.0f);
    Check("settle: after it, a new slice dashes", r.dashes == 2);
}

void TestFollowThrough() {
    Run r;
    r.Once(500.0f);
    // The hand never comes to rest: swinging on and on through the settle and after it.
    r.For(2000, 400.0f);
    Check("rest: the last swing's follow-through never dashes", r.dashes == 1);
    Check("rest: said as the follow-through", r.followThrough > 0);
    r.For(100, 60.0f);  // to rest
    r.Once(500.0f);
    Check("rest: a new swing from rest dashes", r.dashes == 2);
}

void TestBusy() {
    // A strike still on (its late hit) holds the settle back: it starts when it is over.
    Run r;
    r.Once(500.0f);
    r.busyUntil = r.in.now + 2000;
    r.For(1800, 20.0f);
    r.Once(600.0f);
    Check("busy: no dash while the strike is on", r.dashes == 1 && r.lastLeft >= kSettleDefaultMs);
    r.For(300, 20.0f);  // over at 2.0 s
    r.For(700, 20.0f);
    r.Once(600.0f);
    Check("busy: the settle counts from its end", r.dashes == 1);
    r.For(400, 20.0f);
    r.Once(600.0f);
    Check("busy: then the slice", r.dashes == 2);
}

void TestWords() {
    Check("words: settle 1 s by default", Parse(true, "").settleMs == kSettleDefaultMs);
    Check("words: settle 1.5", Parse(true, "settle 1.5").settleMs == 1500);
    Check("words: settle 0", Parse(true, "settle 0").settleMs == 0);
    Check("words: settle 9 out of range", Parse(true, "settle 9").settleMs == kSettleDefaultMs);
    Run r("settle 0");
    r.Once(500.0f);
    r.For(420, 20.0f);
    r.Once(500.0f);
    Check("words: settle 0 re-arms as soon as it is over (still a new slice)", r.dashes == 2);
    Run t("timer");
    t.Once(500.0f);
    t.For(200, 20.0f);
    t.Once(500.0f);
    Check("words: timer: no chain, nothing refused", t.dashes == 1 && t.refused == 0);
}

const uintptr_t kWho[6] = {0x10, 0x20, 0x30, 0x40, 0x50, 0x60};

void TestGaze() {
    const float deg = 0.017453293f;
    // Looking east (0): one 10 deg off at 6 m, another 30 deg off at 3 m (nearer, outside 25).
    const Foe foes[] = {{600.0f * std::cos(10 * deg), 600.0f * std::sin(10 * deg)},
                        {300.0f * std::cos(30 * deg), 300.0f * std::sin(30 * deg)}};
    DashPlan p = PlanDash(foes, kWho, 2, StruckList(), true, 0.0f, kReachDefault,
                          kReachFirstDefault, false);
    Check("gaze: the one looked at, not the nearest", p.pick == 0 && p.byGaze &&
                                                         std::fabs(p.gazeOff - 10.0f) < 0.5f);
    // Two in the cone: the nearer to the gaze line wins, not the nearer to Jin.
    const Foe two[] = {{200.0f * std::cos(20 * deg), 200.0f * std::sin(20 * deg)},
                       {700.0f * std::cos(3 * deg), 700.0f * std::sin(3 * deg)}};
    p = PlanDash(two, kWho, 2, StruckList(), true, 0.0f, kReachDefault, kReachFirstDefault, false);
    Check("gaze: nearest to the gaze line", p.pick == 1 && p.byGaze);
    // No one in the cone: the nearest in front (45 deg).
    const Foe aside[] = {{400.0f * std::cos(40 * deg), 400.0f * std::sin(40 * deg)}};
    p = PlanDash(aside, kWho, 1, StruckList(), true, 0.0f, kReachDefault, kReachFirstDefault, false);
    Check("gaze: fallback nearest in front", p.pick == 0 && !p.byGaze);
    // In the cone but past reach (8 m): not by gaze.
    const Foe far[] = {{1200.0f, 0.0f}};
    p = PlanDash(far, kWho, 1, StruckList(), true, 0.0f, kReachDefault, kReachFirstDefault, false);
    Check("gaze: not past reach", p.pick < 0);
    // The struck are left out.
    StruckList struck;
    struck.Add(kWho[0]);
    p = PlanDash(foes, kWho, 2, struck, true, 0.0f, kReachDefault, kReachFirstDefault, false);
    Check("gaze: the struck left out: fallback", p.pick == 1 && !p.byGaze);
    // The first dash is not by gaze (the entry, reach first).
    p = PlanDash(foes, kWho, 2, StruckList(), true, 0.0f, kReachDefault, kReachFirstDefault, true);
    Check("gaze: the first entry is the nearest in front", p.pick == 1 && !p.byGaze);
    // No gaze known: the nearest.
    p = PlanDash(foes, kWho, 2, StruckList(), false, 0.0f, kReachDefault, kReachFirstDefault, false);
    Check("gaze: none known: the nearest", p.pick == 1 && !p.byGaze);
}

}  // namespace

int main() {
    TestOwnersCase();
    TestFirstEntry();
    TestSettle();
    TestFollowThrough();
    TestBusy();
    TestWords();
    TestGaze();
    std::printf("mushin_chain_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
