// Offline checks for sneaking (src/game/Sneak.h): the game's crouch read from his hips, sneak.txt
// and the noticing. The crouch's decision is tests/crouch_selftest.cpp.
//
//   build\bin\sneak_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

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


// Sneaking in VR (2026-12-16): posture, gait, cover, the tell and the assassination from cover.
void TestRebuild() {
    const Settings d = Parse("");
    Check("rebuild: defaults", d.noticeCreep == 0.4f && d.noticeSprint == 1.0f &&
                                   d.noticeDuck == 0.7f && d.duckShare == 0.4f &&
                                   d.noticeCover == 0.5f && d.tell && d.tellAt == 0.25f &&
                                   d.coverAssassinate && d.behindReach == 10.0f);
    Check("gait: bands", GaitOf(0.0f) == Gait::Creep && GaitOf(149.0f) == Gait::Creep &&
                             GaitOf(150.0f) == Gait::Walk && GaitOf(329.0f) == Gait::Walk &&
                             GaitOf(330.0f) == Gait::Run && GaitOf(499.0f) == Gait::Run &&
                             GaitOf(500.0f) == Gait::Sprint && GaitOf(NAN) == Gait::Unknown &&
                             GaitOf(-1.0f) == Gait::Unknown);
    const auto scale = [&](bool crouched, float speed, bool cover = false, float duck = NAN) {
        Posture p;
        p.crouched = crouched;
        p.speed = speed;
        p.cover = cover;
        p.duck = duck;
        return NoticeScaleFor(d, p).scale;
    };
    const auto near = [](float a, float b) { return std::fabs(a - b) < 1e-5f; };
    // Standing: a creep is quiet, a walk the standing rate, a run and a sprint loud.
    Check("scale: standing creep 0.4", near(scale(false, 100.0f), 0.4f));
    Check("scale: standing walk 0.5", near(scale(false, 250.0f), 0.5f));
    Check("scale: standing run 0.8", near(scale(false, 425.0f), 0.8f));
    Check("scale: standing sprint 1 (the game's)", near(scale(false, 600.0f), 1.0f));
    Check("scale: speed not known is the standing walk", near(scale(false, NAN), 0.5f));
    // Crouched: a creep or a walk is the crouch's, a crouch-run as standing, a sprint loud.
    Check("scale: crouched still 0.3", near(scale(true, 0.0f), 0.3f));
    Check("scale: crouched walk 0.3", near(scale(true, 250.0f), 0.3f));
    Check("scale: crouch-run 0.5", near(scale(true, 380.0f), 0.5f));
    Check("scale: crouched sprint 1", near(scale(true, 600.0f), 1.0f));
    // The player's head low: only with the game's crouch, from duck_share.
    Check("duck: crouched and 45% down: x0.7", near(scale(true, 0.0f, false, 0.45f), 0.21f));
    Check("duck: crouched and 30% down: nothing more", near(scale(true, 0.0f, false, 0.3f), 0.3f));
    Check("duck: standing in the game: nothing more", near(scale(false, 100.0f, false, 0.6f), 0.4f));
    // Cover: the game's hidden stance, x0.5 on whatever else.
    Check("cover: x0.5 standing creep", near(scale(false, 100.0f, true), 0.2f));
    Check("cover: crouched and ducked in it", near(scale(true, 0.0f, true, 0.5f), 0.105f));
    // The product's floor.
    const Settings low = Parse("notice 0.1\nnotice_duck 0.1\nnotice_cover 0.1");
    Posture p;
    p.crouched = true;
    p.speed = 0.0f;
    p.cover = true;
    p.duck = 0.8f;
    Check("scale: never under 0.05", NoticeScaleFor(low, p).scale == kLeastScale);
    const Settings one = Parse("notice 1\nnotice_stand 1\nnotice_run 1\nnotice_creep 1\nnotice_sprint 1\n"
                               "notice_duck 1\nnotice_cover 1");
    Check("scale: all 1 is the game's own", NoticeScaleFor(one, p).scale == 1.0f);
    const Settings w = Parse("notice_creep 0\nnotice_sprint 7\nduck_share 2\ntell_at 0\nbehind_reach 99\ntell 0\ncover_assassinate 0");
    Check("rebuild: clamped", w.noticeCreep == 0.1f && w.noticeSprint == 1.0f && w.duckShare == 0.8f &&
                                  w.tellAt == 0.05f && w.behindReach == 30.0f && !w.tell &&
                                  !w.coverAssassinate);
    // The game's stance, as its stealthy check reads it (+0x8ED760).
    Check("stance: the set keys", GameStance(0x10AC0Cull, 1, 2) == 3 && GameStance(0xF50C99EF28ull, 1, 3) == 2 &&
                                      GameStance(kHiddenSetKey, 1, 3) == 1 && GameStance(0x75E153Bull, 1, 3) == 0 &&
                                      GameStance(0x11ED39ull, 1, 3) == 4);
    Check("stance: an unknown key reads the field in mode 1", GameStance(0x1234ull, 1, 1) == 1);
    Check("stance: an unknown key in another mode is standing", GameStance(0x1234ull, 21, 1) == 3);
    Check("hidden: stance 1 only", HiddenStance(1) && !HiddenStance(2) && !HiddenStance(3) && !HiddenStance(-1));
    // 2026-12-16: the crouch in tall grass (the set A748B53156AB6F34, stance 2) is cover; the
    // game's own stealthy check reads its stance from the field (2), as before.
    Check("grass: the game's stance in it is the crouch's (the field in mode 1)",
          GameStance(kGrassCrouchKey, 1, 2) == 2);
    Check("grass: cover in tall grass", InCover(GameStance(kGrassCrouchKey, 1, 2), kGrassCrouchKey));
    Check("grass: cover in the hidden stance", InCover(1, kHiddenSetKey));
    Check("grass: no cover in the plain crouch or standing",
          !InCover(2, 0xF50C99EF28ull) && !InCover(3, 0x10AC0Cull) && !InCover(-1, 0));
    Check("grass: the crouch's other set is no cover (not known what it is)",
          !InCover(2, kCrouchOtherKey));
    Check("grass: named", std::strcmp(CoverName(2, kGrassCrouchKey), "the game's crouch in tall grass") == 0 &&
                              std::strcmp(CoverName(1, kHiddenSetKey), "the game's hidden stance") == 0);
    // The tell.
    Check("tell: the first", TellNow(true, false, 5000, 0));
    Check("tell: not in a fight", !TellNow(true, true, 5000, 0));
    Check("tell: tell 0", !TellNow(false, false, 5000, 0));
    Check("tell: not within the gap", !TellNow(true, false, 5000 + kTellGapMs - 1, 5000));
    Check("tell: after the gap", TellNow(true, false, 5000 + kTellGapMs, 5000));
    Check("tell: a clock behind", TellNow(true, false, 100, 5000));
    // The assassination from cover.
    Check("armed: the player's own crouch, as before", AssassinArmedBy(true, false, false, false));
    Check("armed: the game's crouch with cover_assassinate", AssassinArmedBy(false, true, false, true));
    Check("armed: the hidden stance with cover_assassinate", AssassinArmedBy(false, false, true, true));
    Check("armed: not without it", !AssassinArmedBy(false, true, true, false));
    Check("armed: standing, nothing", !AssassinArmedBy(false, false, false, true));
    Check("behind: straight behind", BehindExtra(0.0f, 10.0f) == 10.0f);
    Check("behind: at the cone", BehindExtra(kBehindCone, 10.0f) == 10.0f);
    Check("behind: from the side, none", BehindExtra(kBehindCone + 1.0f, 10.0f) == 0.0f);
    Check("behind: not known, none", BehindExtra(NAN, 10.0f) == 0.0f);
    Check("behind: clamped", BehindExtra(10.0f, 99.0f) == 30.0f && BehindExtra(10.0f, -5.0f) == 0.0f);
}

// The skill tree's words (SkillTree.h: Kagebashiri, Mimi, Kasumi).
void TestSkills() {
    const Settings d = Parse("");
    Check("skills: the defaults are the numbers before the tree",
          d.creepSpeed == kCreepSpeed && d.crouchRun == 1.0f && TellGapMs(d) == kTellGapMs && d.graceS == 0.0f);
    const Settings s = Parse("creep_speed 200\ncrouch_run 0.8\ntell_gap 2\ngrace 1.0\ngrace_scale 0.5\n");
    Check("skills: creep_speed", GaitOf(180.0f, s.creepSpeed) == Gait::Creep && GaitOf(180.0f) == Gait::Walk &&
                                     GaitOf(200.0f, s.creepSpeed) == Gait::Walk);
    Posture p;
    p.crouched = true;
    p.speed = 380.0f;
    Check("skills: crouch_run", std::fabs(NoticeScaleFor(s, p).scale - 0.4f) < 1e-5f &&
                                    std::fabs(NoticeScaleFor(d, p).scale - 0.5f) < 1e-5f);
    Check("skills: tell_gap",
          TellNow(true, false, 7000, 5000, TellGapMs(s)) && !TellNow(true, false, 6999, 5000, TellGapMs(s)));
    const Settings w = Parse("creep_speed 900\ncrouch_run 0\ntell_gap 0\ngrace 60\ngrace_scale 0\n");
    Check("skills: clamped", w.creepSpeed == 250.0f && w.crouchRun == 0.5f && w.tellGapS == 1.0f &&
                                 w.graceS == 3.0f && w.graceScale == 0.1f);
    // The grace: an onlooker's first second at half, then none until he has been quiet a while.
    GraceBook book;
    Check("grace: from his first moment", GraceScale(1000, book.FirstSeen(7, 1000), 1.0f, 0.5f) == 0.5f &&
                                              GraceScale(1900, book.FirstSeen(7, 1900), 1.0f, 0.5f) == 0.5f);
    Check("grace: then over", GraceScale(2000, book.FirstSeen(7, 2000), 1.0f, 0.5f) == 1.0f);
    Check("grace: each his own", GraceScale(2000, book.FirstSeen(8, 2000), 1.0f, 0.5f) == 0.5f);
    const uint64_t quiet = 2001 + 2 * kGraceForgetMs;
    Check("grace: again after a quiet",
          book.FirstSeen(7, 2000 + kGraceForgetMs) == 1000 && book.FirstSeen(7, quiet) == quiet);
    Check("grace: none without the skill", GraceScale(1000, 1000, d.graceS, d.graceScale) == 1.0f);
    // More onlookers than slots: the one longest quiet makes room, the last ones keep theirs.
    const uintptr_t last = 100 + 2 * kGraceSlots - 1;
    for (uintptr_t who = 100; who <= last; ++who) book.FirstSeen(who, 20000 + who);
    Check("grace: a full book keeps the latest", book.FirstSeen(last, 20300) == 20000 + last);
}

int main() {
    TestRebuild();
    TestSkills();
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
