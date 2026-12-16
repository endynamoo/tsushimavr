// Offline checks for Kage-Kubi (src/game/KageKubi.h): kage_kubi.txt, the trigger (the tanto
// held and the right stick click), the refusals and their order, the target (the nearest in
// front within range), the black-out, the blink and the pair, the smoke bomb's drop, its count,
// its flight, and the smoke chain's timing.
//
//   build\bin\kage_kubi_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/KageKubi.h"
#include "game/OwnDash.h"

using namespace tsv::kagekubi;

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

bool Near(float a, float b, float within = 1e-3f) { return std::fabs(a - b) < within; }

void TestName() { Check("name: Kage-Kubi, one constant", std::strcmp(kName, "Kage-Kubi") == 0); }

void TestSettings() {
    Settings s = Parse(false, "");
    Check("settings: no file is off (until it has its animation)", !s.on);
    s = Parse(true, "");
    Check("settings: the file there is ON", s.on);
    Check("settings: the defaults", Near(s.range, 800.0f) && s.cooldownMs == 0 &&
                                        Near(s.cost, 1.0f) && s.fadeMs == kFadeDefaultMs &&
                                        s.pair == Pair::Stab && s.smoke && !s.smokeCost &&
                                        s.chainMs == 1500 && s.smokeMs == 10000 &&
                                        Near(s.smokeRadius, 400.0f));
    s = Parse(true, "");
    Check("settings: an empty file is on with the defaults", s.on && Near(s.range, 800.0f));
    s = Parse(true, "off");
    Check("settings: off", !s.on);
    s = Parse(true, "OFF\n");
    Check("settings: OFF, any case", !s.on);
    s = Parse(true, "range 6\ncooldown 4 cost 2 fade 0.5 pair heavy");
    Check("settings: range, cooldown, cost, fade, pair",
          s.on && Near(s.range, 600.0f) && s.cooldownMs == 4000 && Near(s.cost, 2.0f) &&
              s.fadeMs == 500 && s.pair == Pair::Heavy);
    s = Parse(true, "range 50 cooldown 500 cost 99 fade 9");
    Check("settings: out of range keeps the defaults",
          Near(s.range, 800.0f) && s.cooldownMs == 0 && Near(s.cost, 1.0f) && s.fadeMs == kFadeDefaultMs);
    s = Parse(true, "range 1 range 15");
    Check("settings: range bounds (1 m refused, 15 m taken)", Near(s.range, 1500.0f));
    s = Parse(true, "fade 0 cost 0");
    Check("settings: no fade, free", s.fadeMs == 0 && Near(s.cost, 0.0f));
    s = Parse(true, "smoke 0");
    Check("settings: smoke 0", !s.smoke && !s.smokeCost);
    s = Parse(true, "smoke cost 1 smoke time 6 smoke radius 3 chain 0.5");
    Check("settings: the smoke's words", s.smoke && s.smokeCost && s.smokeMs == 6000 &&
                                            Near(s.smokeRadius, 300.0f) && s.chainMs == 500);
    s = Parse(true, "smoke cost 2 smoke radius 50 smoke time 600");
    Check("settings: the smoke's words out of range", !s.smokeCost &&
                                                          Near(s.smokeRadius, 400.0f) &&
                                                          s.smokeMs == 10000);
    s = Parse(true, "pair nonsense");
    Check("settings: an unknown pair keeps the stab", s.pair == Pair::Stab);
    s = Parse(true, "pair assassinate");
    Check("settings: pair assassinate", s.pair == Pair::Assassinate);
    s = Parse(true, "pair finisher");
    Check("settings: pair finisher", s.pair == Pair::Finisher);
    s = Parse(true, "pair heavy pair stab");
    Check("settings: pair stab", s.pair == Pair::Stab);
    Check("settings: pair names", std::strcmp(PairName(Pair::Finisher), "finisher") == 0 &&
                                      std::strcmp(PairName(Pair::Heavy), "heavy") == 0 &&
                                      std::strcmp(PairName(Pair::Stab), "tanto stab") == 0 &&
                                      std::strcmp(PairName(Pair::Assassinate), "assassination") == 0);
    // Bout 213: the game's X took the tanto into its sheath. The default keeps it in the hand.
    Check("settings: the default cut is no game move", !GameMovePair(Parse(false, "").pair));
    Check("settings: the game's moves are game moves", GameMovePair(Pair::Assassinate) &&
                                                          GameMovePair(Pair::Finisher) &&
                                                          GameMovePair(Pair::Heavy));
}

void TestHead() {
    Settings s = Parse(true, "");
    const uint64_t keys[3] = {0x11, 0xABCDEF, 0x33};
    Check("head: off by default (only the log)", s.head == Head::Off && PickHeadRow(keys, 3, s) == -1);
    s = Parse(true, "head key abcdef");
    Check("head: key", s.head == Head::Key && s.headKey == 0xABCDEF && PickHeadRow(keys, 3, s) == 1);
    s = Parse(true, "head key 0x99");
    Check("head: a key he does not have", PickHeadRow(keys, 3, s) == -1);
    s = Parse(true, "head row 2");
    Check("head: row", s.head == Head::Row && s.headRow == 2 && PickHeadRow(keys, 3, s) == 2);
    Check("head: a row he does not have", PickHeadRow(keys, 2, s) == -1);
    Check("head: no rows", PickHeadRow(keys, 0, s) == -1);
    s = Parse(true, "head row 1.5 head row 40");
    Check("head: a row that is no row", s.head == Head::Off);
    s = Parse(true, "head row 1 head off");
    Check("head: off again", s.head == Head::Off);
    s = Parse(true, "head key 0");
    Check("head: key 0 is none", s.head == Head::Off);
}

void TestTrigger() {
    Check("trigger: the tanto held and on takes the click", TakesClick(true, true));
    Check("trigger: no tanto: the click is the game's R3", !TakesClick(true, false));
    Check("trigger: off: the click is the game's R3", !TakesClick(false, true));
    Check("trigger: neither", !TakesClick(false, false));
    Check("trigger: the tanto at the hip with autodraw may take it", TakesClick(true, false, true, true));
    Check("trigger: at the hip, autodraw 0: not", !TakesClick(true, false, true, false));
    Check("trigger: at the hip, off: not", !TakesClick(false, false, true, true));
}

void TestSmokeWords() {
    Settings s = Parse(true, "");
    Check("smoke words: defaults", s.autoDraw && s.smokeKill == SmokeKill::Both && s.smokeKatana &&
                                       Near(s.smokeNeck, 30.0f) && Near(s.smokeCone, 80.0f));
    s = Parse(true, "autodraw 0\nsmoke kill neck\nsmoke katana 0\nsmoke neck 20\nsmoke cone 45");
    Check("smoke words: all set", !s.autoDraw && s.smokeKill == SmokeKill::Neck && !s.smokeKatana &&
                                      Near(s.smokeNeck, 20.0f) && Near(s.smokeCone, 45.0f));
    s = Parse(true, "smoke kill back smoke neck 200 smoke cone 2");
    Check("smoke words: out of range keeps the defaults",
          s.smokeKill == SmokeKill::Back && Near(s.smokeNeck, 30.0f) && Near(s.smokeCone, 80.0f));
    s = Parse(true, "smoke kill off smoke 0 smoke time 5");
    Check("smoke words: beside the old smoke words",
          s.smokeKill == SmokeKill::Off && !s.smoke && s.smokeMs == 5000);
    s = Parse(true, "smoke kill both range 10 cooldown 4 cost 2 fade 0.2 pair stab smoke 1 smoke "
                    "cost 1 smoke time 12 smoke radius 5 chain 1 head row 3 autodraw 1 smoke "
                    "katana 1 smoke neck 25 smoke cone 90");
    Check("smoke words: a long file is read to its end",
          Near(s.range, 1000.0f) && s.head == Head::Row && s.headRow == 3 && Near(s.smokeNeck, 25.0f) &&
              Near(s.smokeCone, 90.0f));
}

SmokeHit Blinded() {
    SmokeHit in;
    in.inSmoke = true;
    in.blade = Blade::Tanto;
    in.stab = true;
    in.neck = 15.0f;
    in.backAngle = 160.0f;  // from his front
    in.height = 150.0f;
    return in;
}

void TestSmokeKill() {
    const Settings s = Parse(true, "");
    SmokePart part = SmokePart::None;
    SmokeHit in = Blinded();
    Check("smoke kill: the tanto at his neck from his front, in the smoke",
          JudgeSmoke(s, in, &part) == SmokeWhy::Yes && part == SmokePart::Neck);
    in.inSmoke = false;
    Check("smoke kill: not in the smoke", JudgeSmoke(s, in) == SmokeWhy::NoSmoke);
    in = Blinded();
    in.blade = Blade::Katana;
    Check("smoke kill: the katana too", JudgeSmoke(s, in) == SmokeWhy::Yes);
    Check("smoke kill: not with `smoke katana 0`",
          JudgeSmoke(Parse(true, "smoke katana 0"), in) == SmokeWhy::Blade);
    in.blade = Blade::Other;
    Check("smoke kill: never an enemy's weapon", JudgeSmoke(s, in) == SmokeWhy::Blade);
    in = Blinded();
    in.stab = false;
    Check("smoke kill: a long cut is not", JudgeSmoke(s, in) == SmokeWhy::NotStab);
    in = Blinded();
    in.downed = true;
    Check("smoke kill: not a downed enemy", JudgeSmoke(s, in) == SmokeWhy::Downed);
    in = Blinded();
    in.neck = 50.0f;
    Check("smoke kill: away from his neck, from his front: no", JudgeSmoke(s, in) == SmokeWhy::NotThere);
    in.backAngle = 30.0f;
    in.height = 120.0f;
    Check("smoke kill: into his back from behind",
          JudgeSmoke(s, in, &part) == SmokeWhy::Yes && part == SmokePart::Back);
    in.height = 40.0f;
    Check("smoke kill: his legs from behind are not his back", JudgeSmoke(s, in) == SmokeWhy::NotThere);
    in.height = 120.0f;
    in.backAngle = 100.0f;
    Check("smoke kill: from his side is not behind", JudgeSmoke(s, in) == SmokeWhy::NotThere);
    in.backAngle = NAN;
    Check("smoke kill: his facing unknown: no back", JudgeSmoke(s, in) == SmokeWhy::NotThere);
    in = Blinded();
    Check("smoke kill: `smoke kill back` takes no neck from the front",
          JudgeSmoke(Parse(true, "smoke kill back"), in) == SmokeWhy::NotThere);
    in.backAngle = 20.0f;
    in.neck = 80.0f;
    in.height = 130.0f;
    Check("smoke kill: `smoke kill neck` takes no back",
          JudgeSmoke(Parse(true, "smoke kill neck"), in) == SmokeWhy::NotThere);
    Check("smoke kill: `smoke kill off`", JudgeSmoke(Parse(true, "smoke kill off"), Blinded()) == SmokeWhy::Off);
    Check("smoke kill: kage_kubi.txt off", JudgeSmoke(Parse(false, ""), Blinded()) == SmokeWhy::Off);
    in = Blinded();
    in.neck = NAN;
    in.backAngle = 10.0f;
    in.height = 100.0f;
    Check("smoke kill: no neck read, the back still counts", JudgeSmoke(s, in) == SmokeWhy::Yes);

    SmokeChain chain;
    Check("smoke chain: the first", chain.Note(1000) == 1);
    Check("smoke chain: the second in the same smoke", chain.Note(1000) == 2);
    Check("smoke chain: a new smoke starts again", chain.Note(5000) == 1);
}

Situation Ready(uint64_t now) {
    Situation in;
    in.now = now;
    in.tantoHeld = true;
    return in;
}

void TestRefusals() {
    const Settings s = Parse(true, "cooldown 8");  // set by the player (none by default)
    Gate gate;
    Situation in = Ready(10000);
    Check("refuse: none when all is well", gate.Check(in, s) == Refuse::None);
    Settings off = s;
    off.on = false;
    Check("refuse: off", gate.Check(in, off) == Refuse::Off);
    in.ready = false;
    Check("refuse: the game's code not checked", gate.Check(in, s) == Refuse::NotReady);
    in = Ready(10000);
    in.tantoHeld = false;
    Check("refuse: no tanto", gate.Check(in, s) == Refuse::NoTanto);
    in = Ready(10000);
    in.dead = true;
    Check("refuse: dead", gate.Check(in, s) == Refuse::Dead);
    in = Ready(10000);
    in.downed = true;
    Check("refuse: downed", gate.Check(in, s) == Refuse::Downed);
    in = Ready(10000);
    in.cutscene = true;
    Check("refuse: a cutscene", gate.Check(in, s) == Refuse::Cutscene);
    in = Ready(10000);
    in.menu = true;
    Check("refuse: a menu", gate.Check(in, s) == Refuse::Menu);
    in = Ready(10000);
    in.mounted = true;
    Check("refuse: mounted", gate.Check(in, s) == Refuse::Mounted);
    in = Ready(10000);
    in.standoff = true;
    Check("refuse: a standoff or Mushin", gate.Check(in, s) == Refuse::Standoff);
    in = Ready(10000);
    in.busy = true;
    Check("refuse: a game move", gate.Check(in, s) == Refuse::Busy);
    // The order: the first that applies.
    in = Ready(10000);
    in.downed = in.cutscene = in.mounted = true;
    Check("refuse: downed before the cutscene and the horse", gate.Check(in, s) == Refuse::Downed);
    in = Ready(10000);
    in.cutscene = in.mounted = true;
    Check("refuse: the cutscene before the horse", gate.Check(in, s) == Refuse::Cutscene);
    // Resolve: only when it can be read.
    in = Ready(10000);
    in.resolveKnown = true;
    in.resolve = 0.5f;
    Check("refuse: not enough Resolve", gate.Check(in, s) == Refuse::Resolve);
    in.resolve = 1.0f;
    Check("refuse: just enough Resolve", gate.Check(in, s) == Refuse::None);
    in.resolveKnown = false;
    in.resolve = 0.0f;
    Check("refuse: Resolve not known: free", gate.Check(in, s) == Refuse::None);
    Settings free = s;
    free.cost = 0.0f;
    in.resolveKnown = true;
    Check("refuse: cost 0 needs none", gate.Check(in, free) == Refuse::None);
    // Running, then the cooldown.
    gate.Started(10000);
    in = Ready(10100);
    Check("refuse: busy while it runs", gate.Check(in, s) == Refuse::Busy);
    gate.Finished();
    uint64_t left = 0;
    Check("refuse: cooling down", gate.Check(in, s, &left) == Refuse::Cooldown && left == 7900);
    in.now = 18000;
    Check("refuse: the cooldown is over at 8 s", gate.Check(in, s) == Refuse::None);
    Check("refuse: names", std::strcmp(RefuseName(Refuse::NoEnemy), "no enemy in front within range") == 0 &&
                               std::strncmp(RefuseName(Refuse::Mounted), "on the horse", 12) == 0);
}

void TestTarget() {
    const Settings s = Parse(true, "");
    tsv::mushin::Foe foes[4];
    // heading 0: +X is in front.
    foes[0].dx = 500.0f;  foes[0].dy = 0.0f;    // 5 m in front
    foes[1].dx = 300.0f;  foes[1].dy = 0.0f;    // 3 m in front: the nearest
    foes[2].dx = -100.0f; foes[2].dy = 0.0f;    // 1 m behind: not in front
    foes[3].dx = 0.0f;    foes[3].dy = 200.0f;  // 2 m to the side: 90 degrees, not in front
    float apart = 0.0f;
    Check("target: the nearest in front", PickTarget(foes, 4, true, 0.0f, s, &apart) == 1 &&
                                              Near(apart, 300.0f));
    Check("target: turned to the side, the one there",
          PickTarget(foes, 4, true, 1.5707963f, s) == 3);
    Check("target: turned round, the one behind", PickTarget(foes, 4, true, 3.1415926f, s) == 2);
    tsv::mushin::Foe far[1];
    far[0].dx = 900.0f;
    Check("target: beyond 8 m is none", PickTarget(far, 1, true, 0.0f, s) == -1);
    Settings wide = s;
    wide.range = 1000.0f;
    Check("target: range 10 takes him", PickTarget(far, 1, true, 0.0f, wide) == 0);
    Check("target: no enemies", PickTarget(foes, 0, true, 0.0f, s) == -1);
    Check("target: no gaze: the nearest within range", PickTarget(foes, 4, false, 0.0f, s) == 2);
}

// 2026-12-11, the owner: "The Kage-Kubi spell only works when you're not moving". The log's taps
// while running up a slope: the nearest 9.5 m away (outside 8 m), others up the slope.
// The proper conditions (2026-12-16, the owner: "Kage-Kubi can be done whenever. It should be
// gated to its proper conditions."): the target unaware of Jin, or in Kage-Kubi's live smoke.
void TestEligible() {
    const Settings s = Parse(true, "");
    Check("eligible: aware is refused by default", !s.awareOk);
    Check("eligible: an unaware enemy", Eligible(false, false, s));
    Check("eligible: an unaware enemy in the smoke", Eligible(false, true, s));
    Check("eligible: an aware enemy out of the smoke: NO", !Eligible(true, false, s));
    Check("eligible: an aware enemy in the live smoke (blinded): the chain", Eligible(true, true, s));
    const Settings any = Parse(true, "aware 1");
    Check("eligible: `aware 1` takes the aware ones too", any.awareOk && Eligible(true, false, any));
    Check("eligible: `aware 0`", !Parse(true, "aware 1 aware 0").awareOk);
    Check("eligible: `aware` with a bad value keeps the default", !Parse(true, "aware 2").awareOk);
    Check("eligible: the refusal's name",
          std::strcmp(RefuseName(Refuse::Seen),
                      "every enemy in front is aware of Jin (in a fight), none in the smoke") == 0);
    Check("eligible: the miss's name",
          std::strcmp(MissName(Miss::Aware), "aware of Jin, not in the smoke") == 0);

    // The pick: the nearest ELIGIBLE one in front, the aware nearer one passed over.
    const float heading = 0.0f;  // +x
    Seen seen[3];
    seen[0].dx = 300.0f;   // aware, nearest
    seen[1].dx = 600.0f;   // unaware
    seen[2].dx = -200.0f;  // unaware, but behind
    bool barred[3] = {true, false, false};
    Miss why[3];
    float apart = 0.0f;
    int pick = Pick(seen, 3, true, heading, 800.0f, why, &apart, barred);
    Check("pick: the aware nearer one passed over for the unaware one",
          pick == 1 && Near(apart, 600.0f) && why[0] == Miss::Aware && why[1] == Miss::Target &&
              why[2] == Miss::Behind && AnyAware(why, 3));
    // Only aware ones in front: no target, and the refusal is Seen (AnyAware), not NoEnemy.
    bool all[3] = {true, true, false};
    pick = Pick(seen, 3, true, heading, 800.0f, why, &apart, all);
    Check("pick: only aware ones in front: none", pick == -1 && AnyAware(why, 3));
    // An aware one too far is "too far", not "aware" (so the refusal is NoEnemy).
    Seen far[1];
    far[0].dx = 1200.0f;
    bool farBarred[1] = {true};
    pick = Pick(far, 1, true, heading, 800.0f, why, &apart, farBarred);
    Check("pick: an aware one out of reach is too far", pick == -1 && why[0] == Miss::Far &&
                                                            !AnyAware(why, 1));
    // No barred list: as before (any one in front).
    pick = Pick(seen, 3, true, heading, 800.0f, why, &apart);
    Check("pick: no barred list is the old pick", pick == 0 && Near(apart, 300.0f));

    // The chain: an aware enemy inside the dropped smoke is eligible while it lives.
    Gate g;
    const float place[3] = {1000.0f, 0.0f, 0.0f};
    g.SmokeDropped(5000, place);
    const float in[3] = {1200.0f, 100.0f, 0.0f};
    const float out[3] = {1600.0f, 0.0f, 0.0f};
    Check("chain: an aware one in the live smoke is eligible",
          Eligible(true, InSmoke(g.smoke(), 6000, s, in), s));
    Check("chain: an aware one 6 m from it is not",
          !Eligible(true, InSmoke(g.smoke(), 6000, s, out), s));
    Check("chain: after the smoke is gone, not",
          !Eligible(true, InSmoke(g.smoke(), 5000 + s.smokeMs + 1, s, in), s));
}

void TestMovingTarget() {
    const Settings s = Parse(true, "");
    Check("moving: standing keeps the range", Near(Reach(s.range, 0.0f), 800.0f));
    Check("moving: a shuffle (under 0.8 m/s) keeps the range", Near(Reach(s.range, 50.0f), 800.0f));
    Check("moving: a run at 3.6 m/s leads 2.7 m", Near(Reach(s.range, 360.0f), 1070.0f));
    Check("moving: a sprint at 7.4 m/s leads at most 4 m", Near(Reach(s.range, 740.0f), 1200.0f));
    Check("moving: a bad speed keeps the range", Near(Reach(s.range, std::nanf("")), 800.0f));
    Check("height: 2.5 m near", Near(HeightAllowed(300.0f), 250.0f));
    Check("height: a slope at 10 m allows 3.5 m", Near(HeightAllowed(1000.0f), 350.0f));
    Check("height: never over 5 m", Near(HeightAllowed(3000.0f), 500.0f));

    Seen e[5];
    e[0].dx = 950.0f; e[0].dz = 30.0f;     // the halberdman of 12:27:12.98: 9.5 m in front
    e[1].dx = 1000.0f; e[1].dy = 100.0f;   // his partner, 10 m, 6 deg off
    e[2].dx = 1200.0f; e[2].dz = 320.0f;   // up the slope, 12 m, 3.2 m up
    e[3].dx = -400.0f;                     // behind, 4 m
    e[4].dx = 600.0f; e[4].dz = 600.0f;    // a tower's archer: 6 m up at 6 m
    Miss why[5];
    float apart = 0.0f;
    Check("moving: standing, 9.5 m is out of reach (as the log)",
          Pick(e, 5, true, 0.0f, Reach(s.range, 0.0f), why) == -1 && why[0] == Miss::Far &&
              why[3] == Miss::Behind && why[4] == Miss::Height);
    Check("moving: running at 3.6 m/s takes the nearest in front, 9.5 m",
          Pick(e, 5, true, 0.0f, Reach(s.range, 360.0f), why, &apart) == 0 && Near(apart, 950.0f) &&
              why[0] == Miss::Target && why[1] == Miss::Target);
    Check("moving: sprinting, the one up the slope is in reach and allowed (3.2 m at 12 m)",
          Pick(e + 2, 1, true, 0.0f, Reach(s.range, 740.0f), why) == 0);
    Check("moving: the tower's archer is never a target, even sprinting",
          Pick(e + 4, 1, true, 0.0f, Reach(s.range, 740.0f), why) == -1 && why[0] == Miss::Height);
    Check("moving: the one behind stays behind (the gaze, not the run)",
          Pick(e + 3, 1, true, 0.0f, Reach(s.range, 740.0f), why) == -1 && why[0] == Miss::Behind);
    Check("moving: looking back over the shoulder while running away takes him",
          Pick(e + 3, 1, true, 3.1415926f, Reach(s.range, 740.0f), why) == 0);
    Seen bad[1];
    bad[0].dx = std::nanf("");
    Check("moving: an unread place is never a target",
          Pick(bad, 1, true, 0.0f, 1200.0f, why) == -1 && why[0] == Miss::Unread);
    Check("moving: no gaze: the nearest in reach, any way",
          Pick(e, 5, false, 0.0f, Reach(s.range, 0.0f), why) == 3);
    float flat = 0.0f, off = 0.0f;
    Check("judge: flat and degrees off",
          Judge(e[1], true, 0.0f, 1200.0f, &flat, &off) == Miss::Target && Near(flat, 1005.0f, 1.0f) &&
              off > 5.0f && off < 6.5f);
    char text[128];
    SeenText(text, sizeof(text), 0x4E8B5A27000ull, 950.0f, 30.0f, 0.0f, Miss::Far);
    Check("log: one enemy's reason", std::strcmp(text, "A27000 9.5 m, 0 deg off, +0.3 m: too far") == 0);
    Check("log: every reason named", std::strcmp(MissName(Miss::Target), "?") != 0 &&
                                         std::strcmp(MissName(Miss::Far), "?") != 0 &&
                                         std::strcmp(MissName(Miss::Height), "?") != 0 &&
                                         std::strcmp(MissName(Miss::Behind), "?") != 0 &&
                                         std::strcmp(MissName(Miss::Unread), "?") != 0);

    // Jin's speed from his feet each image (~11 ms) on a ~16 ms clock.
    MoveSpeed m;
    Check("speed: none at first", Near(m.Note(1000, 0.0f, 0.0f), 0.0f));
    float x = 0.0f;
    uint64_t t = 1000;
    for (int i = 0; i < 60; ++i) {  // 4 m/s for about 1 s
        t += 16;
        x += 4.0f * 16.0f / 10.0f;  // 400 cm/s * 0.016 s = 6.4 cm
        m.Note(t, x, 0.0f);
    }
    Check("speed: a 4 m/s run is read", Near(m.At(t), 400.0f, 10.0f));
    Check("speed: the same tick changes nothing", Near(m.Note(t, x + 50.0f, 0.0f), m.At(t)));
    const float before = m.At(t);
    t += 16;
    Check("speed: a blink (a 5 m jump in 16 ms) starts again", Near(m.Note(t, x + 500.0f, 0.0f), 0.0f) &&
                                                                before > 300.0f);
    Check("speed: a stale reading is 0", Near(m.At(t + 1000), 0.0f));
    t += 2000;
    Check("speed: after a gap it starts again", Near(m.Note(t, 0.0f, 0.0f), 0.0f));
    for (int i = 0; i < 60; ++i) {  // standing (room-scale sway of 0.5 cm)
        t += 16;
        m.Note(t, (i % 2) ? 0.5f : 0.0f, 0.0f);
    }
    Check("speed: standing reads under the moving line", m.At(t) < kMovingCmS);
    Check("moving: standing, the reach is the range", Near(Reach(s.range, m.At(t)), 800.0f));
}

void TestFade() {
    Settings s = Parse(true, "");
    const uint64_t out = kFadeOutMs, hold = kFadeDefaultMs, in = kFadeInMs;
    Check("fade: clear at the click", Near(Fade(0, s), 0.0f));
    Check("fade: half way in", Near(Fade(out / 2, s), 0.5f));
    Check("fade: black once in", Near(Fade(out, s), 1.0f));
    Check("fade: black through the hold", Near(Fade(out + hold - 1, s), 1.0f));
    Check("fade: half way back", Near(Fade(out + hold + in / 2, s), 0.5f, 0.02f));
    Check("fade: clear after", Near(Fade(out + hold + in, s), 0.0f) && Near(Fade(5000, s), 0.0f));
    s.fadeMs = 0;
    Check("fade 0: never dark", Near(Fade(100, s), 0.0f));
    // The hold covers an 8 m blink at the blink's speed (80 m/s: 0.1 s).
    Check("fade: the hold covers the blink", kFadeOutMs + kFadeDefaultMs >= 800.0f / kBlinkSpeedDefault * 1000.0f);
    Check("fade: short (the blink is instant)", kFadeOutMs + kFadeDefaultMs + kFadeInMs <= 400);
}

// The blink's pull (OwnDash.h DashPull with the blink's speed): 8 m in about 0.1 s.
float PullSeconds(float fastest, float pullTime) {
    float jin[2] = {0.0f, 0.0f};
    const float foe[2] = {800.0f, 0.0f};
    float out[2];
    float t = 0.0f;
    for (int frames = 0; frames < 200 && foe[0] - jin[0] > kArrive; ++frames) {
        tsv::owndash::DashPull(jin, foe, 1.0f / 90.0f, out, fastest, pullTime);
        jin[0] += out[0];
        t += 1.0f / 90.0f;
    }
    return t;
}

void TestBlinkPull() {
    const float blink = PullSeconds(kBlinkSpeedDefault, kBlinkPullTime);
    const float dash = PullSeconds(tsv::owndash::kDashFastest, tsv::owndash::kDashPullTime);
    Check("blink: 8 m within 0.15 s", blink <= 0.15f);
    Check("blink: much faster than the dash", blink * 2.0f < dash);
    float jin[2] = {700.0f, 0.0f};
    const float foe[2] = {800.0f, 0.0f};
    float out[2];
    tsv::owndash::DashPull(jin, foe, 1.0f / 90.0f, out, kBlinkSpeedDefault, kBlinkPullTime);
    Check("blink: never through him (contact)", out[0] == 0.0f);
    jin[0] = 0.0f;
    tsv::owndash::DashPull(jin, foe, 1.0f / 90.0f, out, kBlinkSpeedDefault, kBlinkPullTime);
    Check("blink: at most its speed in a frame", out[0] <= kBlinkSpeedDefault / 90.0f + 0.01f);
    tsv::owndash::DashPull(jin, foe, 1.0f / 90.0f, out, 0.0f, 0.0f);
    Check("blink: 0 is the dash's own", out[0] <= tsv::owndash::kDashFastest / 90.0f + 0.01f && out[0] > 0.0f);
}

void TestSlow() {
    Settings s = Parse(true, "");
    Check("slow: on by default, x0.1 for 3 s", Slows(s) && Near(s.slow, 0.1f) && s.slowMs == 3000);
    Check("slow: slowed from the tap", Near(SlowScale(0, s), 0.1f) && Near(SlowScale(2999, s), 0.1f));
    Check("slow: eased back", Near(SlowScale(3000 + kSlowEaseMs / 2, s), 0.55f, 0.01f));
    Check("slow: back to 1", Near(SlowScale(3000 + kSlowEaseMs, s), 1.0f) && Near(SlowScale(99999, s), 1.0f));
    Check("slow: its whole length", SlowAllMs(s) == 3000 + kSlowEaseMs);
    s = Parse(true, "slow 0.25 slow_time 5 blink speed 120");
    Check("slow: words", Near(s.slow, 0.25f) && s.slowMs == 5000 && Near(s.blinkSpeed, 12000.0f));
    s = Parse(true, "slow 0.01 slow_time 99 blink speed 5");
    Check("slow: out of range keeps the defaults",
          Near(s.slow, 0.1f) && s.slowMs == 3000 && Near(s.blinkSpeed, kBlinkSpeedDefault));
    s = Parse(true, "slow 1");
    Check("slow 1: none", !Slows(s) && Near(SlowScale(0, s), 1.0f) && SlowAllMs(s) == 0);
    s = Parse(true, "slow_time 0");
    Check("slow_time 0: none", !Slows(s) && Near(SlowScale(10, s), 1.0f));
    s = Parse(true, "");
    Check("stab window: the slowdown's rest", StabWindowMs(s, 200) == 2800);
    Check("stab window: never under kStabMs", StabWindowMs(s, 2900) == kStabMs && StabWindowMs(s, 5000) == kStabMs);
    Check("stab window: no slowdown, kStabMs", StabWindowMs(Parse(true, "slow 1"), 200) == kStabMs);
    Run run;
    run.Start(1000, 0x1234);
    run.Blink(1100, 100.0f, true);
    Check("stab window: the run waits for the player's stab in it",
          run.Strike(2000, false, 2800) == Event::Nothing && run.Strike(3901, false, 2800) == Event::Kill);
}

void TestRun() {
    Run run;
    Check("run: off at first", run.step() == Step::Off);
    // The stab (the default): no game move.
    run.Start(1000, 0xABC);
    Check("run: blink", run.step() == Step::Blink && run.target() == 0xABC && !run.gameMove());
    Check("run: on the way", run.Blink(1100, 500.0f, true) == Event::Nothing);
    Check("run: arrived within 1.6 m: the stab's window", run.Blink(1300, 150.0f, true) == Event::Arrived &&
                                                             run.step() == Step::Strike && run.pairAt() == 1300);
    Check("run: waits for the player's stab", run.Strike(1500, false) == Event::Nothing);
    Check("run: the mod's cut at 0.4 s", run.Strike(1300 + kStabMs, false) == Event::Kill &&
                                             run.step() == Step::Death);
    Check("run: no second cut", run.Strike(1800, true) == Event::Nothing);
    Check("run: dead: done", run.Death(1750, true) == Event::Dead && run.step() == Step::Done);
    run.Start(2000, 1);
    run.Blink(2100, 100.0f, true);
    Check("run: the player's stab is the cut at once", run.Strike(2150, true) == Event::Kill);
    // Bout 213: the hit's death comes an image or two later: not judged at once.
    Check("run: not dead yet: wait", run.Death(2160, false) == Event::Nothing);
    Check("run: still alive at 0.3 s: the killing hit again", run.Death(2150 + kRetryMs, false) == Event::Retry &&
                                                                run.retries() == 1);
    Check("run: not twice at once", run.Death(2150 + kRetryMs + 10, false) == Event::Nothing);
    Check("run: again at 0.6 s", run.Death(2150 + 2 * kRetryMs, false) == Event::Retry);
    Check("run: and 0.9 s", run.Death(2150 + 3 * kRetryMs, false) == Event::Retry && run.retries() == kMostRetries);
    Check("run: no more retries", run.Death(2150 + 4 * kRetryMs, false) == Event::Nothing);
    Check("run: given up at 1.5 s", run.Death(2150 + kDeathMostMs, false) == Event::Survived &&
                                         run.step() == Step::Done);
    // A game move's pair (pair assassinate, finisher, heavy).
    run.Start(3000, 1, true);
    Check("run: a game move: the pair", run.Blink(3100, 100.0f, true) == Event::Arrived &&
                                            run.step() == Step::Pair && run.gameMove());
    Check("run: no stab window then", run.Strike(3600, true) == Event::Nothing);
    Check("run: the pair while the move runs", !run.PairOver(3500, true));
    Check("run: the pair over with the move: his death next", run.PairOver(3900, false) &&
                                                                   run.step() == Step::Death);
    Check("run: a missed move: the mod kills him", run.Death(3900 + kRetryMs, false) == Event::Retry);
    Check("run: then dead", run.Death(4300, true) == Event::Dead);
    // The player's stab became the game's move (StabAnim.h): the run waits for it as a pair.
    run.Start(4500, 1);
    run.Blink(4600, 100.0f, true);
    Check("run: the stab to the game's move: a pair", run.StrikeToPair(4700) &&
                                                         run.step() == Step::Pair && run.gameMove() &&
                                                         run.pairAt() == 4700);
    Check("run: no stab window while it plays", run.Strike(9000, false) == Event::Nothing);
    Check("run: not twice", !run.StrikeToPair(4710));
    Check("run: its move over: his death made sure of", run.PairOver(6000, false) &&
                                                           run.step() == Step::Death);
    run.Start(4800, 1, true);
    Check("run: no stab to a pair outside the window", !run.StrikeToPair(4800));
    run.Start(5000, 1, true);
    Check("run: at the blink's end, close enough", run.Blink(5700, 250.0f, true) == Event::Arrived);
    Check("run: the pair is never longer than 4 s", run.PairOver(5700 + kPairMostMs, true));
    run.Start(6000, 1);
    Check("run: at the blink's end, too far (a wall)", run.Blink(6700, 600.0f, true) == Event::TooFar &&
                                                           run.step() == Step::Done);
    run.Start(7000, 1);
    Check("run: unreadable at the end is too far", run.Blink(7700, -1.0f, true) == Event::TooFar);
    run.Start(8000, 1);
    Check("run: he died on the way", run.Blink(8100, 400.0f, false) == Event::Gone);
    Check("run: no blink event after", run.Blink(8200, 100.0f, true) == Event::Nothing);
    Check("run: names", std::strcmp(StepName(Step::Pair), "pair") == 0 &&
                            std::strcmp(StepName(Step::Death), "death") == 0);
}

void TestSmokeDrop() {
    SmokeDrop drop;
    Check("drop: idle", !drop.busy());
    Check("drop: asked", drop.Ask(1000, 18));
    Check("drop: not twice", !drop.Ask(1001, 18));
    DropOut out = drop.Update(1010, 18, false, false);
    Check("drop: asks for the smoke bomb, no RB yet", out.select == 19 && !out.rb);
    out = drop.Update(1060, 19, false, false);
    Check("drop: RB once it is his tool", out.rb && out.event == DropEvent::Selected);
    out = drop.Update(1100, 19, false, false);
    Check("drop: RB held", out.rb);
    out = drop.Update(1060 + kPressMs, 19, false, false);
    Check("drop: RB let go", !out.rb && out.event == DropEvent::Pressed);
    out = drop.Update(1300, 19, false, false);
    Check("drop: waits for the launch", out.event == DropEvent::Nothing && drop.busy());
    out = drop.Update(1350, 19, true, false);
    Check("drop: the player's choice back after the launch",
          out.event == DropEvent::Restored && out.restore == 18 && !drop.busy());
    // Not learned: the tool never becomes the smoke bomb.
    drop.Ask(2000, 20);
    drop.Update(2010, 20, false, false);
    out = drop.Update(2000 + kSelectMostMs, 20, false, false);
    Check("drop: not taken by the game", out.event == DropEvent::NotTaken && !out.rb);
    out = drop.Update(2000 + kSelectMostMs + 1, 20, false, false);
    Check("drop: nothing thrown: the choice back at once", out.event == DropEvent::Restored &&
                                                              out.restore == 20);
    // The gadgets' throw first.
    drop.Ask(3000, 19);
    out = drop.Update(3500, 19, false, true);
    Check("drop: waits while the gadgets throw", !out.rb && out.select == -1);
    out = drop.Update(3510, 19, false, false);
    Check("drop: then RB", out.rb);
    drop.Update(3510 + kPressMs, 19, false, false);
    out = drop.Update(3510 + kPressMs + kRestoreMs, 19, false, false);
    Check("drop: the smoke bomb was his own choice: nothing to put back",
          out.event == DropEvent::Restored && out.restore == -1);
}

void TestCount() {
    Check("count: smoke cost 0 keeps it", KeepCount(true, false, false, 3, 2) == 3);
    Check("count: smoke cost 1 spends it", KeepCount(true, true, false, 3, 2) == 2);
    Check("count: outside the drop the game's", KeepCount(false, false, false, 3, 2) == 2);
    Check("count: the one the mod gave is spent", KeepCount(true, false, true, 1, 0) == 0);
    Check("count: a pickup goes in", KeepCount(true, false, false, 2, 5) == 5);
    Check("top up: none left and free", TopUp(false, 0));
    Check("top up: never with smoke cost 1", !TopUp(true, 0));
    Check("top up: not with some left", !TopUp(false, 2));
}

void TestLob() {
    const float from[3] = {0.0f, 0.0f, 150.0f};
    const float to[3] = {140.0f, 0.0f, 0.0f};
    float v[3];
    Check("lob: made", Lob(from, to, -980.0f, kLobSeconds, v));
    // Where it is after kLobSeconds under gravity.
    const float t = kLobSeconds;
    const float x = from[0] + v[0] * t, z = from[2] + v[2] * t - 0.5f * 980.0f * t * t;
    Check("lob: lands on him", Near(x, 140.0f, 0.1f) && Near(z, 0.0f, 0.1f) && Near(v[1], 0.0f));
    Check("lob: no time is no lob", !Lob(from, to, -980.0f, 0.0f, v));
    Check("lob: no gravity read is no lob", !Lob(from, to, NAN, kLobSeconds, v));
}

void TestChain() {
    const Settings s = Parse(true, "cooldown 8");  // set by the player (none by default)
    Gate gate;
    Smoke none;
    Check("chain: no smoke, the full cooldown", CooldownMs(none, 5000, s) == 8000);
    gate.Started(10000);
    gate.Finished();
    const float place[3] = {1000.0f, 2000.0f, 50.0f};
    gate.SmokeDropped(11000, place);
    Check("chain: the smoke is live", SmokeLive(gate.smoke(), 11000, s) &&
                                          SmokeLive(gate.smoke(), 20999, s));
    Check("chain: the smoke is over at 10 s", !SmokeLive(gate.smoke(), 21000, s));
    Check("chain: the short wait while it lives", CooldownMs(gate.smoke(), 11500, s) == 1500);
    Situation in = Ready(11400);
    Check("chain: 1.4 s after the start: still waiting", gate.Check(in, s) == Refuse::Cooldown);
    in.now = 11500;
    Check("chain: 1.5 s after the start, in the smoke: blink again", gate.Check(in, s) == Refuse::None);
    // Blink, decap, smoke, assassinate, repeat: a second run from the smoke.
    gate.Started(11500);
    gate.Finished();
    in.now = 12999;
    Check("chain: the second waits its chain too", gate.Check(in, s) == Refuse::Cooldown);
    in.now = 13000;
    Check("chain: and goes again", gate.Check(in, s) == Refuse::None);
    // Once the smoke is gone the full cooldown is back.
    gate.Started(20000);
    gate.Finished();
    in.now = 21500;
    Check("chain: the smoke gone, the full cooldown", gate.Check(in, s) == Refuse::Cooldown);
    in.now = 28000;
    Check("chain: after it", gate.Check(in, s) == Refuse::None);
    // A chain longer than the cooldown never makes the wait longer.
    Settings odd = s;
    odd.chainMs = 20000;
    Check("chain: never longer than the cooldown", CooldownMs(gate.smoke(), 11500, odd) == 8000);
    // Who is in the smoke (for the tanto's assassination of an aware enemy there).
    const float inside[3] = {1300.0f, 2000.0f, 0.0f};
    const float outside[3] = {1500.0f, 2000.0f, 0.0f};
    const float above[3] = {1000.0f, 2000.0f, 500.0f};
    Check("chain: 3 m from the smoke is in it", InSmoke(gate.smoke(), 12000, s, inside));
    Check("chain: 5 m is not", !InSmoke(gate.smoke(), 12000, s, outside));
    Check("chain: a roof above is not", !InSmoke(gate.smoke(), 12000, s, above));
    Check("chain: not once it is over", !InSmoke(gate.smoke(), 21000, s, inside));
    Gate noPlace;
    noPlace.SmokeDropped(1000, nullptr);
    Check("chain: no place known: nobody is in it, the short wait still holds",
          !InSmoke(noPlace.smoke(), 1500, s, inside) && CooldownMs(noPlace.smoke(), 1500, s) == 1500);
}

}  // namespace

int main() {
    TestName();
    TestSettings();
    TestHead();
    TestTrigger();
    TestSmokeWords();
    TestSmokeKill();
    TestRefusals();
    TestTarget();
    TestMovingTarget();
    TestEligible();
    TestFade();
    TestSlow();
    TestBlinkPull();
    TestRun();
    TestSmokeDrop();
    TestCount();
    TestLob();
    TestChain();
    std::printf("kage_kubi_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
