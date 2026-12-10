// Offline checks for the arm-swing sprint (src/game/ArmSprint.h, docs/ARM-SWING-SPRINT.md): the
// file's words, the detector on made-up arms (running swings at several cadences, one-hand sword
// swings, two hands together, idle, walking in the room, riding, the fists, a strike), the speed
// mapping, the stick merge, the L3 clicker and the step past the sprint.
//
//   build\bin\arm_sprint_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "game/ArmSprint.h"

using namespace tsv::armsprint;

namespace {

int g_checks = 0;
int g_failed = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}

constexpr float kPi = 3.14159265f;
constexpr float kDt = 1.0f / 90.0f;

// One made-up player: the head at 1.6 m, the hands at the hips' height either side. Each hand
// moves `p` metres along its own axis (forward-up for a running pump, unless `axis` says).
struct Arms {
    float headX = 0.0f, headZ = 0.0f;
    float left[3] = {-0.22f, 1.05f, -0.1f};
    float right[3] = {0.22f, 1.05f, -0.1f};
};

// The pump axis: forward (-Z) and up, turned `turn` radians to the left in the floor's plane.
void PumpAxis(float turn, float out[3]) {
    out[0] = -std::sin(turn) * 0.70710678f;
    out[1] = 0.70710678f;
    out[2] = -std::cos(turn) * 0.70710678f;
}

Frame MakeFrame(const Arms& a, float pl, float pr, const float axisL[3], const float axisR[3]) {
    Frame f;
    f.dt = kDt;
    f.tracked[0] = f.tracked[1] = f.headTracked = true;
    f.head[0] = a.headX;
    f.head[1] = 1.6f;
    f.head[2] = a.headZ;
    for (int i = 0; i < 3; ++i) {
        f.hand[0][i] = a.left[i] + axisL[i] * pl;
        f.hand[1][i] = a.right[i] + axisR[i] * pr;
    }
    f.hand[0][0] += a.headX;
    f.hand[1][0] += a.headX;
    f.hand[0][2] += a.headZ;
    f.hand[1][2] += a.headZ;
    return f;
}

struct Run {
    Reading last;
    int activeFrames = 0;
    float firstActive = -1.0f;
    float mostEffort = 0.0f;
    float meanEffort = 0.0f;  // over the last second
    float mostStick = 0.0f;
    float mostStretch = 1.0f;
    bool sprint = false;
};

// Runs `seconds` of opposite-phase pumps at `hz` with amplitude `amp` (m), with the frame's
// gates set by `gates`.
template <typename Gates>
Run RunArms(Detector& d, const Config& c, float hz, float amp, float seconds, Gates gates,
            float turn = 0.0f, float phase = kPi, float ampRight = -1.0f, float* time = nullptr) {
    Arms a;
    float axis[3];
    PumpAxis(turn, axis);
    Run r;
    float t = time ? *time : 0.0f;
    const int frames = static_cast<int>(seconds / kDt);
    bool wasSprint = false;
    float sum = 0.0f;
    int counted = 0;
    for (int i = 0; i < frames; ++i, t += kDt) {
        const float pl = amp * std::sin(2.0f * kPi * hz * t);
        const float pr = (ampRight < 0.0f ? amp : ampRight) * std::sin(2.0f * kPi * hz * t + phase);
        Frame f = MakeFrame(a, pl, pr, axis, axis);
        gates(f);
        r.last = d.Update(f, c);
        if (r.last.active) {
            ++r.activeFrames;
            if (r.firstActive < 0.0f) r.firstActive = static_cast<float>(i) * kDt;
        }
        r.mostEffort = std::fmax(r.mostEffort, r.last.effort);
        const Speed s = Map(r.last.active ? r.last.effort : d.tail(), r.last.active, wasSprint,
                            c.max, c.curve);
        wasSprint = s.sprint;
        r.sprint = r.sprint || s.sprint;
        r.mostStick = std::fmax(r.mostStick, s.stick);
        r.mostStretch = std::fmax(r.mostStretch, s.stretch);
        if (static_cast<float>(i) * kDt >= seconds - 1.0f) {
            sum += r.last.effort;
            ++counted;
        }
    }
    r.meanEffort = counted ? sum / static_cast<float>(counted) : 0.0f;
    if (time) *time = t;
    return r;
}

auto NoGates = [](Frame&) {};

void TestParse() {
    Config c = Parse(false, "");
    Check("no file: on, max 2, curve 1, head", c.on && !c.probe && c.max == 2.0f &&
                                                    c.curve == 1.0f &&
                                                    c.direction == Direction::Head && c.Acts());
    c = Parse(true, "");
    Check("an empty file: on", c.on && c.Acts());
    c = Parse(true, "off\n");
    Check("off", !c.on && !c.Runs());
    c = Parse(true, "probe\n");
    Check("probe: runs, does not act", c.Runs() && !c.Acts());
    c = Parse(true, "on\nmax 1.4\ncurve 1.5\nmin_cadence 1.1\nsensitivity 1.5\ndirection hands\n");
    Check("the words", c.Acts() && std::fabs(c.max - 1.4f) < 1e-4f &&
                           std::fabs(c.curve - 1.5f) < 1e-4f &&
                           std::fabs(c.minCadence - 1.1f) < 1e-4f &&
                           std::fabs(c.sensitivity - 1.5f) < 1e-4f &&
                           c.direction == Direction::Hands);
    c = Parse(true, "MAX 9 direction stick sensitivity 0");
    Check("clamped, upper case, one line", c.max == kMaxMost && c.direction == Direction::Stick &&
                                               c.sensitivity == kSensitivityLeast);
    c = Parse(true, "curve 9");
    Check("curve clamped high", c.curve == kCurveMost);
    c = Parse(true, "curve 0.1 max 0.5");
    Check("curve and max clamped low", c.curve == kCurveLeast && c.max == kMaxLeast);
    Check("a curve changes the config", Parse(true, "curve 2") != Parse(false, ""));
    c = Parse(true, "max probe");
    Check("a word where a number should be is read as a word", c.probe && c.max == kMaxDefault);
    char text[256];
    Describe(Parse(true, "probe"), text, sizeof(text));
    Check("describe names the probe", std::string(text).find("PROBE") != std::string::npos);
}

void TestCadences() {
    const Config c;
    // Several cadences and amplitudes, from a jog's arms to an all-out sprint.
    struct Case {
        float hz, amp;
    } cases[] = {{1.0f, 0.15f}, {1.5f, 0.2f}, {2.0f, 0.25f}, {2.6f, 0.3f}};
    float lastEffort = -1.0f, lastStretch = 0.0f;
    bool rising = true;
    char name[160];
    for (const Case& k : cases) {
        Detector d;
        const Run r = RunArms(d, c, k.hz, k.amp, 4.0f, NoGates);
        std::snprintf(name, sizeof(name),
                      "%.1f Hz, %.2f m: on within 1.5 s (%.2f s), effort %.2f, stick %.2f, "
                      "stretch %.2f, cadence %.2f Hz",
                      k.hz, k.amp, r.firstActive, r.meanEffort, r.mostStick, r.mostStretch,
                      r.last.cadence);
        Check(name, r.last.active && r.firstActive >= 0.0f && r.firstActive < 1.5f &&
                        std::fabs(r.last.cadence - k.hz) < 0.25f * k.hz);
        rising = rising && r.meanEffort > lastEffort && r.mostStretch >= lastStretch;
        lastEffort = r.meanEffort;
        lastStretch = r.mostStretch;
    }
    Check("faster, bigger arms: more effort and never less speed", rising);
    {
        Detector d;
        const Run r = RunArms(d, c, 1.0f, 0.15f, 4.0f, NoGates);
        Check("a jog's arms walk or run Jin, no sprint", r.last.active && !r.sprint &&
                                                             r.mostStick >= kWalkStick &&
                                                             r.mostStretch == 1.0f);
    }
    {
        Detector d;
        const Run r = RunArms(d, c, 2.6f, 0.3f, 4.0f, NoGates);
        Check("all-out arms: the sprint, up to max x2 (the default)",
              r.sprint && r.mostStretch > 1.85f && r.mostStretch <= 2.0f + 1e-4f);
    }
    {
        Detector d;
        Config more = c;
        more.max = 1.4f;
        const Run r = RunArms(d, more, 2.6f, 0.3f, 4.0f, NoGates);
        Check("max 1.4: up to x1.4", r.mostStretch > 1.36f && r.mostStretch <= 1.4f + 1e-4f);
    }
    {
        Detector d;
        Config keen = c;
        keen.sensitivity = 2.0f;
        Detector d2;
        const Run base = RunArms(d2, c, 1.2f, 0.15f, 4.0f, NoGates);
        const Run r = RunArms(d, keen, 1.2f, 0.15f, 4.0f, NoGates);
        Check("sensitivity 2: the same arms give more effort", r.meanEffort > base.meanEffort + 0.1f);
    }
    {
        Detector d;
        const Run r = RunArms(d, c, 0.5f, 0.4f, 5.0f, NoGates);
        Check("slower than min_cadence (0.5 Hz, big): no sprint", r.activeFrames == 0 &&
                                                                     r.mostStick == 0.0f);
    }
    {
        Detector d;
        Config slow = c;
        slow.minCadence = 0.45f;
        const Run r = RunArms(d, slow, 0.5f, 0.4f, 5.0f, NoGates);
        Check("min_cadence 0.45: the same 0.5 Hz arms move him", r.last.active);
    }
}

void TestStops() {
    const Config c;
    Detector d;
    float t = 0.0f;
    RunArms(d, c, 2.0f, 0.25f, 3.0f, NoGates, 0.0f, kPi, -1.0f, &t);
    const Run still = RunArms(d, c, 2.0f, 0.0f, 1.0f, NoGates, 0.0f, kPi, -1.0f, &t);
    Check("arms stop: off within a second", !still.last.active);
    Check("... and the stick has faded out", d.tail() < 0.05f);
    const Run back = RunArms(d, c, 2.0f, 0.25f, 3.0f, NoGates, 0.0f, kPi, -1.0f, &t);
    Check("arms again: on again", back.last.active);
}

void TestFalsePositives() {
    const Config c;
    {
        Detector d;
        Arms a;
        float axis[3], still[3] = {0, 0, 0};
        PumpAxis(0.0f, axis);
        // A sword hand cutting back and forth on a diagonal, the other still: one hand.
        const float diag[3] = {0.6f, 0.6f, -0.5f};
        int active = 0;
        Reading r;
        for (int i = 0; i < 360; ++i) {
            const float t = static_cast<float>(i) * kDt;
            Frame f = MakeFrame(a, 0.0f, 0.5f * std::sin(2.0f * kPi * 1.2f * t), still, diag);
            f.bladeInHand = true;
            r = d.Update(f, c);
            active += r.active ? 1 : 0;
        }
        Check("one-hand sword swings: no sprint", active == 0);
        Check("... named one hand", r.gate == Gate::OneHand || r.gate == Gate::Idle);
        (void)axis;
    }
    {
        Detector d;
        // A small off-hand sway with the sword hand's big swings: still one hand.
        const Run r = RunArms(d, c, 1.4f, 0.04f, 4.0f, NoGates, 0.0f, kPi, 0.45f);
        Check("a big sword swing with a little sway of the other hand: no sprint",
              r.activeFrames == 0);
    }
    {
        Detector d;
        // Both hands together (a two-handed cut, over and over): same phase.
        const Run r = RunArms(d, c, 1.5f, 0.3f, 4.0f, NoGates, 0.0f, 0.0f);
        Check("two hands cutting together: no sprint", r.activeFrames == 0 &&
                                                          r.last.gate == Gate::SamePhase);
    }
    {
        Detector d;
        Arms a;
        float axis[3];
        PumpAxis(0.0f, axis);
        std::srand(7);
        int active = 0;
        Reading r;
        for (int i = 0; i < 450; ++i) {
            const float nl = (static_cast<float>(std::rand() % 1000) / 1000.0f - 0.5f) * 0.006f;
            const float nr = (static_cast<float>(std::rand() % 1000) / 1000.0f - 0.5f) * 0.006f;
            r = d.Update(MakeFrame(a, nl, nr, axis, axis), c);
            active += r.active ? 1 : 0;
        }
        Check("idle hands (tracking noise): no sprint", active == 0 && r.gate == Gate::Idle);
    }
    {
        Detector d;
        Arms a;
        float axis[3];
        PumpAxis(0.0f, axis);
        // Walking in the room at 1.4 m/s with a natural small arm sway (opposite phase).
        int active = 0;
        for (int i = 0; i < 450; ++i) {
            const float t = static_cast<float>(i) * kDt;
            a.headZ = -1.4f * t;
            const float p = 0.05f * std::sin(2.0f * kPi * 0.9f * t);
            active += d.Update(MakeFrame(a, p, -p, axis, axis), c).active ? 1 : 0;
        }
        Check("walking in the room with a natural arm sway: no sprint", active == 0);
    }
    struct GateCase {
        const char* name;
        Gate gate;
        void (*set)(Frame&);
    } gates[] = {
        {"riding: no sprint", Gate::NotFoot, [](Frame& f) { f.riding = true; }},
        {"climbing (not on foot): no sprint", Gate::NotFoot, [](Frame& f) { f.onFoot = false; }},
        {"Mushin's focus: no sprint", Gate::Mushin, [](Frame& f) { f.mushin = true; }},
        {"a menu: no sprint", Gate::Menu, [](Frame& f) { f.blocked = true; }},
        {"the fist stance (one-two punches): no sprint", Gate::Fists,
         [](Frame& f) { f.fists = true; }},
        {"the bow held: no sprint", Gate::Bow, [](Frame& f) { f.bow = true; }},
        {"a blade in hand in a fight: no sprint", Gate::FightBlade,
         [](Frame& f) { f.bladeInHand = f.fight = true; }},
    };
    for (const GateCase& g : gates) {
        Detector d;
        const Run r = RunArms(d, c, 2.0f, 0.25f, 3.0f, g.set);
        Check(g.name, r.activeFrames == 0 && r.mostStick == 0.0f && r.last.gate == g.gate);
    }
    {
        Detector d;
        const Run r = RunArms(d, c, 2.0f, 0.25f, 3.0f, [](Frame& f) { f.bladeInHand = true; });
        Check("a blade in hand out of a fight: running arms still sprint", r.last.active);
    }
    {
        // Running arms, then a strike with the blade (a hand at 6 m/s): off at once, back after.
        Detector d;
        Arms a;
        float axis[3];
        PumpAxis(0.0f, axis);
        float t = 0.0f;
        RunArms(d, c, 2.0f, 0.25f, 2.0f, [](Frame& f) { f.bladeInHand = true; }, 0.0f, kPi,
                -1.0f, &t);
        Frame f = MakeFrame(a, 0.0f, 0.0f, axis, axis);
        f.bladeInHand = true;
        d.Update(f, c);
        f.hand[1][0] += 6.0f * kDt;  // the right hand strikes sideways
        const Reading hit = d.Update(f, c);
        Check("a strike with the blade: off at once", !hit.active && hit.gate == Gate::Strike);
        const Run after = RunArms(d, c, 2.0f, 0.25f, 2.5f,
                                  [](Frame& g) { g.bladeInHand = true; }, 0.0f, kPi, -1.0f, &t);
        Check("... and running arms sprint again after it", after.last.active);
    }
    {
        Detector d;
        Config off;
        off.on = false;
        const Run r = RunArms(d, off, 2.0f, 0.25f, 3.0f, NoGates);
        Check("off: nothing", r.activeFrames == 0 && r.last.gate == Gate::Off);
        Detector p;
        Config probe;
        probe.probe = true;
        const Run q = RunArms(p, probe, 2.0f, 0.25f, 3.0f, NoGates);
        Check("probe: the detector runs (the game gets nothing: Acts false)",
              q.last.active && !probe.Acts());
    }
    {
        Detector d;
        Arms a;
        float axis[3];
        PumpAxis(0.0f, axis);
        Frame f = MakeFrame(a, 0.0f, 0.0f, axis, axis);
        f.tracked[0] = false;
        Check("a hand not tracked: off", d.Update(f, c).gate == Gate::NoTrack);
    }
}

void TestSwingWay() {
    const Config c;
    Detector d;
    const Run r = RunArms(d, c, 2.0f, 0.25f, 3.0f, NoGates, 0.5f);
    char name[120];
    std::snprintf(name, sizeof(name), "arms swung 29 deg to the left: the way %.2f rad",
                  r.last.swingWay);
    Check(name, std::fabs(r.last.swingWay - 0.5f) < 0.1f);
}

void TestMap() {
    Speed s = Map(0.0f, false, false, 1.25f);
    Check("map: no effort, nothing", s.stick == 0.0f && !s.sprint && s.stretch == 1.0f);
    s = Map(0.0001f, true, false, 1.25f);
    Check("map: the least effort walks", std::fabs(s.stick - kWalkStick) < 0.01f && !s.sprint);
    s = Map(0.15f, true, false, 1.25f);
    Check("map: half way to the sprint, a run's push", s.stick > 0.6f && s.stick < 0.9f &&
                                                           !s.sprint);
    s = Map(kSprintEffort, true, false, 1.25f);
    Check("map: the sprint's effort: the game's sprint, x1", s.sprint && s.stick == 1.0f &&
                                                                 s.stretch == 1.0f);
    s = Map(1.0f, true, false, 1.25f);
    Check("map: full effort: x1.25", s.sprint && std::fabs(s.stretch - 1.25f) < 1e-4f);
    s = Map(0.65f, true, false, 1.25f);
    Check("map: half way between, about x1.125", std::fabs(s.stretch - 1.125f) < 0.01f);
    Check("map: the sprint holds down to its lower edge", Map(0.25f, true, true, 1.25f).sprint &&
                                                              !Map(0.25f, true, false, 1.25f).sprint &&
                                                              !Map(0.15f, true, true, 1.25f).sprint);
    Check("map: easing out (not active) pushes the stick, no sprint",
          Map(0.5f, false, true, 1.25f).stick == 1.0f && !Map(0.5f, false, true, 1.25f).sprint);
    Check("map: max 1 is the game's sprint only", Map(1.0f, true, false, 1.0f).stretch == 1.0f);
    Check("map: max clamped", Map(1.0f, true, false, 9.0f).stretch == kMaxMost);
    Check("map: not a number", Map(NAN, true, false, 1.25f).stick == 0.0f);
    bool mono = true;
    float last = 0.0f, lastStretch = 1.0f;
    for (int i = 1; i <= 100; ++i) {
        const Speed m = Map(static_cast<float>(i) / 100.0f, true, false, 1.25f);
        mono = mono && m.stick >= last && m.stretch >= lastStretch;
        last = m.stick;
        lastStretch = m.stretch;
    }
    Check("map: never less with more effort", mono);
}

// The owner's rule (2026-12-09): past the sprint's threshold, his ground speed follows the arms'
// speed (a mapping, not a bonus); below it nothing changes.
void TestSprintMapping() {
    Check("mapping: below the threshold, x1", SprintMultiple(0.0f, 2.0f, 1.0f) == 1.0f &&
                                                  SprintMultiple(0.2f, 2.0f, 1.0f) == 1.0f);
    Check("mapping: at the threshold, the game's sprint (x1)",
          SprintMultiple(kSprintEffort, 2.0f, 1.0f) == 1.0f);
    Check("mapping: full effort, the cap (x2)",
          std::fabs(SprintMultiple(1.0f, 2.0f, 1.0f) - 2.0f) < 1e-5f);
    Check("mapping: past full effort, still the cap",
          std::fabs(SprintMultiple(5.0f, 2.0f, 1.0f) - 2.0f) < 1e-5f);
    Check("mapping: half way, x1.5 (in line with the arms)",
          std::fabs(SprintMultiple(0.65f, 2.0f, 1.0f) - 1.5f) < 1e-4f);
    Check("mapping: curve 2, half way x1.25 (the top end later)",
          std::fabs(SprintMultiple(0.65f, 2.0f, 2.0f) - 1.25f) < 1e-4f);
    Check("mapping: curve 0.5, half way above x1.5 (sooner)",
          SprintMultiple(0.65f, 2.0f, 0.5f) > 1.65f);
    Check("mapping: max 3 at full effort", std::fabs(SprintMultiple(1.0f, 3.0f, 1.0f) - 3.0f) < 1e-5f);
    Check("mapping: max clamped to kMaxMost", SprintMultiple(1.0f, 50.0f, 1.0f) == kMaxMost);
    Check("mapping: not a number", SprintMultiple(NAN, 2.0f, 1.0f) == 1.0f &&
                                       std::isfinite(SprintMultiple(1.0f, NAN, NAN)));
    // The arms' speed (m/s) -> effort -> ground speed: linear between the threshold's arm speed
    // and full effort's, and never less with faster arms.
    const float at = EnergyOf(kSprintEffort), full = kFullEnergy;
    char name[160];
    std::snprintf(name, sizeof(name), "mapping: the sprint's arm speed %.2f m/s, full %.2f m/s",
                  at, full);
    Check(name, std::fabs(Detector::EffortOf(at) - kSprintEffort) < 1e-5f && at < full);
    bool mono = true, linear = true;
    float last = 0.0f;
    for (int i = 0; i <= 40; ++i) {
        const float e = at + (full - at) * static_cast<float>(i) / 40.0f;
        const float m = SprintMultiple(Detector::EffortOf(e), 2.0f, 1.0f);
        mono = mono && m >= last;
        linear = linear && std::fabs(m - (1.0f + static_cast<float>(i) / 40.0f)) < 1e-3f;
        last = m;
    }
    Check("mapping: arm speed -> ground speed rises with the arms", mono);
    Check("mapping: curve 1 is linear in the arms' speed", linear);
    Check("mapping: Map uses it past the sprint",
          std::fabs(Map(0.65f, true, false, 2.0f, 2.0f).stretch - 1.25f) < 1e-4f &&
              Map(0.65f, false, true, 2.0f).stretch == 1.0f);
}

void TestMerge() {
    float x = 0.0f, y = 0.0f;
    Check("merge: no push, head: straight ahead",
          Merge(&x, &y, 0.8f, Direction::Head, 0.4f) && std::fabs(x) < 1e-5f &&
              std::fabs(y - 0.8f) < 1e-5f);
    x = y = 0.0f;
    Check("merge: no push, stick: nothing", !Merge(&x, &y, 0.8f, Direction::Stick, 0.0f) &&
                                                x == 0.0f && y == 0.0f);
    x = y = 0.0f;
    Merge(&x, &y, 1.0f, Direction::Hands, 0.5f);
    Check("merge: hands: the swing's way (left is -X)", x < -0.4f && y > 0.8f);
    x = y = 0.0f;
    Merge(&x, &y, 1.0f, Direction::Hands, 2.0f);
    Check("merge: hands: within 60 degrees", std::fabs(std::atan2(-x, y) - kHandsMostTurn) < 1e-3f);
    x = 0.3f;
    y = 0.0f;
    Check("merge: a light push right plus arms: right, raised",
          Merge(&x, &y, 0.9f, Direction::Stick, 0.0f) && std::fabs(x - 0.9f) < 1e-5f &&
              std::fabs(y) < 1e-5f);
    x = 0.0f;
    y = 1.0f;
    Check("merge: the player's push is more: kept", !Merge(&x, &y, 0.6f, Direction::Head, 0.0f) &&
                                                       y == 1.0f);
    x = 0.1f;
    y = 0.0f;
    Merge(&x, &y, 0.7f, Direction::Head, 0.0f);
    Check("merge: inside the dead zone: the arms' way", std::fabs(y - 0.7f) < 1e-5f);
    x = y = 0.0f;
    Check("merge: no arms: nothing", !Merge(&x, &y, 0.0f, Direction::Head, 0.0f));
}

void TestClicker() {
    Clicker k;
    bool down = k.Update(true, kDt, 0.0f, 0.0f, 0.0f);
    Check("clicker: the sprint asked: L3 down", down && k.clicks() == 1);
    int frames = 1;
    while (k.Update(true, kDt, 0.0f, 0.0f, 0.0f)) ++frames;
    Check("clicker: held about 0.15 s", frames >= 12 && frames <= 15);
    for (int i = 0; i < 300; ++i) k.Update(true, kDt, 0.0f, 0.0f, 0.0f);
    Check("clicker: no speeds known: one click only", k.clicks() == 1);
    Clicker s;
    s.Update(true, kDt, 0.0f, 450.0f, 650.0f);
    for (int i = 0; i < 200; ++i) s.Update(true, kDt, 640.0f, 450.0f, 650.0f);
    Check("clicker: sprinting: no second click", s.clicks() == 1);
    for (int i = 0; i < 200; ++i) s.Update(true, kDt, 450.0f, 450.0f, 650.0f);
    Check("clicker: running, not sprinting, after 1.5 s: clicked again", s.clicks() == 2);
    Clicker t;
    t.Update(true, kDt, 0.0f, 450.0f, 650.0f);
    for (int i = 0; i < 200; ++i) t.Update(true, kDt, 0.0f, 450.0f, 650.0f);
    Check("clicker: standing still: no second click", t.clicks() == 1);
    t.Update(false, kDt, 0.0f, 450.0f, 650.0f);
    for (int i = 0; i < 30; ++i) t.Update(false, kDt, 0.0f, 450.0f, 650.0f);
    t.Update(true, kDt, 0.0f, 450.0f, 650.0f);
    Check("clicker: asked again later: a new click", t.clicks() == 2);
}

void TestStretch() {
    StepIn in;
    in.want = 1.25f;
    in.onFoot = true;
    in.walkGround = true;
    in.sprint = 650.0f;
    in.dt = kDt;
    Stretch st;
    float scale = 1.0f;
    for (int i = 0; i < 180; ++i) {
        float step[2] = {650.0f * kDt, 0.0f};
        scale = st.Update(step, in);
    }
    Check("stretch: his sprint made x1.25 (eased in)", std::fabs(scale - 1.25f) < 0.01f &&
                                                           st.gate() == StepGate::Scaled);
    Check("stretch: the ground speed wanted", std::fabs(st.target() - 1.25f * 650.0f) < 0.5f);
    {
        // Not additive: the game moves him at 560 (its sprint not quite reached); x1.25 of the
        // sprint still means 812 cm/s on the ground.
        Stretch s;
        float got = 1.0f;
        for (int i = 0; i < 180; ++i) {
            float step[2] = {560.0f * kDt, 0.0f};
            got = s.Update(step, in);
        }
        Check("stretch: the arms set the ground speed, not a bonus on the game's",
              std::fabs(560.0f * got - 1.25f * 650.0f) < 5.0f);
    }
    {
        Stretch s;
        StepIn two = in;
        two.want = 2.0f;
        float got = 1.0f;
        for (int i = 0; i < 180; ++i) {
            float step[2] = {650.0f * kDt, 0.0f};
            got = s.Update(step, two);
        }
        Check("stretch: x2 the sprint (the default cap)", std::fabs(got - 2.0f) < 0.02f);
        // The arms slow: back down, eased (no jump).
        StepIn slow = in;
        slow.want = 1.2f;
        float step[2] = {650.0f * kDt, 0.0f};
        const float next = s.Update(step, slow);
        Check("stretch: the arms slow, eased back down", next < got && next > 1.9f);
    }
    {
        float step[2] = {650.0f * kDt, 0.0f};
        StepIn jump = in;
        jump.walkGround = false;
        Check("stretch: a jump, a dodge, a roll: left as it is",
              st.Update(step, jump) == 1.0f && st.gate() == StepGate::NotWalk &&
                  step[0] == 650.0f * kDt);
    }
    struct Case {
        const char* name;
        StepGate gate;
        void (*set)(StepIn&);
    } cases[] = {
        {"stretch: Mushin: left to Mushin's speed", StepGate::Mushin,
         [](StepIn& s) { s.mushin = true; }},
        {"stretch: riding or climbing: none", StepGate::NotFoot,
         [](StepIn& s) { s.onFoot = false; }},
        {"stretch: a pair: none", StepGate::Pair, [](StepIn& s) { s.pair = true; }},
        {"stretch: the dash: none", StepGate::Dash, [](StepIn& s) { s.dash = true; }},
        {"stretch: no gait speeds: none", StepGate::NoGait, [](StepIn& s) { s.sprint = 0.0f; }},
        {"stretch: no arms: none", StepGate::Off, [](StepIn& s) { s.want = 1.0f; }},
    };
    for (const Case& c : cases) {
        Stretch s;
        StepIn k = in;
        c.set(k);
        float step[2] = {650.0f * kDt, 0.0f};
        Check(c.name, s.Update(step, k) == 1.0f && s.gate() == c.gate);
    }
    {
        Stretch s;
        float got = 1.0f;
        for (int i = 0; i < 90; ++i) {
            float step[2] = {450.0f * kDt, 0.0f};  // his run, the sprint not reached yet
            got = s.Update(step, in);
        }
        Check("stretch: a run (the game's sprint not reached yet): none",
              got == 1.0f && s.gate() == StepGate::NotSprint);
    }
    {
        Stretch s;
        float step[2] = {2000.0f * kDt, 0.0f};
        Check("stretch: a game move's fast step: none",
              s.Update(step, in) == 1.0f && s.gate() == StepGate::GameMove);
    }
    {
        Stretch s;
        float step[2] = {200.0f, 0.0f};
        Check("stretch: a warp: reset", s.Update(step, in) == 1.0f && s.gate() == StepGate::Reset);
    }
}

}  // namespace

void TestTwiceSeen() {
    Check("twice the sprint: 2 and 1.9 count, 1.5 and the sprint do not",
          ReachedTwice(2.0f) && ReachedTwice(1.9f) && !ReachedTwice(1.5f) && !ReachedTwice(1.0f));
}

int main() {
    TestParse();
    TestTwiceSeen();
    TestCadences();
    TestStops();
    TestFalsePositives();
    TestSwingWay();
    TestMap();
    TestSprintMapping();
    TestMerge();
    TestClicker();
    TestStretch();
    std::printf("\n%d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
