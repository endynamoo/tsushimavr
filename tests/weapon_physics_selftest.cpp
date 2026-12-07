// Offline checks for a weapon let go of as a rigid body (src/game/WeaponPhysics.h, and its
// use in src/game/NativeDrop.h's Fallen, weapon_physics.txt). 2026-12-06.
//
//   build\bin\weapon_physics_selftest.exe
//
// A small world of planes stands in for the game's rays. Each image the item asks, the world
// answers at once, and the answer is given back the next image, as GroundRay.cpp does.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <string>
#include <vector>

#include "game/NativeDrop.h"
#include "game/WeaponPhysics.h"

using namespace tsv;
using namespace tsv::weaponphysics;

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

constexpr float kPi = 3.14159265f;

// Turned by `yaw` and then `pitch`, at a place (rows are its axes): pitch 0 is point up, pi/2
// flat, pi point down.
void Pose(float yaw, float pitch, float x, float y, float z, float out[16]) {
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float m[16] = {cy * cp, sy * cp, -sp, 0.0f, -sy, cy, 0.0f, 0.0f,
                         cy * sp, sy * sp, cp,  0.0f, x,   y,  z,    1.0f};
    std::memcpy(out, m, sizeof(m));
}

// --- The world ---------------------------------------------------------------------------

// A face that a ray meets from its front: a plane, its surface, and a box it is limited to.
struct Face {
    float at[3];
    float n[3];
    int surface;
    float low[3] = {-1e9f, -1e9f, -1e9f};
    float high[3] = {1e9f, 1e9f, 1e9f};
};

struct World {
    std::vector<Face> faces;

    bool Ray(const float from[3], const float to[3], float hit[3], float normal[3],
             int* surface) const {
        float best = 2.0f;
        for (const Face& f : faces) {
            const float d0 = (from[0] - f.at[0]) * f.n[0] + (from[1] - f.at[1]) * f.n[1] +
                             (from[2] - f.at[2]) * f.n[2];
            const float d1 = (to[0] - f.at[0]) * f.n[0] + (to[1] - f.at[1]) * f.n[1] +
                             (to[2] - f.at[2]) * f.n[2];
            if (!(d0 > 0.0f && d1 <= 0.0f)) {
                continue;
            }
            const float t = d0 / (d0 - d1);
            float p[3];
            bool inside = true;
            for (int k = 0; k < 3; ++k) {
                p[k] = from[k] + (to[k] - from[k]) * t;
                inside = inside && p[k] >= f.low[k] - 1e-3f && p[k] <= f.high[k] + 1e-3f;
            }
            if (inside && t < best) {
                best = t;
                std::memcpy(hit, p, sizeof(p));
                std::memcpy(normal, f.n, sizeof(f.n));
                *surface = f.surface;
            }
        }
        return best <= 1.0f;
    }

    void Answer(const nativedrop::GroundAsk& ask, nativedrop::GroundAnswer* out) const {
        *out = {};
        for (int i = 0; i < nativedrop::kRays; ++i) {
            out->surface[i] = -1;
            if (!ask.use[i]) {
                continue;
            }
            float to[3] = {ask.from[i][0], ask.from[i][1], ask.from[i][2] - nativedrop::kRayDown};
            if (ask.sweep[i]) {
                std::memcpy(to, ask.to[i], sizeof(to));
            }
            out->hit[i] = Ray(ask.from[i], to, out->at[i], out->normal[i], &out->surface[i]);
            out->height[i] = out->at[i][2];
        }
    }
};

Face Ground(float z, int surface) {
    Face f{{0.0f, 0.0f, z}, {0.0f, 0.0f, 1.0f}, surface};
    return f;
}

// A wall across X: its front at `x` facing -X, `thick` cm deep, from the ground up 30 m.
void AddWall(World* w, float x, float thick, int surface, float ground) {
    Face front{{x, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, surface};
    front.low[2] = ground;
    front.high[2] = ground + 3000.0f;
    Face back{{x + thick, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, surface};
    back.low[2] = ground;
    back.high[2] = ground + 3000.0f;
    Face top{{0.0f, 0.0f, ground + 3000.0f}, {0.0f, 0.0f, 1.0f}, surface};
    top.low[0] = x;
    top.high[0] = x + thick;
    w->faces.push_back(front);
    w->faces.push_back(back);
    w->faces.push_back(top);
}

// The glue's order (CameraProbe.cpp DriveDraw's `fall`): last image's answer, a new question
// (answered before the next image), then the step.
struct Sim {
    nativedrop::Fallen item;
    const World* world = nullptr;
    bool rays = true;
    bool pending = false;
    nativedrop::GroundAsk ask{};
    nativedrop::GroundAnswer answer{};

    void Frame(float dt) {
        if (pending) {
            item.Answer(ask, answer);
            pending = false;
        }
        nativedrop::GroundAsk next{};
        if (rays && item.Ask(&next)) {
            ask = next;
            world->Answer(ask, &answer);
            pending = true;
        }
        item.Update(dt);
    }
};

// The lowest of its points above a flat ground at `z` (cm; below 0: in it).
float LowestGap(const nativedrop::Fallen& item, float z) {
    const Rigid& r = item.rigid();
    float lowest = 1e9f;
    for (int i = 0; i < r.shape().count; ++i) {
        float p[3];
        r.PointAt(i, p);
        lowest = std::fmin(lowest, p[2] - r.shape().point[i].radius - z);
    }
    return lowest;
}

float MostX(const nativedrop::Fallen& item) {
    const Rigid& r = item.rigid();
    float most = -1e9f;
    for (int i = 0; i < r.shape().count; ++i) {
        float p[3];
        r.PointAt(i, p);
        most = std::fmax(most, p[0] + r.shape().point[i].radius);
    }
    return most;
}

const Config kOn{};

Shape KatanaShape() {
    const nativedrop::Body& b = nativedrop::kKatana;
    return MakeShape(b.all.from, b.all.to, b.balance, b.curved, b.mass, b.guard);
}

// --- Checks ------------------------------------------------------------------------------

void TestShape() {
    const Shape s = KatanaShape();
    Check("shape: katana 1.2 kg", Near(s.mass, 1.2f, 1e-4f));
    Check("shape: centre of mass 12 cm past the guard", Near(s.com[2], 12.0f, 1e-4f));
    // The research: about 0.12 kg m^2 across (1200 kg cm^2), along it far less.
    Check("shape: inertia across near 0.12 kg m^2", s.across > 900.0f && s.across < 1600.0f);
    Check("shape: inertia along it small", s.along < 0.05f * s.across && s.along > 0.0f);
    Check("shape: a pommel, guard, two edge and back pairs, and the tip",
          s.count == 7 && s.tip == 6 && std::strcmp(s.point[1].name, "guard") == 0 &&
              std::strcmp(s.point[2].name, "edge") == 0 && std::strcmp(s.point[3].name, "back") == 0);
    Check("shape: the pairs are its width", Near(s.point[2].at[1] - s.point[3].at[1], 2.0f, 1e-4f) &&
                                                Near(s.point[4].at[2], s.point[5].at[2], 1e-6f));
    Check("shape: the tsuba's radius", Near(s.point[1].radius, 3.8f, 1e-4f));
    Check("shape: the tip at its end", Near(s.point[s.tip].at[2], 85.6f - 0.4f, 1e-3f));
    Check("shape: curved toward +Y", s.point[s.tip].at[1] > 1.0f && s.into[1] > 0.05f);
    const nativedrop::Body& sc = nativedrop::kScabbard;
    const Shape scabbard = MakeShape(sc.all.from, sc.all.to, sc.balance, sc.curved, sc.mass, sc.guard);
    Check("shape: scabbard 0.5 kg, no guard, its ends and two pairs",
          Near(scabbard.mass, 0.5f, 1e-4f) && scabbard.count == 6 &&
              std::strcmp(scabbard.point[0].name, "end") == 0);
    const Shape tanto = MakeShape(-20.0f, 26.0f, 7.8f, false, 0.42f, 2.0f);
    Check("shape: tanto straight, light", Near(tanto.mass, 0.42f, 1e-4f) &&
                                              tanto.point[tanto.tip].at[1] == 0.0f &&
                                              tanto.into[2] == 1.0f && tanto.across < 300.0f);
    const Shape bad = MakeShape(NAN, 3.0f, 0.0f, true, NAN, 1.0f);
    Check("shape: nonsense is the katana", Near(bad.point[bad.tip].at[2], 85.2f, 1e-3f) &&
                                               Near(bad.mass, 0.011f * 109.3f, 1e-3f));
    const Shape light = MakeShape(-23.7f, 85.6f, 12.0f, true, 0.0f, 3.8f);
    Check("shape: no mass is 1.1 kg a metre", Near(light.mass, 1.2023f, 1e-3f));
}

void TestFreeFall() {
    Config still = kOn;
    still.drag = 0.0f;
    const Shape s = KatanaShape();
    float z[3];
    int r = 0;
    for (const float rate : {30.0f, 72.0f, 144.0f}) {
        float place[16];
        Pose(0.3f, kPi / 2, 100.0f, 200.0f, 10000.0f, place);
        Rigid body;
        const float none[3] = {0, 0, 0};
        Check("fall: starts", body.Start(place, none, none, s, -1e6f, still));
        const float z0 = body.centre()[2];
        for (int i = 0; i < static_cast<int>(rate * 0.5f + 0.5f); ++i) {
            body.Update(1.0f / rate);
        }
        z[r++] = z0 - body.centre()[2];
        // 0.5 s: 122.6 cm, within a step of 1/240 s.
        Check("fall: half g t^2", Near(z0 - body.centre()[2], 122.6f, 2.5f));
        float out[16];
        body.Place(out);
        Check("fall: no turn without spin", Near(out[10], place[10], 1e-4f) &&
                                                  Near(out[0], place[0], 1e-4f));
        Check("fall: straight down", Near(out[12], 100.0f, 1e-3f) && Near(out[13], 200.0f, 1e-3f));
    }
    Check("fall: the same at any frame rate", Near(z[0], z[1], 1.5f) && Near(z[1], z[2], 1.5f));
    // Drag: slower than without, and toward 31 m/s.
    {
        float place[16];
        Pose(0.0f, kPi / 2, 0.0f, 0.0f, 1e6f, place);
        Rigid air, vacuum;
        const float none[3] = {0, 0, 0};
        air.Start(place, none, none, s, -1e9f, kOn);
        vacuum.Start(place, none, none, s, -1e9f, still);
        for (int i = 0; i < 72; ++i) {
            air.Update(1.0f / 72);
            vacuum.Update(1.0f / 72);
        }
        Check("drag: falls a little slower", -air.velocity()[2] < 0.99f * -vacuum.velocity()[2] &&
                                                 -air.velocity()[2] > 0.9f * -vacuum.velocity()[2]);
        for (int i = 0; i < 72 * 9; ++i) {
            air.Update(1.0f / 72);
        }
        Check("drag: near its terminal speed", Near(-air.velocity()[2], std::sqrt(kGravity / kAirDrag), 120.0f));
    }
}

void TestSpin() {
    const Shape s = KatanaShape();
    Config still = kOn;
    still.drag = 0.0f;
    float place[16];
    Pose(0.0f, kPi / 2, 0.0f, 0.0f, 1e6f, place);  // its Z along +X
    // End over end: w across it stays as it was, and so does L.
    {
        Rigid body;
        const float v[3] = {0, 0, 0};
        const float w[3] = {0.0f, 9.0f, 0.0f};
        body.Start(place, v, w, s, -1e9f, still);
        float l0[3];
        std::memcpy(l0, body.momentum(), sizeof(l0));
        for (int i = 0; i < 144; ++i) {
            body.Update(1.0f / 72);
        }
        float wNow[3];
        body.Spin(wNow);
        Check("spin: end over end keeps its speed", Near(wNow[1], 9.0f, 1e-3f) &&
                                                         Near(wNow[0], 0.0f, 1e-3f));
        Check("spin: L kept", Near(body.momentum()[0], l0[0], 1e-2f) &&
                                  Near(body.momentum()[1], l0[1], 1e-2f) &&
                                  Near(body.momentum()[2], l0[2], 1e-2f));
        // 2 s at 9 rad/s: 18 rad about Y. Its Z is (cos 18, 0, -sin 18).
        float out[16];
        body.Place(out);
        Check("spin: turned 18 rad", Near(out[8], std::cos(18.0f), 0.01f) &&
                                         Near(out[10], -std::sin(18.0f), 0.01f));
        // Let go at its hilt, its centre 12 cm along it starts at 9 x 12 cm/s down.
        Check("spin: its centre still falls freely", Near(body.velocity()[2], -108.0f - kGravity * 2.0f, 1.0f));
    }
    // Any way at all: L is kept exactly, and the energy of the turn nearly.
    {
        Rigid body;
        const float v[3] = {0, 0, 0};
        const float w[3] = {3.0f, 4.0f, 5.0f};
        body.Start(place, v, w, s, -1e9f, still);
        float l0[3];
        std::memcpy(l0, body.momentum(), sizeof(l0));
        float w0[3];
        body.Spin(w0);
        const float e0 = 0.5f * (l0[0] * w0[0] + l0[1] * w0[1] + l0[2] * w0[2]);
        for (int i = 0; i < 144; ++i) {
            body.Update(1.0f / 72);
        }
        const float* l = body.momentum();
        float wNow[3];
        body.Spin(wNow);
        const float e = 0.5f * (l[0] * wNow[0] + l[1] * wNow[1] + l[2] * wNow[2]);
        Check("spin: tumbling, L kept", Near(l[0], l0[0], 1e-2f) && Near(l[1], l0[1], 1e-2f) &&
                                            Near(l[2], l0[2], 1e-2f));
        Check("spin: tumbling, energy within 1%", Near(e, e0, 0.01f * e0));
    }
    // The air slows a spin: 0.2 a second.
    {
        Rigid body;
        const float v[3] = {0, 0, 0};
        const float w[3] = {0.0f, 9.0f, 0.0f};
        body.Start(place, v, w, s, -1e9f, kOn);
        for (int i = 0; i < 72; ++i) {
            body.Update(1.0f / 72);
        }
        float wNow[3];
        body.Spin(wNow);
        Check("spin: slowed by the air", Near(wNow[1], 9.0f * std::exp(-kSpinDrag), 0.05f));
    }
    // From the hand: the centre gets the spin's share (w x r).
    {
        Rigid body;
        const float v[3] = {100.0f, 0.0f, 0.0f};
        const float w[3] = {0.0f, 0.0f, 10.0f};
        body.Start(place, v, w, s, -1e9f, kOn);
        // Its centre is 12 cm along it and 0.2 cm off its line (the curve).
        Check("release: v + w x r", Near(body.velocity()[0], 102.0f, 0.2f) &&
                                        Near(body.velocity()[1], 120.0f, 1.0f));
        Check("release: told", Near(body.stats().spin, 10.0f, 1e-3f) &&
                                   Near(body.stats().tumble, 10.0f, 1e-3f));
        Rigid off;
        Config noSpin = kOn;
        noSpin.spin = false;
        off.Start(place, v, w, s, -1e9f, noSpin);
        float wOff[3];
        off.Spin(wOff);
        Check("release: spin 0 takes none", wOff[2] == 0.0f && Near(off.velocity()[1], 0.0f, 1e-4f));
        const float fast[3] = {9000.0f, 0.0f, 0.0f};
        const float wild[3] = {0.0f, 0.0f, 500.0f};
        Rigid capped;
        capped.Start(place, fast, wild, s, -1e9f, kOn);
        float wc[3];
        capped.Spin(wc);
        Check("release: speed and spin capped",
              std::hypot(capped.velocity()[0], capped.velocity()[1]) <= kMostSpeed + 0.1f &&
                  Near(wc[2], kMostSpin, 0.01f));
    }
}

void TestHandSpin() {
    HandSpin spin;
    float place[16];
    for (int i = 0; i <= 27; ++i) {
        Pose(5.0f * i / 90.0f, kPi / 2, 0.0f, 0.0f, 100.0f, place);
        spin.Add(place, 1.0f / 90.0f);
    }
    Check("hand spin: 5 rad/s about Z", Near(spin.spin()[2], 5.0f, 0.1f) &&
                                            Near(spin.spin()[0], 0.0f, 0.01f) &&
                                            Near(spin.spin()[1], 0.0f, 0.01f));
    Pose(5.0f * 27 / 90.0f + 2.0f, kPi / 2, 0.0f, 0.0f, 100.0f, place);
    spin.Add(place, 1.0f / 90.0f);
    Check("hand spin: a snap turn forgets it", spin.spin()[2] == 0.0f);
    spin.Add(place, 0.5f);
    Check("hand spin: a gap forgets it", spin.spin()[2] == 0.0f);
    spin.Add(nullptr, 1.0f / 90.0f);
    Check("hand spin: nothing held forgets it", spin.spin()[2] == 0.0f);
}

void TestConfig() {
    Check("config: no file is on", Parse("").on && Parse("").walls && Parse("").spin);
    Check("config: off", !Parse("off\n").on);
    Check("config: OFF in capitals", !Parse("OFF").on);
    const Config c = Parse("bounce 1.6\nfriction 0.5 # grippy\ndrag 2\nspin 0\nwalls 0\nstick_walls 0\n");
    Check("config: words", c.on && Near(c.bounce, 1.6f, 1e-6f) && Near(c.friction, 0.5f, 1e-6f) &&
                               Near(c.drag, 2.0f, 1e-6f) && !c.spin && !c.walls && !c.stickWalls);
    const Config bad = Parse("bounce 9\nfriction -1\ndrag nan\nspin 2\nwalls\n# off\n");
    Check("config: nonsense keeps the defaults", bad.on && bad.bounce == 1.0f &&
                                                     bad.friction == 1.0f && bad.drag == 1.0f &&
                                                     bad.spin && bad.walls);
    Check("config: equal", Parse("") == Config{} && Parse("off") != Config{});
}

struct Run {
    bool rested = false;
    float time = 0.0f;
    float lowest = 1e9f;   // the lowest gap seen while not stuck
    float mostEnergy = -1e30f;
    float energy0 = 0.0f;
    float mostX = -1e9f;
};

Run Drop(Sim& sim, const float place[16], const float v[3], const float w[3], float ground,
         float rate, float seconds, const nativedrop::Body& body = nativedrop::kKatana,
         const Config& config = kOn) {
    Run run;
    Check("drop: starts", sim.item.Drop(place, v, w, ground, body, config) && sim.item.physics());
    run.energy0 = sim.item.rigid().Energy();
    for (float t = 0.0f; t < seconds && !sim.item.resting(); t += 1.0f / rate) {
        sim.Frame(1.0f / rate);
        run.time = t + 1.0f / rate;
        if (!sim.item.stuck()) {
            run.lowest = std::fmin(run.lowest, LowestGap(sim.item, ground));
        }
        run.mostEnergy = std::fmax(run.mostEnergy, sim.item.rigid().Energy());
        run.mostX = std::fmax(run.mostX, MostX(sim.item));
    }
    run.rested = sim.item.resting();
    return run;
}

const float kNone[3] = {0.0f, 0.0f, 0.0f};

void TestLanding() {
    const float ground = 4700.0f;
    struct Case {
        const char* name;
        int surface;
    };
    for (const Case c : {Case{"Stone", 2}, Case{"Dirt", 9}, Case{"Grass", 10}, Case{"Water", 6},
                         Case{"Wood", 7}}) {
        World world;
        world.faces.push_back(Ground(ground, c.surface));
        for (const float rate : {30.0f, 72.0f, 144.0f}) {
            for (const float pitch : {kPi / 2, 1.2f, 2.0f, 0.3f}) {
                Sim sim;
                sim.world = &world;
                float place[16];
                Pose(0.7f, pitch, -31000.0f, -656000.0f, ground + 120.0f, place);
                const float w[3] = {0.5f, -0.3f, 0.2f};
                const Run run = Drop(sim, place, kNone, w, ground, rate, 8.0f);
                char name[160];
                std::snprintf(name, sizeof(name), "land on %s at %.0f fps, pitch %.1f: ", c.name, rate, pitch);
                const std::string n(name);
                const bool stuck = sim.item.stuck();
                Check((n + "comes to rest").c_str(), run.rested && run.time < 6.0f);
                Check((n + "never in the ground").c_str(), run.lowest > -1.0f);
                Check((n + "no energy gained").c_str(),
                      run.mostEnergy <= run.energy0 + 1.2f * kGravity * 1.0f);
                if (!stuck) {
                    Check((n + "touches the ground").c_str(), Near(LowestGap(sim.item, ground), 0.0f, 1.0f));
                    const float* p = sim.item.place();
                    Check((n + "lies flat").c_str(), std::fabs(p[10]) < 0.1f);
                    Check((n + "on the flat of its blade").c_str(), std::fabs(p[2]) > 0.9f);
                    Check((n + "rigid").c_str(), nativesword::Rigid(p));
                    Check((n + "rays answered").c_str(), sim.item.answered() && !sim.item.rigid().stats().floor);
                    Check((n + "the surface").c_str(), sim.item.surface() == c.surface);
                }
                if (stuck) {
                    Check((n + "only sticks where it can").c_str(), CanStickIn(c.surface));
                }
                // Asleep: it stays exactly where it is.
                float before[16];
                std::memcpy(before, sim.item.place(), sizeof(before));
                for (int i = 0; i < 50; ++i) {
                    sim.Frame(1.0f / rate);
                }
                Check((n + "asleep stays").c_str(), std::memcmp(before, sim.item.place(), sizeof(before)) == 0);
                nativedrop::GroundAsk none{};
                Check((n + "asleep asks for no rays").c_str(), !sim.item.Ask(&none));
            }
        }
    }
}

void TestBounces() {
    const float ground = 0.0f;
    int counts[2] = {};
    const int surfaces[2] = {2, 9};  // Stone, Dirt
    for (int k = 0; k < 2; ++k) {
        World world;
        world.faces.push_back(Ground(ground, surfaces[k]));
        Sim sim;
        sim.world = &world;
        float place[16];
        Pose(0.0f, kPi / 2, 0.0f, 0.0f, ground + 120.0f, place);
        const Run run = Drop(sim, place, kNone, kNone, ground, 90.0f, 8.0f);
        counts[k] = sim.item.rigid().stats().bounces;
        Check("bounce: rests", run.rested);
    }
    Check("bounce: stone clatters", counts[0] >= 1);
    Check("bounce: dirt thuds", counts[1] == 0);
    // Thrown down hard on stone: a few, the first the hardest.
    {
        World world;
        world.faces.push_back(Ground(ground, 2));
        Sim sim;
        sim.world = &world;
        float place[16];
        Pose(0.0f, 1.3f, 0.0f, 0.0f, ground + 150.0f, place);
        const float v[3] = {300.0f, 0.0f, -900.0f};
        const float w[3] = {0.0f, 6.0f, 0.0f};
        const Run run = Drop(sim, place, v, w, ground, 90.0f, 10.0f);
        const Stats& s = sim.item.rigid().stats();
        Check("bounce: a hard throw on stone bounces", s.bounces >= 1 && s.hardest > 300.0f);
        Check("bounce: told for the log", s.hardestSurface == 2);
        Bounce b;
        int told = 0;
        while (sim.item.TakeBounce(&b)) {
            ++told;
            Check("bounce: on stone", b.surface == 2 && b.speed >= 60.0f && !b.wall);
        }
        Check("bounce: each told once", told == std::min(s.bounces, 8) && !sim.item.TakeBounce(&b));
        Check("bounce: no energy gained", run.mostEnergy <= run.energy0 + 1.2f * kGravity * 1.0f);
        Check("bounce: slid some", s.slid > 0.0f);
    }
    // bounce 0 never bounces.
    {
        World world;
        world.faces.push_back(Ground(ground, 2));
        Sim sim;
        sim.world = &world;
        float place[16];
        Pose(0.0f, kPi / 2, 0.0f, 0.0f, ground + 120.0f, place);
        Config dead = kOn;
        dead.bounce = 0.0f;
        Drop(sim, place, kNone, kNone, ground, 90.0f, 8.0f, nativedrop::kKatana, dead);
        Check("bounce: bounce 0 is dead", sim.item.rigid().stats().bounces == 0);
    }
}

void TestPointDown() {
    const float ground = 100.0f;
    struct Case {
        int surface;
        bool point;
        float height;  // of the tip above the ground
        bool sticks;
        const char* name;
    };
    for (const Case c : {Case{9, true, 35.0f, true, "dirt"}, Case{10, true, 35.0f, true, "grass"},
                         Case{2, true, 35.0f, false, "stone"}, Case{6, true, 35.0f, false, "water"},
                         Case{9, false, 35.0f, false, "dirt, no_blade_stick"},
                         Case{9, true, 0.5f, false, "dirt, too slow"}}) {
        for (const float rate : {45.0f, 90.0f}) {
            World world;
            world.faces.push_back(Ground(ground, c.surface));
            Sim sim;
            sim.world = &world;
            float place[16];
            // A slight lean, so that one that does not stick tips over.
            Pose(0.4f, kPi - 0.08f, 0.0f, 0.0f, ground + 85.6f + c.height, place);
            nativedrop::Body body = nativedrop::kKatana;
            body.point = c.point;
            const Run run = Drop(sim, place, kNone, kNone, ground, rate, 8.0f, body);
            char name[160];
            std::snprintf(name, sizeof(name), "point down on %s at %.0f fps: ", c.name, rate);
            const std::string n(name);
            Check((n + "rests").c_str(), run.rested);
            Check((n + (c.sticks ? "sticks" : "does not stick")).c_str(), sim.item.stuck() == c.sticks);
            if (c.sticks) {
                const Stats& s = sim.item.rigid().stats();
                Check((n + "6 to 12 cm in").c_str(), s.depth >= 6.0f && s.depth <= 12.0f &&
                                                       Near(sim.item.depth(), s.depth, 1e-4f));
                Check((n + "nearly straight in").c_str(), s.angle > 80.0f);
                float tip[3];
                sim.item.rigid().PointAt(sim.item.rigid().shape().tip, tip);
                Check((n + "its tip in the ground").c_str(), Near(tip[2] - ground, -s.depth, 2.5f));
                Check((n + "the surface").c_str(), sim.item.surface() == c.surface);
            } else {
                // It tips over and lies down; its point never sinks into the ground.
                Check((n + "never sinks in").c_str(), run.lowest > -1.0f);
                Check((n + "lies down").c_str(), std::fabs(sim.item.place()[10]) < 0.15f);
            }
        }
    }
}

void TestWalls() {
    const float ground = 0.0f;
    // Thrown point first at a wall 2 m away: wood takes it, stone throws it back.
    for (const int surface : {7, 2}) {
        for (const bool stickWalls : {true, false}) {
            for (const float rate : {30.0f, 72.0f, 120.0f}) {
                World world;
                world.faces.push_back(Ground(ground, 9));
                AddWall(&world, 200.0f, 20.0f, surface, ground);
                Sim sim;
                sim.world = &world;
                float place[16];
                Pose(0.0f, kPi / 2, -30.0f, 0.0f, ground + 150.0f, place);
                const float v[3] = {1500.0f, 0.0f, 0.0f};
                Config c = kOn;
                c.stickWalls = stickWalls;
                const Run run = Drop(sim, place, v, kNone, ground, rate, 10.0f, nativedrop::kKatana, c);
                char name[160];
                std::snprintf(name, sizeof(name), "wall of %s, stick_walls %d, %.0f fps: ",
                              SurfaceName(surface), stickWalls ? 1 : 0, rate);
                const std::string n(name);
                const bool sticks = surface == 7 && stickWalls;
                Check((n + "rests").c_str(), run.rested);
                Check((n + (sticks ? "sticks in it" : "does not stick")).c_str(),
                      sim.item.stuck() == sticks);
                Check((n + "never through it").c_str(), run.mostX < 200.0f + (sticks ? 13.0f : 1.0f));
                if (sticks) {
                    Check((n + "a wall, told").c_str(), sim.item.rigid().stats().wall &&
                                                            sim.item.surface() == 7);
                } else {
                    Check((n + "bounced off").c_str(), sim.item.rigid().stats().bounces >= 1);
                    Check((n + "lies in front of it").c_str(),
                          MostX(sim.item) < 200.5f && Near(LowestGap(sim.item, ground), 0.0f, 1.0f));
                }
            }
        }
    }
    // walls 0: no rays along the path, so it goes through, as the old drop.
    {
        World world;
        world.faces.push_back(Ground(ground, 9));
        AddWall(&world, 200.0f, 20.0f, 2, ground);
        Sim sim;
        sim.world = &world;
        float place[16];
        Pose(0.0f, kPi / 2, -30.0f, 0.0f, ground + 150.0f, place);
        const float v[3] = {1500.0f, 0.0f, 0.0f};
        Config c = kOn;
        c.walls = false;
        const Run run = Drop(sim, place, v, kNone, ground, 72.0f, 10.0f, nativedrop::kKatana, c);
        Check("walls 0: through the wall", run.mostX > 230.0f && run.rested);
    }
}

void TestNoTunnel() {
    const float ground = 0.0f;
    // 30 m/s sideways at a 10 cm wall, flat, at any frame rate.
    for (const float rate : {30.0f, 45.0f, 72.0f, 90.0f, 144.0f}) {
        World world;
        world.faces.push_back(Ground(ground, 9));
        AddWall(&world, 200.0f, 10.0f, 2, ground);
        Sim sim;
        sim.world = &world;
        float place[16];
        Pose(kPi / 2, kPi / 2, 0.0f, 0.0f, ground + 100.0f, place);
        const float v[3] = {3000.0f, 0.0f, 0.0f};
        const float w[3] = {0.0f, 0.0f, 3.0f};
        const Run run = Drop(sim, place, v, w, ground, rate, 12.0f);
        char name[160];
        std::snprintf(name, sizeof(name), "30 m/s at a wall, %.0f fps: ", rate);
        const std::string n(name);
        Check((n + "never through it").c_str(), run.mostX < 202.0f);
        Check((n + "rests in front of it").c_str(), run.rested && MostX(sim.item) < 200.5f);
        Check((n + "no energy gained").c_str(), run.mostEnergy <= run.energy0 * 1.001f + 2400.0f);
    }
    // 30 m/s straight down at the ground, tumbling.
    for (const float rate : {30.0f, 72.0f, 144.0f}) {
        World world;
        world.faces.push_back(Ground(ground, 2));
        Sim sim;
        sim.world = &world;
        float place[16];
        Pose(0.2f, 1.0f, 0.0f, 0.0f, ground + 300.0f, place);
        const float v[3] = {0.0f, 0.0f, -3000.0f};
        const float w[3] = {0.0f, 15.0f, 0.0f};
        const Run run = Drop(sim, place, v, w, ground, rate, 12.0f);
        char name[160];
        std::snprintf(name, sizeof(name), "30 m/s down, %.0f fps: ", rate);
        const std::string n(name);
        Check((n + "never into the ground").c_str(), run.lowest > -1.0f);
        Check((n + "rests on it").c_str(), run.rested);
    }
}

void TestSlope() {
    const float s30 = std::sin(kPi / 6), c30 = std::cos(kPi / 6);
    for (const int surface : {9, 4}) {  // Dirt holds it, Ice lets it slide
        World world;
        Face slope{{0.0f, 0.0f, 0.0f}, {-s30, 0.0f, c30}, surface};
        world.faces.push_back(slope);
        Sim sim;
        sim.world = &world;
        float place[16];
        Pose(kPi / 2, kPi / 2, 0.0f, 0.0f, 80.0f, place);  // across the slope
        sim.item.Drop(place, kNone, kNone, -1e4f, nativedrop::kKatana, kOn);
        const float x0 = sim.item.rigid().centre()[0];
        float lowest = 1e9f;
        float t = 0.0f;
        for (; t < 2.0f && !sim.item.resting(); t += 1.0f / 90) {
            sim.Frame(1.0f / 90);
            const Rigid& r = sim.item.rigid();
            for (int i = 0; i < r.shape().count; ++i) {
                float p[3];
                r.PointAt(i, p);
                lowest = std::fmin(lowest, -s30 * p[0] + c30 * p[2] - r.shape().point[i].radius);
            }
        }
        const float moved = x0 - sim.item.rigid().centre()[0];  // down the slope is -X
        if (surface == 9) {
            for (; t < 8.0f && !sim.item.resting(); t += 1.0f / 90) {
                sim.Frame(1.0f / 90);
            }
            Check("slope 30 deg, dirt: comes to rest", sim.item.resting() && !sim.item.rigid().stats().forced);
            Check("slope 30 deg, dirt: on it", lowest > -1.0f);
        } else {
            Check("slope 30 deg, ice: slides down", moved > 50.0f);
            Check("slope 30 deg, ice: on it", lowest > -1.0f);
        }
    }
}

void TestLedge() {
    // Let go under a table: the rays down meet its top above it, which is not its ground.
    const float ground = 0.0f;
    World world;
    world.faces.push_back(Ground(ground, 9));
    Face top{{0.0f, 0.0f, ground + 15.0f}, {0.0f, 0.0f, 1.0f}, 7};
    top.low[0] = -200.0f;
    top.high[0] = 200.0f;
    top.low[1] = -200.0f;
    top.high[1] = 200.0f;
    world.faces.push_back(top);
    Sim sim;
    sim.world = &world;
    float place[16];
    Pose(0.0f, kPi / 2, -30.0f, 0.0f, ground + 9.0f, place);
    const Run run = Drop(sim, place, kNone, kNone, ground, 90.0f, 5.0f);
    Check("ledge: rests", run.rested);
    Check("ledge: on the ground under it", Near(LowestGap(sim.item, ground), 0.0f, 1.0f));
}

void TestPlant() {
    // Let go slowly with its point 10 cm in the ground: it stays exactly there.
    const float ground = 50.0f;
    World world;
    world.faces.push_back(Ground(ground, 9));
    Sim sim;
    sim.world = &world;
    float place[16];
    Pose(0.0f, kPi, 0.0f, 0.0f, ground + 85.6f - 10.0f, place);
    const float slow[3] = {10.0f, 0.0f, -20.0f};
    sim.item.Drop(place, slow, kNone, ground, nativedrop::kKatana, kOn);
    sim.Frame(1.0f / 90);
    sim.Frame(1.0f / 90);
    Check("plant: stuck at once", sim.item.stuck() && sim.item.resting());
    Check("plant: where it was let go", Near(sim.item.place()[14], place[14], 1e-3f) &&
                                            Near(sim.item.place()[12], place[12], 1e-3f));
    Check("plant: about 10 cm in", Near(sim.item.depth(), 10.0f, 1.0f));
    Check("plant: told", sim.item.rigid().stats().stuck);
}

void TestNoRays() {
    // No rays at all: it lands at his feet's height, as the old drop.
    Sim sim;
    World world;
    sim.world = &world;
    sim.rays = false;
    float place[16];
    Pose(0.0f, kPi / 2, 0.0f, 0.0f, 1150.0f, place);
    const Run run = Drop(sim, place, kNone, kNone, 1000.0f, 72.0f, 5.0f);
    Check("no rays: rests", run.rested);
    Check("no rays: at his feet's height", Near(LowestGap(sim.item, 1000.0f), 0.0f, 1.0f) &&
                                               sim.item.rigid().stats().floor && !sim.item.answered());
}

void TestDeathTurn() {
    // A death's drop turned point-down as it falls (Fallen::PointDown) sticks where it can.
    const float ground = 0.0f;
    World world;
    world.faces.push_back(Ground(ground, 9));
    Sim sim;
    sim.world = &world;
    float place[16];
    Pose(0.5f, kPi / 2, 0.0f, 0.0f, ground + 150.0f, place);
    const float v[3] = {200.0f, 0.0f, 300.0f};
    const float w[3] = {0.0f, 6.0f, 0.0f};
    sim.item.Drop(place, v, w, ground, nativedrop::kKatana, kOn);
    sim.item.PointDown(0.25f, 0.05f, 0.0f);
    Check("death turn: turning", sim.item.turning());
    for (float t = 0.0f; t < 4.0f && !sim.item.resting(); t += 1.0f / 90) {
        sim.Frame(1.0f / 90);
    }
    Check("death turn: stuck point-down", sim.item.stuck() && sim.item.place()[10] < -0.9f);
}

void TestGuards() {
    const Shape s = KatanaShape();
    float place[16];
    Pose(0.0f, kPi / 2, 0.0f, 0.0f, 100.0f, place);
    Rigid body;
    const float bad[3] = {NAN, 0.0f, 0.0f};
    Check("guard: NaN speed refused", !body.Start(place, bad, kNone, s, 0.0f, kOn) && !body.active());
    float sheared[16];
    std::memcpy(sheared, place, sizeof(sheared));
    sheared[2] *= 2.0f;
    Check("guard: a sheared place refused", !body.Start(sheared, kNone, kNone, s, 0.0f, kOn));
    Check("guard: NaN floor refused", !body.Start(place, kNone, kNone, s, NAN, kOn));
    Check("guard: NaN spin is none", body.Start(place, kNone, bad, s, -1e6f, kOn) &&
                                         body.stats().spin == 0.0f);
    const float z = body.centre()[2];
    body.Update(NAN);
    body.Update(-1.0f);
    Check("guard: bad steps change nothing", body.centre()[2] == z);
    body.Update(5.0f);  // a long image: 0.25 s at most
    Check("guard: a long image is 0.25 s", Near(z - body.centre()[2], 0.5f * kGravity * 0.0625f, 3.0f));
    nativedrop::Fallen item;
    Check("guard: the old Drop is the old drop", item.Drop(place, kNone, 0.0f) && !item.physics());
    Config off = kOn;
    off.on = false;
    Check("guard: weapon_physics off is the old drop",
          item.Drop(place, kNone, kNone, 0.0f, nativedrop::kKatana, off) && !item.physics());
    Check("guard: on is the rigid body",
          item.Drop(place, kNone, kNone, 0.0f, nativedrop::kKatana, kOn) && item.physics());
    item.Clear();
    Check("guard: Clear ends it", !item.active() && !item.physics());
    // Its rays: 3 down and the tip, and 4 along its path when it moves.
    nativedrop::GroundAsk ask{};
    const float v[3] = {500.0f, 0.0f, 0.0f};
    item.Drop(place, v, kNone, 0.0f, nativedrop::kKatana, kOn);
    Check("ask: physics asks", item.Ask(&ask));
    int down = 0, sweep = 0;
    for (int i = 0; i < nativedrop::kRays; ++i) {
        down += ask.use[i] && !ask.sweep[i];
        sweep += ask.use[i] && ask.sweep[i];
    }
    Check("ask: 4 down, 7 along", down == 4 && sweep == 7);
    Check("ask: down from above it", ask.from[0][2] > ask.level[0]);
    Check("ask: along its way", ask.to[nativedrop::kFirstSweep][0] > ask.from[nativedrop::kFirstSweep][0] + 20.0f);
    nativedrop::Fallen old;
    old.Drop(place, v, 0.0f);
    nativedrop::GroundAsk oldAsk{};
    old.Ask(&oldAsk);
    bool none = true;
    for (int i = 0; i < nativedrop::kRays; ++i) {
        none = none && !oldAsk.sweep[i] && (i < nativedrop::kFirstSweep || !oldAsk.use[i]);
    }
    Check("ask: the old drop asks as before", none && oldAsk.use[0] && oldAsk.use[1] && oldAsk.use[2]);
}

void TestFrameRates() {
    // The same drop at three frame rates lands at the same time and nearly the same place.
    const float ground = 0.0f;
    float first[3], x[3];
    int k = 0;
    for (const float rate : {45.0f, 90.0f, 144.0f}) {
        World world;
        world.faces.push_back(Ground(ground, 9));
        Sim sim;
        sim.world = &world;
        float place[16];
        Pose(0.3f, kPi / 2, 0.0f, 0.0f, ground + 120.0f, place);
        const float v[3] = {150.0f, 0.0f, 0.0f};
        Drop(sim, place, v, kNone, ground, rate, 6.0f);
        first[k] = sim.item.rigid().stats().firstTouch;
        x[k] = sim.item.place()[12];
        ++k;
    }
    Check("frame rate: lands at the same time", Near(first[0], first[1], 0.01f) && Near(first[1], first[2], 0.01f));
    Check("frame rate: lies nearly in the same place", Near(x[0], x[1], 3.0f) && Near(x[1], x[2], 3.0f));
}

// Many throws of every kind (katana, scabbard, tanto), any way, at any speed up to 20 m/s and
// any spin up to 15 rad/s, let go above a ground and short of a wall, at 45, 72 and 120 fps:
// none ends through either, none gains energy, all come to rest, and some stick.
void TestManyThrows(const uint32_t first) {
    const float ground = 0.0f;
    uint32_t seed = first;
    const auto random = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / 16777216.0f;
    };
    const int surfaces[] = {2, 9, 10, 7, 6, 11, 4};
    nativedrop::Body tanto{{-20.0f, 26.0f}, 7.8f, true, false, 0.42f, 2.0f};
    const nativedrop::Body* bodies[] = {&nativedrop::kKatana, &nativedrop::kScabbard, &tanto};
    int stuck = 0, rested = 0, forced = 0, through = 0, dipped = 0, ends = 0, sunk = 0;
    int gained = 0, bad = 0, wall = 0;
    float deepest = 0.0f;
    const int count = 300;
    for (int i = 0; i < count; ++i) {
        World world;
        world.faces.push_back(Ground(ground, surfaces[i % 7]));
        AddWall(&world, 250.0f, 20.0f, surfaces[(i / 7) % 7], ground);
        Sim sim;
        sim.world = &world;
        float place[16];
        // All of it above the ground (let go in it is a plant, TestPlant).
        Pose(random() * 6.28f, random() * 3.14f, 0.0f, 0.0f, ground + 95.0f + 90.0f * random(), place);
        const float speed = 2000.0f * random() * random();
        const float heading = (random() - 0.5f) * 1.2f;
        const float up = (random() - 0.4f) * 0.8f;
        const float v[3] = {speed * std::cos(heading), speed * std::sin(heading), speed * up};
        const float w[3] = {(random() - 0.5f) * 30.0f, (random() - 0.5f) * 30.0f, (random() - 0.5f) * 10.0f};
        const float rate = i % 3 == 0 ? 45.0f : i % 3 == 1 ? 72.0f : 120.0f;
        const nativedrop::Body& body = *bodies[i % 3];
        const Run run = Drop(sim, place, v, w, ground, rate, 14.0f, body);
        const bool inWall = sim.item.stuck() && sim.item.rigid().stats().wall;
        stuck += sim.item.stuck();
        wall += inWall;
        rested += run.rested;
        forced += sim.item.rigid().stats().forced;
        // Through: at rest past it (its back face is at 270). Into it: a point can be found in
        // it an image late (a bounce right next to it sets the blade spinning faster than the
        // last rays foresaw), and is pushed back out.
        through += MostX(sim.item) > 270.0f || sim.item.rigid().centre()[0] > 250.0f;
        if (!inWall) {
            dipped += run.mostX > 255.0f;
            deepest = std::fmax(deepest, run.mostX - 250.0f);
            ends += !sim.item.stuck() && MostX(sim.item) > 251.0f;  // stuck: where it went in
        }
        sunk += run.lowest < -1.5f;
        gained += run.mostEnergy > run.energy0 * 1.001f + 2400.0f;
        bad += !nativesword::Rigid(sim.item.place());
    }
    std::printf("many throws (seed %u): %d of %d rest (%d put to rest after 12 s), %d stuck (%d in "
                "walls), %d a little into the wall (deepest %.1f cm)\n",
                first, rested, count, forced, stuck, wall, dipped, deepest);
    Check("many throws: all rest", rested == count);
    Check("many throws: hardly any still moving after 12 s", forced <= count / 50);
    Check("many throws: none through the wall", through == 0);
    Check("many throws: hardly any into it more than 5 cm, and for an image at most",
          dipped <= count / 50 && deepest < 30.0f);
    Check("many throws: none ends in it", ends == 0);
    Check("many throws: none sinks into the ground", sunk == 0);
    Check("many throws: none gains energy", gained == 0);
    Check("many throws: always rigid", bad == 0);
    Check("many throws: some stick", stuck > 0);
}

void TestDescribe() {
    char text[256];
    Stats s;
    s.speed = 1420.0f;
    s.spin = 9.1f;
    s.tumble = 8.7f;
    DescribeStart(text, sizeof(text), "katana", s);
    Check("log: start", std::strcmp(text, "the katana thrown 14.2 m/s, spin 9.1 rad/s (8.7 end over end)") == 0);
    s.bounces = 2;
    s.hardest = 340.0f;
    s.hardestSurface = 2;
    s.slid = 34.0f;
    s.time = 1.8f;
    s.surface = 9;
    DescribeEnd(text, sizeof(text), "katana", s);
    Check("log: rest", std::strcmp(text, "the katana bounced 2x (hardest 340 cm/s on Stone), slid 34 cm, "
                                         "came to rest 1.80 s after the hand, on Dirt") == 0);
    s.stuck = true;
    s.surface = 10;
    s.angle = 63.0f;
    s.depth = 7.9f;
    s.stuckSpeed = 520.0f;
    s.time = 0.4f;
    s.bounces = 0;
    DescribeEnd(text, sizeof(text), "katana", s);
    Check("log: stuck", std::strcmp(text, "the katana STUCK in Grass at 63 deg, 7.9 cm in at 520 cm/s, "
                                          "0.40 s after the hand, bounced 0x") == 0);
    Bounce b;
    b.speed = 340.0f;
    b.surface = 2;
    b.point = 6;
    b.wall = true;
    b.time = 0.42f;
    DescribeBounce(text, sizeof(text), "katana", KatanaShape(), b);
    Check("log: bounce", std::strcmp(text, "the katana BOUNCED off Stone at 340 cm/s (its tip, a wall), "
                                           "0.42 s after the hand") == 0);
    DescribeConfig(text, sizeof(text), Config{});
    Check("log: config", std::strstr(text, "ON: bounce 1.00") == text);
    Config off;
    off.on = false;
    DescribeConfig(text, sizeof(text), off);
    Check("log: config off", std::strstr(text, "OFF") == text);
}

}  // namespace

int main() {
    TestShape();
    TestFreeFall();
    TestSpin();
    TestHandSpin();
    TestConfig();
    TestLanding();
    TestBounces();
    TestPointDown();
    TestWalls();
    TestNoTunnel();
    TestSlope();
    TestLedge();
    TestPlant();
    TestNoRays();
    TestDeathTurn();
    TestGuards();
    TestFrameRates();
    for (const uint32_t seed : {12345u, 99991u, 31337u}) {
        TestManyThrows(seed);
    }
    TestDescribe();
    std::printf("weapon_physics_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
