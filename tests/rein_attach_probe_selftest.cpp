// Offline checks for the rein attach probe (ReinAttachProbe.h): reading rein_attach_probe.txt,
// the 4 s on and 4 s off, the bytes a try writes, and the fields that keep one value riding
// and another on foot. Run: build\bin\rein_attach_probe_selftest.exe

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "game/ReinAttachProbe.h"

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

}  // namespace

int main() {
    TestParse();
    TestPhase();
    TestEncode();
    TestDiff();
    std::printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
