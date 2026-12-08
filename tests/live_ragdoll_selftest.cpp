// Offline checks for the live ragdoll and the probe's fixes (docs/LIVE-RAGDOLL.md, 2026-12-08):
// 1. LiveRagdoll.h: the weight's envelope (in, hold, out, over), the living body's tuning, the
//    punch's impulse (its way, its speed held between the slowest and the fastest, the cap, the
//    fallback way), whether a head punch starts one.
// 2. A living man punched in the head: the head and chest go with the punch, the pelvis stays
//    near his clip's, and by the end of the envelope the body is back near the clip.
// 3. The local frame (RagdollDrive.h AnchorOf, ShiftPose, ShiftGround): a limp body dropped at
//    the probe's place (-586, -5971, 28) m in world floats does not settle as it does at the
//    origin; anchored, it does, the same as at the origin.
// 4. The parent table from raw bytes (int32, int16, refused), and ragdoll.txt's `live` words.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/LiveRagdoll.h"
#include "game/RagdollDrive.h"

using namespace tsv::ragdoll;
namespace live = tsv::liveragdoll;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", name);
    }
}
bool Near(float a, float b, float t) { return std::fabs(a - b) <= t; }

// A man standing at `o`, facing +X (left +Y), metres; odd joint rotations (as ragdoll_selftest).
Pose Standing(Vec3 o = Vec3{}) {
    const Vec3 at[kRoles] = {
        V3(0, 0, 1.00f),      V3(0, 0, 1.10f),      V3(0, 0, 1.30f),      V3(0, 0, 1.50f),
        V3(0, 0, 1.62f),      V3(0, 0.20f, 1.45f),  V3(0, 0.22f, 1.16f),  V3(0, 0.23f, 0.92f),
        V3(0, -0.20f, 1.45f), V3(0, -0.22f, 1.16f), V3(0, -0.23f, 0.92f), V3(0, 0.09f, 0.95f),
        V3(0.01f, 0.09f, 0.52f), V3(0, 0.09f, 0.09f), V3(0, -0.09f, 0.95f), V3(0.01f, -0.09f, 0.52f),
        V3(0, -0.09f, 0.09f)};
    Pose p;
    for (int r = 0; r < kRoles; ++r) {
        p.bone[r].p = at[r] + o;
        p.bone[r].q = AxisAngle(V3(0.3f + 0.1f * r, -0.7f, 0.2f * (r % 3) + 0.1f), 0.4f + 0.37f * r);
        p.valid |= 1u << r;
    }
    return p;
}

void TestEnvelope() {
    const live::Settings s;
    Check("envelope: 0 before the punch", live::Weight(s, 0.0f) == 0.0f && live::Weight(s, -1.0f) == 0.0f);
    Check("envelope: rising in the first ms", live::Weight(s, 0.03f) > 0.3f && live::Weight(s, 0.03f) < 0.7f);
    Check("envelope: full after `in`", Near(live::Weight(s, 0.06f), 1.0f, 1e-4f));
    Check("envelope: full through the hold", Near(live::Weight(s, 0.06f + 0.44f), 1.0f, 1e-4f));
    float last = 1.0f;
    bool falling = true;
    for (float t = 0.52f; t <= live::Length(s); t += 0.01f) {
        const float w = live::Weight(s, t);
        falling = falling && w <= last + 1e-6f;
        last = w;
    }
    Check("envelope: never rises on the way back", falling);
    Check("envelope: 0 at the end", Near(live::Weight(s, live::Length(s)), 0.0f, 1e-4f));
    Check("envelope: its length is in + hold + out", Near(live::Length(s), 0.96f, 1e-4f));
    Check("envelope: over at the end, not before", live::Over(s, 0.96f) && !live::Over(s, 0.9f));
    Check("envelope: a NaN time is no weight and not over", live::Weight(s, NAN) == 0.0f && !live::Over(s, NAN));
    live::Settings z;
    z.inMs = 0.0f;
    z.outMs = 0.0f;
    z.hold = 0.2f;
    Check("envelope: no in and no out is a step", live::Weight(z, 0.1f) == 1.0f && live::Weight(z, 0.25f) == 0.0f);

    const Config c = live::ConfigFor(Config{}, s);
    Check("tuning: a living body's drives do not fade", !c.fade && c.limp > 1e6f);
    Check("tuning: weak drives, a soft root", Near(c.strength, 0.5f, 1e-6f) && c.rootStiffness > 0.0f &&
                                                   c.rootTurnStiffness > 0.0f && c.rootStiffness < 2e5f);
    Config b;
    b.substeps = 5;
    b.gravity = V3(0, 0, -12.0f);
    const Config c2 = live::ConfigFor(b, s);
    Check("tuning: gravity and substeps kept", c2.substeps == 5 && Near(c2.gravity.z, -12.0f, 1e-6f));
}

void TestImpulse() {
    const live::Settings s;
    const Vec3 j = live::PunchImpulse(V3(6, 0, 0), V3(0, 1, 0), 1.0f, s);
    Check("impulse: along the fist", Near(j.x, 18.0f, 1e-3f) && Near(j.y, 0.0f, 1e-6f));
    const Vec3 slow = live::PunchImpulse(V3(0, 0.35f, 0), Vec3{}, 1.0f, s);
    Check("impulse: a slow punch hits as the slowest", Near(Length(slow), 9.0f, 1e-3f) && slow.y > 0.0f);
    const Vec3 fast = live::PunchImpulse(V3(0, 0, -40), Vec3{}, 1.0f, s);
    Check("impulse: a fast one as the fastest", Near(Length(fast), 30.0f, 1e-3f) && fast.z < 0.0f);
    const Vec3 big = live::PunchImpulse(V3(10, 0, 0), Vec3{}, 4.0f, s);
    Check("impulse: capped", Near(Length(big), 60.0f, 1e-3f));
    const Vec3 away = live::PunchImpulse(Vec3{}, V3(0, -5, 0), 1.0f, s);
    Check("impulse: no fist way: away from Jin", Near(away.y, -9.0f, 1e-3f));
    Check("impulse: no way at all: none", Length(live::PunchImpulse(Vec3{}, Vec3{}, 1.0f, s)) == 0.0f);
    Check("impulse: a scale of 0: none", Length(live::PunchImpulse(V3(5, 0, 0), Vec3{}, 0.0f, s)) == 0.0f);
    Check("impulse: a NaN fist: away", Near(live::PunchImpulse(V3(NAN, 0, 0), V3(1, 0, 0), 1.0f, s).x, 9.0f, 1e-3f));

    using S = live::Start;
    Check("start: no file", live::Decide(false, true, true, true) == S::Off);
    Check("start: no `live`", live::Decide(true, false, true, true) == S::Off);
    Check("start: not a knock-down", live::Decide(true, true, true, false) == S::NotKnock);
    Check("start: probe simulates", live::Decide(true, true, false, true) == S::NotWriting);
    Check("start: on", live::Decide(true, true, true, true) == S::Yes);
}

// A living man (the live tuning) following a still clip for the envelope's length, punched in the
// head by a fist at `fist` m/s (none: 0). What is seen is the clip blended into the ragdoll by the
// envelope's weight (RagdollGame.cpp RunJob), so the head's place is measured both ways.
struct Punched {
    float headMost = 0.0f, chestMost = 0.0f, pelvisMost = 0.0f;
    Vec3 firstWay;          // the head's move after 0.15 s
    float seenLate = 0.0f;  // the most the SEEN head is off the clip in the last 150 ms
    float seenEnd = 1.0f;   // and at the end
    bool ok = true;
};
Punched Punch(Vec3 fist) {
    const live::Settings s;
    const Pose clip = Standing();
    Ragdoll r;
    Punched out;
    out.ok = r.Init(clip, nullptr, 0.0f, live::ConfigFor(Config{}, s), Ground::Flat(0.0f));
    const Vec3 head = clip.bone[kHead].p;
    if (Length(fist) > 0.0f) r.ApplyImpulse(head, live::PunchImpulse(fist, Vec3{}, 1.0f, s), -1, 0.2f);
    Pose p, seen;
    bool wayKept = false;
    while (!live::Over(s, r.Time())) {
        r.SetTargets(clip);
        out.ok = r.Step(1.0f / 90.0f) && out.ok;
        r.GetPose(&p);
        BlendPose(clip, p, live::Weight(s, r.Time()), &seen);
        out.headMost = std::fmax(out.headMost, Length(p.bone[kHead].p - head));
        out.chestMost = std::fmax(out.chestMost, Length(p.bone[kChest].p - clip.bone[kChest].p));
        out.pelvisMost = std::fmax(out.pelvisMost, Length(p.bone[kPelvis].p - clip.bone[kPelvis].p));
        if (!wayKept && r.Time() >= 0.15f) {
            wayKept = true;
            out.firstWay = p.bone[kHead].p - head;
        }
        const float off = Length(seen.bone[kHead].p - head);
        if (r.Time() >= live::Length(s) - 0.15f) out.seenLate = std::fmax(out.seenLate, off);
        out.seenEnd = off;
    }
    return out;
}

void TestLivingPunch() {
    const Punched still = Punch(Vec3{});
    const Punched hit = Punch(V3(0, -7, 0));
    std::printf("living punch: head %.1f cm at most (%.1f unpunched), chest %.1f, pelvis %.1f; seen %.1f cm off in "
                "the last 150 ms, %.2f at the end\n",
                hit.headMost * 100, still.headMost * 100, hit.chestMost * 100, hit.pelvisMost * 100,
                hit.seenLate * 100, hit.seenEnd * 100);
    Check("living: stepped", hit.ok && still.ok);
    Check("living: the head goes with the punch (10 cm or more)", hit.headMost >= 0.10f);
    Check("living: unpunched, the head stays (under 2 cm)", still.headMost < 0.02f);
    Check("living: the head went the punch's way first", hit.firstWay.y < -0.05f);
    Check("living: the chest moves less than the head", hit.chestMost < hit.headMost);
    Check("living: the pelvis stays near his clip's (under 15 cm)", hit.pelvisMost < 0.15f);
    Check("living: seen, he is nearly back in the last 150 ms (under 3 cm)", hit.seenLate < 0.03f);
    Check("living: seen, he is his clip at the end", hit.seenEnd < 0.002f);
}

// A limp body dropped from 0.3 m, tipped, onto flat ground at height `o.z`; returns the second it
// slept (or -1) and the pelvis's drift (m) over the last 2 s.
struct Drop {
    float slept = -1.0f;
    float drift = 0.0f;
};
Drop DropAt(Vec3 o, bool anchored) {
    Pose pose = Standing();
    for (int r = 0; r < kRoles; ++r) {
        pose.bone[r].p = V3(pose.bone[r].p.x * 0.9f + 0.4f * pose.bone[r].p.z, pose.bone[r].p.y,
                            pose.bone[r].p.z * 0.9f + 0.3f);
    }
    ShiftPose(&pose, o);
    Vec3 anchor{};
    if (anchored) anchor = AnchorOf(pose);
    Pose local = pose;
    ShiftPose(&local, anchor * -1.0f);
    Ground g = Ground::Flat(o.z);
    ShiftGround(&g, anchor * -1.0f);
    Config c;
    c.limp = 0.0f;
    Ragdoll r;
    r.Init(local, nullptr, 0.0f, c, g);
    Drop d;
    Vec3 mark{};
    const float dt = 1.0f / 80.0f;
    for (int i = 0; i < 80 * 8; ++i) {
        r.Step(dt);
        if (d.slept < 0.0f && r.asleep()) d.slept = r.Time();
        if (i == 80 * 6) {
            Pose q;
            r.GetPose(&q);
            mark = q.bone[kPelvis].p;
        }
    }
    Pose q;
    r.GetPose(&q);
    d.drift = Length(q.bone[kPelvis].p - mark);
    return d;
}

void TestLocalFrame() {
    const Vec3 far = V3(-586.52f, -5971.64f, 28.55f);
    const Drop home = DropAt(Vec3{}, false);
    const Drop world = DropAt(far, false);
    const Drop anchored = DropAt(far, true);
    std::printf("local frame: at the origin asleep at %.2f s (drift %.2f cm); at the probe's place in world floats "
                "%.2f s (drift %.2f cm); anchored %.2f s (drift %.2f cm)\n",
                home.slept, home.drift * 100, world.slept, world.drift * 100, anchored.slept, anchored.drift * 100);
    Check("local frame: at the origin it sleeps", home.slept > 0.0f && home.drift < 0.005f);
    Check("local frame: in world floats it does not settle (the probe's bodies)",
          world.slept < 0.0f || world.slept > home.slept + 1.0f || world.drift > 0.02f);
    Check("local frame: anchored it sleeps as at the origin",
          anchored.slept > 0.0f && Near(anchored.slept, home.slept, 0.3f) && anchored.drift < 0.005f);

    Pose p = Standing(far);
    const Vec3 a = AnchorOf(p);
    Check("anchor: whole metres at the pelvis", a.x == -587.0f && a.y == -5972.0f && a.z == 30.0f);
    ShiftPose(&p, a * -1.0f);
    Check("anchor: the local pelvis is within a metre", Length(p.bone[kPelvis].p) < 1.0f);
    Pose half;
    half.bone[kHead].p = V3(1, 2, 3);
    half.valid = 1u << kHead;
    ShiftPose(&half, V3(1, 1, 1));
    Check("anchor: only valid roles move", half.bone[kHead].p.z == 4.0f && half.bone[kPelvis].p.z == 0.0f);

    const float heights[9] = {100, 110, 120, 100, 110, 120, 100, 110, 120};
    Ground f;
    FieldFromRays(heights, -58652.0f, -597164.0f, 120.0f, 0.01f, &f);
    float h0 = 0.0f, h1 = 0.0f;
    Vec3 n0, n1;
    f.At(-586.52f, -5971.64f, &h0, &n0);
    Ground lf = f;
    Check("ground: a field moves", ShiftGround(&lf, a * -1.0f));
    lf.At(-586.52f - a.x, -5971.64f - a.y, &h1, &n1);
    Check("ground: the same height under the same place", Near(h1 + a.z, h0, 1e-3f) && Near(n0.x, n1.x, 1e-4f));
    Ground plane = Ground::Flat(28.0f);
    ShiftGround(&plane, a * -1.0f);
    Check("ground: a plane moves", Near(plane.point.z, -2.0f, 1e-4f));
    Ground cb;
    cb.kind = Ground::Kind::Callback;
    Check("ground: a callback cannot", !ShiftGround(&cb, a));
}

void TestParentsAndWords() {
    int32_t out[8];
    const int32_t wide[6] = {-1, 0, 1, 2, 1, 4};
    Check("parents: int32", ParentsFrom(wide, sizeof(wide), 6, out) == 32 && out[5] == 4);
    const int16_t narrow[6] = {-1, 0, 1, 1, 3, 3};
    Check("parents: int16 (only count * 2 bytes)", ParentsFrom(narrow, sizeof(narrow), 6, out) == 16 && out[4] == 3);
    int16_t pad[12] = {-1, 0, 1, 1, 3, 3, 0x1234, 0x7F00, 9, 9, 9, 9};
    Check("parents: int16 with more bytes behind", ParentsFrom(pad, sizeof(pad), 6, out) == 16);
    const int32_t bad[6] = {-1, 0, 5, 2, 1, 4};
    Check("parents: a joint after its child: refused", ParentsFrom(bad, sizeof(bad), 6, out) == 0);
    const float floats[6] = {1.0f, 2.0f, 0.5f, 0.0f, 3.0f, 8.0f};
    Check("parents: floats: refused", ParentsFrom(floats, sizeof(floats), 6, out) == 0);
    Check("parents: too few bytes", ParentsFrom(wide, 4, 6, out) == 0);
    Check("parents: null", ParentsFrom(nullptr, 64, 6, out) == 0);

    const Switch s = ParseSwitch(true, "on live live_hold 0.7");
    Check("words: live and its hold", s.mode == Mode::On && s.live && Near(s.liveHold, 0.7f, 1e-6f));
    const Switch d = ParseSwitch(true, "probe");
    Check("words: live is off by default", !d.live && Near(d.liveHold, 0.45f, 1e-6f));
    const Switch big = ParseSwitch(true, "live live_hold 9");
    Check("words: a hold over 3 s is ignored", big.live && Near(big.liveHold, 0.45f, 1e-6f));
    char text[400];
    DescribeSwitch(s, text, sizeof(text));
    Check("words: described", std::string(text).find("LIVE") != std::string::npos);
    Check("words: a change of live is a change", !(s == ParseSwitch(true, "on")));
}

}  // namespace

int main() {
    TestEnvelope();
    TestImpulse();
    TestLivingPunch();
    TestLocalFrame();
    TestParentsAndWords();
    std::printf("live_ragdoll_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
