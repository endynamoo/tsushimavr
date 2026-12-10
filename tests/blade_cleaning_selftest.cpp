// Offline checks for the blade cleaning system (BladeCleaning.h): the flick, the arm wipe and its
// spine rule, the state per weapon and the strips. Run:
//   build\bin\blade_cleaning_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/BladeCleaning.h"
#include "game/WeaponBlood.h"

using namespace tsv;
using namespace tsv::bladeclean;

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

bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

constexpr float kDt = 1.0f / 90.0f;

Config On() { return Parse(true, ""); }

// The blade's way at `elevation` (deg, up +) and `azimuth` (deg round Z).
void Way(float elevation, float azimuth, float out[3]) {
    const float e = elevation / kDeg, a = azimuth / kDeg;
    out[0] = std::cos(e) * std::cos(a);
    out[1] = std::cos(e) * std::sin(a);
    out[2] = std::sin(e);
}

struct Motion {
    float from = 35.0f;        // elevation (deg)
    float to = -35.0f;
    float speed = 1000.0f;     // deg/s
    float azimuth = 0.0f;      // the plane it turns in
    float handSpeed = 20.0f;   // cm/s the hand moves while it turns
    bool hit = false;
    bool allowed = true;
};

// Still, then the turn, then still: every event seen, the last one kept.
struct Seen {
    int flicks = 0;
    int refused = 0;
    FlickShape shape;
    std::string why;
};

Seen Run(FlickDetector& d, const Motion& m, const Config& c, float length = 80.0f) {
    Seen s;
    FlickInput in;
    in.allowed = m.allowed;
    in.dt = kDt;
    in.length = length;
    in.hit = m.hit;
    float hand[3] = {0.0f, 0.0f, 100.0f};
    const auto step = [&](float elevation, float handMove) {
        Way(elevation, m.azimuth, in.axis);
        hand[0] += handMove * kDt;
        std::memcpy(in.hand, hand, sizeof(hand));
        const FlickEvent e = d.Update(in, c);
        if (e == FlickEvent::Flick) {
            ++s.flicks;
            s.shape = d.last();
        } else if (e == FlickEvent::Refused) {
            ++s.refused;
            s.shape = d.last();
            s.why = d.why();
        }
    };
    for (int i = 0; i < 5; ++i) step(m.from, 0.0f);
    const float way = m.to < m.from ? -1.0f : 1.0f;
    const float per = m.speed * kDt;
    float e = m.from;
    while ((way < 0.0f && e > m.to) || (way > 0.0f && e < m.to)) {
        e += way * per;
        if ((way < 0.0f && e < m.to) || (way > 0.0f && e > m.to)) e = m.to;
        step(e, m.handSpeed);
    }
    for (int i = 0; i < 5; ++i) step(m.to, 0.0f);
    return s;
}

void TestParse() {
    const Config off = Parse(false, "");
    Check("parse: no file: off", !off.on);
    const Config d = On();
    Check("parse: defaults", d.on && d.flick && d.arm && Near(d.flickSpeed, 800.0f, 0.01f) &&
                                 Near(d.flickArc, 45.0f, 0.01f) && Near(d.flickAmount, 0.8f, 1e-4f) &&
                                 Near(d.wipeAmount, 1.0f, 1e-4f));
    const Config c = Parse(true, "flick off\narm off\nflick_speed 1200 flick_arc 60, flick_amount 0.5;"
                                 " wipe_amount 0.7");
    Check("parse: flick off, arm off", !c.flick && !c.arm);
    Check("parse: numbers", Near(c.flickSpeed, 1200.0f, 0.01f) && Near(c.flickArc, 60.0f, 0.01f) &&
                                Near(c.flickAmount, 0.5f, 1e-4f) && Near(c.wipeAmount, 0.7f, 1e-4f));
    const Config lim = Parse(true, "flick_speed 10 flick_arc 999 flick_amount 0 wipe_amount 5");
    Check("parse: limits", Near(lim.flickSpeed, 300.0f, 0.01f) && Near(lim.flickArc, 150.0f, 0.01f) &&
                               Near(lim.flickAmount, 0.1f, 1e-4f) && Near(lim.wipeAmount, 1.0f, 1e-4f));
    const Config bare = Parse(true, "flick arm on");
    Check("parse: a bare word is on", bare.flick && bare.arm);
    // The wipe's own words in the same file are left alone.
    const Config wipe = Parse(true, "clean drift 14 done 0.7 rate 0.6 right 0.85 left 0 gradual probe");
    Check("parse: the wipe's words are skipped", wipe == On());
    Check("parse: a bad number keeps the default", Near(Parse(true, "flick_speed fast").flickSpeed, 800.0f, 0.01f));
}

void TestFlick() {
    const Config c = On();
    {
        FlickDetector d;
        const Seen s = Run(d, Motion{}, c);
        Check("flick: +35 to -35 at 1000 deg/s, the wrist: a flick", s.flicks == 1 && s.refused == 0);
        Check("flick: its arc about 70", Near(s.shape.arc, 70.0f, 3.0f));
        Check("flick: its peak about 1000", Near(s.shape.peak, 1000.0f, 30.0f));
        Check("flick: the tip went down", s.shape.from > 30.0f && s.shape.to < -30.0f);
        Check("flick: the wrist's share small", s.shape.wrist < 0.1f);
    }
    {
        // Mirrored per hand: the other side's plane (the left hand's cast) is the same flick.
        Motion m;
        m.azimuth = 120.0f;
        FlickDetector d;
        Check("flick: in any plane (either hand)", Run(d, m, c).flicks == 1);
        m.azimuth = -60.0f;
        FlickDetector d2;
        Check("flick: mirrored", Run(d2, m, c).flicks == 1);
    }
    {
        Motion m;
        m.speed = 400.0f;
        FlickDetector d;
        const Seen s = Run(d, m, c);
        Check("flick: slow: nothing at all", s.flicks == 0 && s.refused == 0);
    }
    {
        Motion m;
        m.from = 10.0f;
        m.to = -10.0f;
        FlickDetector d;
        const Seen s = Run(d, m, c);
        Check("flick: 20 deg: too short an arc", s.flicks == 0 && s.refused == 1 && s.why == "too short an arc");
    }
    {
        Motion m;
        m.from = 80.0f;
        m.to = -85.0f;
        m.speed = 1400.0f;
        FlickDetector d;
        const Seen s = Run(d, m, c);
        Check("flick: 165 deg: a swing", s.flicks == 0 && s.refused == 1);
    }
    {
        Motion m;
        m.from = -35.0f;
        m.to = 35.0f;
        FlickDetector d;
        const Seen s = Run(d, m, c);
        Check("flick: the tip UP: not a flick", s.flicks == 0 && s.refused == 1 &&
                                                    s.why == "the tip did not snap down");
    }
    {
        Motion m;
        m.handSpeed = 900.0f;  // the arm swung it: the hand flies with the blade
        FlickDetector d;
        const Seen s = Run(d, m, c);
        Check("flick: the arm's swing: not a flick", s.flicks == 0 && s.refused == 1 &&
                                                         s.why == "the arm swung it, not the wrist");
    }
    {
        Motion m;
        m.hit = true;
        FlickDetector d;
        const Seen s = Run(d, m, c);
        Check("flick: a swing that met something: never", s.flicks == 0 && s.refused == 1 &&
                                                              s.why == "the blade met something (a swing)");
    }
    {
        // Fast enough at its peak, but drawn out over 0.4 s: a swing.
        Config slowOk = c;
        slowOk.flickSpeed = 300.0f;
        Motion m;
        m.from = 60.0f;
        m.to = -60.0f;
        m.speed = 300.0f;
        FlickDetector d;
        const Seen s = Run(d, m, slowOk);
        Check("flick: too long for a flick", s.flicks == 0 && s.refused == 1 &&
                                                 s.why == "too long for a flick (a swing)");
    }
    {
        // Cooldown: a second flick right after the first is refused, one later counts.
        FlickDetector d;
        Motion down;
        Check("flick: first", Run(d, down, c).flicks == 1);
        FlickInput in;
        // Straight back up within the cooldown in 2 frames, then down again.
        Seen again = Run(d, down, c);  // its still frames came first: 10 frames = 0.11 s
        Check("flick: too soon after the last", again.flicks == 0 && again.why == "too soon after the last flick");
        // Wait out the cooldown.
        in.allowed = true;
        in.dt = kDt;
        Way(35.0f, 0.0f, in.axis);
        in.hand[0] = 0.0f;
        in.hand[1] = 0.0f;
        in.hand[2] = 100.0f;
        for (int i = 0; i < 60; ++i) d.Update(in, c);
        Check("flick: after the cooldown", Run(d, down, c).flicks == 1);
    }
    {
        Config off = c;
        off.flick = false;
        FlickDetector d;
        Check("flick: flick off", Run(d, Motion{}, off).flicks == 0);
        Motion m;
        m.allowed = false;
        FlickDetector d2;
        Check("flick: not allowed (a game move, wiping)", Run(d2, m, c).flicks == 0);
    }
    {
        // A bigger flick_arc refuses the owner's 70 deg; flick_speed above its peak ignores it.
        Config big = c;
        big.flickArc = 90.0f;
        FlickDetector d;
        Check("flick: flick_arc 90 refuses 70", Run(d, Motion{}, big).refused == 1);
        Config fast = c;
        fast.flickSpeed = 1500.0f;
        FlickDetector d2;
        const Seen s = Run(d2, Motion{}, fast);
        Check("flick: flick_speed 1500: 1000 is nothing", s.flicks == 0 && s.refused == 0);
    }
    {
        // A tracking gap: nothing.
        FlickDetector d;
        FlickInput in;
        in.allowed = true;
        in.dt = 0.5f;
        Way(35.0f, 0.0f, in.axis);
        in.hand[0] = in.hand[1] = 0.0f;
        in.hand[2] = 100.0f;
        d.Update(in, c);
        Way(-35.0f, 0.0f, in.axis);
        Check("flick: a gap is no turn", d.Update(in, c) == FlickEvent::None && !d.active());
        in.dt = kDt;
        in.axis[0] = NAN;
        Check("flick: NAN way: nothing", d.Update(in, c) == FlickEvent::None);
    }
    {
        // The tanto: a short blade, the same flick.
        FlickDetector d;
        Check("flick: the tanto (26 cm)", Run(d, Motion{}, c, 26.0f).flicks == 1);
    }
}

void TestState() {
    CleanState s;
    Check("state: clean at first", s.blade == 0.0f && s.hilt == 0.0f);
    s.Hit(false);
    s.Hit(false);
    Check("state: two hits", Near(s.blade, 0.7f, 1e-4f) && Near(s.hilt, 0.16f, 1e-4f) && s.hits == 2);
    s.Hit(true);
    s.Hit(true);
    Check("state: at most 1", s.blade == 1.0f && s.hilt <= 1.0f);
    s.Flick(0.8f);
    Check("state: a flick takes 80% of the blade, none of the hilt", Near(s.blade, 0.2f, 1e-4f) &&
                                                                       Near(s.hilt, 0.32f, 1e-4f));
    s.Wipe(1.0f);
    Check("state: a wipe: both 0", s.blade == 0.0f && s.hilt == 0.0f && s.wipes == 1 && s.flicks == 1);
    s.Hit(false);
    s.Wipe(0.5f);
    Check("state: half a wipe", Near(s.blade, 0.175f, 1e-4f) && Near(s.hilt, 0.04f, 1e-4f));
    s.Flick(NAN);
    Check("state: NAN amount takes nothing", Near(s.blade, 0.175f, 1e-4f));

    CleanTable t;
    t.Of(Key{0, 0}).Hit(false);
    t.Of(Key{1, 0}).Hit(true);
    Check("table: per weapon", Near(t.Of(Key{0, 0}).blade, 0.35f, 1e-4f) &&
                                   Near(t.Of(Key{1, 0}).blade, 0.5f, 1e-4f) && t.count() == 2);
    for (uintptr_t i = 1; i <= 20; ++i) t.Of(Key{2, i}).Hit(false);
    Check("table: many enemy weapons: the own blades kept", t.count() == CleanTable::kMost &&
                                                               Near(t.Of(Key{0, 0}).blade, 0.35f, 1e-4f) &&
                                                               Near(t.Of(Key{1, 0}).blade, 0.5f, 1e-4f));
    Check("table: an instance of its own", Near(t.Of(Key{2, 20}).blade, 0.35f, 1e-4f) &&
                                               t.Of(Key{2, 999}).blade == 0.0f);
}

void TestStrips() {
    const weapon::BloodProfile k = weapon::KatanaBlood();
    float z[64];
    const int n = FlickStrips(k.guardZ, k.tipZ, z, 64);
    Check("strips: the flick's start clear of the hilt", n > 5 && Near(z[0], k.guardZ + kClearOfHilt, 1e-3f));
    Check("strips: the flick's end at the tip", Near(z[n - 1], k.tipZ, 1e-3f));
    bool step = true;
    for (int i = 1; i < n - 1; ++i) step = step && Near(z[i] - z[i - 1], kFlickStep, 1e-3f);
    Check("strips: the flick's every 6 cm", step);
    Check("strips: never below the guard's clearance (the hilt keeps its blood)",
          z[0] - k.guardZ >= kClearOfHilt - 1e-3f);
    const int h = HiltStrips(k.hiltZ, k.guardZ, z, 64);
    Check("strips: the hilt's from its end to the guard", h >= 7 && Near(z[0], -20.0f, 1e-3f) &&
                                                             Near(z[h - 1], k.guardZ, 1e-3f));
    Check("strips: at most `most`", FlickStrips(k.guardZ, k.tipZ, z, 3) == 3 && HiltStrips(-20, 9, z, 2) == 2);
    Check("strips: nonsense: none", FlickStrips(10, 5, z, 8) == 0 && HiltStrips(NAN, 9, z, 8) == 0 &&
                                        FlickStrips(0, 26, z, 0) == 0);
    const weapon::BloodProfile t = weapon::TantoBlood();
    const int tn = FlickStrips(t.guardZ, t.tipZ, z, 64);
    Check("strips: the tanto's flick", tn >= 3 && Near(z[0], 7.0f, 1e-3f) && Near(z[tn - 1], 26.0f, 1e-3f));
    // A blade shorter than twice the clearance starts at its middle.
    Check("strips: a short blade starts at its middle", FlickStrips(0.0f, 10.0f, z, 8) >= 1 && Near(z[0], 5.0f, 1e-3f));
}

void TestProfiles() {
    const weapon::BloodProfile k = weapon::KatanaBlood();
    const weapon::BloodProfile t = weapon::TantoBlood();
    Check("profiles: the katana's hilt end", Near(k.hiltZ, -20.0f, 1e-4f) && k.hiltZ < k.guardZ);
    Check("profiles: the tanto's hilt end", Near(t.hiltZ, -10.0f, 1e-4f) && t.hiltZ < t.guardZ);
    Check("profiles: the edges on -Y", k.edge[1] == -1.0f && t.edge[1] == -1.0f && k.edge[2] == 0.0f);
    Check("profiles: the spots stay on the axis (edgeOff 0)", k.edgeOff == 0.0f && t.edgeOff == 0.0f);
}

void TestSpine() {
    const float axis[3] = {0.0f, 1.0f, 0.0f};
    const float blade[3] = {0.0f, 0.0f, 6.0f};
    const float arm[3] = {0.0f, 0.0f, 0.0f};  // below the blade
    const float edgeUp[3] = {0.0f, 0.0f, 1.0f};
    const float edgeDown[3] = {0.0f, 0.0f, -1.0f};
    const float edgeSide[3] = {1.0f, 0.0f, 0.0f};
    float d = 0.0f;
    Check("spine: the edge up, the arm below: the spine", SpineFacing(edgeUp, axis, blade, arm, &d) == Facing::Spine &&
                                                            Near(d, -1.0f, 1e-4f));
    Check("spine: the edge down onto the arm: the edge", SpineFacing(edgeDown, axis, blade, arm) == Facing::Edge);
    Check("spine: the flat to the arm", SpineFacing(edgeSide, axis, blade, arm) == Facing::Flat);
    const float tilt[3] = {0.5f, 0.0f, 0.866f};  // 30 deg off the spine
    Check("spine: 30 deg off: still the spine", SpineFacing(tilt, axis, blade, arm) == Facing::Spine);
    const float tilt70[3] = {0.94f, 0.0f, 0.342f};  // 70 deg off
    Check("spine: 70 deg off: the flat", SpineFacing(tilt70, axis, blade, arm) == Facing::Flat);
    // The way to the arm is taken square to the blade: along it counts nothing.
    const float along[3] = {0.0f, 30.0f, 6.0f};
    Check("spine: the arm along the blade's line: unknown", SpineFacing(edgeUp, axis, blade, along) == Facing::Unknown);
    const float frame[16] = {1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1};  // Y row is -Z: the edge (-Y) is +Z
    const float local[3] = {0.0f, -1.0f, 0.0f};
    float e[3];
    Check("spine: EdgeOf through the frame", EdgeOf(frame, local, e) && Near(e[2], 1.0f, 1e-5f));
    float s = 0, t = 0;
    const float p0[3] = {0, -10, 5}, p1[3] = {0, 10, 5}, q0[3] = {-10, 0, 0}, q1[3] = {10, 0, 0};
    Check("segments: crossing 5 apart", Near(SegmentsApart(p0, p1, q0, q1, &s, &t), 5.0f, 1e-4f) &&
                                             Near(s, 0.5f, 1e-4f) && Near(t, 0.5f, 1e-4f));
}

// The left arm lying along X at Y 20 (bicep 0 to 30, forearm 30 to 54); the blade across it, over
// it (Z), drawn along its own line (Y) by `d`.
ArmInput Across(float d, float x, bool spineDown, float height = kBicepRadius + kBladeHalf + 1.0f) {
    ArmInput in;
    in.allowed = true;
    in.dt = kDt;
    in.guardZ = 9.0f;
    in.tipZ = 85.6f;
    const float length = in.tipZ - in.guardZ;
    const float y0 = 20.0f - d;
    in.guard[0] = x;
    in.guard[1] = y0;
    in.guard[2] = height;
    in.tip[0] = x;
    in.tip[1] = y0 + length;
    in.tip[2] = height;
    in.edge[0] = 0.0f;
    in.edge[1] = 0.0f;
    in.edge[2] = spineDown ? 1.0f : -1.0f;
    in.armKnown = true;
    const float sh[3] = {0, 20, 0}, el[3] = {30, 20, 0}, wr[3] = {54, 20, 0};
    std::memcpy(in.shoulder, sh, sizeof(sh));
    std::memcpy(in.elbow, el, sizeof(el));
    std::memcpy(in.wrist, wr, sizeof(wr));
    return in;
}

void TestArm() {
    const Config c = On();
    {
        ArmWiper w;
        int touches = 0, strips = 0, dones = 0;
        for (float d = 10.0f; d <= 50.0f; d += 1.0f) {
            const ArmEvent e = w.Update(Across(d, 15.0f, true), c);
            touches += e == ArmEvent::Touch;
            strips += e == ArmEvent::Strip;
            dones += e == ArmEvent::Done;
        }
        Check("arm: the spine drawn over the bicep: one wipe", touches == 1 && dones == 1);
        Check("arm: strips as it slides", strips >= 8);
        Check("arm: on the bicep", w.bicep());
        // Held there, more sliding: nothing until it has been clear of the arm.
        int more = 0;
        for (float d = 50.0f; d >= 5.0f; d -= 1.0f) more += w.Update(Across(d, 15.0f, true), c) == ArmEvent::Done;
        Check("arm: one wipe a stroke", more == 0);
        for (int i = 0; i < 40; ++i) w.Update(Across(30.0f, 15.0f, true, 40.0f), c);  // lifted off
        for (float d = 10.0f; d <= 50.0f; d += 1.0f) more += w.Update(Across(d, 15.0f, true), c) == ArmEvent::Done;
        Check("arm: clear of it, then again", more == 1);
    }
    {
        ArmWiper w;
        int dones = 0, edges = 0;
        for (float d = 10.0f; d <= 50.0f; d += 1.0f) {
            const ArmEvent e = w.Update(Across(d, 40.0f, false), c);
            dones += e == ArmEvent::Done;
            edges += e == ArmEvent::EdgeIn;
        }
        Check("arm: the EDGE to the forearm: never a wipe", dones == 0);
        Check("arm: the edge said once", edges == 1);
        Check("arm: on the forearm", !w.bicep());
    }
    {
        ArmWiper w;
        int dones = 0;
        for (float d = 10.0f; d <= 50.0f; d += 1.0f) dones += w.Update(Across(d, 40.0f, true), c) == ArmEvent::Done;
        Check("arm: the spine on the forearm: a wipe", dones == 1);
    }
    {
        ArmWiper w;
        int dones = 0, lost = 0;
        for (float d = 10.0f; d <= 30.0f; d += 1.0f) dones += w.Update(Across(d, 15.0f, true), c) == ArmEvent::Done;
        for (int i = 0; i < 30; ++i) lost += w.Update(Across(30.0f, 15.0f, true, 40.0f), c) == ArmEvent::Lost;
        Check("arm: too short a stroke, lifted: lost, no wipe", dones == 0 && lost == 1);
    }
    {
        ArmWiper w;
        int dones = 0;
        for (float d = 10.0f; d <= 50.0f; d += 1.0f) dones += w.Update(Across(d, 15.0f, true, 20.0f), c) == ArmEvent::Done;
        Check("arm: above the arm, not on it: nothing", dones == 0 && !w.touching());
    }
    {
        ArmWiper w;
        int dones = 0;
        // Still on the arm: no travel, no wipe (a guard against the arm).
        for (int i = 0; i < 200; ++i) dones += w.Update(Across(20.0f, 15.0f, true), c) == ArmEvent::Done;
        Check("arm: resting on the arm: nothing", dones == 0 && w.touching());
    }
    {
        Config off = c;
        off.arm = false;
        ArmWiper w;
        int dones = 0;
        for (float d = 10.0f; d <= 50.0f; d += 1.0f) dones += w.Update(Across(d, 15.0f, true), off) == ArmEvent::Done;
        Check("arm: arm off", dones == 0);
        ArmInput in = Across(20.0f, 15.0f, true);
        in.armKnown = false;
        Check("arm: no arm: nothing", w.Update(in, c) == ArmEvent::None);
    }
}

}  // namespace

int main() {
    TestParse();
    TestFlick();
    TestState();
    TestStrips();
    TestProfiles();
    TestSpine();
    TestArm();
    std::printf("blade_cleaning_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
