// Offline checks for sneaking (src/game/Sneak.h): the game's crouch read from his hips, sneak.txt
// and the noticing. The crouch's decision is tests/crouch_selftest.cpp.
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


// 2026-12-11 (12:27:05-12:27:13): at a run his hips are 82 to 85, in the crouch-walk about 82.
void TestSpeed() {
    Check("hips: a run is standing even at 73 (a sprint's dip)",
          ReadHips(73.0f, 450.0f) == HipsSay::High);
    Check("hips: a run at 83 is standing", ReadHips(83.0f, 400.0f) == HipsSay::High);
    // 2026-12-14: a standing walk with the katana out sits at 76 to 84 too: no crouch-walk band.
    Check("hips: a walk at 82 is between (no crouch-walk band)",
          ReadHips(82.0f, 200.0f) == HipsSay::Between);
    Check("hips: still at 78 (the katana's stance) is between", ReadHips(78.0f, 0.0f) == HipsSay::Between);
    Check("hips: speed not known: the hips alone", ReadHips(83.0f, NAN) == HipsSay::Between &&
                                                     ReadHips(70.0f, -1.0f) == HipsSay::Low &&
                                                     ReadHips(95.0f, NAN) == HipsSay::High);
    Check("hips: a standing walk at 95", ReadHips(95.0f, 200.0f) == HipsSay::High);

    // 2026-12-14, 14:19:13 to 14:21:11: a standing walk with the katana out, hips 76 to 84 at 57
    // to 262 cm/s, read "crouch ON" and "off" every second. Now no crouch.
    CrouchSense s;
    for (int i = 0; i < 30; ++i) s.Update(95.0f, true, kDt, 230.0f);
    bool c = false, any = false;
    for (int i = 0; i < 600; ++i) {
        c = s.Update(76.0f + static_cast<float>(i % 9), true, kDt, 57.0f + static_cast<float>(i % 200));
        any = any || c;
    }
    Check("speed: the katana's walk at 76 to 84 is no crouch", !any);
    // A crouch read still (70) and then a crouch-walk at 82: kept, not firm (between).
    for (int i = 0; i < 40; ++i) c = s.Update(70.0f, true, kDt, 0.0f);
    for (int i = 0; i < 40; ++i) c = s.Update(82.0f, true, kDt, 200.0f);
    Check("speed: a crouch-walk at 82 keeps the crouch, not firm", c && !s.firm());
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
}


int main() {
    TestSpeed();
    TestNoticeScale();
    TestBodyRatio();
    TestSense();
    TestSettings();
    TestNotice();
    std::printf("sneak: self-test %s checks=%d failures=%d\n", g_failures ? "FAILED" : "PASSED",
                g_checks, g_failures);
    return g_failures ? 1 : 0;
}
