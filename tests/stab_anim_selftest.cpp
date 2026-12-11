// Offline checks for the stab's own animation (src/game/StabAnim.h): the kind of stab (where on
// him, from which side, which way the blade went), the kill reason, the move asked, the keys per
// kind, and tanto.txt's `anim` words.
//
//   build\bin\stab_anim_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/StabAnim.h"
#include "game/Tanto.h"

using namespace tsv::stabanim;
namespace backstab = tsv::backstab;
namespace tanto = tsv::tanto;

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

Stab Make(backstab::Part part, float backAngle, float underNeck, float mx, float my, float mz) {
    Stab s;
    s.part = part;
    s.backAngle = backAngle;
    s.underNeck = underNeck;
    s.move[0] = mx;
    s.move[1] = my;
    s.move[2] = mz;
    return s;
}

void TestClassify() {
    // Bout 293, 12:27:15: a thrust into the neck, Jin 178 deg from his back, 11 cm from the joint.
    Check("bout 293's front neck thrust is the throat",
          Classify(Make(backstab::Part::Neck, 178.0f, 2.0f, 700.0f, 100.0f, -150.0f)) ==
              Kind::Throat);
    Check("the neck from behind is the nape",
          Classify(Make(backstab::Part::Neck, 20.0f, 0.0f, 600.0f, 0.0f, 0.0f)) == Kind::Nape);
    Check("the neck at exactly 90 deg is the nape (not from the front)",
          Classify(Make(backstab::Part::Neck, 90.0f, 0.0f, 600.0f, 0.0f, 0.0f)) == Kind::Nape);
    Check("the neck from an unknown side is the throat",
          Classify(Make(backstab::Part::Neck, NAN, 0.0f, 600.0f, 0.0f, 0.0f)) == Kind::Throat);
    Check("the head is the head, even straight down",
          Classify(Make(backstab::Part::Head, 170.0f, -10.0f, 0.0f, 0.0f, -900.0f)) == Kind::Head);
    Check("the chest from the front is the heart",
          Classify(Make(backstab::Part::Body, 170.0f, 25.0f, 600.0f, 0.0f, 0.0f)) == Kind::Heart);
    Check("the heart's edge (40 cm under the neck)",
          Classify(Make(backstab::Part::Body, 170.0f, kHeartDrop, 600.0f, 0.0f, 0.0f)) ==
              Kind::Heart);
    Check("lower is the belly",
          Classify(Make(backstab::Part::Body, 170.0f, 60.0f, 600.0f, 0.0f, 0.0f)) == Kind::Belly);
    Check("the body from behind is the back",
          Classify(Make(backstab::Part::Body, 30.0f, 30.0f, 600.0f, 0.0f, 0.0f)) == Kind::Back);
    Check("Backstab's back is the back",
          Classify(Make(backstab::Part::Back, 10.0f, 30.0f, 600.0f, 0.0f, 0.0f)) == Kind::Back);
    Check("straight down into the neck is from above",
          Classify(Make(backstab::Part::Neck, 170.0f, 0.0f, 100.0f, 0.0f, -800.0f)) == Kind::Above);
    Check("straight down into the shoulders from behind is from above",
          Classify(Make(backstab::Part::Body, 20.0f, 30.0f, 0.0f, 100.0f, -800.0f)) == Kind::Above);
    Check("down at 45 deg counts (0.7)",
          Classify(Make(backstab::Part::Neck, 170.0f, 0.0f, 0.70f, 0.0f, -0.72f)) == Kind::Above);
    Check("down at 30 deg does not",
          Classify(Make(backstab::Part::Neck, 170.0f, 0.0f, 0.87f, 0.0f, -0.5f)) == Kind::Throat);
    Check("straight down into the belly is not from above",
          Classify(Make(backstab::Part::Body, 170.0f, 70.0f, 0.0f, 0.0f, -800.0f)) == Kind::Belly);
    Check("no way known: by the part",
          Classify(Make(backstab::Part::Neck, 170.0f, 0.0f, 0.0f, 0.0f, 0.0f)) == Kind::Throat);
    Check("no part: none",
          Classify(Make(backstab::Part::None, 170.0f, 0.0f, 0.0f, 0.0f, -800.0f)) == Kind::None);
    Check("DownOf straight down", std::fabs(DownOf(Make(backstab::Part::None, 0, 0, 0, 0, -5).move) + 1.0f) < 1e-4f);
    Check("DownOf nothing is NaN", std::isnan(DownOf(Make(backstab::Part::None, 0, 0, 0, 0, 0).move)));
}

void TestReason() {
    Target t;
    Check("no reason", ReasonOf(t) == Reason::None);
    t.kills = true;
    Check("a killing stab", ReasonOf(t) == Reason::Killing);
    t.staggered = true;
    Check("broken before killing", ReasonOf(t) == Reason::Staggered);
    t.unaware = true;
    Check("unaware before broken", ReasonOf(t) == Reason::Unaware);
    t.downed = true;
    Check("downed before unaware", ReasonOf(t) == Reason::Downed);
    t.kageCut = true;
    Check("Kage-Kubi's cut first", ReasonOf(t) == Reason::KageCut);
}

void TestRequest() {
    Config c;
    Check("tanto, Kage-Kubi's throat: the assassination",
          RequestOf(c, Kind::Throat, Reason::KageCut, true) == Request::Assassination);
    Check("tanto, a lethal throat stab: the assassination",
          RequestOf(c, Kind::Throat, Reason::Killing, true) == Request::Assassination);
    Check("tanto, the heart of an unaware enemy: the assassination",
          RequestOf(c, Kind::Heart, Reason::Unaware, true) == Request::Assassination);
    Check("tanto, a broken guard's nape: the assassination",
          RequestOf(c, Kind::Nape, Reason::Staggered, true) == Request::Assassination);
    Check("tanto, a downed enemy: the end of suffering",
          RequestOf(c, Kind::Above, Reason::Downed, true) == Request::EndSuffering);
    Check("tanto, no reason: nothing", RequestOf(c, Kind::Throat, Reason::None, true) == Request::None);
    Check("tanto, no kind: nothing", RequestOf(c, Kind::None, Reason::KageCut, true) == Request::None);
    Check("katana, a killing stab: the finisher",
          RequestOf(c, Kind::Heart, Reason::Killing, false) == Request::Finisher);
    Check("katana, a broken guard: the execution",
          RequestOf(c, Kind::Throat, Reason::Staggered, false) == Request::Execution);
    Check("katana, downed: the end of suffering",
          RequestOf(c, Kind::Above, Reason::Downed, false) == Request::EndSuffering);
    Check("katana, unaware: never an assassination",
          RequestOf(c, Kind::Nape, Reason::Unaware, false) == Request::None);
    Config off;
    off.on = false;
    Check("anim off: nothing", RequestOf(off, Kind::Throat, Reason::KageCut, true) == Request::None);
    Config noLethal;
    noLethal.lethal = false;
    Check("anim lethal off: a lethal stab plays nothing",
          RequestOf(noLethal, Kind::Throat, Reason::Killing, true) == Request::None);
    Check("anim lethal off: Kage-Kubi's cut still does",
          RequestOf(noLethal, Kind::Throat, Reason::KageCut, true) == Request::Assassination);
    Config noSuffer;
    noSuffer.suffering = false;
    Check("anim suffering off: the tanto ends no suffering",
          RequestOf(noSuffer, Kind::Above, Reason::Downed, true) == Request::None);

    // The lethal tanto's act with it (bout 293: Kill without the trigger).
    Check("bout 293: Kill becomes the game's ask",
          Upgrade(backstab::Act::Kill, Request::Assassination) == backstab::Act::AskGame);
    Check("Heavy stays Heavy with no request",
          Upgrade(backstab::Act::Heavy, Request::None) == backstab::Act::Heavy);
    Check("a body cut's None becomes the ask for Kage-Kubi",
          Upgrade(backstab::Act::None, Request::Assassination) == backstab::Act::AskGame);
}

void TestKeysAndWords() {
    Config c;
    uint64_t k[kMostKeys] = {};
    int n = KeysFor(c, Kind::Throat, k);
    Check("default keys: the logged yes first", n == 2 && k[0] == kStealthA && k[1] == kStealthB);
    Check("the stealth family", StealthFamily(kStealthA) && StealthFamily(kStealthB) &&
                                    !StealthFamily(kEndSuffering) && !StealthFamily(0));

    tanto::Config t = tanto::Parse(true, "");
    Check("tanto.txt: anim on by default", t.anim.on && t.anim.lethal && t.anim.suffering);
    t = tanto::Parse(true, "anim off");
    Check("anim off", !t.anim.on);
    t = tanto::Parse(true, "anim lethal off\nanim suffering off");
    Check("anim lethal off, anim suffering off", t.anim.on && !t.anim.lethal && !t.anim.suffering);
    t = tanto::Parse(true, "anim throat 0F2E52D4830016D5 0x0F2E52D49C0F3A98\nreach 20");
    n = KeysFor(t.anim, Kind::Throat, k);
    Check("anim throat: its order", n == 2 && k[0] == kStealthB && k[1] == kStealthA);
    Check("the words after it still read", t.reach == 20.0f);
    n = KeysFor(t.anim, Kind::Nape, k);
    Check("the other kinds keep the defaults", n == 2 && k[0] == kStealthA);
    t = tanto::Parse(true, "anim above 1 2 3 4 5");
    n = KeysFor(t.anim, Kind::Above, k);
    Check("at most four keys", n == 4 && k[0] == 1 && k[3] == 4);
    t = tanto::Parse(true, "anim heart zz");
    n = KeysFor(t.anim, Kind::Heart, k);
    Check("a bad key keeps the defaults", n == 2 && k[0] == kStealthA);
    t = tanto::Parse(true, "anim nonsense backstab off");
    Check("an unknown kind is skipped", t.anim.on && !t.backstab.on);
}

}  // namespace

int main() {
    TestClassify();
    TestReason();
    TestRequest();
    TestKeysAndWords();
    std::printf("stab_anim_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
