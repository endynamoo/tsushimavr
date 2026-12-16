// Offline checks for grass touch (src/game/GrassTouch.h): grass_touch.txt, the capsules, the
// points along them, a joint's frame, and the spawn's packing.

#include "game/GrassTouch.h"
#include "game/PsysKindList.h"

#include <cmath>
#include <cstdio>
#include <map>

using namespace tsv::grasstouch;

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

bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }
bool NearV(V3 a, V3 b, float eps = 1e-3f) {
    return Near(a.x, b.x, eps) && Near(a.y, b.y, eps) && Near(a.z, b.z, eps);
}

// A joint's row-vector matrix: turned `yaw` round Z, scaled by `scale`, at `t`.
void Matrix(float yaw, float scale, V3 t, float m[16]) {
    const float c = std::cos(yaw) * scale, s = std::sin(yaw) * scale;
    const float rows[16] = {c, s, 0, 0, -s, c, 0, 0, 0, 0, scale, 0, t.x, t.y, t.z, 1};
    for (int i = 0; i < 16; ++i) m[i] = rows[i];
}
}  // namespace

int main() {
    // --- grass_touch.txt ---
    {
        const Settings s = Parse("", false);
        Check("defaults: on", s.on && !s.probe && !s.file);
        Check("defaults: body and hands on", s.body && s.hands);
        Check("defaults: radii 30 and 6", s.bodyRadius == 30.0f && s.handRadius == 6.0f);
        Check("defaults: strength 1, no effect", s.strength == 1.0f && s.effects == 0);
    }
    {
        const Settings s = Parse("body 40\nhands 8 strength 2\neffect 21012EED06B74C32\n");
        Check("parse: body 40", s.bodyRadius == 40.0f);
        Check("parse: hands 8", s.handRadius == 8.0f);
        Check("parse: strength 2", s.strength == 2.0f);
        Check("parse: one effect", s.effects == 1 && s.effect[0] == 0x21012EED06B74C32ull);
        Check("parse: file", s.file);
    }
    {
        const Settings s = Parse("OFF\nPROBE\nbody off hands off\n");
        Check("parse: off (any case)", !s.on);
        Check("parse: probe", s.probe);
        Check("parse: body off", !s.body);
        Check("parse: hands off", !s.hands);
    }
    {
        const Settings s = Parse("body 99 hands 1 strength 9 strength nan\n# body 20\n");
        Check("parse: out of range body ignored", s.bodyRadius == kDefaultBody);
        Check("parse: out of range hands ignored", s.handRadius == kDefaultHands);
        Check("parse: out of range strength ignored", s.strength == 1.0f);
    }
    {
        const Settings s =
            Parse("effect 1 effect 2 effect 1 effect 3 effect 4 effect 5 effect zz effect 0\n");
        Check("parse: effects kept once, at most four", s.effects == 4);
        Check("parse: effects in order", s.effect[0] == 1 && s.effect[3] == 4);
        Check("parse: 0 and junk not effects", Parse("effect 0 effect zz").effects == 0);
        Check("parse: -1 not an effect", Parse("effect FFFFFFFFFFFFFFFF").effects == 0);
    }
    {
        // The psys by name: hashed as the game does (lower case, h * 101 + c).
        Check("names: grass_displacement's hash (core_common.sprig)",
              tsv::fxcat::NameHash("grass_displacement") == 0x7A8D3E8B2642E9B8ull);
        Check("names: PsysGrassDisplacement's hash",
              tsv::fxcat::NameHash("PsysGrassDisplacement") == 0xA2D879AFCF107020ull);
        const Settings s = Parse("effect Grass_Displacement effect psysgrassdisplacement\n");
        Check("parse: names hashed (any case)",
              s.effects == 2 && s.effect[0] == 0x7A8D3E8B2642E9B8ull &&
                  s.effect[1] == 0xA2D879AFCF107020ull);
        Check("parse: a short or odd word is not a name",
              Parse("effect zz effect grass! effect ffffff_ effect grass-touch").effects == 1);
        Check("parse: a hex-looking word stays hex", Parse("effect abcdef").effect[0] == 0xABCDEF);
        Check("defaults: grass_displacement tried first",
              kDefaultNameCount >= 2 && std::string(kDefaultNames[0]) == "grass_displacement");
    }
    Check("parse: off then on", Parse("off on").on);
    Check("same: equal", SameShapes(Parse("body 40"), Parse("body 40")));
    Check("same: a radius differs", !SameShapes(Parse("body 40"), Parse("body 41")));
    Check("same: an effect differs", !SameShapes(Parse("effect 1"), Parse("effect 2")));

    // --- the capsule ---
    {
        Capsule c;
        c.a = {0, 0, 0};
        c.b = {0, 0, 100};
        c.radius = 10;
        Check("distance: on the axis is -r", Near(Distance(c, {0, 0, 50}), -10.0f));
        Check("distance: at the side", Near(Distance(c, {25, 0, 50}), 15.0f));
        Check("distance: past an end is round", Near(Distance(c, {0, 0, 130}), 20.0f));
        Check("distance: below the start", Near(Distance(c, {0, 30, -40}), 40.0f));
        Capsule p = c;
        p.b = p.a;
        Check("distance: a point capsule is a sphere", Near(Distance(p, {3, 4, 0}), -5.0f));
    }

    // --- points along ---
    Check("points: 120 cm at 30 is 5", PointsAlong(120.0f, 30.0f, 1.0f) == 5);
    Check("points: strength 2 doubles them", PointsAlong(120.0f, 30.0f, 2.0f) == 9);
    Check("points: a short one has its two ends", PointsAlong(4.0f, 6.0f, 1.0f) == 2);
    Check("points: zero length is one", PointsAlong(0.0f, 6.0f, 1.0f) == 1);
    Check("points: capped", PointsAlong(1000.0f, 2.0f, 4.0f) == kMostPerCapsule);
    Check("points: NAN is one", PointsAlong(NAN, 6.0f, 1.0f) == 1);
    Check("points: exact multiple", PointsAlong(24.0f, 6.0f, 1.0f) == 5);

    // --- the body ---
    {
        const Capsule body = BodyCapsule(30.0f);
        Check("body: on the entity", body.joint == kRootJoint && body.ring);
        Check("body: feet to chest", body.a.z == kBodyBottom && body.b.z == kBodyTop);
        Emitter e[kMostEmitters];
        const int n = PlaceCapsule(body, 1.0f, e, 0, kMostEmitters);
        Check("body: 5 along, each with a ring of 4", n == 25);
        bool inside = true, upright = true;
        for (int i = 0; i < n; ++i) {
            inside = inside && Distance(body, e[i].at) <= 1e-3f;
            upright = upright && e[i].at.z >= kBodyBottom - 1e-3f && e[i].at.z <= kBodyTop + 1e-3f;
        }
        Check("body: every point inside the cylinder", inside);
        Check("body: every point between feet and chest", upright);
        Check("body: the first at the bottom", NearV(e[0].at, {0, 0, kBodyBottom}));
        Check("body: its ring at 0.7 r", NearV(e[1].at, {21, 0, kBodyBottom}));
        Check("body: local is its own place", NearV(e[3].local, e[3].at));
        Check("body: room respected", PlaceCapsule(body, 1.0f, e, 0, 7) == 7);
        Check("body: appended after n", PlaceCapsule(body, 1.0f, e, 60, kMostEmitters) == 64);
    }

    // --- the arms ---
    {
        ArmJoints j;
        j.known[0] = j.known[1] = true;
        j.elbow[0] = {0, 0, 100};
        j.wrist[0] = {26, 0, 100};
        j.tip[0] = {44, 0, 100};
        j.elbow[1] = {0, 50, 100};
        j.wrist[1] = {0, 76, 100};
        j.tip[1] = {0, 94, 100};
        Capsule c[4];
        const int n = ArmCapsules(j, 6.0f, c, 4);
        Check("arms: four capsules", n == 4);
        Check("arms: left forearm on 505", c[0].part == kLeftForearm && c[0].joint == 505);
        Check("arms: left hand on 513", c[1].part == kLeftHand && c[1].joint == 513);
        Check("arms: right forearm on 553", c[2].part == kRightForearm && c[2].joint == 553);
        Check("arms: right hand on 561", c[3].part == kRightHand && c[3].joint == 561);
        Check("arms: radius", c[0].radius == 6.0f && c[3].radius == 6.0f);
        Check("arms: elbow to wrist", NearV(c[0].a, j.elbow[0]) && NearV(c[0].b, j.wrist[0]));
        Check("arms: wrist to tip", NearV(c[1].a, j.wrist[0]) && NearV(c[1].b, j.tip[0]));
        Emitter e[kMostEmitters];
        int m = 0;
        for (int i = 0; i < n; ++i) m = PlaceCapsule(c[i], 1.0f, e, m, kMostEmitters);
        Check("arms: 26 cm -> 6 points, 18 cm -> 4, both sides", m == 20);
        const Counts k = Count(e, m, n);
        Check("arms: counted by part", k.part[kLeftForearm] == 6 && k.part[kLeftHand] == 4 &&
                                           k.part[kRightForearm] == 6 && k.part[kRightHand] == 4 &&
                                           k.part[kBody] == 0 && k.total == 20 && k.capsules == 4);
        Check("arms: no ring", NearV(e[1].at, {5.2f, 0, 100}));
        Check("arms: room", ArmCapsules(j, 6.0f, c, 3) == 2);

        ArmJoints bad = j;
        bad.wrist[0] = {80, 0, 100};  // an 80 cm forearm: not Jin's arm
        Check("arms: a long forearm is left out", ArmCapsules(bad, 6.0f, c, 4) == 2 &&
                                                       c[0].part == kRightForearm);
        bad = j;
        bad.tip[1] = {0, 77, 100};  // a 1 cm hand
        Check("arms: a short hand is left out", ArmCapsules(bad, 6.0f, c, 4) == 2);
        bad = j;
        bad.known[0] = false;
        bad.elbow[1].x = NAN;
        Check("arms: unknown and NAN sides left out", ArmCapsules(bad, 6.0f, c, 4) == 0);
    }

    // --- a joint's frame ---
    {
        float m[16];
        Matrix(0.0f, 1.0f, {10, 20, 30}, m);
        V3 l;
        Check("frame: identity turn", WorldToLocal(m, {11, 22, 33}, &l) && NearV(l, {1, 2, 3}));
        Matrix(1.5707964f, 1.0f, {0, 0, 0}, m);  // X -> world Y, Y -> world -X
        Check("frame: turned 90", WorldToLocal(m, {0, 5, 0}, &l) && NearV(l, {5, 0, 0}));
        Check("frame: and back", NearV(LocalToWorld(m, l), {0, 5, 0}));
        Matrix(0.7f, 2.0f, {100, -50, 7}, m);  // a scale in the rows
        const V3 w{123, -40, 50};
        Check("frame: scaled round trip", WorldToLocal(m, w, &l) && NearV(LocalToWorld(m, l), w, 1e-2f));
        float bad[16];
        Matrix(0.0f, 1.0f, {0, 0, 0}, bad);
        bad[4] = 1.0f;  // row 1 along row 0
        Check("frame: a sheared matrix refused", !WorldToLocal(bad, w, &l));
        Matrix(0.0f, 1.0f, {0, 0, 0}, bad);
        bad[12] = NAN;
        Check("frame: NAN refused", !WorldToLocal(bad, w, &l));
        float zero[16] = {};
        Check("frame: zero rows refused", !WorldToLocal(zero, w, &l));

        // A forearm's points held by the elbow joint stay on the forearm when the joint turns.
        Matrix(0.3f, 1.0f, {0, 0, 100}, m);
        Capsule fore;
        fore.part = kLeftForearm;
        fore.joint = 505;
        fore.a = {0, 0, 100};
        fore.b = LocalToWorld(m, {26, 0, 0});
        fore.radius = 6.0f;
        Emitter e[kMostEmitters];
        const int n = PlaceCapsule(fore, 1.0f, e, 0, kMostEmitters);
        bool all = true;
        for (int i = 0; i < n; ++i) all = all && WorldToLocal(m, e[i].at, &e[i].local);
        Check("frame: forearm points into the elbow's frame", all && n == 6);
        Check("frame: the wrist end is 26 along X", NearV(e[n - 1].local, {26, 0, 0}, 1e-2f));
        float moved[16];
        Matrix(1.2f, 1.0f, {5, 5, 90}, moved);
        Capsule after = fore;
        after.a = LocalToWorld(moved, {0, 0, 0});
        after.b = LocalToWorld(moved, {26, 0, 0});
        bool on = true;
        for (int i = 0; i < n; ++i) on = on && Distance(after, LocalToWorld(moved, e[i].local)) < -5.9f;
        Check("frame: the points follow the turned forearm", on);
    }

    // --- the packing ---
    {
        Emitter e;
        e.local = {1.5f, -2.0f, 90.0f};
        float out[4] = {9, 9, 9, 9};
        Pack(e, out);
        Check("pack: xyz then 1", out[0] == 1.5f && out[1] == -2.0f && out[2] == 90.0f &&
                                      out[3] == 1.0f);
        Check("pack: 16 bytes", sizeof(out) == 16);
    }
    Check("names: every part named", std::string(PartName(kBody)) == "body" &&
                                         std::string(PartName(kRightHand)) == "right hand" &&
                                         std::string(PartName(99)) == "?");
    Check("budget: body + both arms fit", 25 + 20 <= kMostEmitters);

    // --- the arms only when low ---
    {
        Check("low: default 110 cm", Parse("").low == kDefaultLow && kDefaultLow == 110.0f);
        Check("low: 90", Parse("low 90").low == 90.0f);
        Check("low: off is always", Parse("low off").low == 0.0f);
        Check("low: out of range ignored", Parse("low 10 low 500").low == kDefaultLow);
        Check("low: a gate change is not a shape change",
              SameShapes(Parse("low 90"), Parse("low 120")) && !SameGate(Parse("low 90"), Parse("low 120")));
        Check("low: same gate", SameGate(Parse("low 90 body 40"), Parse("low 90")));

        Capsule hand;
        hand.a = {0, 0, 180};
        hand.b = {0, 0, 160};
        Check("lowest: the lower end above the ground", Near(LowestAbove(hand, 50.0f), 110.0f));
        Check("gate: below the line starts", StaysLow(100.0f, false, 110.0f));
        Check("gate: at the line starts", StaysLow(110.0f, false, 110.0f));
        Check("gate: above the line does not start", !StaysLow(115.0f, false, 110.0f));
        Check("gate: inside the band stays", StaysLow(120.0f, true, 110.0f));
        Check("gate: past the band stops", !StaysLow(126.0f, true, 110.0f));
        Check("gate: off is always low", StaysLow(500.0f, false, 0.0f));
        Check("gate: NAN keeps the state", StaysLow(NAN, true, 110.0f) && !StaysLow(NAN, false, 110.0f));
        Check("held: on the body's axis, inside its cylinder",
              kHeldPlace[0] == 0.0f && kHeldPlace[1] == 0.0f && kHeldPlace[2] >= kBodyBottom &&
                  kHeldPlace[2] <= kBodyTop && kHeldPlace[3] == 1.0f);
    }

    // --- the 10 s count ---
    {
        FedWindow w;
        Check("window: not due before it begins", !Due(w, 50000));
        FedTick t;
        t.fed[kBody] = 25;
        t.fed[kLeftHand] = 4;
        t.held = 6;
        t.unknown = 1;
        Check("tick: total is fed and unknown, not held", Total(t) == 30);
        Add(w, t, 1000);
        FedTick u;
        u.fed[kBody] = 15;
        Add(w, u, 1100);
        Check("window: two ticks", w.ticks == 2 && w.start == 1000);
        Check("window: body per tick", Near(PerTick(w, w.fed[kBody]), 20.0f));
        Check("window: all fed per tick", Near(FedPerTick(w), 22.5f));
        Check("window: held per tick", Near(PerTick(w, w.held), 3.0f));
        Check("window: peak", w.peak == 30);
        Check("window: not due at 9.9 s", !Due(w, 10900));
        Check("window: due at 10 s", Due(w, 11000));
        Check("window: no ticks is 0", PerTick(FedWindow{}, 5) == 0.0f);
        FedWindow z;
        Add(z, FedTick{}, 0);
        Check("window: a start at time 0 still begins", z.start != 0);
    }

    // --- every loaded psys: the scene's list ---
    {
        using namespace tsv::psyskinds;
        Check("list: psys list's place in the scene",
              ListHead(0x140000000ull, kPsysKind) == 0x140000000ull + 0x1ED1FD0 + 0x12078 + 0x3C80);
        std::map<uint64_t, uint64_t> mem;
        auto read = [&](uint64_t a, uint64_t* out) {
            const auto it = mem.find(a);
            if (it == mem.end()) return false;
            *out = it->second;
            return true;
        };
        const uint64_t head = 0x5000000;
        mem[head] = 0x100000;  // first
        mem[0x100000 + kNext] = 0x200000;
        mem[0x200000 + kNext] = 0x300000;
        mem[0x300000 + kNext] = 0;
        int n = 0;
        uint64_t seen[8] = {};
        int at = 0;
        Walked w = Walk(head, read, [&](uint64_t r) { seen[at < 7 ? at++ : 7] = r; return true; }, 100, &n);
        Check("walk: three to the end", w == Walked::kEnd && n == 3 && seen[0] == 0x100000 &&
                                            seen[2] == 0x300000);
        w = Walk(head, read, [&](uint64_t r) { return r != 0x200000; }, 100, &n);
        Check("walk: stops when asked", w == Walked::kStopped && n == 2);
        w = Walk(head, read, [](uint64_t) { return true; }, 2, &n);
        Check("walk: cut at its bound", w == Walked::kCut && n == 2);
        mem[0x300000 + kNext] = 0x100000;  // back to the first
        w = Walk(head, read, [](uint64_t) { return true; }, 100, &n);
        Check("walk: a loop to the first refused", w == Walked::kBroken && n == 3);
        mem[0x300000 + kNext] = 0x300000;  // to itself
        w = Walk(head, read, [](uint64_t) { return true; }, 100, &n);
        Check("walk: a self-loop refused", w == Walked::kBroken);
        mem[0x300000 + kNext] = 0x400000;  // unreadable next's next
        w = Walk(head, read, [](uint64_t) { return true; }, 100, &n);
        Check("walk: an unreadable entry is broken", w == Walked::kBroken && n == 4);
        mem[0x300000 + kNext] = 0x20;  // a low address
        w = Walk(head, read, [](uint64_t) { return true; }, 100, &n);
        Check("walk: a low address is broken", w == Walked::kBroken && n == 3);
        mem[head] = 0;
        w = Walk(head, read, [](uint64_t) { return true; }, 100, &n);
        Check("walk: an empty list", w == Walked::kEnd && n == 0);
        w = Walk(0x7777, read, [](uint64_t) { return true; }, 100, &n);
        Check("walk: an unreadable head", w == Walked::kBroken && n == 0);
        Check("walk: names", std::string(WalkedName(Walked::kCut)).find("CUT") != std::string::npos);

        Ranked top[3];
        int k = 0;
        const int counts[] = {5, 9, 1, 9, 12, 3};
        for (int i = 0; i < 6; ++i) {
            Ranked r;
            r.hash = static_cast<uint64_t>(i + 1);
            r.instances = counts[i];
            k = KeepTop(top, k, 3, r);
        }
        Check("top: three kept", k == 3);
        Check("top: largest first", top[0].instances == 12 && top[1].instances == 9 &&
                                        top[2].instances == 9);
        Check("top: a tie keeps the first seen first", top[1].hash == 2 && top[2].hash == 4);
        Ranked one;
        one.instances = 1;
        Check("top: no room keeps none", KeepTop(top, 0, 0, one) == 0);
    }

    std::printf("grass_touch_selftest: %d/%d checks passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
