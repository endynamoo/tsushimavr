// Offline checks for POV cutscenes (src/game/CutscenePov.h): which images of a scripted
// camera go to Jin's eyes, and how the eye follows him.
//
//   build\bin\cutscene_pov_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/CutscenePov.h"

using namespace tsv::cutscenepov;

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

void Near(const char* name, float actual, float expected, float tolerance) {
    ++g_checks;
    if (!(std::fabs(actual - expected) <= tolerance)) {
        ++g_failures;
        std::printf("FAIL %s actual=%.4f expected=%.4f\n", name, actual, expected);
    }
}

constexpr float kDt = 1.0f / 60.0f;

// A cinematic shot 3 m in front of Jin, his skeleton posed this image.
Sample Scene(float x, float y, float z, float heading) {
    Sample s;
    s.dt = kDt;
    s.site = 0xA33664;
    s.cinematic = true;
    s.jinRead = true;
    s.headAge = 0.01f;
    s.head[0] = x;
    s.head[1] = y;
    s.head[2] = z;
    s.heading = heading;
    s.camera[0] = x + 300.0f;
    s.camera[1] = y;
    s.camera[2] = z;
    return s;
}

void TestParse() {
    Settings s;
    Check("parse: comment", ParseLine("# a comment", &s));
    Check("parse: empty", ParseLine("   ", &s));
    Check("parse: pov site", ParseLine("pov A3381D", &s) && s.povSites[0] == 0xA3381D);
    Check("parse: pov site with 0x", ParseLine("pov 0xA33899", &s) && s.povSites[1] == 0xA33899);
    Check("parse: flat site", ParseLine("flat a34c6f", &s) && s.flatSites[0] == 0xA34C6F);
    Check("parse: same site once", ParseLine("pov A3381D", &s) && s.povSites[2] == 0);
    Check("parse: distance", ParseLine("distance 1500", &s) && s.maxDistance == 1500.0f);
    Check("parse: shake", ParseLine("shake 200", &s) && s.wildShake == 200.0f &&
                              s.calmShake == 80.0f);
    Check("parse: yaw 0", ParseLine("yaw 0", &s) && s.yawRate == 0.0f);
    Check("parse: lean", ParseLine("lean\t20", &s) && s.leanLimit == 20.0f);
    Check("parse: calm", ParseLine("calm 3", &s) && s.calmSeconds == 3.0f);
    Settings untouched;
    Check("parse: unknown name", !ParseLine("speed 3", &untouched));
    Check("parse: no number", !ParseLine("distance far", &untouched));
    Check("parse: negative", !ParseLine("shake -5", &untouched));
    Check("parse: too small a distance", !ParseLine("distance 5", &untouched));
    Check("parse: site 0", !ParseLine("pov 0", &untouched));
    Check("parse: bad lines change nothing", untouched.maxDistance == Settings().maxDistance &&
                                                 untouched.wildShake == Settings().wildShake);
    Settings full;
    for (uint32_t i = 1; i <= kListedSites; ++i) {
        Check("parse: room for eight", AddSite(full.flatSites, i));
    }
    Check("parse: a ninth does not fit", !AddSite(full.flatSites, 99));
}

void TestReasons() {
    const Settings settings;
    Sample s = Scene(0, 0, 170, 0);
    Check("reason: a cinematic with Jin", HardReason(s, settings) == Reason::Pov);
    s.menu = true;
    s.movie = true;
    Check("reason: the menu first", HardReason(s, settings) == Reason::Menu);
    s.menu = false;
    Check("reason: a movie", HardReason(s, settings) == Reason::Movie);
    s.movie = false;
    s.enabled = false;
    s.hold = true;
    Check("reason: off before all", HardReason(s, settings) == Reason::Off);
    s.enabled = true;
    Check("reason: hold", HardReason(s, settings) == Reason::Hold);
    s.hold = false;
    s.immersive = false;
    Check("reason: no headset", HardReason(s, settings) == Reason::NotImmersive);
    s.immersive = true;
    s.cinematic = false;
    Check("reason: unknown camera", HardReason(s, settings) == Reason::NotCinematic);
    Settings listed;
    AddSite(listed.povSites, 0xA33664);
    Check("reason: a listed camera needs no FOV code", HardReason(s, listed) == Reason::Pov);
    AddSite(listed.flatSites, 0xA33664);
    Check("reason: flat wins over pov", HardReason(s, listed) == Reason::Excluded);
    s.cinematic = true;
    s.jinRead = false;
    Check("reason: no Jin", HardReason(s, settings) == Reason::NoJin);
    s.jinRead = true;
    s.headAge = 0.5f;
    Check("reason: his skeleton is not posed", HardReason(s, settings) == Reason::JinStill);
    s.headAge = 0.01f;
    s.camera[0] = 4000.0f;
    Check("reason: far from the shot", HardReason(s, settings) == Reason::JinFar);
    s.camera[0] = 2400.0f;
    Check("reason: 24 m is near enough", HardReason(s, settings) == Reason::Pov);
    s.head[0] = NAN;
    Check("reason: a torn read is far", HardReason(s, settings) == Reason::JinFar);
    for (int r = 0; r <= static_cast<int>(Reason::Wild); ++r) {
        Check("reason: every one has a text", ReasonText(static_cast<Reason>(r))[0] != '?');
    }
}

void TestWalk() {
    // He walks at 1.5 m/s with a 2 cm bob: in his eyes from the first image, never wild.
    const Settings settings;
    Director director;
    director.Begin();
    Decision d;
    bool always = true, entered = false;
    for (int i = 0; i < 600; ++i) {
        const float t = i * kDt;
        d = director.Update(Scene(150.0f * t, 0, 170.0f + 2.0f * std::sin(t * 12.0f), 0),
                            settings);
        always = always && d.pov;
        entered = entered || d.entered;
        if (i == 0) {
            Check("walk: the first image is in his eyes", d.pov && d.entered && d.changed &&
                                                              d.cut);
        }
    }
    Check("walk: always in his eyes", always);
    Check("walk: entered once", entered && director.summary().switches == 1);
    Check("walk: no cuts", director.summary().cuts == 0);
    Near("walk: the eye keeps up across", d.eye[0], 150.0f * 599 * kDt, 10.0f);
    Near("walk: the eye is 8 cm over the head joint", d.eye[2], 178.0f, 2.5f);
    Check("walk: the shake stays low", director.summary().mostShake < settings.calmShake);
}

void TestRide() {
    // A canter at 8 m/s with a 6 cm bob: fast, but smooth.
    const Settings settings;
    Director director;
    director.Begin();
    bool always = true;
    for (int i = 0; i < 600; ++i) {
        const float t = i * kDt;
        always = always && director.Update(Scene(800.0f * t, 0,
                                                 230.0f + 6.0f * std::sin(t * 9.0f), 0),
                                           settings)
                               .pov;
    }
    Check("ride: fast but smooth stays in his eyes", always);
    // Setting off: 0 to 8 m/s in 1.6 s.
    director.Begin();
    always = true;
    float x = 0.0f;
    for (int i = 0; i < 300; ++i) {
        const float speed = std::fmin(800.0f, 500.0f * i * kDt);
        x += speed * kDt;
        always = always && director.Update(Scene(x, 0, 230.0f, 0), settings).pov;
    }
    Check("ride: setting off stays in his eyes", always);
}

void TestCut() {
    const Settings settings;
    Director director;
    director.Begin();
    for (int i = 0; i < 60; ++i) {
        director.Update(Scene(0, 0, 170, 0), settings);
    }
    const Decision d = director.Update(Scene(500, 0, 170, 1.0f), settings);
    Check("cut: still in his eyes", d.pov && d.cut);
    Near("cut: the eye is snapped", d.eye[0], 500.0f, 0.01f);
    Near("cut: the heading is snapped", d.facing, 1.0f, 0.001f);
    Check("cut: counted", director.summary().cuts == 1);
}

void TestShake() {
    // His head thrown about (a fight, a fall): 20 cm one way and the other, ten times a second.
    const Settings settings;
    Director director;
    director.Begin();
    int left = -1;
    for (int i = 0; i < 120; ++i) {
        const float t = i * kDt;
        const float jolt = (static_cast<int>(t * 10.0f) % 2 ? 20.0f : -20.0f);
        const Decision d = director.Update(Scene(jolt, 0, 170, 0), settings);
        if (!d.pov && left < 0) {
            left = i;
            Check("shake: the screen for comfort", d.reason == Reason::Wild && d.changed);
        }
    }
    Check("shake: left his eyes within a second", left > 0 && left < 60);
    Check("shake: counted", director.summary().wild == 1);
    // Calm again: back after calmSeconds, not before.
    int back = -1;
    for (int i = 0; i < 300; ++i) {
        const Decision d = director.Update(Scene(0, 0, 170, 0), settings);
        if (d.pov && back < 0) {
            back = i;
        }
    }
    Check("shake: back in his eyes once calm", back > 0);
    Check("shake: not before the calm time",
          back * kDt >= settings.calmSeconds - 0.01f && back * kDt < settings.calmSeconds + 1.0f);
    Check("shake: the flat reason", director.summary().flatReason == Reason::Wild);
}

void TestSpin() {
    const Settings settings;
    Director director;
    director.Begin();
    bool left = false;
    for (int i = 0; i < 120; ++i) {
        const float heading = Wrap(i * kDt * 400.0f * kDegree);  // 400 deg/s
        left = left || !director.Update(Scene(0, 0, 170, heading), settings).pov;
    }
    Check("spin: a fast spin is too hard", left);
}

void TestStorm() {
    // Cuts every 0.3 s: three within two seconds are too many.
    const Settings settings;
    Director director;
    director.Begin();
    bool left = false;
    for (int i = 0; i < 90; ++i) {
        const float x = static_cast<float>((i / 18) % 2) * 400.0f;
        const Decision d = director.Update(Scene(x, 0, 170, 0), settings);
        left = left || (!d.pov && d.reason == Reason::Wild);
    }
    Check("storm: too many cuts", left);
}

void TestGrace() {
    const Settings settings;
    Director director;
    director.Begin();
    for (int i = 0; i < 30; ++i) {
        director.Update(Scene(0, 0, 170, 0), settings);
    }
    Sample lost = Scene(0, 0, 170, 0);
    lost.headAge = 0.4f;
    bool kept = true;
    for (int i = 0; i < 6; ++i) {  // 0.1 s
        const Decision d = director.Update(lost, settings);
        kept = kept && d.pov;
        Near("grace: the last eye", d.eye[2], 178.0f, 0.5f);
    }
    Check("grace: a short loss keeps his eyes", kept);
    Decision d;
    for (int i = 0; i < 30; ++i) {
        d = director.Update(lost, settings);
    }
    Check("grace: a long loss goes to the screen", !d.pov && d.reason == Reason::JinStill);
    d = director.Update(Scene(0, 0, 170, 0), settings);
    Check("grace: back at once when he is posed again", d.pov && !d.entered && d.changed);
    Check("grace: two switches", director.summary().switches == 3);
}

void TestYaw() {
    Settings settings;
    Director director;
    director.Begin();
    director.Update(Scene(0, 0, 170, 0), settings);
    // He turns 50 degrees (under a cut) and stays: the view follows at most 45 deg/s.
    const float turn = 50.0f * kDegree;
    Decision d = director.Update(Scene(0, 0, 170, turn), settings);
    Check("yaw: not snapped", !d.cut && d.facing <= settings.yawRate * kDt + 1.0e-4f);
    for (int i = 0; i < 29; ++i) {
        d = director.Update(Scene(0, 0, 170, turn), settings);
    }
    Check("yaw: at most 45 deg/s", d.facing <= 0.5f * settings.yawRate + 1.0e-3f);
    for (int i = 0; i < 300; ++i) {
        d = director.Update(Scene(0, 0, 170, turn), settings);
    }
    Near("yaw: gets there", d.facing, turn, 0.01f);
    Settings fixed;
    fixed.yawRate = 0.0f;
    director.Begin();
    director.Update(Scene(0, 0, 170, 0), fixed);
    for (int i = 0; i < 300; ++i) {
        d = director.Update(Scene(0, 0, 170, turn), fixed);
    }
    Near("yaw: yaw 0 keeps the entry heading", d.facing, 0.0f, 1.0e-5f);
}

void TestEndAndRestart() {
    const Settings settings;
    Director director;
    director.Begin();
    Sample menu = Scene(0, 0, 170, 0);
    menu.menu = true;
    Decision d = director.Update(menu, settings);
    Check("menu: the screen", !d.pov && d.reason == Reason::Menu && !d.changed);
    Check("menu: first reason", director.summary().firstReason == Reason::Menu);
    d = director.Update(Scene(0, 0, 170, 0), settings);
    Check("menu: then his eyes", d.pov && d.entered);
    director.Begin();
    Check("begin: forgets the last cutscene", director.summary().switches == 0 &&
                                                  !director.everPov());
}

void TestLean() {
    const float origin[3] = {0.0f, 1.6f, 0.0f};
    float near[3] = {0.1f, 1.6f, 0.1f};
    Check("lean: a lean is kept", !ClampLean(near, origin, 35.0f) && near[0] == 0.1f);
    float far[3] = {1.0f, 1.6f, 0.0f};
    Check("lean: a walk is clamped", ClampLean(far, origin, 35.0f));
    Near("lean: to the limit", far[0], 0.35f, 1.0e-4f);
    Near("lean: height kept", far[1], 1.6f, 1.0e-4f);
}

void TestAngle() {
    // A camera at the origin facing +X.
    float camera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const float ahead[3] = {300.0f, 0.0f, 0.0f};
    const float behind[3] = {-300.0f, 0.0f, 0.0f};
    const float side[3] = {0.0f, 300.0f, 0.0f};
    Near("angle: ahead", AngleToHead(camera, ahead), 0.0f, 0.1f);
    Near("angle: behind", AngleToHead(camera, behind), 180.0f, 0.1f);
    Near("angle: to the side", AngleToHead(camera, side), 90.0f, 0.1f);
}

}  // namespace

int main() {
    TestParse();
    TestReasons();
    TestWalk();
    TestRide();
    TestCut();
    TestShake();
    TestSpin();
    TestStorm();
    TestGrace();
    TestYaw();
    TestEndAndRestart();
    TestLean();
    TestAngle();
    std::printf("cutscene_pov_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
