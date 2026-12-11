// Offline checks for sneaking (src/game/Sneak.h): the game's crouch read from his hips, the crouch
// keeper, sneak.txt.
//
//   build\bin\sneak_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/Sneak.h"

using namespace tsv::sneak;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, float value = 0.0f) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s value=%.5f\n", name, value);
    }
}

constexpr float kDt = 1.0f / 60.0f;

bool Run(CrouchSense& s, float hips, float seconds, bool onFoot = true) {
    bool out = s.crouched();
    for (float t = 0.0f; t < seconds; t += kDt) out = s.Update(hips, onFoot, kDt);
    return out;
}

void TestSense() {
    CrouchSense s;
    Check("sense: standing at 95", !Run(s, 95.0f, 0.5f) && s.known());
    Check("sense: the crouch at 70", Run(s, 70.0f, 0.5f));
    // Bout 174: hips 69 to 71 in the crouch, read as starting and ending many times a second.
    bool steady = true;
    for (int i = 0; i < 600; ++i) {
        steady = steady && s.Update(69.0f + static_cast<float>(i % 3), true, kDt);
    }
    Check("sense: bout 174, hips 69 to 71 stay one crouch", steady);
    Check("sense: a moment at 90 is not standing", Run(s, 90.0f, 0.1f));
    Check("sense: standing once it lasts", !Run(s, 92.0f, 0.3f));
    Check("sense: 83 (between) keeps standing", !Run(s, 83.0f, 1.0f));
    Run(s, 70.0f, 0.5f);
    Check("sense: 83 keeps the crouch too", Run(s, 83.0f, 1.0f));
    Check("sense: a roll (30) keeps the crouch", Run(s, 30.0f, 1.0f));
    Check("sense: NAN keeps it", s.Update(NAN, true, kDt));
    Check("sense: off his feet is no crouch", !s.Update(70.0f, false, kDt));
    CrouchSense fresh;
    Check("sense: not known until a clear height", !Run(fresh, 83.0f, 1.0f) && !fresh.known());

    // Bout 237: the drawn katana's stance (hips 76 to 80, no B) and the B's quick dip
    // (75 -> 68 -> 83 in 0.25 to 0.4 s) are not the crouch.
    CrouchSense k;
    Run(k, 96.0f, 0.5f);
    bool stance = false;
    for (int i = 0; i < 300; ++i) stance = stance || k.Update(76.0f + static_cast<float>(i % 5), true, kDt);
    Check("sense: bout 237, the katana's stance at 76 to 80 is no crouch", !stance);
    CrouchSense dip;
    Run(dip, 96.0f, 0.5f);
    bool dipped = Run(dip, 75.0f, 0.05f);
    dipped = Run(dip, 68.0f, 0.25f) || dipped;
    dipped = Run(dip, 83.0f, 0.6f) || dipped;
    Check("sense: bout 237, the B's 0.3 s dip is no crouch", !dipped);
    CrouchSense real;
    Run(real, 96.0f, 0.5f);
    Check("sense: a crouch is not read before kSettleIn", !Run(real, 70.0f, kSettleIn - 0.05f));
    Check("sense: the crouch read once it lasts", Run(real, 70.0f, 0.2f));
    Check("firm: crouched at 70", real.firm());
    Run(real, 83.0f, 1.0f);
    Check("firm: crouched, then 83 (between) is not firm", real.crouched() && !real.firm());
    Run(real, 95.0f, 0.3f);
    Check("firm: standing at 95", !real.crouched() && real.firm());
    Run(real, 83.0f, 0.3f);
    Check("firm: standing, 83 is not firm", !real.crouched() && !real.firm());
    CrouchSense none;
    Check("firm: nothing read is not firm", !none.firm());
}

void TestSettings() {
    const Settings d = Parse("");
    Check("settings: on by default", d.keep && d.body && d.bodyDrop == 25.0f && d.notice == 0.3f &&
                                         d.noticeStand == 0.5f && d.noticeRun == 0.8f &&
                                         d.bodyRatio == 0.8f);
    const Settings s = Parse("keep 0\nbody=0\nbody_drop: 40\nnotice 0.3 # less noticing");
    Check("settings: read", !s.keep && !s.body && s.bodyDrop == 40.0f &&
                                std::fabs(s.notice - 0.3f) < 1e-6f);
    const Settings w = Parse("body_drop 500\nnotice 0");
    Check("settings: clamped", w.bodyDrop == 80.0f && w.notice == 0.1f);
}

// One step of the keeper; `since` is the time since the last button (s), `sinceB` since the
// last B (the crouch toggle).
Why Step(Keeper& k, const Settings& s, bool crouched, float drop, float since = 9.0f,
         bool fight = false, bool known = true, float sinceB = 1e9f) {
    Input in;
    in.known = known;
    in.crouched = crouched;
    in.drop = drop;
    in.fight = fight;
    in.sinceButton = since;
    in.sinceCrouchButton = sinceB;
    in.dt = kDt;
    return k.Update(s, in);
}

// The player presses B and the crouch is read 0.3 s later; then it holds for `seconds`.
void PressBAndCrouch(Keeper& k, const Settings& s, float seconds) {
    Step(k, s, true, 0.0f, 0.3f, false, true, 0.3f);
    for (float t = 0.0f; t < seconds; t += kDt) Step(k, s, true, 0.0f, 0.3f + t, false, true, 0.3f + t);
}

Why RunKeeper(Keeper& k, const Settings& s, float seconds, bool crouched, float drop,
              float since = 9.0f, bool fight = false, int* presses = nullptr) {
    Why last = Why::None;
    for (float t = 0.0f; t < seconds; t += kDt) {
        const Why w = Step(k, s, crouched, drop, since, fight);
        if (w != Why::None) {
            last = w;
            if (presses) ++*presses;
        }
    }
    return last;
}

void TestBody() {
    const Settings s;
    Keeper k;
    Check("body: standing, nothing", RunKeeper(k, s, 1.0f, false, 0.0f) == Why::None);
    Check("body: a quick duck is nothing", RunKeeper(k, s, 0.2f, false, 40.0f) == Why::None);
    RunKeeper(k, s, 0.5f, false, 0.0f);
    Check("body: down for real crouches him", RunKeeper(k, s, 0.4f, false, 40.0f) == Why::Body);
    Check("body: and then nothing more", RunKeeper(k, s, 2.0f, true, 40.0f) == Why::None);
    Check("body: up again stands him", RunKeeper(k, s, 1.5f, true, 0.0f) == Why::BodyUp);
    Check("body: then nothing", RunKeeper(k, s, 2.0f, false, 0.0f) == Why::None);

    // A crouch of the button's is not stood up by the player standing.
    Keeper own;
    RunKeeper(own, s, 1.0f, true, 0.0f);
    RunKeeper(own, s, 1.0f, true, 40.0f);
    Check("body: the button's crouch is the player's", RunKeeper(own, s, 2.0f, true, 0.0f) == Why::None);

    // The player stands Jin up with B while down: their choice holds until they stand.
    Keeper veto;
    RunKeeper(veto, s, 0.5f, false, 40.0f);  // Body
    RunKeeper(veto, s, 1.5f, true, 40.0f);
    Step(veto, s, false, 40.0f, 0.05f);  // B, and he stands
    Check("body: the player's B wins while they stay down",
          RunKeeper(veto, s, 3.0f, false, 40.0f) == Why::None);
    RunKeeper(veto, s, 1.0f, false, 0.0f);
    Check("body: down again crouches him again", RunKeeper(veto, s, 1.5f, false, 40.0f) == Why::Body);

    Settings off;
    off.body = false;
    Keeper none;
    Check("body: body = 0 does nothing", RunKeeper(none, off, 2.0f, false, 40.0f) == Why::None);
}

void TestRestore() {
    const Settings s;
    Keeper k;
    PressBAndCrouch(k, s, 2.0f);
    Check("restore: B's crouch began with B", k.byButton());
    Check("restore: a crouch that ends with no button is put back",
          RunKeeper(k, s, 0.5f, false, 0.0f) == Why::Restore);
    Check("restore: once", RunKeeper(k, s, 2.0f, false, 0.0f) == Why::None);

    Keeper b;
    PressBAndCrouch(b, s, 2.0f);
    Step(b, s, false, 0.0f, 0.1f);  // a button stood him up
    Check("restore: not after a button", RunKeeper(b, s, 3.0f, false, 0.0f, 9.0f) == Why::None);

    // Bout 218: a crouch read with no B before it is his pose, not the toggle.
    Keeper noB;
    RunKeeper(noB, s, 2.0f, true, 0.0f);
    Check("restore: a crouch no B began is not put back",
          !noB.byButton() && RunKeeper(noB, s, 2.0f, false, 0.0f) == Why::None);
    Keeper lateB;
    Step(lateB, s, true, 0.0f, 2.5f, false, true, 2.5f);  // the last B 2.5 s before
    RunKeeper(lateB, s, 2.0f, true, 0.0f);
    Check("restore: nor one read 2.5 s after a B (bout 218, after he died)",
          RunKeeper(lateB, s, 2.0f, false, 0.0f) == Why::None);

    Keeper fight;
    PressBAndCrouch(fight, s, 2.0f);
    Check("restore: never in a fight (B is the dodge)",
          RunKeeper(fight, s, 2.0f, false, 0.0f, 9.0f, true) == Why::None);
    Check("restore: nor after it", RunKeeper(fight, s, 2.0f, false, 0.0f) == Why::None);
    Check("body: never in a fight", RunKeeper(fight, s, 2.0f, false, 40.0f, 9.0f, true) == Why::None);

    Keeper scene;
    PressBAndCrouch(scene, s, 2.0f);
    for (int i = 0; i < 60; ++i) Step(scene, s, false, 0.0f, 9.0f, false, false);  // a scene
    Check("restore: not after a scene stood him up", RunKeeper(scene, s, 2.0f, false, 0.0f) == Why::None);

    Settings off;
    off.keep = false;
    Keeper none;
    PressBAndCrouch(none, off, 2.0f);
    Check("restore: keep = 0 does nothing", RunKeeper(none, off, 2.0f, false, 0.0f) == Why::None);
}

// The crouch sense and the keeper together, as KeepCrouch runs them, on his hips over his root.
struct Run218 {
    CrouchSense sense;
    Keeper keeper;
    Settings settings;
    float sinceButton = 9.0f;  // L3, B, ...
    float sinceB = 1e9f;
    float drop = 0.0f;  // cm the player's head is down
    int presses = 0;
    bool sawCrouch = false;

    void Hips(float hips, float seconds) {
        for (float t = 0.0f; t < seconds; t += kDt) {
            const bool crouched = sense.Update(hips, true, kDt);
            sawCrouch = sawCrouch || crouched;
            Input in;
            in.known = sense.known();
            in.crouched = crouched;
            in.firm = sense.firm();
            in.drop = drop;
            in.sinceButton = sinceButton;
            in.sinceCrouchButton = sinceB;
            in.dt = kDt;
            if (keeper.Update(settings, in) != Why::None) {
                ++presses;
                sinceButton = 0.0f;  // the keeper's B reaches the pad
                sinceB = 0.0f;
            }
            sinceButton += kDt;
            sinceB += kDt;
        }
    }
};

// Bout 218, 2026-12-06: "I was trying to walk and it looked like Jin started dodging or crouching
// and sliding." The log's own numbers, 20:27:17 to 20:27:29.
void TestBout218() {
    Run218 r;
    r.Hips(96.0f, 1.0f);  // standing
    // Walking with the katana drawn: his hips at 81 to 83 (the anchor's 82 line flipped 110
    // times); between the sense's two lines, so no crouch.
    for (int i = 0; i < 300; ++i) r.Hips(81.0f + static_cast<float>(i % 3), kDt);
    Check("bout 218: the katana walk at 81 to 83 is no crouch", !r.sawCrouch && r.presses == 0);
    // L3 (the sprint) at 20:27:26.2: his hips dip to 79 then 73 for 1.95 s at 581 cm/s, then
    // rise to 87 to 96 (28.3), 2.1 s after the click.
    r.sinceButton = 0.0f;
    r.Hips(79.0f, 0.2f);
    r.Hips(73.0f, 1.75f);
    Check("bout 218: the sprint's dip reads as a crouch (the misread)", r.sense.crouched());
    r.Hips(87.0f, 0.3f);
    r.Hips(96.0f, 1.5f);
    // Before: "his crouch ended with no button: put back" at 28.585, and a crouch at a run.
    Check("bout 218: no B when the sprint's dip ends", r.presses == 0,
          static_cast<float>(r.presses));
    // A landing (20:27:59.6, hips 57 for 0.37 s) with no B either.
    r.Hips(57.0f, 0.37f);
    r.Hips(96.0f, 1.5f);
    Check("bout 218: no B after a landing", r.presses == 0, static_cast<float>(r.presses));
    // The game's crouch of the player's B (read 0.15 s later, hips 66 to 70), stood up by
    // nothing the player pressed: still put back.
    r.sinceButton = 0.0f;
    r.sinceB = 0.0f;
    r.Hips(96.0f, 0.15f);
    r.Hips(68.0f, 5.0f);
    r.Hips(95.0f, 1.0f);
    Check("bout 218: a crouch of B's that ends with no button is still put back",
          r.presses == 1, static_cast<float>(r.presses));
}

// Bout 237, 2026-12-08, 16:34:11-13: the player crouches, the keeper's B dips Jin (75 -> 68 ->
// 83 in 0.4 s) and he walks on at 83 to 85; the player stands up 1 s later. Before: the dip read
// as the crouch, 85 kept it, and the keeper's "stand up" B (12.49) dipped him once more.
void TestBout237() {
    Run218 r;
    r.Hips(98.0f, 1.0f);
    r.drop = 28.0f;
    r.Hips(98.0f, 0.4f);
    Check("bout 237: the player's crouch presses B", r.presses == 1, static_cast<float>(r.presses));
    r.Hips(75.0f, 0.05f);
    r.Hips(68.0f, 0.25f);
    r.Hips(83.0f, 0.4f);
    r.drop = 0.0f;
    r.Hips(84.0f, 2.0f);
    Check("bout 237: the dip is no crouch", !r.sawCrouch);
    Check("bout 237: no stand-up B for a dip", r.presses == 1, static_cast<float>(r.presses));

    // A real crouch the keeper began, then his hips between the lines (a run, the stance): the
    // player stands, but the reading is not plain, so no toggle; once it is, the B.
    Run218 g;
    g.Hips(98.0f, 1.0f);
    g.drop = 30.0f;
    g.Hips(98.0f, 0.4f);
    g.Hips(70.0f, 1.5f);
    Check("bout 237: a real crouch is read", g.sense.crouched() && g.presses == 1);
    g.drop = 0.0f;
    g.Hips(83.0f, 2.0f);
    Check("bout 237: not firm, no stand-up B", g.presses == 1, static_cast<float>(g.presses));
    g.Hips(70.0f, 0.5f);
    Check("bout 237: firm and the player up: the stand-up B", g.presses == 2,
          static_cast<float>(g.presses));

    // The stand-up waits kBodyUpHold (a momentary head reading is not standing up).
    Run218 h;
    h.Hips(98.0f, 1.0f);
    h.drop = 30.0f;
    h.Hips(98.0f, 0.4f);
    h.Hips(70.0f, 1.5f);
    h.drop = 0.0f;
    h.Hips(70.0f, kBodyUpHold - 0.1f);
    h.drop = 30.0f;
    h.Hips(70.0f, 1.0f);
    Check("bout 237: a head up for under kBodyUpHold stands nothing", h.presses == 1,
          static_cast<float>(h.presses));
}

void TestGiveUp() {
    const Settings s;
    Keeper k;
    int presses = 0;
    // The player stays down; B never takes (an area where he cannot crouch).
    RunKeeper(k, s, 10.0f, false, 40.0f, 9.0f, false, &presses);
    Check("give up: after 3 presses", presses == kMostTries && k.gaveUp(), static_cast<float>(presses));
    RunKeeper(k, s, 2.5f, false, 0.0f);  // stands up for 2 s
    Check("give up: standing up starts again", !k.gaveUp());
    presses = 0;
    RunKeeper(k, s, 1.2f, false, 40.0f, 9.0f, false, &presses);
    Check("give up: one press a second at most", presses == 1, static_cast<float>(presses));
}

void TestNotice() {
    // +0x9560D0's rate for Jin, crouched: times notice.
    Check("notice: halves a crouched Jin's rate",
          std::fabs(NoticeRate(2.0f, 0.5f, true, true) - 1.0f) < 1e-6f,
          NoticeRate(2.0f, 0.5f, true, true));
    Check("notice: standing, the game's own", NoticeRate(2.0f, 0.5f, false, true) == 2.0f);
    Check("notice: another target (an ally, an animal), the game's own",
          NoticeRate(2.0f, 0.5f, true, false) == 2.0f);
    Check("notice: 1 changes nothing", NoticeRate(2.0f, 1.0f, true, true) == 2.0f);
    Check("notice: never under 0.1", std::fabs(NoticeRate(2.0f, 0.0f, true, true) - 0.2f) < 1e-6f,
          NoticeRate(2.0f, 0.0f, true, true));
    Check("notice: never over 1", NoticeRate(2.0f, 3.0f, true, true) == 2.0f);
    Check("notice: a bad notice is 1", NoticeRate(2.0f, std::nanf(""), true, true) == 2.0f);
    // Only a fill: no rate, a negative one or a bad one is left alone.
    Check("notice: 0 stays 0", NoticeRate(0.0f, 0.5f, true, true) == 0.0f);
    Check("notice: a drain is left alone", NoticeRate(-1.0f, 0.5f, true, true) == -1.0f);
    Check("notice: NaN is left alone", std::isnan(NoticeRate(std::nanf(""), 0.5f, true, true)));
    // The keeper's crouch, published each pose: older than 0.5 s it is not trusted.
    Check("fresh: just published", CrouchFresh(true, 1000, 1200));
    Check("fresh: 0.5 s old", CrouchFresh(true, 1000, 1500));
    Check("fresh: stale after 0.5 s", !CrouchFresh(true, 1000, 1501));
    Check("fresh: never published", !CrouchFresh(true, 0, 100));
    Check("fresh: standing", !CrouchFresh(false, 1000, 1100));
    Check("fresh: a clock behind", !CrouchFresh(true, 1000, 900));
    Check("settings: notice 0.3 by default", Parse("").notice == 0.3f);
}

}  // namespace

// Bout 230: a crouch tap at a run (436-464 cm/s) was a quick dip and he ran on.
void TestRunCrouch() {
    {
        RunCrouch r;
        Check("run crouch: a walk presses at once", r.Tap(true, 200.0f, 0) == RunCrouchEvent::PressNow);
        RunCrouch off;
        Check("run crouch: off presses at once", off.Tap(false, 450.0f, 0) == RunCrouchEvent::PressNow);
        RunCrouch up;
        Check("run crouch: standing up at a run presses at once",
              up.Tap(true, 450.0f, 1) == RunCrouchEvent::PressNow);
        RunCrouch unknown;
        Check("run crouch: speed not known presses at once",
              unknown.Tap(true, -1.0f, 0) == RunCrouchEvent::PressNow);
    }
    {
        // Bout 230's run: the stick let go until he slows, then the press; then held.
        RunCrouch r;
        Check("run crouch: at 450 the stick lets go", r.Tap(true, 450.0f, 0) == RunCrouchEvent::Stopping);
        bool block = false;
        RunCrouchEvent e = r.Update(kDt, 450.0f, 0, &block);
        Check("run crouch: still fast: let go, no press", e == RunCrouchEvent::None && block);
        e = r.Update(kDt, 200.0f, 0, &block);
        Check("run crouch: 200 cm/s is not slow enough (2026-12-11)", e == RunCrouchEvent::None && block);
        e = r.Update(kDt, 120.0f, 0, &block);
        Check("run crouch: slow but under the least stop waits", e == RunCrouchEvent::None && block);
        float t = 3.0f * kDt;
        while (e == RunCrouchEvent::None && t < 1.0f) {
            e = r.Update(kDt, 120.0f, 0, &block);
            t += kDt;
        }
        Check("run crouch: pressed once slow and past the least stop",
              e == RunCrouchEvent::PressStopped && !block && t >= kStopLeast &&
                  t < kStopLeast + 0.05f, t);
        e = RunCrouchEvent::None;
        for (int i = 0; i < 200 && e == RunCrouchEvent::None; ++i) e = r.Update(kDt, 220.0f, 1, &block);
        Check("run crouch: the crouch-walk holds", e == RunCrouchEvent::Held && !block);
    }
    {
        // The run never slows (a slope, a load): the stop times out and presses anyway.
        RunCrouch r;
        r.Tap(true, 450.0f, 0);
        bool block = false;
        RunCrouchEvent e = RunCrouchEvent::None;
        float t = 0.0f;
        while (e == RunCrouchEvent::None && t < 2.0f) {
            e = r.Update(kDt, 450.0f, 0, &block);
            t += kDt;
        }
        Check("run crouch: the stop times out and presses", e == RunCrouchEvent::PressStopped &&
              t >= kStopMost - 0.001f && t < kStopMost + 0.05f, t);
        // The crouch starts, then the game stands him up at a run: one more try, a longer stop.
        r.Update(kDt, 300.0f, 1, &block);
        e = r.Update(kDt, 450.0f, 0, &block);
        Check("run crouch: a pop at a run tries again", e == RunCrouchEvent::Popped && block &&
              r.stopping() && r.retried());
        e = RunCrouchEvent::None;
        t = 0.0f;
        while (e == RunCrouchEvent::None && t < 2.0f) {
            e = r.Update(kDt, 450.0f, 0, &block);
            t += kDt;
        }
        Check("run crouch: the second stop is longer", e == RunCrouchEvent::PressStopped &&
              t >= 2.0f * kStopMost - 0.001f, t);
        r.Update(kDt, 300.0f, 1, &block);
        e = r.Update(kDt, 450.0f, 0, &block);
        Check("run crouch: a second pop is left as it is", e == RunCrouchEvent::PoppedAgain &&
              !block && !r.stopping() && !r.watching());
    }
    {
        RunCrouch r;
        r.Tap(true, 450.0f, 0);
        Check("run crouch: a second tap while it waits cancels",
              r.Tap(true, 450.0f, 0) == RunCrouchEvent::Cancelled && !r.stopping());
        bool block = true;
        Check("run crouch: cancelled lets the stick be",
              r.Update(kDt, 450.0f, 0, &block) == RunCrouchEvent::None && !block);
    }
    {
        RunCrouch r;
        r.Tap(true, 200.0f, 0);
        bool block = false;
        RunCrouchEvent e = RunCrouchEvent::None;
        for (int i = 0; i < 200 && e == RunCrouchEvent::None; ++i) e = r.Update(kDt, 0.0f, 0, &block);
        Check("run crouch: no crouch read is said", e == RunCrouchEvent::NotSeen);
        r.Tap(true, 100.0f, 0);
        r.Update(kDt, 100.0f, 1, &block);
        e = r.Update(kDt, 100.0f, 0, &block);
        Check("run crouch: an end at a walk is said, no retry", e == RunCrouchEvent::Ended && !block);
    }
    {
        // Bout 237 (16:34:24.5-27.6): standing still, the tap taken but no crouch, his hips at 98
        // the whole watch: one more press (the keeper's B), then said.
        RunCrouch r;
        Check("retry: a tap standing presses at once", r.Tap(true, 0.0f, 0) == RunCrouchEvent::PressNow);
        bool block = false;
        RunCrouchEvent e = RunCrouchEvent::None;
        for (int i = 0; i < 200 && e == RunCrouchEvent::None; ++i) e = r.Update(kDt, 0.0f, 0, &block, 98.0f);
        Check("retry: no crouch, hips standing: pressed once more", e == RunCrouchEvent::Retry &&
              r.watching() && r.again() && !block);
        e = RunCrouchEvent::None;
        for (int i = 0; i < 200 && e == RunCrouchEvent::None; ++i) e = r.Update(kDt, 0.0f, 0, &block, 98.0f);
        Check("retry: only once, then said", e == RunCrouchEvent::NotSeen && !r.watching());
        // The retry's crouch holds.
        RunCrouch h;
        h.Tap(true, 0.0f, 0);
        e = RunCrouchEvent::None;
        for (int i = 0; i < 200 && e == RunCrouchEvent::None; ++i) e = h.Update(kDt, 0.0f, 0, &block, 98.0f);
        e = RunCrouchEvent::None;
        for (int i = 0; i < 200 && e == RunCrouchEvent::None; ++i) e = h.Update(kDt, 0.0f, 1, &block, 70.0f);
        Check("retry: its crouch holds", e == RunCrouchEvent::Held);
        // Hips between the lines (a crouch the hips cannot read?): never a second toggle.
        RunCrouch g;
        g.Tap(true, 0.0f, 0);
        e = RunCrouchEvent::None;
        for (int i = 0; i < 200 && e == RunCrouchEvent::None; ++i) e = g.Update(kDt, 0.0f, -1, &block, 83.0f);
        Check("retry: hips between the lines: no second press", e == RunCrouchEvent::NotSeen);
        RunCrouch n;
        n.Tap(true, 0.0f, 0);
        e = RunCrouchEvent::None;
        for (int i = 0; i < 200 && e == RunCrouchEvent::None; ++i) e = n.Update(kDt, 0.0f, 0, &block);
        Check("retry: hips not known: no second press", e == RunCrouchEvent::NotSeen);
        RunCrouch m;
        m.Tap(true, 0.0f, 0);
        e = RunCrouchEvent::None;
        for (int i = 0; i < 200 && e == RunCrouchEvent::None; ++i)
            e = m.Update(kDt, 0.0f, 0, &block, i < 30 ? 98.0f : 78.0f);
        Check("retry: hips went down once: no second press", e == RunCrouchEvent::NotSeen);
        // A toggle off is never watched, so never pressed twice.
        RunCrouch o;
        Check("retry: off presses once", o.Tap(false, 0.0f, 1) == RunCrouchEvent::PressNow && !o.watching());
    }
    Check("settings: run_crouch on by default", Parse("").runCrouch);
    Check("settings: run_crouch 0", !Parse("run_crouch 0").runCrouch);
}

// 2026-12-11 (12:27:05-12:27:13): at a run his hips are 82 to 85, in the crouch-walk about 82.
void TestSpeed() {
    Check("hips: a run is standing even at 73 (a sprint's dip)",
          ReadHips(73.0f, 450.0f) == HipsSay::High);
    Check("hips: a run at 83 is standing", ReadHips(83.0f, 400.0f) == HipsSay::High);
    Check("hips: a walk at 82 is the crouch-walk", ReadHips(82.0f, 200.0f) == HipsSay::Low);
    Check("hips: still at 78 (the katana's stance) is between", ReadHips(78.0f, 0.0f) == HipsSay::Between);
    Check("hips: speed not known: the hips alone", ReadHips(83.0f, NAN) == HipsSay::Between &&
                                                     ReadHips(70.0f, -1.0f) == HipsSay::Low &&
                                                     ReadHips(95.0f, NAN) == HipsSay::High);
    Check("hips: a standing walk at 95", ReadHips(95.0f, 200.0f) == HipsSay::High);

    // The log's case: a crouch begun at a walk, hips 76 then 82 while he crouch-walks.
    CrouchSense s;
    for (int i = 0; i < 30; ++i) s.Update(95.0f, true, kDt, 230.0f);
    bool c = false;
    for (int i = 0; i < 6; ++i) c = s.Update(76.0f, true, kDt, 200.0f);
    for (int i = 0; i < 40; ++i) c = s.Update(82.0f, true, kDt, 200.0f);
    Check("speed: a crouch-walk at 82 is read crouched", c && s.firm());
    // He stands and runs on: hips 82 to 85 at 400.
    for (int i = 0; i < 20; ++i) c = s.Update(84.0f, true, kDt, 400.0f);
    Check("speed: a run at 84 reads standing, firm", !c && s.firm());
    // The game's quick dip at a run (hips 76 for 0.3 s at 330) is no crouch.
    bool dipped = false;
    for (int i = 0; i < 18; ++i) dipped = s.Update(76.0f, true, kDt, 340.0f) || dipped;
    Check("speed: the run's dip is no crouch", !dipped);
    // A sprint's dip to 73 for 2 s at 550 (bout 218) is no crouch.
    for (int i = 0; i < 120; ++i) dipped = s.Update(73.0f, true, kDt, 550.0f) || dipped;
    Check("speed: a sprint's long dip is no crouch", !dipped);
    // Still at 70: the crouch, as before.
    for (int i = 0; i < 40; ++i) c = s.Update(70.0f, true, kDt, 0.0f);
    Check("speed: still at 70 is the crouch", c && s.firm());
    for (int i = 0; i < 60; ++i) c = s.Update(78.0f, true, kDt, 0.0f);
    Check("speed: still between keeps it, not firm", c && !s.firm());
}

void TestNoticeScale() {
    const Settings d = Parse("");
    Check("scale: crouched 0.3", std::fabs(NoticeScale(d, true, 100.0f) - 0.3f) < 1e-6f);
    Check("scale: standing 0.5", std::fabs(NoticeScale(d, false, 100.0f) - 0.5f) < 1e-6f);
    Check("scale: running 0.8", std::fabs(NoticeScale(d, false, 400.0f) - 0.8f) < 1e-6f);
    Check("scale: speed not known is standing", std::fabs(NoticeScale(d, false, NAN) - 0.5f) < 1e-6f);
    const Settings g = Parse("notice 1\nnotice_stand 1\nnotice_run 1");
    Check("scale: all 1 is the game's own", NoticeScale(g, true, 0.0f) == 1.0f &&
                                                NoticeScale(g, false, 0.0f) == 1.0f &&
                                                NoticeScale(g, false, 500.0f) == 1.0f);
    const Settings w = Parse("notice_stand 0\nnotice_run 9");
    Check("scale: clamped", w.noticeStand == 0.1f && w.noticeRun == 1.0f);
    Settings bad;
    bad.noticeStand = NAN;
    Check("scale: a bad one is 1", NoticeScale(bad, false, 0.0f) == 1.0f);
    Check("cross: half", Crosses(0.45f, 0.1f, 0.5f) && !Crosses(0.5f, 0.1f, 0.5f));
    Check("cross: full", Crosses(0.95f, 0.06f, 1.0f) && !Crosses(0.9f, 0.05f, 1.0f));
    Check("cross: no fill, nothing", !Crosses(0.99f, 0.0f, 1.0f) && !Crosses(NAN, 0.5f, 1.0f));
}

void TestBodyRatio() {
    const Settings d = Parse("");
    Check("ratio: 160 cm eye at 0.8 is 32 cm", std::fabs(BodyDropFor(d, 160.0f) - 32.0f) < 1e-4f,
          BodyDropFor(d, 160.0f));
    Check("ratio: not known is body_drop", BodyDropFor(d, NAN) == 25.0f &&
                                              BodyDropFor(d, 50.0f) == 25.0f);
    const Settings z = Parse("body_ratio 0");
    Check("ratio: 0 is body_drop", BodyDropFor(z, 160.0f) == 25.0f);
    const Settings lo = Parse("body_ratio 0.2");
    Check("ratio: clamped to 0.5", lo.bodyRatio == 0.5f && BodyDropFor(lo, 170.0f) == 80.0f);
    StandingEye eye;
    Check("eye: not known at first", !eye.known() && std::isnan(eye.eye()));
    eye.Update(158.0f, 30.0f, kDt);
    Check("eye: not learnt while crouched", !eye.known());
    eye.Update(158.0f, 1.0f, kDt);
    Check("eye: learnt standing", eye.known() && eye.eye() == 158.0f);
    for (int i = 0; i < 60; ++i) eye.Update(120.0f, 30.0f, kDt);
    Check("eye: a crouch does not move it", eye.eye() == 158.0f);
    for (int i = 0; i < 600; ++i) eye.Update(165.0f, 0.0f, kDt);
    Check("eye: follows a new standing height", std::fabs(eye.eye() - 165.0f) < 1.0f, eye.eye());
    eye.Update(400.0f, 0.0f, kDt);
    Check("eye: a bad height is left out", std::fabs(eye.eye() - 165.0f) < 1.0f);
    // The keeper with the ratio's drop: 30 cm down is not yet crouched at 32.
    Keeper k;
    Settings s = d;
    s.bodyDrop = BodyDropFor(d, 160.0f);
    Input in;
    in.known = true;
    in.drop = 30.0f;
    in.dt = kDt;
    Why why = Why::None;
    for (int i = 0; i < 60 && why == Why::None; ++i) why = k.Update(s, in);
    Check("ratio: 30 cm down is not 32", why == Why::None);
    in.drop = 34.0f;
    for (int i = 0; i < 60 && why == Why::None; ++i) why = k.Update(s, in);
    Check("ratio: 34 cm down crouches him", why == Why::Body);
}

// 2026-12-11: the press after the stop was the run's dip, and he ran on: once more, longer.
void TestRunRetry() {
    RunCrouch r;
    Check("run retry: at 404 the stick lets go", r.Tap(true, 404.0f, 0) == RunCrouchEvent::Stopping);
    bool block = false;
    RunCrouchEvent e = RunCrouchEvent::None;
    for (int i = 0; i < 200 && e == RunCrouchEvent::None; ++i) e = r.Update(kDt, 120.0f, 0, &block, 94.0f);
    Check("run retry: pressed after the stop", e == RunCrouchEvent::PressStopped);
    e = RunCrouchEvent::None;
    for (int i = 0; i < 200 && e == RunCrouchEvent::None; ++i) e = r.Update(kDt, 420.0f, 0, &block, 83.0f);
    Check("run retry: never held, running again: once more with the longer stop",
          e == RunCrouchEvent::Popped && block && r.stopping() && r.retried());
    e = RunCrouchEvent::None;
    for (int i = 0; i < 200 && e == RunCrouchEvent::None; ++i) e = r.Update(kDt, 420.0f, 0, &block, 83.0f);
    Check("run retry: the second press", e == RunCrouchEvent::PressStopped);
    e = RunCrouchEvent::None;
    for (int i = 0; i < 200 && e == RunCrouchEvent::None; ++i) e = r.Update(kDt, 420.0f, 0, &block, 83.0f);
    Check("run retry: only once, then said", e == RunCrouchEvent::NotSeen && !r.watching());
    // Read not known all the watch (between the lines, slow): never a second press.
    RunCrouch q;
    q.Tap(true, 404.0f, 0);
    e = RunCrouchEvent::None;
    for (int i = 0; i < 200 && e == RunCrouchEvent::None; ++i) e = q.Update(kDt, 120.0f, 0, &block, 94.0f);
    e = RunCrouchEvent::None;
    for (int i = 0; i < 200 && e == RunCrouchEvent::None; ++i) e = q.Update(kDt, 420.0f, -1, &block, 83.0f);
    Check("run retry: not known is no second press", e == RunCrouchEvent::NotSeen);
}

int main() {
    TestSpeed();
    TestNoticeScale();
    TestBodyRatio();
    TestRunRetry();
    TestSense();
    TestSettings();
    TestBody();
    TestRestore();
    TestBout218();
    TestBout237();
    TestGiveUp();
    TestNotice();
    TestRunCrouch();
    std::printf("sneak: self-test %s checks=%d failures=%d\n", g_failures ? "FAILED" : "PASSED",
                g_checks, g_failures);
    return g_failures ? 1 : 0;
}
