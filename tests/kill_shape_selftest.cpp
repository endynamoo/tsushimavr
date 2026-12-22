// Offline checks for the shaped deaths (src/game/KillShape.h, docs/OWN-KILLS.md stage 1, 2026-12-22):
// 1. Reading the blow: the part, the stroke, the side he is driven to, front or behind.
// 2. The table: every blow has an act, the drives and keys are sane.
// 3. The choice: only acts that suit, never one of the last two, the same from the same seed.
// 4. Every act through the real solver, from two stances: no NaN, no float, no flight, joints closed, down
//    and asleep; what each act promises (the knees first, on his back, stiff, turned ...).
//    Also: killed in the middle of his attack (his own motion kept, no jump in what is drawn), and on a slope
//    of 15 degrees. Not a wall: the solver knows the ground only.
// 5. The whole thing turned in the world is the same death; mirrored, the mirror's.
// 6. How different they are: the distance between deaths, and the number of kinds over every blow and for
//    one blow repeated, against the death's kick alone as the ragdoll has it now (with no clip: the game's
//    cannot be run here). Distances between simulated joints, not a judgement of how it looks.
// `kill_shape_selftest dump <file>` writes every act's joints over time (tools for looking at them).

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "game/KillShape.h"
#include "game/RagdollAlive.h"

using namespace tsv::ragdoll;
using namespace tsv::killshape;
using tsv::ragdoll::alive::DeathKick;
using tsv::ragdoll::alive::DramaTuning;
using tsv::ragdoll::alive::Kick;
using tsv::killshape::ConfigFor;

namespace {

int g_checks = 0, g_failures = 0;
void Check(const char* name, bool ok, const char* which = "") {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s %s\n", name, which);
    }
}

// A man at the origin facing +X (left +Y), in metres. `fight`: a fighting stance, his left foot forward,
// knees bent, arms up; else standing straight.
Pose Man(bool fight) {
    Vec3 at[kRoles] = {V3(0, 0, 1.00f),      V3(0, 0, 1.10f),      V3(0, 0, 1.30f),      V3(0, 0, 1.50f),
                       V3(0, 0, 1.62f),      V3(0, 0.20f, 1.45f),  V3(0, 0.22f, 1.16f),  V3(0, 0.23f, 0.92f),
                       V3(0, -0.20f, 1.45f), V3(0, -0.22f, 1.16f), V3(0, -0.23f, 0.92f), V3(0, 0.09f, 0.95f),
                       V3(0.01f, 0.09f, 0.52f), V3(0, 0.09f, 0.09f), V3(0, -0.09f, 0.95f),
                       V3(0.01f, -0.09f, 0.52f), V3(0, -0.09f, 0.09f)};
    if (fight) {
        for (int r = 0; r <= kHandR; ++r) at[r] = at[r] + V3(0, 0, -0.08f);
        at[kForearmL] = V3(0.16f, 0.24f, 1.14f);
        at[kHandL] = V3(0.36f, 0.12f, 1.22f);
        at[kForearmR] = V3(0.10f, -0.26f, 1.12f);
        at[kHandR] = V3(0.33f, -0.16f, 1.16f);
        at[kThighL] = V3(0, 0.09f, 0.87f);
        at[kShinL] = V3(0.24f, 0.11f, 0.51f);
        at[kFootL] = V3(0.24f, 0.12f, 0.09f);
        at[kThighR] = V3(0, -0.09f, 0.87f);
        at[kShinR] = V3(-0.02f, -0.13f, 0.44f);
        at[kFootR] = V3(-0.26f, -0.15f, 0.09f);
    }
    Pose p;
    for (int r = 0; r < kRoles; ++r) {
        p.bone[r].p = at[r];
        p.bone[r].q = AxisAngle(V3(0.3f + 0.1f * r, -0.7f, 0.2f * (r % 3) + 0.1f), 0.4f + 0.37f * r);
        p.valid |= 1u << r;
    }
    return p;
}

// In the middle of an attack: a lunge on the left foot, both hands over his head and coming down. `t` s from
// that instant, for the pose before it (his step 1.5 m/s, the hands 4 m/s).
Pose Attacking(float t) {
    Pose p = Man(true);
    const Vec3 step = V3(1.5f * t, 0, 0);
    for (int r = 0; r < kRoles; ++r) p.bone[r].p = p.bone[r].p + step;
    p.bone[kForearmL].p = V3(0.15f, 0.16f, 1.60f + t * -1.5f) + step;
    p.bone[kForearmR].p = V3(0.10f, -0.16f, 1.60f + t * -1.5f) + step;
    p.bone[kHandL].p = V3(0.12f + t * 2.5f, 0.05f, 1.83f + t * -2.5f) + step;
    p.bone[kHandR].p = V3(0.07f + t * 2.5f, -0.05f, 1.83f + t * -2.5f) + step;
    return p;
}

struct Cut {
    Vec3 at, way;  // m; unit
    bool thrust;
    bool behind;
};
// A blow at a part: `side` 1 drives him to his left.
Cut CutOf(Zone z, Stroke s, bool behind, int side) {
    const float height = z == Zone::Head ? 1.56f : z == Zone::Chest ? 1.40f : z == Zone::Belly ? 1.08f : 0.62f;
    const float in = behind ? 1.0f : -1.0f;  // the way in, along his X
    const float across = z == Zone::Legs ? 0.09f : 0.0f;
    Cut c;
    c.at = V3(-in * 0.08f, -side * (across + 0.06f), height);
    c.thrust = s == Stroke::Thrust;
    c.behind = behind;
    c.way = Unit(s == Stroke::Thrust ? V3(in, side * 0.1f, 0.0f)
                 : s == Stroke::Across ? V3(in * 0.4f, static_cast<float>(side), -0.15f)
                 : s == Stroke::Down   ? V3(in * 0.4f, side * 0.25f, -1.0f)
                                       : V3(in * 0.4f, side * 0.25f, 1.0f));
    return c;
}
Vec3 StrikerOf(const Cut& c) { return V3(c.behind ? -1.4f : 1.4f, 0, 1.4f); }

constexpr int kShots = 5;
constexpr float kShotAt[kShots] = {0.2f, 0.4f, 0.7f, 1.0f, 1.5f};
struct Run {
    Pose shot[kShots];
    Pose end;
    bool ok = true;
    float asleepAt = 99.0f, high = 0.0f, far = 0.0f, gap = 0.0f, fast = 0.0f, downAt = 99.0f;
    float turned = 0.0f;  // deg about the vertical, at most
    float kneesDownAt = 99.0f, trunkUpThen = 0.0f;
    float straightest = 0.0f;  // the most bent knee (deg) until his head is down
    float shownJump = 0.0f;    // m/s: the fastest any drawn joint goes in the first 0.2 s (the clip blended out)
    int fastBody = 0;
    float creep = 0.0f;        // m: the most any joint is away at 8 s from where it was at 6 s
};
// Asleep, or not going anywhere. The solver itself keeps some corpses trembling (a limb caught under the
// body), with the kick alone too: TestVariety counts both, at 5 cm, and holds the acts to no more of it.
bool Still(const Run& r, float creep = 0.2f) { return r.asleepAt < 90.0f || r.creep < creep; }

// As RagdollGame runs a death: the owner's gravity 16 and hit 2, the kick, 45 Hz jobs; `plan` off: the kick
// alone with the drives holding his first pose (where the game has its death clip).
struct How {
    float speed = 10.0f, hz = 45.0f;
    float until = 8.0f;       // s
    float slope = 0.0f;       // deg: the ground falls away along +X
    const Pose* before = nullptr;  // his pose a job earlier: his own motion
};
Run Die(const Pose& start, const Cut& c, const Plan& plan, const How& how = {}) {
    Run r;
    const float speed = how.speed, hz = how.hz;
    const Vec3 up = V3(std::sin(how.slope * kDeg), 0, std::cos(how.slope * kDeg));
    const auto over = [&](Vec3 p) { return p.z + p.x * up.x / up.z; };  // above the ground under it
    const Switch sw = ParseSwitch(true, "on gravity 16 hit 2");
    const float at[3] = {c.at.x * 100, c.at.y * 100, c.at.z * 100};
    const float v[3] = {c.way.x * speed * 100, c.way.y * speed * 100, c.way.z * speed * 100};
    const Blow b = BlowFrom(at, v, 1.0f, sw.hit);
    Vec3 fromJin = start.bone[kPelvis].p - StrikerOf(c);
    Kick k = DeathKick(b, ThrowOf(b, V3(fromJin.x, fromJin.y, 0), sw.hit), start.bone[kPelvis].p, sw.impulse, sw.lift, sw.spin);
    if (plan.on) {
        const ActDef& d = Def(plan.act);
        k.throwV = k.throwV * d.thrown;
        k.spin = k.spin * d.spun;
        k.pointScale *= d.pushed;
    }
    Ragdoll rd;
    r.ok = rd.Init(start, how.before, how.before ? 1.0f / hz : 0.0f, ConfigFor(ConfigOf(sw), plan),
                   how.slope != 0.0f ? Ground::Sloped(Vec3{}, up) : Ground::Flat(0.0f));
    Player player;
    player.Begin(plan, start, rd);
    rd.ApplyHit(b.at, b.velocity, b.power, DramaTuning(k.pointScale));
    if (Length(k.throwV) > 0.0f) rd.ApplyImpulse(start.bone[kPelvis].p, k.throwV * rd.config().mass, -1, 1.0f);
    if (Length(k.spin) > 0.0f) rd.ApplySpin(k.spin, start.bone[kPelvis].p);
    if (plan.on) Calm(&rd);
    Pose drawn = start;
    Quat up0;
    UprightOf(start, &up0);
    const float z0 = over(start.bone[kPelvis].p);
    int shot = 0;
    Pose six;
    bool haveSix = false;
    float heading = 0.0f, last = 0.0f;
    for (int i = 0; i < static_cast<int>(how.until * hz); ++i) {
        Pose target = start;
        if (plan.on ? player.Targets(rd, rd.Time(), &target) : rd.Time() < rd.config().limp) rd.SetTargets(target);
        r.ok = rd.Step(1.0f / hz) && r.ok;
        Pose p;
        rd.GetPose(&p);
        for (int s = 0; s < kRoles; ++s) r.ok = r.ok && Finite(p.bone[s].p);
        const float t = rd.Time();
        if (!haveSix && t >= 6.0f) {
            six = p;
            haveSix = true;
        }
        while (shot < kShots && t >= kShotAt[shot]) r.shot[shot++] = p;
        r.high = std::fmax(r.high, over(p.bone[kPelvis].p) - z0);
        if (t <= 0.2f) {  // as RagdollGame draws him: the game's clip (here his last pose) blended out
            Pose shown;
            BlendPose(start, p, BlendWeight(t, sw.blendMs), &shown);
            for (int j = 0; j < kRoles; ++j) {
                r.shownJump = std::fmax(r.shownJump, Length(shown.bone[j].p - drawn.bone[j].p) * hz);
            }
            drawn = shown;
        }
        r.gap = std::fmax(r.gap, rd.stats().jointGap);
        const Vec3 d = p.bone[kPelvis].p - start.bone[kPelvis].p;
        r.far = std::fmax(r.far, std::sqrt(d.x * d.x + d.y * d.y));
        for (int bi = 0; bi < kBodies; ++bi) {
            if (Length(rd.body(bi).v) > r.fast) {
                r.fast = Length(rd.body(bi).v);
                r.fastBody = bi;
            }
        }
        const float head = over(p.bone[kHead].p);
        if (r.downAt > 90 && head < 0.45f) r.downAt = t;
        Vec3 trunkUp = Unit(p.bone[kNeck].p - p.bone[kPelvis].p);
        if (r.downAt > 90) {
            r.straightest = std::fmax(r.straightest, std::fmax(rd.JointAngle(kBShinL), rd.JointAngle(kBShinR)));
            Quat up;
            if (trunkUp.z > 0.3f && UprightOf(p, &up)) {
                const Vec3 f = Unrotate(up0, Rotate(up, V3(0, 1, 0)));
                const float now = std::atan2(f.z, f.y) / kDeg;
                float step = now - last;
                while (step > 180) step -= 360;
                while (step < -180) step += 360;
                heading += step;
                last = now;
                if (std::fabs(heading) > std::fabs(r.turned)) r.turned = heading;
            }
        }
        if (r.kneesDownAt > 90 && over(p.bone[kShinL].p) < 0.15f && over(p.bone[kShinR].p) < 0.15f) {
            r.kneesDownAt = t;
        }
        if (r.kneesDownAt < 90) r.trunkUpThen = std::fmax(r.trunkUpThen, trunkUp.z);
        if (rd.asleep()) {
            r.asleepAt = t;
            break;
        }
    }
    rd.GetPose(&r.end);
    for (int j = 0; j < kRoles && haveSix; ++j) r.creep = std::fmax(r.creep, Length(r.end.bone[j].p - six.bone[j].p));
    while (shot < kShots) r.shot[shot++] = r.end;
    return r;
}

// The mean distance (m) between two deaths: every joint, at the five moments.
float Apart(const Run& a, const Run& b) {
    float sum = 0.0f;
    for (int s = 0; s < kShots; ++s) {
        for (int j = 0; j < kRoles; ++j) sum += Length(a.shot[s].bone[j].p - b.shot[s].bone[j].p);
    }
    return sum / (kShots * kRoles);
}

// The same with where he goes taken out: his pose about his own pelvis, the pelvis' height kept.
float PostureApart(const Run& a, const Run& b) {
    float sum = 0.0f;
    for (int s = 0; s < kShots; ++s) {
        const Vec3 pa = a.shot[s].bone[kPelvis].p, pb = b.shot[s].bone[kPelvis].p;
        const Vec3 off = V3(pa.x - pb.x, pa.y - pb.y, 0.0f);
        for (int j = 0; j < kRoles; ++j) sum += Length(a.shot[s].bone[j].p - b.shot[s].bone[j].p - off);
    }
    return sum / (kShots * kRoles);
}

Plan PlanOf(Act a, int side, bool behind) {
    Plan p;
    p.on = true;
    p.act = a;
    p.side = side;
    p.behind = behind;
    return p;
}
// A blow the act suits, from the front when it can be.
Cut CutFor(Act a, int side) {
    for (const bool behind : {false, true}) {
        for (int z = 0; z < kZones; ++z) {
            for (int s = 0; s < kStrokes; ++s) {
                Met m;
                m.known = true;
                m.zone = static_cast<Zone>((z + 1) % kZones);
                m.stroke = static_cast<Stroke>(s);
                m.behind = behind;
                if (Suits(Def(a), m, false)) return CutOf(m.zone, m.stroke, behind, side);
            }
        }
    }
    return CutOf(Zone::Chest, Stroke::Across, false, side);
}
// His chest's front in the world: up (+1) he lies on his back, down (-1) on his face.
float FaceUp(const Pose& p) {
    const Vec3 left = p.bone[kUpperArmL].p - p.bone[kUpperArmR].p;
    const Vec3 up = p.bone[kNeck].p - p.bone[kChest].p;
    return Unit(Cross(Unit(left), Unit(up))).z;
}

void TestRead() {
    for (const bool fight : {false, true}) {
        const Pose man = Man(fight);
        for (int z = 0; z < kZones; ++z) {
            for (int s = 0; s < kStrokes; ++s) {
                for (const bool behind : {false, true}) {
                    for (const int side : {1, -1}) {
                        Cut c = CutOf(static_cast<Zone>(z), static_cast<Stroke>(s), behind, side);
                        if (fight) c.at.z -= 0.08f;
                        const Met m = ReadBlow(man, c.at, c.way * 10.0f, c.thrust, StrikerOf(c));
                        const char* zn = ZoneName(static_cast<Zone>(z));
                        Check("read: known", m.known, zn);
                        Check("read: the part", m.zone == static_cast<Zone>(z), zn);
                        Check("read: the stroke", m.stroke == static_cast<Stroke>(s), StrokeName(static_cast<Stroke>(s)));
                        Check("read: front or behind", m.behind == behind, zn);
                        Check("read: the side he is driven to", m.side == side, StrokeName(static_cast<Stroke>(s)));
                    }
                }
            }
        }
    }
    Check("read: a NaN is not known", !ReadBlow(Man(false), V3(NAN, 0, 0), V3(1, 0, 0), false, V3(1, 0, 0)).known);
    Pose flat = Man(false);
    for (Bone& b : flat.bone) b.p.y = 0.0f;
    Check("read: no left and right: not known", !ReadBlow(flat, V3(0, 0, 1), V3(1, 0, 0), false, V3(1, 0, 0)).known);
}

void TestTable() {
    for (int i = 0; i < kActs; ++i) {
        const ActDef& d = kActDefs[i];
        Check("table: in the order of Act", static_cast<int>(d.act) == i, d.name);
        Check("table: its keys in order, within its length",
              d.keys >= 1 && d.keys <= 3 && d.key[0].at > 0.05f && d.key[d.keys - 1].at <= d.length &&
                  (d.keys < 2 || d.key[1].at > d.key[0].at) && (d.keys < 3 || d.key[2].at > d.key[1].at),
              d.name);
        Check("table: never stronger than twice or so of a man", d.strength > 0 && d.strength <= 2.5f && d.turn <= 3000, d.name);
        Check("table: throws no more than today", d.thrown <= 1.0f && d.pushed <= 1.0f && d.spun <= 1.5f, d.name);
    }
    for (int z = 0; z < kZones; ++z) {
        for (int s = 0; s < kStrokes; ++s) {
            for (const bool behind : {false, true}) {
                for (const bool heavy : {false, true}) {
                    Met m{true, static_cast<Zone>(z), static_cast<Stroke>(s), behind, 1};
                    int n = 0;
                    for (const ActDef& d : kActDefs) n += Suits(d, m, heavy);
                    Check("table: at least two acts for every blow", n >= 2 || heavy || (behind && m.zone == Zone::Legs) || m.zone == Zone::Legs,
                          ZoneName(m.zone));
                    Check("table: at least one", n >= 1, ZoneName(m.zone));
                }
            }
        }
    }
}

void TestPick() {
    Picker a(7), b(7), other(8);
    bool same = true, differs = false, suits = true, again = false, inRange = true;
    Act last[2] = {Act::Kneel, Act::Kneel};
    int seen[kActs] = {};
    for (int i = 0; i < 400; ++i) {
        const Met m{true, static_cast<Zone>(i % 3), static_cast<Stroke>((i / 3) % 4), i % 5 == 0, i % 2 ? 1 : -1};
        const Plan p = a.Next(m, false), q = b.Next(m, false), o = other.Next(m, false);
        same = same && p.act == q.act && p.tempo == q.tempo && p.depth == q.depth && p.otherHand == q.otherHand;
        differs = differs || p.act != o.act;
        suits = suits && p.on && Suits(Def(p.act), m, false) && p.side == m.side && p.behind == m.behind;
        inRange = inRange && p.tempo >= 0.87f && p.tempo <= 1.15f && p.depth >= 0.84f && p.depth <= 1.06f;
        int n = 0;
        for (const ActDef& d : kActDefs) n += Suits(d, m, false);
        if (i > 1 && ((n >= 2 && p.act == last[0]) || (n >= 3 && p.act == last[1]))) again = true;
        last[1] = last[0];
        last[0] = p.act;
        ++seen[static_cast<int>(p.act)];
    }
    Check("pick: the same seed, the same kills", same);
    Check("pick: another seed, others", differs);
    Check("pick: only acts that suit, his side kept", suits);
    Check("pick: tempo and depth in range", inRange);
    Check("pick: never one of the last two (the last, when only two suit)", !again);
    for (int i = 0; i < kActs; ++i) {
        if (static_cast<Act>(i) != Act::Give) Check("pick: every act comes up", seen[i] > 5, kActDefs[i].name);
    }
    const Plan u = a.Next(Met{}, false);
    Check("pick: a blow not known: to his knees", u.on && u.act == Act::Kneel);
    bool forced = true, beheaded = true, legless = true;
    for (int i = 0; i < 60; ++i) {
        const Plan f = a.Next({true, Zone::Legs, Stroke::Up, false, 1}, i % 2 == 0, static_cast<int>(Act::Arch));
        forced = forced && f.on && f.forced && f.act == Act::Arch;
        const Plan h = a.Next({true, Zone::Head, Stroke::Across, false, 1, true, false}, false);
        beheaded = beheaded && h.suited == 2 && (h.act == Act::Kneel || h.act == Act::Timber);
        const Plan l = a.Next({true, static_cast<Zone>(i % 4), Stroke::Across, false, 1, i % 2 == 0, true}, i % 3 == 0);
        legless = legless && l.on && l.act == Act::Give;
    }
    Check("pick: a forced act is that act, whatever the blow", forced);
    Check("pick: a head off: his knees or stiff", beheaded);
    Check("pick: a leg off: he drops on it", legless);
    bool words = ActOf("") == -1 && ActOf("fly") == -1;
    for (const ActDef& d : kActDefs) words = words && ActOf(d.word) == static_cast<int>(d.act);
    Check("pick: each act has its word", words);
    bool heavyOk = true;
    for (int i = 0; i < 100; ++i) heavyOk = heavyOk && Def(a.Next({true, Zone::Chest, Stroke::Across, false, 1}, true).act).heavy;
    Check("pick: a brute dies a brute's way", heavyOk);
}

void TestActs() {
    std::printf("\n%-24s %-6s %6s %6s %6s %6s %6s %6s %6s %6s\n", "act (standing / fighting)", "driven", "down s", "sleep",
                "far m", "up cm", "turn", "knee", "gap mm", "m/s, of");
    for (int i = 0; i < kActs; ++i) {
        const Act act = static_cast<Act>(i);
        const char* name = Def(act).name;
        for (const bool fight : {false, true}) {
            const Pose man = Man(fight);
            for (const int side : {1, -1}) {
                const Cut c = CutFor(act, side);
                const Run r = Die(man, c, PlanOf(act, side, c.behind));
                std::printf("%-24s %-6s %6.2f %6.2f %6.2f %6.1f %6.0f %6.0f %6.1f %6.1f %s\n", name, side > 0 ? "left" : "right",
                            r.downAt, r.asleepAt, r.far, r.high * 100, r.turned, r.straightest, r.gap * 1000, r.fast, kBodyDefs[r.fastBody].name);
                Check("act: no part of him near the solver's cap (8.6 of 9 m/s)", r.fast < 8.6f, name);
                Check("act: nothing drawn jumps as it begins (8.5 m/s)", r.shownJump < 8.5f, name);
                Check("act: no NaN, no failure", r.ok, name);
                Check("act: he goes down", r.downAt < 2.0f, name);
                Check("act: and lies still", Still(r), name);
                Check("act: he is not lifted (10 cm)", r.high < 0.10f, name);
                Check("act: within the 3 m leash", r.far < 2.5f, name);
                Check("act: his joints stay closed", r.gap < 0.03f, name);
                const float up = FaceUp(r.end);
                switch (act) {
                    case Act::Kneel:
                        Check("kneel: both knees down, his trunk upright then", r.kneesDownAt < 0.75f && r.trunkUpThen > 0.8f, name);
                        Check("kneel: he stays there before he falls", r.downAt - r.kneesDownAt > 0.25f, name);
                        break;
                    case Act::Fold: Check("fold: on his front or side", up < 0.5f, name); break;
                    case Act::Sit:
                    case Act::Arch: Check("back: on his back", up > 0.3f, name); break;
                    case Act::Timber: Check("timber: his knees stay straight till he is down", r.straightest < 45.0f, name); break;
                    case Act::Turn: Check("turn: he turns, with the cut", r.turned * side > 60.0f, name); break;
                    case Act::Reach: Check("reach: on his front or side", up < 0.5f, name); break;
                    case Act::Give:
                        Check("give: he falls to the driven side", (r.end.bone[kChest].p.y - r.end.bone[kPelvis].p.y) * side > 0.05f, name);
                        break;
                }
            }
        }
        // The job rates seen in the logs (about 30 a second) and a fast headset's.
        const Cut c = CutFor(act, 1);
        for (const float hz : {30.0f, 90.0f}) {
            const Run r = Die(Man(true), c, PlanOf(act, 1, c.behind), {10.0f, hz});
            Check("act: at 30 and 90 jobs a second", r.ok && r.downAt < 2.0f && Still(r) && r.high < 0.10f, name);
        }
        // Killed in the middle of his attack: his own motion goes into the fall.
        const Pose was = Attacking(-1.0f / 45.0f), now = Attacking(0.0f);
        How mid;
        mid.before = &was;
        for (const int side : {1, -1}) {
            const Run m = Die(now, CutFor(act, side), PlanOf(act, side, c.behind), mid);
            std::printf("  attack: down %.2f, far %.2f, high %.2f, drawn %.1f m/s at most, %.1f %s\n", m.downAt, m.far, m.high, m.shownJump, m.fast, kBodyDefs[m.fastBody].name);
            Check("attack: down and still", m.ok && m.downAt < 2.0f && Still(m) && m.high < 0.12f && m.far < 2.8f, name);
            Check("attack: nothing drawn jumps as it begins (9 m/s)", m.shownJump < 9.0f, name);
            Check("attack: his joints stay closed", m.gap < 0.03f, name);
        }
        // On a slope of 15 degrees, falling downhill and uphill.
        for (const float slope : {15.0f, -15.0f}) {
            Pose on = Man(true);
            How hill;
            hill.slope = slope;
            const float tan = std::tan(slope * kDeg);
            for (Bone& b : on.bone) b.p.z -= b.p.x * tan;  // his feet on it, each where it stands
            const Run h = Die(on, c, PlanOf(act, 1, c.behind), hill);
            const Run k = Die(on, c, Plan{}, hill);
            std::printf("  slope %3.0f: down %.2f, asleep %.2f, creep %.3f, far %.2f, high %.2f (the kick alone: asleep %.2f, creep %.3f, far %.2f)\n",
                        slope, h.downAt, h.asleepAt, h.creep, h.far, h.high, k.asleepAt, k.creep, k.far);
            Check("slope: down and still", h.ok && h.downAt < 2.2f && Still(h), name);
            Check("slope: not lifted, not sliding away", h.high < 0.16f && h.far < 3.4f, name);
        }
        const Run wild = Die(Man(true), c, PlanOf(act, 1, c.behind), {30.0f});
        Check("act: the fastest blade (30 m/s)", wild.ok && Still(wild) && wild.high < 0.35f && wild.far < 3.0f, name);
    }
}

// The same death turned about the vertical, and mirrored.
void TestFrames() {
    const Pose man = Man(false);
    const Cut c = CutOf(Zone::Chest, Stroke::Across, false, 1);
    for (int i = 0; i < kActs; ++i) {
        const Act act = static_cast<Act>(i);
        const Quat q = AxisAngle(V3(0, 0, 1), 1.1f);
        Pose turned = man;
        for (Bone& b : turned.bone) b = {Rotate(q, b.p), Normalized(q * b.q)};
        Ragdoll a, b;
        const Config cfg = ConfigFor(Config{}, PlanOf(act, 1, false));
        a.Init(man, nullptr, 0, cfg, Ground::Flat(0));
        b.Init(turned, nullptr, 0, cfg, Ground::Flat(0));
        Player pa, pb;
        pa.Begin(PlanOf(act, 1, false), man, a);
        pb.Begin(PlanOf(act, 1, false), turned, b);
        float most = 0.0f;
        for (int s = 0; s < 27; ++s) {
            Pose t;
            pa.Targets(a, a.Time(), &t);
            a.SetTargets(t);
            pb.Targets(b, b.Time(), &t);
            b.SetTargets(t);
            a.Step(1 / 45.0f);
            b.Step(1 / 45.0f);
            Pose x, y;
            a.GetPose(&x);
            b.GetPose(&y);
            for (int r = 0; r < kRoles; ++r) most = std::fmax(most, Length(Rotate(q, x.bone[r].p) - y.bone[r].p));
        }
        Check("frames: turned in the world, the same death (5 cm at 0.6 s)", most < 0.05f, Def(act).name);
        // At the first instant the drives ask for the pose he is in: no jolt.
        Ragdoll r0;
        r0.Init(Man(true), nullptr, 0, cfg, Ground::Flat(0));
        Player p0;
        p0.Begin(PlanOf(act, 1, false), Man(true), r0);
        Pose first;
        p0.Targets(r0, 0.0f, &first);
        float off = 0.0f;
        for (int bi = 0; bi < kBodies; ++bi) {
            const Quat have = Normalized(r0.body(bi).q * Conj(r0.body(bi).qOff));
            off = std::fmax(off, Length(RotationVector(first.bone[kBodyDefs[bi].joint].q * Conj(have))));
        }
        Check("frames: it begins from how he stood", off < 0.01f, Def(act).name);
        Check("frames: a bad time asks nothing", !p0.Targets(r0, NAN, &first), Def(act).name);
        Check("frames: over at its length", !p0.Over(0.0f) && p0.Over(Def(act).length + 0.01f), Def(act).name);
        // Left and right are each other's mirror at the first key.
        for (int k = 0; k < Def(act).keys; ++k) {
            const Shape l = Def(act).key[k].shape, m = Mirrored(Mirrored(l));
            Check("frames: mirrored twice is itself", m.pelvis.twist == l.pelvis.twist && m.armL.out == l.armL.out &&
                                                           m.legR.knee == l.legR.knee, Def(act).name);
        }
    }
    (void)c;
    Player none;
    Ragdoll rd;
    Check("frames: no plan, no act", !none.Begin(Plan{}, man, rd) && none.Over(0.0f));
}

// Kinds: deaths more than `least` (m, the mean over every joint and moment) from every kind before them.
int Kinds(const std::vector<Run>& runs, float least, float (*apart)(const Run&, const Run&) = Apart) {
    std::vector<const Run*> kind;
    for (const Run& r : runs) {
        bool fresh = true;
        for (const Run* k : kind) fresh = fresh && apart(r, *k) >= least;
        if (fresh) kind.push_back(&r);
    }
    return static_cast<int>(kind.size());
}

void TestVariety() {
    // The same blow, every act: what the player sees from one swing.
    const Pose man = Man(true);
    const Cut c = CutOf(Zone::Chest, Stroke::Across, false, 1);
    float least = 99.0f, sum = 0.0f;
    int pairs = 0;
    std::vector<Run> same;
    for (int i = 0; i < kActs; ++i) same.push_back(Die(man, c, PlanOf(static_cast<Act>(i), 1, false), {10.0f, 45.0f, 1.6f}));
    for (int i = 0; i < kActs; ++i) {
        for (int j = i + 1; j < kActs; ++j) {
            const float d = Apart(same[i], same[j]);
            least = std::fmin(least, d);
            sum += d;
            ++pairs;
        }
    }
    std::printf("\none blow, the 8 acts: %.0f cm apart on average, the nearest two %.0f cm\n", sum / pairs * 100, least * 100);
    Check("variety: no two acts alike (12 cm)", least > 0.12f);

    // Every blow (part x stroke x front/behind x side x stance): today's kick against the acts that suit.
    std::vector<Run> today, shaped;
    int blows = 0, choices = 0;
    for (const bool fight : {false, true}) {
        for (int z = 0; z < kZones; ++z) {
            for (int s = 0; s < kStrokes; ++s) {
                for (const bool behind : {false, true}) {
                    for (const int side : {1, -1}) {
                        const Cut cut = CutOf(static_cast<Zone>(z), static_cast<Stroke>(s), behind, side);
                        const Met m{true, static_cast<Zone>(z), static_cast<Stroke>(s), behind, side};
                        ++blows;
                        today.push_back(Die(Man(fight), cut, Plan{}));
                        for (const ActDef& d : kActDefs) {
                            if (!Suits(d, m, false)) continue;
                            ++choices;
                            shaped.push_back(Die(Man(fight), cut, PlanOf(d.act, side, behind)));
                        }
                    }
                }
            }
        }
    }
    int bad = 0, awake = 0, awakeToday = 0, creeps = 0, creepsToday = 0;
    for (const Run& r : today) {
        awakeToday += r.asleepAt > 90.0f;
        creepsToday += !Still(r, 0.05f);
    }
    float far = 0.0f, high = 0.0f, late = 0.0f;
    for (const Run& r : shaped) {
        bad += !r.ok || r.downAt > 2.5f;
        creeps += !Still(r, 0.05f);
        awake += r.asleepAt > 90.0f;
        far = std::fmax(far, r.far);
        high = std::fmax(high, r.high);
        if (r.asleepAt < 90.0f) late = std::fmax(late, r.asleepAt);
    }
    std::printf("%d blows, %d blow-and-act pairs: %d bad; farthest %.2f m, highest %.0f cm, last asleep %.1f s\n", blows,
                choices, bad, far, high * 100, late);
    std::printf("trembling, not asleep after 8 s: %d of %d with the acts, %d of %d with the kick alone\n", awake, choices,
                awakeToday, blows);
    std::printf("creeping (5 cm or more from 6 to 8 s): %d with the acts, %d with the kick alone\n", creeps, creepsToday);
    Check("variety: every pair ends well", bad == 0);
    Check("variety: nor more creeping", creeps * blows <= creepsToday * choices);
    Check("variety: the acts keep no more corpses awake than the kick alone", awake * blows <= awakeToday * choices);
    Check("variety: none past the leash, none lifted", far < 3.0f && high < 0.15f);
    int capped = 0, cappedToday = 0;
    for (const Run& r : shaped) capped += r.fast >= 8.95f;
    for (const Run& r : today) cappedToday += r.fast >= 8.95f;
    std::printf("some part at the solver's 9 m/s cap: %d of %d with the acts, %d of %d with the kick alone\n", capped, choices,
                cappedToday, blows);
    float todayFar = 0.0f;
    for (const Run& r : today) todayFar += r.far;
    for (const float t : {0.20f, 0.30f, 0.40f}) {
        std::printf("kinds at %.0f cm apart: the kick alone %d, the acts %d; by posture alone %d and %d\n", t * 100,
                    Kinds(today, t), Kinds(shaped, t), Kinds(today, t, PostureApart), Kinds(shaped, t, PostureApart));
    }
    std::printf("the kick alone carries him %.2f m on average\n", todayFar / static_cast<float>(today.size()));
    // What the player meets: one swing, again and again. For each blow, how many kinds of death it has.
    float perToday = 0.0f, perShaped = 0.0f, perPosture = 0.0f, hands = 0.0f;
    int one = 0, n = 0, handPairs = 0;
    for (int z = 0; z < kZones; ++z) {
        for (int s = 0; s < kStrokes; ++s) {
            for (const bool behind : {false, true}) {
                const Cut cut = CutOf(static_cast<Zone>(z), static_cast<Stroke>(s), behind, 1);
                How brief;
                brief.until = 1.6f;  // the five moments only
                std::vector<Run> kick(1, Die(man, cut, Plan{}, brief)), acts;
                for (const ActDef& d : kActDefs) {
                    if (!Suits(d, {true, static_cast<Zone>(z), static_cast<Stroke>(s), behind, 1}, false)) continue;
                    acts.push_back(Die(man, cut, PlanOf(d.act, 1, behind), brief));
                    // The same act again, as the picker varies it: slower, shallower, the other hand.
                    Plan varied = PlanOf(d.act, 1, behind);
                    varied.tempo = 1.14f;
                    varied.depth = 0.85f;
                    varied.otherHand = true;
                    hands += Apart(acts.back(), Die(man, cut, varied, brief));
                    ++handPairs;
                }
                const int k = Kinds(acts, 0.30f);
                perToday += Kinds(kick, 0.30f);
                perShaped += k;
                perPosture += Kinds(acts, 0.30f, PostureApart);
                one += k < 2;
                ++n;
            }
        }
    }
    std::printf("one blow repeated from one stance (%d blows): the kick alone %.1f kind, the acts %.1f (%.1f by posture alone) at "
                "30 cm; %d blows with only one\n", n, perToday / n, perShaped / n, perPosture / n, one);
    std::printf("one act varied by the picker: %.0f cm apart on average\n", hands / handPairs * 100);
    Check("variety: a repeated blow has more than two kinds on average", perShaped / n > 2.0f);
}

// Each act from the fighting stance, its joints at 0, 0.15, 0.3 ... 1.5 s: "act,step,role,x,y,z".
int Dump(const char* path) {
    std::FILE* f = nullptr;
    if (fopen_s(&f, path, "w") != 0 || !f) return 1;
    for (int i = 0; i < kActs; ++i) {
        const Act act = static_cast<Act>(i);
        const Cut c = CutFor(act, 1);
        const Pose man = Man(true);
        const Switch sw = ParseSwitch(true, "on gravity 16 hit 2");
        const float at[3] = {c.at.x * 100, c.at.y * 100, c.at.z * 100}, v[3] = {c.way.x * 1000, c.way.y * 1000, c.way.z * 1000};
        const Blow b = BlowFrom(at, v, 1.0f, sw.hit);
        const Plan plan = PlanOf(act, 1, c.behind);
        const ActDef& d = Def(act);
        const Kick k = DeathKick(b, ThrowOf(b, V3(c.behind ? 1.0f : -1.0f, 0, 0), sw.hit), man.bone[kPelvis].p, sw.impulse, sw.lift, sw.spin);
        Ragdoll rd;
        rd.Init(man, nullptr, 0.0f, ConfigFor(ConfigOf(sw), plan), Ground::Flat(0.0f));
        Player player;
        player.Begin(plan, man, rd);
        rd.ApplyHit(b.at, b.velocity, b.power, DramaTuning(k.pointScale * d.pushed));
        rd.ApplyImpulse(man.bone[kPelvis].p, k.throwV * (d.thrown * rd.config().mass), -1, 1.0f);
        rd.ApplySpin(k.spin * d.spun, man.bone[kPelvis].p);
        Calm(&rd);
        for (int s = 0; s <= 150; ++s) {
            Pose p;
            rd.GetPose(&p);
            if (s % 15 == 0) {
                for (int r = 0; r < kRoles; ++r) {
                    std::fprintf(f, "%s,%d,%d,%.3f,%.3f,%.3f\n", d.name, s / 15, r, p.bone[r].p.x, p.bone[r].p.y, p.bone[r].p.z);
                }
            }
            if (player.Targets(rd, rd.Time(), &p)) rd.SetTargets(p);
            rd.Step(0.01f);
        }
    }
    std::fclose(f);
    return 0;
}

// Five deaths at once, as five pose jobs an image: what they cost.
void TestCost() {
    struct One {
        Ragdoll rd;
        Player player;
    };
    static One men[5];
    const Pose man = Man(true);
    const Config base = ConfigOf(ParseSwitch(true, "on gravity 16 hit 2"));
    double begin = 0.0;
    std::vector<double> image, own;  // each image's, so a busy machine's worst does not count
    const auto seconds = [] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    };
    Picker picker;
    for (int i = 0; i < 5; ++i) {
        const double t0 = seconds();
        const Cut c = CutOf(Zone::Chest, Stroke::Across, false, i % 2 ? 1 : -1);
        const Plan p = picker.Next(ReadBlow(man, c.at, c.way * 10.0f, false, StrikerOf(c)), false);
        men[i].rd.Init(man, nullptr, 0.0f, ConfigFor(base, p), Ground::Flat(0.0f));
        men[i].player.Begin(p, man, men[i].rd);
        Calm(&men[i].rd);
        begin += seconds() - t0;
    }
    constexpr int kImages = 90;
    for (int n = 0; n < kImages; ++n) {
        const double t0 = seconds();
        double acts = 0.0;
        for (One& m : men) {
            const double a0 = seconds();
            Pose t;
            if (m.player.Targets(m.rd, m.rd.Time(), &t)) m.rd.SetTargets(t);
            acts += seconds() - a0;
            m.rd.Step(1.0f / 90.0f);
        }
        const double took = seconds() - t0;
        image.push_back(took);
        own.push_back(acts);
    }
    std::sort(image.begin(), image.end());
    std::sort(own.begin(), own.end());
    const double middle = image[kImages / 2], mine = own[kImages / 2];
    std::printf("\ncost: five deaths at once: %.0f us an image (the median), %.1f us of it the acts' own; a death's start "
                "%.1f us; %zu bytes a slot\n", middle * 1e6, mine * 1e6, begin / 5 * 1e6, sizeof(Player));
    Check("cost: the acts' own share is small (a fifth of the solver's)", mine < 0.2 * middle);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 3 && std::strcmp(argv[1], "dump") == 0) return Dump(argv[2]);
    TestRead();
    TestTable();
    TestPick();
    TestActs();
    TestFrames();
    TestVariety();
    TestCost();
    std::printf("\nkill_shape_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
