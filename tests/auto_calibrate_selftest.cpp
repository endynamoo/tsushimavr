// Offline checks for auto calibration's pure part (src/game/AutoCalibrate.h): the T-pose,
// holding it, what it measures, the reach scale, the chase camera's offset, and the files.
//
//   build\bin\auto_calibrate_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>

#include "game/AutoCalibrate.h"

using namespace tsv;
using namespace tsv::autocal;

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

void Near(const char* name, float actual, float expected, float tolerance = 1.0e-3f) {
    ++g_checks;
    if (!(std::fabs(actual - expected) <= tolerance)) {
        ++g_failures;
        std::printf("FAIL %s actual=%.5f expected=%.5f\n", name, actual, expected);
    }
}

// A head turned `yaw` radians to the left about +Y (OpenXR), and pitched `pitch` up.
void Turn(float yaw, float pitch, float q[4]) {
    const float cy = std::cos(0.5f * yaw), sy = std::sin(0.5f * yaw);
    const float cp = std::cos(0.5f * pitch), sp = std::sin(0.5f * pitch);
    // q = yaw(Y) * pitch(X)
    q[0] = cy * sp;
    q[1] = sy * cp;
    q[2] = -sy * sp;
    q[3] = cy * cp;
}

// A player whose eyes are `eye` m above the floor, facing `yaw`, in a T-pose: grips
// `half` m out from the middle of the shoulders, which are `drop` below and `back` behind
// the eyes. The LOCAL origin is 1.2 m below the floor's level of the eyes... here: the
// floor is `floor` m below the LOCAL origin's height (floorM is the origin above it).
Sample TPose(float half, float drop, float back, float yaw = 0.0f, float eye = 1.62f,
             float floorM = 0.0f) {
    Sample s;
    s.headValid = true;
    s.head[0] = 0.3f;
    s.head[1] = eye - floorM;
    s.head[2] = -0.2f;
    Turn(yaw, 0.0f, s.headQ);
    const float forward[3] = {-std::sin(yaw), 0.0f, -std::cos(yaw)};
    const float right[3] = {std::cos(yaw), 0.0f, -std::sin(yaw)};
    for (int i = 0; i < 3; ++i) {
        const float mid = s.head[i] - forward[i] * back;
        s.hand[0][i] = mid - right[i] * half;
        s.hand[1][i] = mid + right[i] * half;
    }
    s.hand[0][1] -= drop;
    s.hand[1][1] -= drop;
    s.handValid[0] = s.handValid[1] = true;
    s.halfIpdM = 0.0315f;
    s.floorM = floorM;
    return s;
}

}  // namespace

int main() {
    // The pose: a real T, and each way it is not one.
    {
        const Sample t = TPose(0.80f, 0.20f, 0.08f);
        Check("pose: a T-pose", CheckTPose(t) == Why::Ok);
        Check("pose: turned in the room", CheckTPose(TPose(0.80f, 0.20f, 0.08f, 2.1f)) == Why::Ok);
        Check("pose: turned the other way", CheckTPose(TPose(0.80f, 0.20f, 0.08f, -1.3f)) == Why::Ok);
        Sample s = t;
        s.handValid[1] = false;
        Check("pose: a controller lost", CheckTPose(s) == Why::NoTracking);
        s = t;
        s.gripHeld[0] = true;
        Check("pose: a grip held", CheckTPose(s) == Why::GripHeld);
        // A finger resting on the grip is not a squeeze, when the runtime gives its value.
        s.grip[0] = 0.5f;
        Check("pose: a grip lightly held is fine", CheckTPose(s) == Why::Ok);
        s.grip[0] = kGripFirm;
        Check("pose: a grip squeezed firmly is held", CheckTPose(s) == Why::GripHeld);
        s = t;
        s.grip[1] = 0.6f;
        Check("pose: a resting finger without the held flag is fine", CheckTPose(s) == Why::Ok);
        Check("pose: hands together", CheckTPose(TPose(0.30f, 0.20f, 0.08f)) == Why::ArmsNotOut);
        s = t;
        s.hand[0][1] += 0.3f;
        Check("pose: one hand up", CheckTPose(s) == Why::ArmsNotLevel);
        s = t;
        s.hand[0][1] += 0.15f;
        Check("pose: one hand a little higher is fine (was not, at 12 cm)", CheckTPose(s) == Why::Ok);
        Check("pose: hands a little over the eyes is fine", CheckTPose(TPose(0.80f, -0.08f, 0.08f)) == Why::Ok);
        Check("pose: hands a bit low is fine", CheckTPose(TPose(0.80f, 0.50f, 0.08f)) == Why::Ok);
        Check("pose: hands at the hips", CheckTPose(TPose(0.80f, 0.70f, 0.08f)) == Why::NotAtShoulders);
        Check("pose: hands over the head", CheckTPose(TPose(0.80f, -0.30f, 0.08f)) == Why::NotAtShoulders);
        // Arms straight ahead, a span apart: the line between the hands is sideways, but
        // both hands far forward, and a forward line is caught.
        s = t;
        s.hand[0][0] = 0.3f;
        s.hand[1][0] = 0.3f;
        s.hand[0][2] = -0.2f - 0.1f;
        s.hand[1][2] = -0.2f - 1.5f;
        Check("pose: arms along the forward", CheckTPose(s) == Why::NotToTheSides);
        s = t;
        std::swap(s.hand[0][0], s.hand[1][0]);
        Check("pose: hands crossed", CheckTPose(s) == Why::NotToTheSides);
        s = t;
        Turn(0.0f, 0.6f, s.headQ);
        Check("pose: looking up", CheckTPose(s) == Why::NotLookingAhead);
        Turn(0.0f, -0.6f, s.headQ);
        Check("pose: looking down", CheckTPose(s) == Why::NotLookingAhead);
        Turn(0.0f, 0.3f, s.headQ);
        Check("pose: a little up is ahead", CheckTPose(s) == Why::Ok);
        Check("pose: every reason has a name", WhyName(Why::NotLookingAhead)[0] != '\0');
    }

    // What it measures.
    {
        const Body b = Measure(TPose(0.80f, 0.20f, 0.08f, 0.7f, 1.62f, 1.10f));
        Near("measure: span", b.spanCm, 160.0f, 0.05f);
        Near("measure: half span", b.halfSpanCm, 80.0f, 0.05f);
        Near("measure: drop", b.dropCm, 20.0f, 0.05f);
        Near("measure: back, whatever the heading", b.backCm, 8.0f, 0.05f);
        Near("measure: eye height from the floor", b.eyeHeightCm, 162.0f, 0.05f);
        Near("measure: height from the span", b.heightCm, 180.0f, 0.05f);
        Near("measure: eye distance", b.ipdMm, 63.0f, 0.05f);
        Sample s = TPose(0.80f, 0.20f, 0.08f);
        s.floorM = NAN;
        s.halfIpdM = 0.0f;
        const Body unknown = Measure(s);
        Check("measure: no floor, no eye height", !std::isfinite(unknown.eyeHeightCm));
        Check("measure: no eye distance", unknown.ipdMm == 0.0f);
    }

    // Jin.
    {
        const JinBody jin = DefaultJin();
        Near("jin: arm to the grip", jin.armCm, 55.26f, 0.01f);
        Near("jin: drop", jin.dropCm, 22.0f);
        Near("jin: back", jin.backCm, 12.0f);
        Check("jin: an estimate", !jin.live);
        const float left[3] = {2.0f, 18.0f, 146.0f}, right[3] = {4.0f, -18.0f, 148.0f};
        const JinBody live = JinFromShoulders(left, right, 3.0f);
        Check("jin: live", live.live);
        Near("jin: live half width", live.shoulderHalfCm, 18.0f);
        Near("jin: live drop", live.dropCm, 22.0f);
        Near("jin: live back", live.backCm, 12.0f);
        Near("jin: live arm with the palm", live.armCm, 56.26f, 0.01f);
        const float torn[3] = {2.0f, 18.0f, 40.0f};
        Check("jin: a torn read is the estimate", !JinFromShoulders(torn, right, 2.0f).live);
        const float nan[3] = {NAN, 0.0f, 0.0f};
        Check("jin: NaN is the estimate", !JinFromShoulders(nan, right, 2.0f).live);
    }

    // The reach scale.
    {
        const JinBody jin = DefaultJin();
        // A player shaped like Jin: 1.
        Body same;
        same.halfSpanCm = jin.shoulderHalfCm + jin.armCm;
        same.dropCm = jin.dropCm;
        same.backCm = jin.backCm;
        Near("reach: Jin's own shape is 1", ReachScale(same, jin), 1.0f);
        // Twice his size: a half (but clamped).
        Body twice = same;
        twice.halfSpanCm *= 1.1f;
        twice.dropCm *= 1.1f;
        twice.backCm *= 1.1f;
        Near("reach: 10% bigger is 0.91", ReachScale(twice, jin), 0.91f);
        Body tall;
        tall.halfSpanCm = 90.0f;  // a 2 m player
        tall.dropCm = 24.0f;
        tall.backCm = 9.0f;
        const float t = ReachScale(tall, jin);
        Check("reach: a tall player's hands come in", t < 0.85f && t >= kReachLeast);
        Body child;
        child.halfSpanCm = 55.0f;
        child.dropCm = 15.0f;
        child.backCm = 6.0f;
        Check("reach: a child's go out", ReachScale(child, jin) > 1.2f);
        child.halfSpanCm = 30.0f;
        Near("reach: clamped up", ReachScale(child, jin), kReachMost);
        tall.halfSpanCm = 200.0f;
        Near("reach: clamped down", ReachScale(tall, jin), kReachLeast);
        Body near = same;
        near.halfSpanCm *= 1.004f;
        Near("reach: within 1% is 1", ReachScale(near, jin), 1.0f);
        Near("reach: nothing measured is 1", ReachScale(Body(), jin), 1.0f);
        // The whole way: a 180 cm player against the default Jin.
        const Body b = Measure(TPose(0.80f, 0.20f, 0.08f));
        const float scale = ReachScale(b, jin);
        Check("reach: a 180 cm player, about 0.9", scale > 0.85f && scale < 0.95f);
        // Rounded to hundredths.
        Near("reach: hundredths", std::round(scale * 100.0f) / 100.0f, scale, 1.0e-6f);

        Near("reach file: a number", ParseReach("0.92\n"), 0.92f);
        Near("reach file: empty is 1", ParseReach(""), 1.0f);
        Near("reach file: words are 1", ParseReach("on\n"), 1.0f);
        Near("reach file: too small is 1", ParseReach("0.5"), 1.0f);
        Near("reach file: too big is 1", ParseReach("1.6"), 1.0f);

        const float head[3] = {0.1f, 1.6f, -0.2f}, hand[3] = {0.9f, 1.4f, -0.2f};
        float out[3];
        ApplyReach(head, hand, 0.9f, out);
        Near("apply: x", out[0], 0.1f + 0.72f);
        Near("apply: y", out[1], 1.6f - 0.18f);
        Near("apply: z", out[2], -0.2f);
        ApplyReach(head, hand, 1.0f, out);
        Check("apply: 1 changes nothing", out[0] == hand[0] && out[1] == hand[1] && out[2] == hand[2]);
    }

    // The chase camera: a camera 300 cm behind, 70 cm right and 60 cm below his head, looking
    // along +X with left +Y and up +Z, is 300 / 70 / 60, and turned the same.
    {
        float camera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 100, 200, 50, 1};
        const float head[3] = {400.0f, 270.0f, 110.0f};
        Chase c = ChaseOffset(camera, head);
        Near("chase: forward", c.forward, 300.0f);
        Near("chase: left", c.left, 70.0f);
        Near("chase: up", c.up, 60.0f);
        Check("chase: plausible", ChasePlausible(c));
        // Turned 90 degrees: forward +Y, left -X.
        float turned[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        const float ahead[3] = {-70.0f, 300.0f, 60.0f};
        c = ChaseOffset(turned, ahead);
        Near("chase: turned forward", c.forward, 300.0f);
        Near("chase: turned left", c.left, 70.0f);
        Near("chase: turned up", c.up, 60.0f);
        Chase far;
        far.forward = 2000.0f;
        Check("chase: 20 m is not his head", !ChasePlausible(far));
        Chase behind;
        behind.forward = -100.0f;
        Check("chase: behind the camera is not", !ChasePlausible(behind));
    }

    // Holding the pose.
    {
        const Sample t = TPose(0.80f, 0.20f, 0.08f);
        const Chase chase{300.0f, 70.0f, 60.0f};
        {
            Session s;
            Check("hold: nothing asked, nothing", s.Update(t, 0.05f, false, false, &chase) == Event::None);
            Check("hold: asked starts", s.Update(t, 0.05f, true, false, &chase) == Event::Started);
            int seconds = 0;
            Event e = Event::None;
            for (int i = 0; i < 100 && e != Event::Finished; ++i) {
                e = s.Update(t, 0.05f, true, false, &chase);
                seconds += e == Event::Second ? 1 : 0;
            }
            Check("hold: asked finishes", e == Event::Finished);
            Check("hold: one tick a second", seconds == 2);  // 1 s, 2 s, then 3 s is the end
            Near("hold: the average", s.Result().hand[1][0], t.hand[1][0]);
            Check("hold: chase known", s.ChaseKnown());
            Near("hold: chase average", s.ChaseResult().forward, 300.0f);
            Check("hold: then a cooldown", s.Update(t, 0.05f, true, false, &chase) == Event::None);
        }
        {
            Session s;
            s.Update(t, 0.05f, false, true, nullptr);
            float time = 0.0f;
            Event e = Event::None;
            while (e != Event::Finished && time < 10.0f) {
                e = s.Update(t, 0.05f, false, true, nullptr);
                time += 0.05f;
            }
            Check("gesture: finishes", e == Event::Finished);
            Near("gesture: after kHoldGestureS", time, kHoldGestureS, 0.06f);
            Check("gesture: no chase without Jin", !s.ChaseKnown());
            // Held on past the cooldown: no second one until the pose is let go.
            bool again = false;
            for (int i = 0; i < static_cast<int>((kCooldownS + 5.0f) / 0.05f); ++i) {
                again = again || s.Update(t, 0.05f, false, true, nullptr) != Event::None;
            }
            Check("gesture: not again while held", !again);
            Sample down = t;
            down.hand[0][1] -= 0.6f;
            s.Update(down, 0.05f, false, true, nullptr);
            Check("gesture: again after letting go", s.Update(t, 0.05f, false, true, nullptr) == Event::Started);
        }
        {
            Session s;
            s.Update(t, 0.05f, true, false, nullptr);
            s.Update(t, 0.05f, true, false, nullptr);
            Sample drift = t;
            drift.hand[1][2] += 0.08f;
            Check("hold: a small drift goes on (was a restart at 5 cm)",
                  s.Update(drift, 0.05f, true, false, nullptr) == Event::None && s.Holding() &&
                      !s.Paused());
            Sample moved = t;
            moved.hand[1][2] += 0.25f;
            const float before = s.Held();
            Check("hold: a big move pauses it", s.Update(moved, 0.05f, true, false, nullptr) == Event::Paused);
            Check("hold: says it moved", s.LastWhy() == Why::Moving && s.Paused());
            s.Update(moved, 0.05f, true, false, nullptr);
            Near("hold: the count waits in a pause", s.Held(), before);
            Check("hold: back in place resumes it", s.Update(t, 0.05f, true, false, nullptr) == Event::Resumed);
            Check("hold: not from zero", s.Held() > before && s.Holding() && !s.Paused());
            Sample broken = t;
            broken.gripHeld[1] = true;
            Check("hold: a grip pauses it", s.Update(broken, 0.05f, true, false, nullptr) == Event::Paused);
            Check("hold: says why", s.LastWhy() == Why::GripHeld);
            Event e = Event::None;
            float wobble = 0.0f;
            while (e != Event::Broken && wobble < 5.0f) {
                e = s.Update(broken, 0.05f, true, false, nullptr);
                wobble += 0.05f;
            }
            Check("hold: a long wobble breaks it", e == Event::Broken);
            Near("hold: after kWobbleS", wobble, kWobbleS, 0.11f);
            Check("hold: not holding", !s.Holding());
            // A long pause does not count as holding.
            s.Update(t, 0.05f, true, false, nullptr);
            s.Update(t, 5.0f, true, false, nullptr);
            Check("hold: a pause does not count", s.Held() < 0.1f);
        }
        {
            // A tracking blink and arms dipping for half a second still finish, near on time.
            Session s;
            s.Update(t, 0.05f, true, false, nullptr);
            Sample lost = t;
            lost.handValid[0] = false;
            Sample dipped = TPose(0.80f, 0.80f, 0.08f);
            Event e = Event::None;
            float time = 0.0f;
            int paused = 0;
            for (int i = 0; i < 200 && e != Event::Finished; ++i) {
                const Sample& now = (i >= 10 && i < 14) ? lost : (i >= 30 && i < 40) ? dipped : t;
                e = s.Update(now, 0.05f, true, false, nullptr);
                paused += e == Event::Paused ? 1 : 0;
                time += 0.05f;
            }
            Check("wobble: a blink and a dip still finish", e == Event::Finished);
            Check("wobble: both paused it", paused == 2);
            Near("wobble: the pauses are added, not restarted", time, kHoldAskedS + 0.7f, 0.11f);
        }
        {
            // Not asked any more (the prompt went away): the hold ends at once.
            Session s;
            s.Update(t, 0.05f, true, false, nullptr);
            Check("hold: no longer asked ends it", s.Update(t, 0.05f, false, false, nullptr) == Event::Broken);
            Check("events: every event has a name", EventName(Event::Paused)[0] != '\0' &&
                                                        EventName(Event::Resumed)[0] != '\0');
            Check("why: moving has a name", WhyName(Why::Moving)[0] != '\0');
        }
        {
            // The floor is averaged only over samples that had it.
            Session s;
            Sample a = TPose(0.80f, 0.20f, 0.08f, 0.0f, 1.62f, 1.0f);
            Sample b = a;
            b.floorM = NAN;
            s.Update(a, 0.05f, true, false, nullptr);
            Event e = Event::None;
            for (int i = 0; i < 100 && e != Event::Finished; ++i) {
                e = s.Update(i % 2 ? a : b, 0.05f, true, false, nullptr);
            }
            Near("hold: floor from the samples that had it", s.Result().floorM, 1.0f);
            Near("hold: eye height", Measure(s.Result()).eyeHeightCm, 162.0f, 0.05f);
        }
    }

    // Files and backups.
    {
        Check("numbers: two", Numbers("2 3\n").size() == 2);
        Check("numbers: same", SameNumbers("300\n", "300.0"));
        Check("numbers: different", !SameNumbers("300\n", "287\n"));
        Check("numbers: counts differ", !SameNumbers("1 2", "1"));
        Check("backup: not there", !NeedsBackup(false, "", ""));
        Check("backup: never calibrated, the player's", NeedsBackup(true, "300\n", ""));
        Check("backup: ours, untouched", !NeedsBackup(true, "287\n", "287\n"));
        Check("backup: ours, changed by hand", NeedsBackup(true, "250\n", "287\n"));

        const Chase chase{287.4f, 66.6f, 58.2f};
        std::vector<Write> plan = Plan(0.92f, true, chase);
        Check("plan: four files", plan.size() == 4);
        Check("plan: reach first", std::wstring(plan[0].file) == L"reach.txt" && plan[0].text == "0.92\n");
        Check("plan: boom", plan[1].text == "287\n");
        Check("plan: left", plan[2].text == "67\n");
        Check("plan: up", plan[3].text == "58\n");
        Check("plan: no Jin, only reach", Plan(1.0f, false, chase).size() == 1);
        Chase far;
        far.forward = 5000.0f;
        Check("plan: a wild camera, only reach", Plan(1.0f, true, far).size() == 1);

        Body body = Measure(TPose(0.80f, 0.20f, 0.08f));
        const std::string record =
            RecordText(body, DefaultJin(), 0.92f, true, chase, plan, "2026-12-04 10:00");
        Check("record: says the scale", record.find("reach_scale=0.92") != std::string::npos);
        Check("record: says the estimate", record.find("(estimate)") != std::string::npos);
        Check("record: last written reach", LastWritten(record, L"reach.txt") == "0.92\n");
        Check("record: last written boom", LastWritten(record, L"camera_boom.txt") == "287\n");
        Check("record: not written", LastWritten(record, L"stereo_ipd.txt").empty());
        Check("record: CR LF too", LastWritten("written reach.txt=0.9\r\n", L"reach.txt") == "0.9\n");
        Check("record: round trip, no backup needed",
              !NeedsBackup(true, "287\n", LastWritten(record, L"camera_boom.txt")));
        body.eyeHeightCm = NAN;
        Check("record: unknown eye height",
              RecordText(body, DefaultJin(), 1.0f, false, chase, {}, "x").find("eye_height_cm=unknown") !=
                  std::string::npos);
    }

    // One calibration, whole (Derive): what the mod and the launcher both write.
    {
        const Sample mean = TPose(0.80f, 0.20f, 0.08f);
        const Chase chase{287.0f, 66.0f, 58.0f};
        const Outcome game = Derive(mean, DefaultJin(), true, chase);
        Check("derive: the measure", std::fabs(game.body.spanCm - 160.0f) < 0.05f);
        Check("derive: the scale", game.reach == ReachScale(game.body, DefaultJin()));
        Check("derive: in the game, four files", game.plan.size() == 4 && game.chaseKnown);
        const Outcome launcher = Derive(mean, DefaultJin(), false, Chase());
        Check("derive: before the game, reach only", launcher.plan.size() == 1 && !launcher.chaseKnown &&
                                                          std::wstring(launcher.plan[0].file) == L"reach.txt");
        Check("derive: the same scale either way", launcher.reach == game.reach &&
                                                         launcher.plan[0].text == game.plan[0].text);
        Chase wild;
        wild.forward = 5000.0f;
        Check("derive: a wild chase is not kept", !Derive(mean, DefaultJin(), true, wild).chaseKnown);
    }

    std::printf("auto calibrate: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
