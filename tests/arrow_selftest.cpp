// Offline checks for deflecting arrows with the blade (src/game/ArrowPath.h).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

#include "game/ArrowPath.h"

using namespace tsv::arrows;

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

bool Near(float a, float b, float within = 0.05f) { return std::fabs(a - b) < within; }

constexpr float kNan = std::numeric_limits<float>::quiet_NaN();

// Jin stands at the origin, z up; his chest is 130 cm up. An archer 20 m away along +x.
const float kChest[3] = {0.0f, 0.0f, kChestHeight};
const float kArcher[3] = {2000.0f, 0.0f, 150.0f};
const float kStill[3] = {0.0f, 0.0f, 0.0f};

void TestParse() {
    const Config off = Parse(false, nullptr, 0);
    Check("parse: no file, off", !off.on);
    const Config plain = Parse(true, nullptr, 0);
    Check("parse: an empty file is on with the defaults",
          plain.on && plain.radius == kRadius && plain.lead == kDeflectLead &&
              plain.perfectLead == kPerfectLead);
    const float numbers[3] = {25.0f, 0.3f, 0.12f};
    const Config set = Parse(true, numbers, 3);
    Check("parse: the three numbers",
          set.radius == 25.0f && Near(set.lead, 0.3f) && Near(set.perfectLead, 0.12f));
    const float wild[3] = {500.0f, -1.0f, 0.5f};
    const Config clamped = Parse(true, wild, 3);
    Check("parse: the radius stays within 10 to 80 cm", clamped.radius == 80.0f);
    Check("parse: a lead below 0 is 0", clamped.lead == 0.0f);
    Check("parse: the perfect lead is never longer than the lead", clamped.perfectLead == 0.0f);
    const float bad[2] = {kNan, kNan};
    const Config fallback = Parse(true, bad, 2);
    Check("parse: not a number keeps the default",
          fallback.radius == kRadius && fallback.lead == kDeflectLead);
    Check("parse: the swat bars default", plain.swat == kSwat && plain.perfect == kSwing);
    const float five[5] = {30.0f, 0.2f, 0.1f, 600.0f, 1200.0f};
    const Config bars = Parse(true, five, 5);
    Check("parse: the swat bars", bars.swat == 600.0f && bars.perfect == 1200.0f);
    const float upside[5] = {30.0f, 0.2f, 0.1f, 1800.0f, 1000.0f};
    Check("parse: perfect is never below the swat", Parse(true, upside, 5).perfect == 1800.0f);
    const float one[1] = {40.0f};
    Check("parse: only the radius", Parse(true, one, 1).radius == 40.0f &&
                                        Parse(true, one, 1).lead == kDeflectLead);
}

void TestSegments() {
    const float a0[3] = {0, 0, 0}, a1[3] = {100, 0, 0};
    const float b0[3] = {50, -50, 30}, b1[3] = {50, 50, 30};
    Check("segments: crossing 30 cm apart", Near(SegmentDistance(a0, a1, b0, b1), 30.0f));
    const float c0[3] = {0, 20, 0}, c1[3] = {100, 20, 0};
    Check("segments: side by side", Near(SegmentDistance(a0, a1, c0, c1), 20.0f));
    const float d0[3] = {150, 0, 0}, d1[3] = {200, 0, 0};
    Check("segments: one after the other", Near(SegmentDistance(a0, a1, d0, d1), 50.0f));
    const float p[3] = {50, 10, 0};
    Check("segments: a point beside one", Near(SegmentDistance(a0, a1, p, p), 10.0f));
    const float q[3] = {3, 4, 0};
    Check("segments: two points", Near(SegmentDistance(a0, a0, q, q), 5.0f));
    const float e0[3] = {120, -50, 0}, e1[3] = {120, 50, 0};
    Check("segments: past the end of one", Near(SegmentDistance(a0, a1, e0, e1), 20.0f));
    Check("segments: the same both ways",
          Near(SegmentDistance(a0, a1, b0, b1), SegmentDistance(b0, b1, a0, a1)));
}

void TestToward() {
    // From the archer at 4000 cm/s straight at his chest: lands in 0.5 s.
    float move[3];
    {
        const float d[3] = {kChest[0] - kArcher[0], kChest[1] - kArcher[1],
                            kChest[2] - kArcher[2]};
        const float length = Length(d);
        for (int k = 0; k < 3; ++k) {
            move[k] = d[k] / length * 4000.0f;
        }
    }
    const Incoming straight = Toward(kArcher, move, kChest, false, 0.0f);
    Check("toward: straight at him", straight.at && Near(straight.eta, 0.5f, 0.01f) &&
                                         Near(straight.miss, 0.0f, 0.5f));
    Check("toward: it lands at his chest", Near(straight.impact[0], 0.0f, 0.5f) &&
                                               Near(straight.impact[2], kChestHeight, 0.5f));
    const float away[3] = {-move[0], -move[1], -move[2]};
    Check("toward: flying away is not at him", !Toward(kArcher, away, kChest, false, 0.0f).at);
    const float slow[3] = {-1000.0f, 0.0f, 0.0f};
    Check("toward: a slow one is not an arrow", !Toward(kArcher, slow, kChest, false, 0.0f).at);
    const float wide[3] = {2000.0f, 200.0f, 130.0f};
    const float along[3] = {-4000.0f, 0.0f, 0.0f};
    Check("toward: 2 m to the side is not at him", !Toward(wide, along, kChest, false, 0.0f).at);
    const float close[3] = {2000.0f, 100.0f, 130.0f};
    const Incoming passing = Toward(close, along, kChest, false, 0.0f);
    Check("toward: 1 m to the side is at him", passing.at && Near(passing.miss, 100.0f, 0.5f));
    const float far[3] = {40000.0f, 0.0f, 130.0f};
    Check("toward: more than 4 s away is not watched", !Toward(far, along, kChest, false, 0.0f).at);
    const Incoming steered = Toward(kArcher, away, kChest, true, 0.7f);
    Check("toward: steered at him, it lands when the game says",
          steered.at && Near(steered.eta, 0.7f) && Near(steered.impact[2], kChestHeight));
    Check("toward: steered, but too far ahead, goes by its flight",
          !Toward(kArcher, away, kChest, true, 9.0f).at);
    Check("toward: steered, but already landed, goes by its flight",
          !Toward(kArcher, away, kChest, true, -0.5f).at);
    const Incoming unknown = Toward(kArcher, move, kChest, true, kNan);
    Check("toward: steered, with no arrival, goes by its flight",
          unknown.at && Near(unknown.eta, 0.5f, 0.01f));
    const float none[3] = {kNan, 0.0f, 0.0f};
    Check("toward: a velocity that is not a number", !Toward(kArcher, none, kChest, false, 0.0f).at);
}

void TestJudge() {
    // The blade held across the line, 60 cm in front of his chest.
    const float hilt[3] = {60.0f, -40.0f, 130.0f}, tip[3] = {60.0f, 40.0f, 140.0f};
    Judgement j = Judge(kArcher, kChest, hilt, tip, kStill, kStill, 0.5f, kRadius);
    Check("judge: held in its path", j.why == Why::Across && j.distance < 5.0f);
    // 40 cm above the path, across it, in front of him: held across.
    const float hiltUp[3] = {60.0f, -40.0f, 172.0f}, tipUp[3] = {60.0f, 40.0f, 172.0f};
    j = Judge(kArcher, kChest, hiltUp, tipUp, kStill, kStill, 0.5f, kRadius);
    Check("judge: held across, a little off its path", j.why == Why::Guard);
    // The same behind him.
    const float hiltBack[3] = {-60.0f, -40.0f, 172.0f}, tipBack[3] = {-60.0f, 40.0f, 172.0f};
    j = Judge(kArcher, kChest, hiltBack, tipBack, kStill, kStill, 0.5f, kRadius);
    Check("judge: behind him is nothing", j.why == Why::None);
    // Along the path, not across it.
    const float hiltAlong[3] = {60.0f, 0.0f, 172.0f}, tipAlong[3] = {140.0f, 0.0f, 174.0f};
    j = Judge(kArcher, kChest, hiltAlong, tipAlong, kStill, kStill, 0.5f, kRadius);
    Check("judge: along its line, off it, is nothing", j.why == Why::None);
    // Too far off.
    const float hiltFar[3] = {60.0f, 100.0f, 130.0f}, tipFar[3] = {60.0f, 180.0f, 130.0f};
    j = Judge(kArcher, kChest, hiltFar, tipFar, kStill, kStill, 0.5f, kRadius);
    Check("judge: a metre off is nothing", j.why == Why::None && j.distance > 90.0f);
    // A swing from the side that reaches its path in 0.1 s.
    const float hiltSide[3] = {60.0f, 60.0f, 130.0f}, tipSide[3] = {60.0f, 140.0f, 130.0f};
    const float toward[3] = {0.0f, -600.0f, 0.0f}, sweep[3] = {0.0f, -1500.0f, 0.0f};
    j = Judge(kArcher, kChest, hiltSide, tipSide, toward, sweep, 0.5f, kRadius);
    Check("judge: a swing into its path", j.why == Why::Swing);
    const float back[3] = {0.0f, 600.0f, 0.0f}, backSweep[3] = {0.0f, 1500.0f, 0.0f};
    j = Judge(kArcher, kChest, hiltSide, tipSide, back, backSweep, 0.5f, kRadius);
    Check("judge: a swing away from it is nothing", j.why == Why::None);
    // A swing that would reach it only after it has landed.
    j = Judge(kArcher, kChest, hiltSide, tipSide, toward, sweep, 0.02f, kRadius);
    Check("judge: a swing too late is nothing", j.why == Why::None);
    // A bigger radius takes more.
    const float hiltOff[3] = {60.0f, -40.0f, 175.0f}, tipOff[3] = {60.0f, 40.0f, 175.0f};
    Check("judge: 45 cm off is not in its path at 30",
          Judge(kArcher, kChest, hiltOff, tipOff, kStill, kStill, 0.5f, 30.0f).why != Why::Across);
    Check("judge: 45 cm off is in its path at 50",
          Judge(kArcher, kChest, hiltOff, tipOff, kStill, kStill, 0.5f, 50.0f).why == Why::Across);
}

void TestTiming() {
    Check("grade: no blade, nothing", GradeOf(Why::None, 5000.0f) == Grade::None);
    Check("grade: a blade only held in the way, nothing (bout 20: too easy)",
          GradeOf(Why::Guard, 100.0f) == Grade::None &&
              GradeOf(Why::Across, 316.0f) == Grade::None);
    Check("grade: a swat, a deflect", GradeOf(Why::Across, kSwat) == Grade::Deflect &&
                                          GradeOf(Why::Crossed, 1200.0f) == Grade::Deflect);
    Check("grade: a hard swat, perfect", GradeOf(Why::Swing, 1500.0f) == Grade::Perfect &&
                                             GradeOf(Why::Across, kSwing) == Grade::Perfect);
    Check("grade: a swing that is not a number is nothing",
          GradeOf(Why::Crossed, kNan) == Grade::None);
    Check("grade: the file's bars", GradeOf(Why::Across, 600.0f, 500.0f, 2000.0f) ==
                                         Grade::Deflect &&
                                     GradeOf(Why::Across, 2000.0f, 500.0f, 2000.0f) ==
                                         Grade::Perfect &&
                                     GradeOf(Why::Across, 400.0f, 500.0f, 2000.0f) == Grade::None);
    Config config;
    Check("lead: by the grade", LeadOf(Grade::Perfect, config) == kPerfectLead &&
                                    LeadOf(Grade::Deflect, config) == kDeflectLead);
    Check("press: not yet", !PressNow(0.25f, 0.20f));
    Check("press: now", PressNow(0.19f, 0.20f));
    Check("press: past the lead but not landed, at once", PressNow(0.05f, 0.20f));
    Check("press: too late", !PressNow(0.02f, 0.20f) && !PressNow(-0.1f, 0.20f));
    Check("press: not a number", !PressNow(kNan, 0.20f));
    Check("hold: through the landing", HoldMs(Grade::Deflect, 0.2f) == 550 &&
                                           HoldMs(Grade::Perfect, 0.1f) == 250);
    Check("hold: at most 1.2 s", HoldMs(Grade::Deflect, 5.0f) == 1200);
    Check("hold: at least 0.12 s", HoldMs(Grade::Perfect, -1.0f) == 150 &&
                                       HoldMs(Grade::Perfect, kNan) >= 120);
    Check("clock: 1440 ticks a second", Near(SecondsUntil(2880, 1440, 1.0f), 1.0f));
    Check("clock: slow motion makes it later", Near(SecondsUntil(2880, 1440, 0.5f), 2.0f));
    Check("clock: a time scale that is not one is 1",
          Near(SecondsUntil(2880, 1440, kNan), 1.0f) && Near(SecondsUntil(2880, 1440, 0.0f), 1.0f));
    Check("clock: already past", SecondsUntil(1000, 1440, 1.0f) < 0.0f);
    Check("names", std::strlen(Name(Why::Swing)) > 0 && std::strlen(Name(Grade::Perfect)) > 0 &&
                       std::strlen(Name(Why::None)) > 0 && std::strlen(Name(Grade::None)) > 0);
}

}  // namespace

int main() {
    TestParse();
    TestSegments();
    TestToward();
    TestJudge();
    TestTiming();
    std::printf("arrow: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
