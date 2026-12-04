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

// Without the dwell or the wait for a new shot: each rule on its own.
Settings NoDwell() {
    Settings s;
    s.dwellSeconds = 0.0f;
    s.stayShot = 0.0f;
    s.returnSeconds = 0.4f;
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
    Check("parse: defaults leave at 12 m, back at 9 m after 1.5 s, dwell 3 s, very far 40 m",
          s.maxDistance == 1200.0f && s.returnDistance == 900.0f && s.returnSeconds == 1.5f &&
              s.dwellSeconds == 3.0f && s.farNow == 4000.0f && s.stayShot == 20.0f);
    Check("parse: distance", ParseLine("distance 1500", &s) && s.maxDistance == 1500.0f &&
                                 s.returnDistance == 1125.0f);
    Check("parse: return", ParseLine("return 1000", &s) && s.returnDistance == 1000.0f);
    Check("parse: return at most the distance",
          ParseLine("return 3000", &s) && s.returnDistance == 1500.0f);
    Check("parse: wait", ParseLine("wait 1.5", &s) && s.returnSeconds == 1.5f);
    Check("parse: too long a wait", !ParseLine("wait 60", &s) && s.returnSeconds == 1.5f);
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
    s.camera[0] = 1560.0f;  // bout 131's shot at 96 s: the frame rate fell by a third
    Check("reason: far from the shot", HardReason(s, settings) == Reason::JinFar);
    s.camera[0] = 1160.0f;  // bout 131's first shot (11.6 m, behind him) stays in his eyes
    Check("reason: 11.6 m is near enough", HardReason(s, settings) == Reason::Pov);
    s.head[0] = NAN;
    Check("reason: a torn read is far", HardReason(s, settings) == Reason::JinFar);
    for (int r = 0; r <= static_cast<int>(Reason::Dwell); ++r) {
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
    const Settings settings = NoDwell();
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
    const Settings settings = NoDwell();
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
    const Settings settings = NoDwell();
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

// A shot moved `metres` from his head (along +X), Jin standing still.
Sample ShotAt(float metres) {
    Sample s = Scene(0, 0, 170, 0);
    s.camera[0] = metres * 100.0f;
    return s;
}

void TestFarShot() {
    const Settings settings = NoDwell();
    Director director;
    director.Begin();
    for (int i = 0; i < 30; ++i) {
        director.Update(ShotAt(5.0f), settings);
    }
    Check("far: in his eyes with a shot 5 m off", director.Update(ShotAt(5.0f), settings).pov);
    // Bout 131 at 96 s: the shot cut to 15.6 m. The game's camera at once.
    Decision d = director.Update(ShotAt(15.6f), settings);
    Check("far: a cut to 15.6 m leaves at once", !d.pov && d.changed);
    Check("far: its reason", d.reason == Reason::JinFar);
    Check("far: counted", director.summary().farShots == 1);
    // The shot drifts back in (12.8, 11.7, 10.8 m): still the game's camera (hysteresis).
    bool stayed = true;
    const float drift[] = {12.8f, 11.7f, 10.8f, 9.8f, 9.1f};
    for (float m : drift) {
        for (int i = 0; i < 60; ++i) {
            stayed = stayed && !director.Update(ShotAt(m), settings).pov;
        }
    }
    Check("far: not back between 12 and 9 m", stayed);
    // Within 9 m: back after the wait (0.4 s), not before.
    int images = 0;
    while (!director.Update(ShotAt(8.9f), settings).pov && images < 600) {
        ++images;
    }
    Near("far: back after the wait within 9 m", images * kDt, settings.returnSeconds, 2.0f * kDt);
    // A shot that flickers across 9 m does not bring it back.
    director.Update(ShotAt(20.0f), settings);
    bool flicker = true;
    for (int i = 0; i < 120; ++i) {
        flicker = flicker && !director.Update(ShotAt(i % 10 == 0 ? 10.0f : 8.0f), settings).pov;
    }
    Check("far: a shot flickering across 9 m stays away", flicker);
    Check("far: counted again", director.summary().farShots == 2);
    // A torn read (NaN) does not count as a far shot by itself: it is HardReason's.
    Director other;
    other.Begin();
    other.Update(ShotAt(3.0f), settings);
    Sample torn = ShotAt(3.0f);
    torn.head[0] = NAN;
    other.Update(torn, settings);
    Check("far: a torn read is no far shot", !other.away());
    // A cutscene that starts far waits for the shot to come near.
    Director late;
    late.Begin();
    Check("far: starts far", !late.Update(ShotAt(130.0f), settings).pov);
    Check("far: 11 m is not near enough after a far start",
          !late.Update(ShotAt(11.0f), settings).pov);
    // Its own settings: a 25 m limit (the old one) keeps 15.6 m in his eyes.
    Settings old;
    ParseLine("distance 2500", &old);
    Director wide;
    wide.Begin();
    wide.Update(ShotAt(5.0f), old);
    Check("far: distance 2500 keeps 15.6 m", wide.Update(ShotAt(15.6f), old).pov);
}

// Runs `seconds` of a shot `metres` off; returns the images that were in his eyes.
int Run(Director& director, const Settings& settings, float metres, float seconds,
        int* switches = nullptr) {
    int pov = 0;
    const int images = static_cast<int>(seconds / kDt + 0.5f);
    for (int i = 0; i < images; ++i) {
        const Decision d = director.Update(ShotAt(metres), settings);
        pov += d.pov ? 1 : 0;
        if (switches && d.changed) ++*switches;
    }
    return pov;
}

void TestDwell() {
    const Settings settings;
    // A far shot within the dwell waits it out in his eyes, then goes.
    Director a;
    a.Begin();
    Run(a, settings, 5.0f, 1.0f);
    Check("dwell: a 15.6 m shot 1 s in stays in his eyes for now",
          Run(a, settings, 15.6f, 1.9f) == static_cast<int>(1.9f / kDt + 0.5f));
    int switches = 0;
    const int stayed = Run(a, settings, 15.6f, 1.0f, &switches);
    Check("dwell: ... and leaves at 3 s", switches == 1 && stayed > 0 && stayed < 15);
    Check("dwell: counted as delayed", a.summary().delayed == 1 && a.summary().farShots == 1);
    // A very far shot (over 40 m) goes at once.
    Director b;
    b.Begin();
    Run(b, settings, 5.0f, 1.0f);
    Check("dwell: a 130 m shot goes at once", !b.Update(ShotAt(130.0f), settings).pov);
    // Comfort goes at once too.
    Director c;
    c.Begin();
    Run(c, settings, 3.0f, 0.5f);
    bool shaken = false;
    for (int i = 0; i < 60 && !shaken; ++i) {
        Sample s = ShotAt(3.0f);
        s.head[0] = (static_cast<int>(i * kDt * 10.0f) % 2) ? 20.0f : -20.0f;
        shaken = !c.Update(s, settings).pov;
    }
    Check("dwell: a hard shake leaves within the dwell", shaken);
    // A far shot that is over before the dwell is: never left, and counted as avoided.
    Director d;
    d.Begin();
    Run(d, settings, 5.0f, 1.0f);
    Run(d, settings, 15.0f, 1.0f);
    Check("dwell: a short far shot is ridden out", Run(d, settings, 5.0f, 3.0f) ==
                                                       static_cast<int>(3.0f / kDt + 0.5f));
    Check("dwell: counted as avoided", d.summary().avoided == 1 &&
                                           d.summary().switches == 1);
    // Back from the screen: a near shot shorter than the wait (1 s) does not come back.
    Director e;
    e.Begin();
    Run(e, settings, 5.0f, 4.0f);
    Run(e, settings, 30.0f, 4.0f);  // left at once (4 s in: no dwell)
    Check("dwell: a 1.4 s near shot (bout 133, 94 s) stays on the screen",
          Run(e, settings, 2.0f, 1.4f) == 0);
    Run(e, settings, 30.0f, 4.0f);
    Check("dwell: a 3 s near shot comes back after the wait",
          Run(e, settings, 2.0f, 3.0f) ==
              static_cast<int>((3.0f - settings.returnSeconds) / kDt + 0.5f));
    Check("dwell: no two switches closer than 3 s", e.summary().closest >= 3.0f);
    // Left in the middle of a shot (it drifts out past 12 m): not back while the same shot
    // drifts in again, but at the game's next shot.
    Director f;
    f.Begin();
    Run(f, settings, 5.0f, 4.0f);
    Decision last;
    for (int i = 0; i <= 120; ++i) {  // 5 m to 15 m in 2 s
        last = f.Update(ShotAt(5.0f + i * (10.0f / 120.0f)), settings);
    }
    Check("dwell: a drifting shot leaves", !last.pov && last.reason == Reason::JinFar);
    bool held = true;
    Reason why = Reason::Pov;
    for (int i = 0; i <= 240; ++i) {  // back to 3 m in 2 s, then 2 s there
        const float m = i < 120 ? 15.0f - i * (12.0f / 120.0f) : 3.0f;
        const Decision g = f.Update(ShotAt(m), settings);
        held = held && !g.pov;
        why = g.reason;
    }
    Check("dwell: the same shot drifting back stays on the screen", held);
    Check("dwell: its reason", why == Reason::Dwell);
    int images = 0;
    while (!f.Update(ShotAt(6.5f), settings).pov && images < 600) {  // a cut to a new shot
        ++images;
    }
    // It has been near for over the wait already: the new shot is back in his eyes at once.
    Check("dwell: the next shot is back in his eyes", images == 0);
    Check("dwell: the new shot is seen", f.summary().shots >= 1);
    // A Jin lost within the dwell keeps the last eye.
    Director g;
    g.Begin();
    Run(g, settings, 3.0f, 0.5f);
    Sample lost = ShotAt(3.0f);
    lost.headAge = 0.4f;
    bool kept = true;
    for (int i = 0; i < 60; ++i) kept = kept && g.Update(lost, settings).pov;
    Check("dwell: a lost Jin keeps the last eye through the dwell", kept);
    Run(g, settings, 3.0f, 3.0f);
    Decision gone;
    for (int i = 0; i < 30; ++i) gone = g.Update(lost, settings);
    Check("dwell: after it, a lost Jin goes to the screen", !gone.pov);
    // dwell 0 in the file: as before.
    Settings none;
    Check("dwell: parse", ParseLine("dwell 0", &none) && none.dwellSeconds == 0.0f &&
                              ParseLine("veryfar 6000", &none) && none.farNow == 6000.0f &&
                              ParseLine("shot 0", &none) && none.stayShot == 0.0f &&
                              !ParseLine("dwell 99", &none));
}

void TestFade() {
    Near("fade: dark at once", EntryFade(0.0f), 1.0f, 1e-6f);
    Near("fade: held", EntryFade(kFadeHoldMs - 1.0f), 1.0f, 1e-6f);
    Near("fade: halfway", EntryFade((kFadeHoldMs + kFadeEndMs) * 0.5f), 0.5f, 1e-4f);
    Near("fade: clear at the end", EntryFade(kFadeEndMs), 0.0f, 1e-6f);
    Near("fade: clear long after", EntryFade(5000.0f), 0.0f, 1e-6f);
    Near("fade: never before", EntryFade(-5.0f), 0.0f, 1e-6f);
}

void TestArmParse() {
    ArmSettings a;
    Check("arms: no number keeps the defaults", ParseArms("", &a) && a.share == 0.5f);
    Check("arms: a share", ParseArms("0.7", &a) && a.share == 0.7f);
    Check("arms: off", ParseArms("0\r\n", &a) && a.share == 0.0f);
    Check("arms: share and speeds", ParseArms("0.5 10 60", &a) && a.calmSpeed == 10.0f &&
                                        a.busySpeed == 60.0f);
    ArmSettings untouched;
    Check("arms: too big a share", !ParseArms("1.5", &untouched));
    Check("arms: two numbers", !ParseArms("0.5 10", &untouched));
    Check("arms: busy below calm", !ParseArms("0.5 60 10", &untouched));
    Check("arms: bad ones change nothing", untouched.share == 0.5f &&
                                               untouched.busySpeed == ArmSettings().busySpeed);
    Near("arms: calm share", CalmShare(5.0f, ArmSettings()), 0.5f, 1e-6f);
    Near("arms: busy share", CalmShare(200.0f, ArmSettings()), 0.0f, 1e-6f);
    const ArmSettings d;
    Near("arms: halfway share", CalmShare((d.calmSpeed + d.busySpeed) * 0.5f, d), 0.25f, 1e-4f);
}

// The game's wrist about the shoulder at time t: still, idle sway, or a gesture.
void Wrist(float t, float amplitude, float hz, float out[3]) {
    out[0] = 20.0f + amplitude * std::sin(6.2831853f * hz * t);
    out[1] = 10.0f;
    out[2] = -45.0f;
}

void TestArms() {
    const ArmSettings settings;
    ArmBlend arm;
    float wrist[3];
    float share = 0.0f;
    // Standing: a breathing sway of 1 cm at 0.3 Hz (2 cm/s).
    for (int i = 0; i < 180; ++i) {
        Wrist(i * kDt, 1.0f, 0.3f, wrist);
        share = arm.Update(wrist, true, true, kDt, settings);
    }
    Near("arms: standing gives the player the share", share, settings.share, 0.02f);
    // It comes in slowly: a quarter second in, well under the share.
    ArmBlend fresh;
    for (int i = 0; i < 15; ++i) {
        Wrist(i * kDt, 1.0f, 0.3f, wrist);
        share = fresh.Update(wrist, true, true, kDt, settings);
    }
    Check("arms: comes in slowly", share > 0.05f && share < 0.3f);
    // A gesture (20 cm at 1.5 Hz: up to 190 cm/s): the scene takes the arm back at once.
    float most = 0.0f;
    for (int i = 0; i < 60; ++i) {
        Wrist(3.0f + i * kDt, 20.0f, 1.5f, wrist);
        share = arm.Update(wrist, true, true, kDt, settings);
        if (i >= 20) most = std::fmax(most, share);
    }
    Check("arms: a gesture is the scene's", most < 0.02f && arm.busy());
    // Still again: held for holdSeconds, then back slowly.
    Wrist(4.0f, 0.0f, 0.0f, wrist);
    for (int i = 0; i < 30; ++i) {
        share = arm.Update(wrist, true, true, kDt, settings);
    }
    Check("arms: held a little after the gesture", share < 0.02f);
    for (int i = 0; i < 180; ++i) {
        share = arm.Update(wrist, true, true, kDt, settings);
    }
    Near("arms: back after the hold", share, settings.share, 0.03f);
    // The controller lost, or the view out of his eyes: none, quickly.
    for (int i = 0; i < 20; ++i) {
        share = arm.Update(wrist, false, true, kDt, settings);
    }
    Check("arms: an untracked hand lets go", share < 0.01f);
    ArmBlend out;
    for (int i = 0; i < 120; ++i) {
        share = out.Update(wrist, true, false, kDt, settings);
    }
    Check("arms: never outside his eyes", share == 0.0f);
    // Off: 0.
    ArmSettings off;
    ParseArms("0", &off);
    ArmBlend none;
    for (int i = 0; i < 120; ++i) {
        share = none.Update(wrist, true, true, kDt, off);
    }
    Check("arms: share 0 is off", share == 0.0f);
    // A gap (no image for a second) starts it over from the scene.
    share = arm.Update(wrist, true, true, 1.0f, settings);
    Check("arms: a gap starts over", share == 0.0f);
    // A torn read.
    float torn[3] = {NAN, 0.0f, 0.0f};
    Check("arms: a torn read is none", arm.Update(torn, true, true, kDt, settings) == 0.0f);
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
    TestFarShot();
    TestDwell();
    TestFade();
    TestArmParse();
    TestArms();
    std::printf("cutscene_pov_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
