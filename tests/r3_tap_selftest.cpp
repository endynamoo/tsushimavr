// Offline checks for the right stick click's tap (src/game/R3Tap.h): whose each tap is, by
// priority and state: Chi-Homura, Kage-Kubi (the tanto in the hand or at the hip, a target), or
// the crouch.
//
//   build\bin\r3_tap_selftest.exe

#include <cstdio>
#include <cstring>

#include "game/R3Tap.h"

using namespace tsv::r3tap;
using tsv::kagekubi::Refuse;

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

PadIn On() {
    PadIn in;
    in.kageOn = true;
    in.autoDraw = true;
    return in;
}

void TestPad() {
    Why why = Why::Ask;
    PadIn in = On();
    in.chiHomura = true;
    in.tantoInHand = true;
    Check("pad: Chi-Homura's grip first", AtPad(in, &why) == Owner::ChiHomura && why == Why::ChiGrip);
    in = On();
    in.tantoInHand = true;
    Check("pad: the tanto in the hand: Kage-Kubi's checks", AtPad(in, &why) == Owner::Ask && why == Why::Ask);
    in = On();
    in.tantoAtHip = true;
    Check("pad: the tanto at the hip (the owner's bout): Kage-Kubi's checks", AtPad(in, &why) == Owner::Ask);
    in.autoDraw = false;
    Check("pad: at the hip with autodraw 0: crouch", AtPad(in, &why) == Owner::Crouch && why == Why::NoTanto);
    in = On();
    Check("pad: no tanto anywhere (dropped, its sheath taken): crouch",
          AtPad(in, &why) == Owner::Crouch && why == Why::NoTanto);
    in = On();
    in.kageOn = false;
    in.tantoInHand = true;
    Check("pad: Kage-Kubi off (no kage_kubi.txt, the owner's bout): crouch",
          AtPad(in, &why) == Owner::Crouch && why == Why::KageOff);
}

void TestJob() {
    Why why = Why::Ask;
    Check("job: a target, nothing refuses: Kage-Kubi",
          AtJob(Refuse::None, true, &why) == Owner::KageKubi && why == Why::Target);
    Check("job: no target: crouch", AtJob(Refuse::None, false, &why) == Owner::Crouch && why == Why::NoTarget);
    Check("job: NoEnemy is no target: crouch", AtJob(Refuse::NoEnemy, false, &why) == Owner::Crouch);
    const Refuse never[] = {Refuse::NotReady, Refuse::Dead,    Refuse::Downed,  Refuse::Cutscene,
                            Refuse::Menu,     Refuse::Mounted, Refuse::Standoff};
    for (const Refuse r : never) {
        Check("job: a state where it never goes: crouch, even with a target",
              AtJob(r, true, &why) == Owner::Crouch && why == Why::Situation);
    }
    Check("job: off: crouch", AtJob(Refuse::Off, true, &why) == Owner::Crouch && why == Why::KageOff);
    Check("job: the tanto gone since the tap: crouch",
          AtJob(Refuse::NoTanto, true, &why) == Owner::Crouch && why == Why::NoTanto);
    const Refuse waits[] = {Refuse::Busy, Refuse::Cooldown, Refuse::Resolve};
    for (const Refuse r : waits) {
        Check("job: a wait with a target: Kage-Kubi refused, no crouch",
              AtJob(r, true, &why) == Owner::KageRefused && why == Why::Waits);
        Check("job: a wait with no target: crouch", AtJob(r, false, &why) == Owner::Crouch && why == Why::NoTarget);
        Check("job: Waits", Waits(r));
    }
    Check("job: a state is not a wait", !Waits(Refuse::Dead) && !Waits(Refuse::None));
    // 2026-12-16 (the owner: "Kage-Kubi can be done whenever"): every enemy in front aware and
    // out of the smoke: the crouch with the tanto at the hip, refused with it in the hand.
    Check("job: seen, the tanto at the hip: crouch",
          AtJob(Refuse::Seen, false, &why, false) == Owner::Crouch && why == Why::Seen);
    Check("job: seen, the tanto in the hand: Kage-Kubi refused, no crouch",
          AtJob(Refuse::Seen, false, &why, true) == Owner::KageRefused && why == Why::Seen);
    Check("job: seen is not a wait", !Waits(Refuse::Seen));
    Check("job: seen's text", std::strcmp(WhyText(Why::Seen),
                                          "every enemy in front is aware of Jin (in a fight), none in the smoke") == 0);
    // 2026-12-11: the tanto IN the hand and no target is Kage-Kubi's refusal, never a crouch.
    Check("job: the tanto in the hand, no target: Kage-Kubi refused, no crouch",
          AtJob(Refuse::NoEnemy, false, &why, true) == Owner::KageRefused && why == Why::NoTarget);
    Check("job: the tanto in the hand, no target, nothing refused: refused, no crouch",
          AtJob(Refuse::None, false, &why, true) == Owner::KageRefused && why == Why::NoTarget);
    Check("job: the tanto in the hand, a wait and no target: refused, no crouch",
          AtJob(Refuse::Cooldown, false, &why, true) == Owner::KageRefused);
    Check("job: the tanto at the hip, no target: still the crouch",
          AtJob(Refuse::NoEnemy, false, &why, false) == Owner::Crouch && why == Why::NoTarget);
    Check("job: the tanto in the hand, a never-state: still the crouch",
          AtJob(Refuse::Mounted, false, &why, true) == Owner::Crouch && why == Why::Situation);
    Check("job: the tanto in the hand and a target: Kage-Kubi",
          AtJob(Refuse::None, true, &why, true) == Owner::KageKubi);
}

void TestNames() {
    Why why = Why::Ask;
    for (int w = 0; w <= static_cast<int>(Why::Target); ++w) {
        Check("names: every reason has words", WhyText(static_cast<Why>(w))[0] != '?');
    }
    for (int o = 0; o <= static_cast<int>(Owner::KageRefused); ++o) {
        Check("names: every owner has a name", OwnerName(static_cast<Owner>(o))[0] != '?');
    }
    (void)why;
}

}  // namespace

int main() {
    TestPad();
    TestJob();
    TestNames();
    std::printf("r3_tap_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
