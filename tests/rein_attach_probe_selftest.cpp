// Offline checks for the rein attach probe (ReinAttachProbe.h): reading rein_attach_probe.txt,
// the 4 s on and 4 s off, the bytes a try writes, and the fields that keep one value riding
// and another on foot. And the rein rope probe (ReinRopeProbe.h, rein_rope_probe.txt): its
// file, the lift cycle, the job pick, the parent table and the pose order.
// Run: build\bin\rein_attach_probe_selftest.exe

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "game/ReinAttachProbe.h"
#include "game/ReinRopeProbe.h"

using namespace tsv::reinattach;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failures += ok ? 0 : 1;
}

void TestParse() {
    Plan p;
    Check("parse: an empty file logs", Parse("", &p) && p.mode == Mode::Log);
    Check("parse: log", Parse("log\r\n", &p) && p.mode == Mode::Log);
    Check("parse: nonsense is not understood and logs", !Parse("lift me", &p) && p.mode == Mode::Log);
    Check("parse: lift Jin's joints",
          Parse("try lift 637 639", &p) && p.mode == Mode::LiftJin && p.jointCount == 2 &&
              p.joints[0] == 637 && p.joints[1] == 639);
    Check("parse: no joint past his 655", !Parse("try lift 700", &p) && p.mode == Mode::Log);
    Check("parse: lift a job", Parse("try job 40", &p) && p.mode == Mode::LiftJob && p.jobJoints == 40);
    Check("parse: no job of 0 joints", !Parse("try job 0", &p));
    Check("parse: a horse field",
          Parse("TRY horse 0x9C8>0x40 u16 0x30", &p) && p.mode == Mode::Field &&
              p.base == Base::Horse && p.steps == 2 && p.path[0] == 0x9C8 && p.path[1] == 0x40 &&
              p.kind == Kind::U16 && p.value == 0x30);
    Check("parse: a thing of Jin's",
          Parse("try jin.thing3 0xF0 u32 10", &p) && p.base == Base::JinThing && p.thing == 3 &&
              p.steps == 1 && p.path[0] == 0xF0 && p.value == 10.0);
    Check("parse: a thing of the horse's, a float",
          Parse("try horse.thing12 0x100 f32 -1.5", &p) && p.base == Base::HorseThing &&
              p.thing == 12 && p.kind == Kind::F32 && p.value == -1.5);
    Check("parse: no unknown base", !Parse("try saddle 0x10 u8 1", &p));
    Check("parse: no unknown kind", !Parse("try horse 0x10 u64 1", &p));
    Check("parse: no more than 4 pointers", !Parse("try horse 1>2>3>4>5>6 u8 1", &p));
    Check("parse: 4 pointers", Parse("try horse 8>8>8>8>0x10 u8 1", &p) && p.steps == 5);
    Check("parse: no word as a value", !Parse("try horse 0x10 f32 off", &p) &&
                                           !Parse("try horse 0x10 u8 off", &p));
}

void TestPhase() {
    Check("phase: on at the start", TryOn(0) && TryOn(3999));
    Check("phase: off after 4 s", !TryOn(4000) && !TryOn(7999));
    Check("phase: on again after 8 s", TryOn(8000));
}

void TestEncode() {
    Plan p;
    uint8_t b[4];
    Parse("try horse 0x10 u16 0x1234", &p);
    Check("encode: u16", Encode(p, b) == 2 && b[0] == 0x34 && b[1] == 0x12);
    Parse("try horse 0x10 u8 255", &p);
    Check("encode: u8", Encode(p, b) == 1 && b[0] == 0xFF);
    Parse("try horse 0x10 f32 1", &p);
    float f = 0.0f;
    Check("encode: f32", Encode(p, b) == 4 && (std::memcpy(&f, b, 4), f == 1.0f));
}

void TestDiff() {
    FieldDiff d(4);
    uint64_t ride[4] = {1, 0x30, 100, 7};
    uint64_t foot[4] = {1, 0x00, 200, 7};
    for (int i = 0; i < 2; ++i) {
        d.Sample(ride, 4, true);
        d.Sample(foot, 4, false);
    }
    Check("diff: not ready before 3 samples of each", !d.Ready() && d.Report().empty());
    ride[2] = 101;  // moves while riding: dropped
    d.Sample(ride, 4, true);
    d.Sample(foot, 4, false);
    const auto r = d.Report();
    Check("diff: only the field that keeps a value in each state and differs",
          r.size() == 1 && r[0].offset == 8 && r[0].riding == 0x30 && r[0].foot == 0);
    d.Sample(ride, 3, true);  // the wrong size is ignored
    Check("diff: a sample of the wrong size is ignored", d.Report().size() == 1);
    d.Resize(4);
    Check("diff: a resize starts again", !d.Ready());
    Check("tack-like: both reins", TackLike(0x30) && TackLike(0xFF0000) && !TackLike(0x31));
}

void TestRopeParse() {
    using namespace tsv::reinrope;
    tsv::reinrope::Plan p;
    Check("rope: an empty file logs", tsv::reinrope::Parse("", &p) && !p.lift);
    Check("rope: log", tsv::reinrope::Parse("log\r\n", &p) && !p.lift);
    Check("rope: try lifts every joint in turn",
          tsv::reinrope::Parse("TRY\n", &p) && p.lift && p.count == 13 && p.joints[0] == 0 &&
              p.joints[12] == 12);
    Check("rope: try with joints",
          tsv::reinrope::Parse("try 3 9", &p) && p.lift && p.count == 2 && p.joints[0] == 3 &&
              p.joints[1] == 9);
    Check("rope: no joint past 12", !tsv::reinrope::Parse("try 13", &p) && !p.lift);
    Check("rope: no word as a joint", !tsv::reinrope::Parse("try three", &p) && !p.lift);
    Check("rope: nonsense logs", !tsv::reinrope::Parse("lift 3", &p) && !p.lift);
}

void TestRopeLift() {
    using namespace tsv::reinrope;
    tsv::reinrope::Plan p;
    tsv::reinrope::Parse("try", &p);
    Lift l = LiftAt(p, 0);
    Check("lift: j0 at the start", l.on && l.joint == 0 && l.cycle == 0);
    l = LiftAt(p, 2999);
    Check("lift: on for 3 s", l.on && l.joint == 0);
    l = LiftAt(p, 3000);
    Check("lift: off after 3 s", !l.on && l.joint == 0);
    l = LiftAt(p, 6000);
    Check("lift: j1 after 6 s", l.on && l.joint == 1 && l.cycle == 1);
    l = LiftAt(p, 12 * 6000 + 100);
    Check("lift: j12 last", l.on && l.joint == 12);
    l = LiftAt(p, 13 * 6000);
    Check("lift: then j0 again", l.on && l.joint == 0 && l.cycle == 13);
    tsv::reinrope::Parse("try 3 9", &p);
    Check("lift: a list in turn", LiftAt(p, 0).joint == 3 && LiftAt(p, 6000).joint == 9 &&
                                      LiftAt(p, 12000).joint == 3);
    tsv::reinrope::Parse("log", &p);
    Check("lift: none when logging", LiftAt(p, 0).joint == -1 && !LiftAt(p, 0).on);
}

void TestRopeJob() {
    using namespace tsv::reinrope;
    Check("job: 13 joints on the horse", IsRopeJob(13, 0.0f) && IsRopeJob(13, 39.0f));
    Check("job: not another horse's", !IsRopeJob(13, 300.0f));
    Check("job: not another count", !IsRopeJob(12, 0.0f) && !IsRopeJob(122, 0.0f));
    Check("job: not NaN", !IsRopeJob(13, NAN));
    const float pts[4 * 3] = {0, 0, 0, 10, 0, 0, 20, 0, 0, NAN, 0, 0};
    const float at[3] = {12, 1, 0};
    float cm = 0.0f;
    Check("nearest: the second point", Nearest(pts, 3, 4, at, &cm) == 1 && std::fabs(cm - 2.236f) < 0.01f);
    Check("nearest: none", Nearest(pts, 3, 0, at, &cm) == -1);
    float world[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 5, 6, 7, 1};  // turned 90 deg
    float up[3];
    UpInModel(world, 15.0f, up);
    Check("up: a turned world lifts along its own Z", up[0] == 0.0f && up[1] == 0.0f && up[2] == 15.0f);
    Check("yaw: of the X axis", std::fabs(Yaw(world) - 1.5707964f) < 1e-5f);
    const float tilted[16] = {1, 0, 0, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1};  // Y is up
    UpInModel(tilted, 15.0f, up);
    Check("up: a tilted world lifts along its Y", up[0] == 0.0f && up[1] == 15.0f && up[2] == 0.0f);
}

void TestRopeParents() {
    using namespace tsv::reinrope;
    const int32_t chain[13] = {-1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    Parents p = CheckParents(chain, 13);
    Check("parents: a chain", p.valid && p.roots == 1 && p.outOfOrder == 0 && p.count == 13);
    Check("parents: text", ParentsText(p).rfind("-1,0,1,2", 0) == 0);
    const int32_t two[13] = {-1, 0, 1, 2, 3, 4, 0, 6, 7, 8, 9, 10, 11};
    Check("parents: two reins from the root", CheckParents(two, 13).valid);
    const int32_t back[4] = {-1, 2, 0, 1};
    p = CheckParents(back, 4);
    Check("parents: out of order counted", p.valid && p.outOfOrder == 1);
    const int32_t bad[4] = {-1, 0, 9, 1};
    Check("parents: out of range", !CheckParents(bad, 4).valid);
    const int32_t self[4] = {-1, 1, 0, 1};
    Check("parents: not its own", !CheckParents(self, 4).valid);
    const int32_t noRoot[4] = {1, 0, 1, 2};
    Check("parents: a root", !CheckParents(noRoot, 4).valid);
    const int32_t junk[4] = {0x41414141, 0, 1, 2};
    Check("parents: junk", !CheckParents(junk, 4).valid && !CheckParents(nullptr, 4).valid &&
                              !CheckParents(chain, 1).valid);
}

void TestRopeOrder() {
    using namespace tsv::reinrope;
    Order o;
    Check("order: not before a mount", !o.Recording(0) && !o.Finish(5000));
    o.Start(1000);
    Check("order: recording after a mount", o.Recording(1000) && o.Recording(2999));
    for (int frame = 0; frame < 10; ++frame) {
        const double t = frame * 11.0;
        o.Add(Who::Hero, false, t);
        o.Add(Who::Horse, false, t + 0.4);
        o.Add(Who::Rein, false, t + 0.6);
        o.Add(Who::Hero, true, t + 5.5);
        o.Add(Who::Horse, true, t + 5.9);
        o.Add(Who::Rein, true, t + 6.1);
    }
    Check("order: counts", o.count(Who::Rein, false) == 10 && o.count(Who::Rein, true) == 10 &&
                               o.count(Who::Hero, true) == 10);
    Check("order: per eye", o.Verdict() == "the rein is posed once per eye");
    Check("order: after the hero and the horse of its eye",
          o.reinAfterHero() == 20 && o.reinAfterHorse() == 20);
    Check("order: the sequence", o.Sequence(0, 3) == "hero L 0.0, horse L 0.4, rein L 0.6");
    Check("order: kept is bounded", o.kept() == Order::kKept);
    Check("order: not finished in time", !o.Finish(2999) && o.Recording(2999));
    Check("order: finished once", o.Finish(3000) && !o.Finish(3001) && !o.Recording(3001));
    o.Start(0);
    for (int frame = 0; frame < 10; ++frame) {
        o.Add(Who::Hero, false, frame * 11.0);
        o.Add(Who::Rein, false, frame * 11.0 + 1.0);
        o.Add(Who::Hero, true, frame * 11.0 + 5.0);
    }
    Check("order: once a frame", o.Verdict() == "the rein is posed once a frame (the left eye's image only)");
    Check("order: the rein after the hero of its eye", o.reinAfterHero() == 10 &&
                                                         o.reinAfterHorse() == 0);
    o.Start(0);
    Check("order: none", o.Verdict() == "the rein was not posed");
}

}  // namespace

int main() {
    TestParse();
    TestPhase();
    TestEncode();
    TestDiff();
    TestRopeParse();
    TestRopeLift();
    TestRopeJob();
    TestRopeParents();
    TestRopeOrder();
    std::printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
