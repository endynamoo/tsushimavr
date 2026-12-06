// Offline checks for the spine lean's limit, fade and ease and the eye's guard
// (src/game/LeanBody.h, docs/LEAN-AND-BODY.md).
//
//   build\bin\lean_body_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/LeanBody.h"

using namespace tsv::leanbody;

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

bool Near(float a, float b, float tolerance = 1.0e-3f) { return std::fabs(a - b) <= tolerance; }

void TestSettings() {
    const Settings d = Parse("");
    Check("default on", d.on && d.guard);
    Check("default max", Near(d.maxLean, 12.0f), d.maxLean);
    Check("default fade", Near(d.fadeStart, 150.0f) && Near(d.fadeEnd, 350.0f));
    const Settings s = Parse("max_lean 8\nFADE_START=100 # comment\nfade_end: 200\nguard 0\n"
                             "guard_back 5\nguard_low 7\nease 0.1\n");
    Check("parse max", Near(s.maxLean, 8.0f), s.maxLean);
    Check("parse fade", Near(s.fadeStart, 100.0f) && Near(s.fadeEnd, 200.0f));
    Check("parse guard", !s.guard && Near(s.guardBack, 5.0f) && Near(s.guardLow, 7.0f));
    Check("parse ease", Near(s.ease, 0.1f), s.ease);
    Check("off", !Parse("off\n").on && !Parse("off 1").on && Parse("off 0").on);
    const Settings bad = Parse("max_lean 900\nfade_start 300\nfade_end 100\nguard_back -4\n");
    Check("clamp max", Near(bad.maxLean, 100.0f), bad.maxLean);
    Check("fade end after start", bad.fadeEnd > bad.fadeStart, bad.fadeEnd);
    Check("clamp back", Near(bad.guardBack, 0.0f), bad.guardBack);
}

void TestSpeedShare() {
    const Settings s;
    Check("standing keeps all", Near(SpeedShare(0.0f, s), 1.0f));
    Check("walk keeps all", Near(SpeedShare(150.0f, s), 1.0f));
    Check("half way", Near(SpeedShare(250.0f, s), 0.5f), SpeedShare(250.0f, s));
    Check("run keeps none", Near(SpeedShare(350.0f, s), 0.0f));
    Check("sprint keeps none", Near(SpeedShare(600.0f, s), 0.0f));
    Check("nan keeps all", Near(SpeedShare(NAN, s), 1.0f));
    float previous = 1.0f;
    bool falls = true;
    for (float v = 0.0f; v <= 400.0f; v += 5.0f) {
        const float k = SpeedShare(v, s);
        falls = falls && k <= previous + 1.0e-6f;
        previous = k;
    }
    Check("never rises with speed", falls);
}

void TestLimit() {
    float out[3];
    const float small[3] = {3.0f, -4.0f, 2.0f};
    LimitLean(small, 12.0f, 1.0f, out);
    Check("small kept", Near(out[0], 3.0f) && Near(out[1], -4.0f) && Near(out[2], 2.0f));
    // Bout 181, mark 12: (-35.7, 20.6) -> 12 cm in the same direction.
    const float big[3] = {-35.7f, 20.6f, -5.0f};
    LimitLean(big, 12.0f, 1.0f, out);
    Check("big limited", Near(std::hypot(out[0], out[1]), 12.0f), std::hypot(out[0], out[1]));
    Check("same direction", Near(std::atan2(out[1], out[0]), std::atan2(20.6f, -35.7f)));
    Check("height kept", Near(out[2], -5.0f), out[2]);
    LimitLean(big, 12.0f, 0.0f, out);
    Check("running none", Near(out[0], 0.0f) && Near(out[1], 0.0f) && Near(out[2], -5.0f));
    const float bad[3] = {NAN, 5.0f, 0.0f};
    LimitLean(bad, 12.0f, 1.0f, out);
    Check("nan dropped", Near(out[0], 0.0f) && Near(out[1], 5.0f));
}

void TestEase() {
    Ease3 ease;
    const float a[3] = {10.0f, 0.0f, 0.0f};
    const float* v = ease.Update(a, 1.0f / 90.0f, 0.2f);
    Check("first jumps", Near(v[0], 10.0f), v[0]);
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    v = ease.Update(zero, 1.0f / 90.0f, 0.2f);
    Check("one image moves a little", v[0] > 9.0f && v[0] < 10.0f, v[0]);
    float most = 0.0f, previous = v[0];
    for (int i = 0; i < 90; ++i) {
        v = ease.Update(zero, 1.0f / 90.0f, 0.2f);
        most = std::fmax(most, previous - v[0]);
        previous = v[0];
    }
    Check("no pop: at most 0.6 cm an image", most < 0.6f, most);
    Check("one second: nearly gone", v[0] < 0.1f, v[0]);
    v = ease.Update(a, 0.0f, 0.2f);
    Check("right eye holds", Near(v[0], previous), v[0]);
    v = ease.Update(a, 1.0f, 0.2f);
    Check("a gap jumps", Near(v[0], 10.0f), v[0]);
}

void TestGuard() {
    const float neck[3] = {100.0f, 200.0f, 150.0f};
    float push[3];
    // Facing +X. The player's neck 3.5 cm behind and 6 cm over Jin's (the bind pose): fine.
    const float normal[3] = {96.5f, 200.0f, 156.0f};
    Check("normal untouched", GuardPush(normal, neck, 0.0f, 8.0f, 10.0f, push) == 0.0f);
    // Leaning back 20 cm past what the spine follows: pushed forward to 8 cm behind.
    const float behind[3] = {80.0f, 203.0f, 156.0f};
    const float size = GuardPush(behind, neck, 0.0f, 8.0f, 10.0f, push);
    Check("behind pushed", Near(size, 12.0f) && Near(push[0], 12.0f) && Near(push[1], 0.0f),
          size);
    Check("behind not up", Near(push[2], 0.0f), push[2]);
    // Facing +Y: behind is -Y.
    const float behindY[3] = {100.0f, 185.0f, 156.0f};
    GuardPush(behindY, neck, 1.5707963f, 8.0f, 10.0f, push);
    Check("facing y", Near(push[0], 0.0f) && Near(push[1], 7.0f), push[1]);
    // Sideways: nothing without a side limit, and only what is over it with one.
    const float side[3] = {100.0f, 230.0f, 156.0f};
    Check("side untouched", GuardPush(side, neck, 0.0f, 8.0f, 10.0f, push) == 0.0f);
    const float sideSize = GuardPush(side, neck, 0.0f, 8.0f, 10.0f, push, 20.0f);
    Check("side tethered", Near(sideSize, 10.0f) && Near(push[1], -10.0f) && Near(push[0], 0.0f),
          push[1]);
    const float right[3] = {100.0f, 175.0f, 156.0f};
    GuardPush(right, neck, 0.0f, 8.0f, 10.0f, push, 20.0f);
    Check("right tethered", Near(push[1], 5.0f), push[1]);
    const float near[3] = {100.0f, 215.0f, 156.0f};
    Check("inside the tether", GuardPush(near, neck, 0.0f, 8.0f, 10.0f, push, 20.0f) == 0.0f);
    // Facing +Y, the player to Jin's left is -X.
    const float leftY[3] = {70.0f, 200.0f, 156.0f};
    GuardPush(leftY, neck, 1.5707963f, 8.0f, 10.0f, push, 20.0f);
    Check("side facing y", Near(push[0], 10.0f, 0.01f) && Near(push[1], 0.0f, 0.01f), push[0]);
    Check("parse side", Near(Parse("guard_side 30").guardSide, 30.0f) &&
                            Near(Parse("").guardSide, 20.0f));
    // In front never pushes.
    const float front[3] = {140.0f, 200.0f, 156.0f};
    Check("front untouched", GuardPush(front, neck, 0.0f, 8.0f, 10.0f, push) == 0.0f);
    // Low: the player's neck 25 cm under Jin's: up by 15.
    const float low[3] = {100.0f, 200.0f, 125.0f};
    GuardPush(low, neck, 0.0f, 8.0f, 10.0f, push);
    Check("low pushed up", Near(push[2], 15.0f) && Near(push[0], 0.0f), push[2]);
    // Nonsense in, nothing out.
    const float far[3] = {1000.0f, 200.0f, 150.0f};
    Check("far ignored", GuardPush(far, neck, 0.0f, 8.0f, 10.0f, push) == 0.0f);
    Check("nan heading", GuardPush(behind, neck, NAN, 8.0f, 10.0f, push) == 0.0f);
}

void TestPlayerNeck() {
    // Looking straight ahead (+X), up +Z: the neck is 10.5 behind and 14.7 under the eyes.
    const float level[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 50, 60, 170, 1};
    float n[3];
    PlayerNeck(level, 10.5f, 14.7f, n);
    Check("level neck", Near(n[0], 39.5f) && Near(n[1], 60.0f) && Near(n[2], 155.3f));
    // Looking down 45 degrees: the eyes move, the neck model does not.
    const float c = 0.70710678f;
    const float eyeX = 39.5f + 10.5f * c + 14.7f * c, eyeZ = 155.3f - 10.5f * c + 14.7f * c;
    const float down[16] = {c, 0, -c, 0, 0, 1, 0, 0, c, 0, c, 0, eyeX, 60, eyeZ, 1};
    PlayerNeck(down, 10.5f, 14.7f, n);
    Check("looking down keeps the neck", Near(n[0], 39.5f, 0.01f) && Near(n[2], 155.3f, 0.01f),
          n[0]);
}

void TestEyeFloor() {
    // The soft floor: nothing over floor + ramp, the clamp under floor - ramp, smooth between.
    Check("soft above", SoftFloorPush(25.0f, 12.0f, 8.0f) == 0.0f);
    Check("soft at the top", Near(SoftFloorPush(20.0f, 12.0f, 8.0f), 0.0f));
    Check("soft at the floor", Near(SoftFloorPush(12.0f, 12.0f, 8.0f), 2.0f),
          SoftFloorPush(12.0f, 12.0f, 8.0f));
    Check("soft clamps", Near(SoftFloorPush(0.0f, 12.0f, 8.0f), 12.0f));
    Check("hard ramp 0", Near(SoftFloorPush(5.0f, 12.0f, 0.0f), 7.0f) &&
                             SoftFloorPush(13.0f, 12.0f, 0.0f) == 0.0f);
    bool never = true, monotone = true, smooth = true;
    float lastOut = -1.0e9f, lastPush = SoftFloorPush(-30.0f, 12.0f, 8.0f);
    for (float h = -30.0f; h <= 40.0f; h += 0.05f) {
        const float push = SoftFloorPush(h, 12.0f, 8.0f);
        const float out = h + push;
        never = never && out >= 12.0f - 1.0e-4f;
        monotone = monotone && out >= lastOut - 1.0e-4f;
        smooth = smooth && std::fabs(push - lastPush) <= 0.0501f;  // no step
        lastOut = out;
        lastPush = push;
    }
    Check("soft never under", never);
    Check("soft monotone", monotone);
    Check("soft no step", smooth);
    Check("near floor", NearFloor(30.0f, 12.0f, 8.0f) == 0.0f &&
                            NearFloor(12.0f, 12.0f, 8.0f) == 1.0f &&
                            Near(NearFloor(16.0f, 12.0f, 8.0f), 0.5f));

    const float neck[3] = {100.0f, 200.0f, 150.0f};
    const float up[3] = {0.0f, 0.0f, 1.0f};
    float push[3], height = 0.0f;
    // Standing: the anchor about 23 cm over joint 12, right over it: untouched.
    const float stand[3] = {100.0f, 200.0f, 173.0f};
    Check("standing untouched",
          EyeFloorPush(stand, neck, up, 0.0f, 12.0f, 8.0f, 3.0f, push, &height) == 0.0f &&
              Near(height, 23.0f));
    // Looking down 60 degrees: 7 cm forward and 7 cm over: up to about the floor, no forward.
    const float down[3] = {107.0f, 200.0f, 157.0f};
    float size = EyeFloorPush(down, neck, up, 0.0f, 12.0f, 8.0f, 3.0f, push, &height);
    Check("looking down lifted", Near(push[2], 5.0f + 9.0f / 32.0f, 0.01f) &&
                                     Near(push[0], 0.0f) && Near(size, push[2]),
          push[2]);
    // Deep in the torso, 10 cm under joint 12 and 5 behind: onto the floor, and forward.
    const float deep[3] = {95.0f, 200.0f, 140.0f};
    EyeFloorPush(deep, neck, up, 0.0f, 12.0f, 8.0f, 3.0f, push);
    Check("deep clamped", Near(push[2], 22.0f) && Near(push[0], 8.0f), push[0]);
    // Facing +Y: forward is +Y.
    const float deepY[3] = {100.0f, 195.0f, 140.0f};
    EyeFloorPush(deepY, neck, up, 1.5707963f, 12.0f, 8.0f, 3.0f, push);
    Check("deep facing y", Near(push[1], 8.0f, 0.01f) && Near(push[0], 0.0f, 0.01f), push[1]);
    // Hunched 45 degrees forward: the floor is up his chest, so it pushes forward and up.
    const float c = 0.70710678f;
    const float hunch[3] = {c, 0.0f, c};
    const float sunk[3] = {100.0f, 200.0f, 150.0f};
    EyeFloorPush(sunk, neck, hunch, 0.0f, 12.0f, 8.0f, 0.0f, push, &height);
    Check("hunched along the chest",
          Near(height, 0.0f) && Near(push[2], 12.0f * c, 0.01f) && push[0] > 12.0f * c - 0.01f,
          push[0]);
    // Off, and bad input.
    Check("floor 0 off", EyeFloorPush(deep, neck, up, 0.0f, 0.0f, 8.0f, 3.0f, push) == 0.0f);
    const float far[3] = {600.0f, 200.0f, 150.0f};
    Check("far ignored", EyeFloorPush(far, neck, up, 0.0f, 12.0f, 8.0f, 3.0f, push) == 0.0f);
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    Check("no up ignored", EyeFloorPush(deep, neck, zero, 0.0f, 12.0f, 8.0f, 3.0f, push) == 0.0f);
    // Settings.
    const Settings d = Parse("");
    Check("eye floor default", Near(d.eyeFloor, 12.0f) && Near(d.eyeRamp, 8.0f) &&
                                   Near(d.eyeForward, 3.0f));
    const Settings e = Parse("eye_floor 15\neye_ramp 5\neye_forward 2\n");
    Check("eye floor parse", Near(e.eyeFloor, 15.0f) && Near(e.eyeRamp, 5.0f) &&
                                 Near(e.eyeForward, 2.0f));
    Check("eye floor off", Parse("eye_floor 0").eyeFloor == 0.0f &&
                               Near(Parse("eye_floor 900").eyeFloor, 40.0f));
}

}  // namespace

int main() {
    TestSettings();
    TestSpeedShare();
    TestLimit();
    TestEase();
    TestGuard();
    TestPlayerNeck();
    TestEyeFloor();
    std::printf("lean_body: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
