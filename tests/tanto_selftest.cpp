// Offline checks for the tanto (src/game/Tanto.h): tanto.txt, which blade a right grip takes
// (standing: the katana; crouched: the tanto), the draw, hold and put-away, its hits, and the
// assassination's trigger (the neck's reach, once an approach, never on an aware enemy).
//
//   build\bin\tanto_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>

#include "game/GameMove.h"
#include "game/Tanto.h"
#include "game/TantoImpale.h"
#include "game/SpotProbe.h"
#include "game/ScabbardDef.h"

using namespace tsv::tanto;
namespace grab = tsv::grab;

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

void TestConfig() {
    Config c = Parse(false, "");
    Check("config: no file is off", !c.on);
    c = Parse(true, "");
    Check("config: an empty file is on, with the defaults",
          c.on && c.reach == kReachDefault && c.neck == kNeckDefault &&
              c.damage == kDamageDefault && c.crouch == kCrouchDefault &&
              c.button == Button::Y && c.attach == kAttachDefault && c.assassinate && c.grip == kGripDefault &&
              c.weight == kWeightDefault && c.drop && c.spare == kSpareDefault);
    c = Parse(true, "reach 15\nneck 25, damage 0.25 crouch 30 grip -3 button rt attach 640 weight 0.5 nodrop spare 700");
    Check("config: every word", c.reach == 15.0f && c.neck == 25.0f && c.damage == 0.25f &&
                                    c.crouch == 30.0f && c.grip == -3.0f && c.weight == 0.5f && !c.drop && c.spare == 700 &&
                                    c.button == Button::RightTrigger && c.attach == 640);
    c = Parse(true, "REACH 99 neck 2 damage -1 button z");
    Check("config: out of range keeps the default",
          c.reach == kReachDefault && c.neck == kNeckDefault && c.damage == kDamageDefault &&
              c.button == Button::Y);
    c = Parse(true, "damage 0 noassassinate button x");
    Check("config: no hits, no assassinations, X",
          c.damage == 0.0f && !c.assassinate && c.button == Button::X);
    c = Parse(true, "");
    Check("joint: 637 with the katana in its scabbard", AttachJoint(c, false) == 637);
    Check("joint: 639 with the katana out (on 637)", AttachJoint(c, true) == 639);
    c = Parse(true, "attach 0");
    Check("joint: attach 0 moves its own, katana out or not",
          AttachJoint(c, true) == 0 && AttachJoint(c, false) == 0);
    Check("config: attach 0 moves its own joint", c.attach == 0);
    c = Parse(true, "attach 5000");
    Check("config: attach out of range keeps 637", c.attach == kAttachDefault);
    c = Parse(true, "");
    Check("config: the force pull on by default, 1.5 times, 40 degrees, the sheath falls past 35 cm",
          c.pull && c.pullSpeed == kPullDefault && c.aim == kAimDefault &&
              c.sheathDrop == kSheathDropDefault);
    c = Parse(true, "nopull pull 2 aim 25 sheathdrop 0");
    Check("config: nopull, pull, aim, sheathdrop", !c.pull && c.pullSpeed == 2.0f && c.aim == 25.0f &&
                                                       c.sheathDrop == 0.0f);
    c = Parse(true, "pull 9 aim 5 sheathdrop 500");
    Check("config: the pull's words out of range keep the defaults",
          c.pullSpeed == kPullDefault && c.aim == kAimDefault && c.sheathDrop == kSheathDropDefault);
    c = Parse(true, "hits reach");
    Check("config: a word with no number, and an unknown word", c.on && c.reach == kReachDefault);
}

Reach Make(float katana, float tanto, bool crouched) {
    Reach r;
    r.katana = katana;
    r.katanaLimit = 19.8f;  // nativedraw::kReach[1]
    r.katanaFree = true;
    r.tanto = tanto;
    r.tantoLimit = kReachDefault;
    r.tantoFree = true;
    r.crouched = crouched;
    return r;
}

// Bout 155: the palm's way decides (GrabChoice.h), crouching only breaks a tie.
void TestPalm() {
    Reach r = Make(10.0f, 6.0f, false);
    r.palmKnown = true;
    r.palm[2] = 1.0f;  // up
    grab::Result scores;
    Check("palm: up at the same spot, the tanto", Choose(r, &scores) == Pick::Tanto);
    r.palm[2] = -1.0f;  // down
    Check("palm: down at the same spot, the katana", Choose(r) == Pick::Katana);
    r.crouched = true;
    Check("palm: down crouched, still the katana", Choose(r) == Pick::Katana);
    r.palm[2] = 0.0f;
    r.palm[0] = 1.0f;  // sideways: no way of its own
    Check("palm: sideways crouched, the tanto (the tie)", Choose(r) == Pick::Tanto);
    r.crouched = false;
    Reach s = Make(5.0f, 11.0f, false);
    s.palmKnown = true;
    s.palm[0] = 1.0f;
    Check("palm: sideways standing, the katana (the old order)", Choose(s) == Pick::Katana);
    // Only one in reach: it, whatever the palm (no ambiguity), but never the tanto for a hand
    // on its way to the hilt (just past its reach).
    Reach t = Make(40.0f, 6.0f, false);
    t.palmKnown = true;
    t.palm[2] = -1.0f;
    Check("palm: the tanto alone, palm down, still the tanto", Choose(t) == Pick::Tanto);
    Reach k = Make(10.0f, 30.0f, true);
    k.palmKnown = true;
    k.palm[2] = 1.0f;
    Check("palm: the katana alone, palm up, still the katana", Choose(k) == Pick::Katana);
    Reach m = Make(24.0f, 6.0f, false);
    m.palmKnown = true;
    m.palm[2] = -1.0f;
    Check("palm: down, near the hilt (past its reach): nothing", Choose(m) == Pick::None);
    m.palm[2] = 1.0f;
    Check("palm: up there, the tanto", Choose(m) == Pick::Tanto);
    // A gadget at the hip.
    Reach g = Make(40.0f, 9.0f, false);
    g.palmKnown = true;
    g.palm[2] = 1.0f;
    g.gadget = 3.0f;
    g.gadgetReach = 12.0f;
    Check("gadget: much nearer, it", Choose(g) == Pick::Gadget);
    g.gadget = 11.0f;
    g.tanto = 4.0f;
    Check("gadget: the tanto nearer, palm up, the tanto", Choose(g, &scores) == Pick::Tanto);
    Check("gadget: scores told", scores.best == kTantoId && scores.second == kGadgetId);
    // No palm: the old order, as before.
    Reach o = Make(10.0f, 5.0f, false);
    Check("no palm: the katana standing", Choose(o) == Pick::Katana);
    o.crouched = true;
    Check("no palm: the tanto crouched", Choose(o) == Pick::Tanto);
    // grab_prefer.txt off: the palm's weight 0, the old order.
    Reach z = Make(10.0f, 5.0f, false);
    z.palmKnown = true;
    z.palm[2] = 1.0f;
    z.weights = grab::ParseWeights("off");
    Check("off: the old order", Choose(z) == Pick::Katana);
}

void TestReverse() {
    float m[16];
    ReverseInGrip(-4.7f, 0.0f, m);
    // Its handle's middle where the fingers hold, its tip down the other way.
    const float handleZ = -4.7f * m[10] + m[14];
    const float tipZ = 36.0f * m[10] + m[14];
    Check("reverse: the handle in the fingers", std::fabs(handleZ - kGripMiddle) < 1e-4f);
    Check("reverse: the blade out of the little finger's side", tipZ < kGripMiddle - 30.0f);
    Check("reverse: the edge's side kept", m[5] == 1.0f && m[0] == -1.0f);
    ReverseInGrip(-4.7f, -2.0f, m);
    Check("reverse: a grip below 0 moves the hand toward the pommel",
          std::fabs((-4.7f - 2.0f) * m[10] + m[14] - kGripMiddle) < 1e-4f);
    // Bout 156: "a little closer up against the guard": 2.5 cm by default.
    ReverseInGrip(-4.7f, kGripDefault, m);
    const float hand = -4.7f + kGripDefault;
    Check("grip: by default the hand is 2.5 cm nearer the guard",
          std::fabs(hand * m[10] + m[14] - kGripMiddle) < 1e-4f &&
              std::fabs(HandOn(-4.7f, kGripDefault) - (-2.2f)) < 1e-4f);
    // The guard (its 0) is then nearer the fingers' middle: 2.2 cm, from 4.7.
    const float guardAt = kGuardZ * m[10] + m[14];
    Check("grip: the guard 2.2 cm from the fingers' middle", std::fabs(guardAt - kGripMiddle + 2.2f) < 1e-4f);
    Check("grip: never past the guard", HandOn(-4.7f, 20.0f) == kGuardZ);
    Check("grip: never off the handle's end", HandOn(-4.7f, -20.0f) >= -9.4f + 0.99f);
    Check("grip: NAN is the default", HandOn(-4.7f, NAN) == HandOn(-4.7f, kGripDefault));
}

void TestPriority() {
    // Standing: never the tanto while the katana is in reach, however near the tanto is.
    for (float k = 0.0f; k <= 19.8f; k += 0.9f) {
        for (float t = 0.0f; t <= 12.0f; t += 1.0f) {
            if (Choose(Make(k, t, false)) != Pick::Katana) {
                Check("standing: the katana in reach always wins", false);
                return;
            }
        }
    }
    Check("standing: the katana in reach always wins", true);
    // Standing, just out of the katana's reach: still not the tanto (the hand passes it).
    Check("standing: near the katana's reach, nothing", Choose(Make(25.0f, 3.0f, false)) == Pick::None);
    Check("standing: at the margin, nothing", Choose(Make(29.7f, 3.0f, false)) == Pick::None);
    Check("standing: clearly away from the katana, the tanto",
          Choose(Make(35.0f, 3.0f, false)) == Pick::Tanto);
    Check("standing: tanto out of reach: the katana", Choose(Make(10.0f, 20.0f, false)) == Pick::Katana);
    Check("standing: nothing in reach", Choose(Make(40.0f, 20.0f, false)) == Pick::None);
    // Crouched: the tanto wins when both are in reach.
    Check("crouched: both in reach, the tanto", Choose(Make(5.0f, 11.0f, true)) == Pick::Tanto);
    Check("crouched: the katana alone, the katana", Choose(Make(5.0f, 13.0f, true)) == Pick::Katana);
    Check("crouched: the tanto alone", Choose(Make(30.0f, 4.0f, true)) == Pick::Tanto);
    // A katana that is not on his body (dropped, in the hand): the tanto standing too.
    Reach r = Make(-1.0f, 5.0f, false);
    r.katanaFree = false;
    Check("standing: the katana dropped, the tanto", Choose(r) == Pick::Tanto);
    r = Make(5.0f, 5.0f, false);
    r.katanaFree = false;
    Check("standing: the katana not free, the tanto", Choose(r) == Pick::Tanto);
    // The tanto not free (the hand holds something): never the tanto.
    r = Make(30.0f, 2.0f, true);
    r.tantoFree = false;
    Check("crouched: the tanto not free, nothing", Choose(r) == Pick::None);
    Check("crouched: unknown distance, nothing", Choose(Make(-1.0f, -1.0f, true)) == Pick::None);
    // Crouching: the legs' drop.
    Check("crouch: 25 of 20", Crouched(25.0f, 20.0f, false));
    Check("crouch: 10 of 20", !Crouched(10.0f, 20.0f, false));
    Check("crouch: never riding", !Crouched(40.0f, 20.0f, true));
    Check("crouch: NAN is not", !Crouched(NAN, 20.0f, false));
    Check("handle: from its box", HandleMiddle(-12.0f) == -6.0f && HandleMiddle(NAN) == kHandleEnd * 0.5f);
    Check("tip: from its box", TipOf(30.0f) == 30.0f && TipOf(100.0f) == kTipEnd);
}

Draw::Input Step(bool grip, bool take, float handZ) {
    Draw::Input in;
    in.dt = 1.0f / 72.0f;
    in.known = true;
    in.grip = grip;
    in.take = take;
    in.handValid = true;
    in.hand[2] = handZ;
    in.length = 26.0f;
    return in;
}

void TestDraw() {
    Draw d;
    Draw::Output out = d.Update(Step(true, false, 0.0f));
    Check("draw: a grip without the pick takes nothing", out.state == State::Stored && !out.hold);
    out = d.Update(Step(true, true, 0.0f));
    Check("draw: taken", out.state == State::Sliding && out.event == Event::Took && out.hold);
    out = d.Update(Step(true, false, -8.0f));
    Check("draw: slides with the pull", out.state == State::Sliding && out.travel == 8.0f);
    out = d.Update(Step(true, false, -16.0f));
    Check("draw: free after 60%", out.state == State::Held && out.event == Event::Freed);
    for (int i = 0; i < 20; ++i) {
        out = d.Update(Step(true, false, -30.0f));
    }
    Check("draw: turned into the hand", out.state == State::Held && out.turn == 1.0f && out.hold);
    // Back to the mouth, in line: it goes in.
    Draw::Input in = Step(true, false, -30.0f);
    in.bladeKnown = true;
    in.tip[0] = 1.0f;
    in.tip[2] = 0.5f;
    in.along[2] = 0.95f;
    out = d.Update(in);
    Check("sheathe: at the mouth in line, it goes in", out.state == State::Inserting &&
                                                           out.event == Event::Inserting &&
                                                           out.nearMouth);
    in = Step(true, false, -30.0f + 20.0f);
    out = d.Update(in);
    // With the hand and the magnet (2026-12-10: DrawSheathe.h pullIn, one image of it).
    Check("sheathe: slides in with the hand", out.state == State::Inserting &&
                                                  std::fabs(out.travel - (6.0f - kSheathe.pullIn / 72.0f)) < 1e-3f);
    in = Step(false, false, -10.0f);
    out = d.Update(in);
    Check("sheathe: let go deep: put away", out.state == State::Returning && out.event == Event::Sheathed);
    for (int i = 0; i < 40; ++i) {
        out = d.Update(Step(false, false, 0.0f));
    }
    Check("sheathe: home", out.state == State::Stored);

    // Not in line at the mouth: no going in.
    Draw e;
    e.Update(Step(true, true, 0.0f));
    e.Update(Step(true, false, -20.0f));
    for (int i = 0; i < 20; ++i) {
        e.Update(Step(true, false, -30.0f));
    }
    in = Step(true, false, -30.0f);
    in.bladeKnown = true;
    in.tip[2] = 0.0f;
    in.along[0] = 1.0f;  // across the mouth
    out = e.Update(in);
    Check("sheathe: across the mouth, it stays in the hand, lit", out.state == State::Held && out.nearMouth);
    // With `nodrop`, let go away from the sheath: it goes back by itself.
    in = Step(false, false, -30.0f);
    in.drop = false;
    out = e.Update(in);
    Check("nodrop: back to its sheath", out.state == State::Returning && out.event == Event::PutBack);
    // Never stuck: its tip held at the mouth at any angle for a second, it is put away.
    {
        Draw x;
        x.Update(Step(true, true, 0.0f));
        x.Update(Step(true, false, -20.0f));
        for (int i = 0; i < 20; ++i) {
            x.Update(Step(true, false, -30.0f));
        }
        Draw::Input at = Step(true, false, -30.0f);
        at.bladeKnown = true;
        at.tip[0] = 6.0f;
        at.tip[2] = -5.0f;
        at.along[0] = -1.0f;  // pointing away from the sheath's line
        bool early = false;
        for (int i = 0; i < 70; ++i) {
            early = early || x.Update(at).state != State::Held;
        }
        Draw::Output esc{};
        for (int i = 0; i < 4 && esc.event == Event::None; ++i) {
            esc = x.Update(at);
        }
        Check("escape: not before a second", !early);
        Check("escape: put away whatever its angle",
              esc.state == State::Returning && esc.event == Event::Sheathed && esc.escaped);
    }
    for (int i = 0; i < 80; ++i) {
        out = e.Update(Step(false, false, 0.0f));
    }
    Check("nodrop: home", out.state == State::Stored);

    // A grip let go while it slides: back in.
    Draw f;
    f.Update(Step(true, true, 0.0f));
    f.Update(Step(true, false, -5.0f));
    out = f.Update(Step(false, false, -5.0f));
    Check("slide: let go, back in", out.state == State::Returning && !out.hold);
    // The game's move takes it at once.
    Draw g;
    g.Update(Step(true, true, 0.0f));
    g.Update(Step(true, false, -20.0f));
    in = Step(true, false, -20.0f);
    in.gameMove = true;
    out = g.Update(in);
    Check("game move: the game's at once", out.state == State::Stored && out.event == Event::ByGame);
    // Unknown: nothing held.
    Draw h;
    h.Update(Step(true, true, 0.0f));
    in = Step(true, false, -3.0f);
    in.known = false;
    out = h.Update(in);
    Check("unknown: back to stored", out.state == State::Stored && !out.hold);
}

// Let go away from its sheath, it falls where it is, as the katana does (the owner after bout
// 156), and a right grip near it takes it again.
Draw Drawn() {
    Draw d;
    d.Update(Step(true, true, 0.0f));
    d.Update(Step(true, false, -20.0f));
    for (int i = 0; i < 20; ++i) {
        d.Update(Step(true, false, -30.0f));
    }
    return d;
}

void TestDrop() {
    Draw d = Drawn();
    Draw::Output out = d.Update(Step(false, false, -30.0f));
    Check("drop: let go in the hand, it falls", out.state == State::Dropped &&
                                                    out.event == Event::Dropped && !out.hold);
    out = d.Update(Step(false, false, -30.0f));
    Check("drop: it lies there", out.state == State::Dropped && out.event == Event::None);
    Check("drop: the hand is not kept on it", AnchorWeight(State::Dropped, 0.0f, 1.0f, 0.12f) == 0.0f);
    // A game move (a finisher with the katana, say) leaves it where it lies.
    Draw::Input in = Step(false, false, -30.0f);
    in.gameMove = true;
    out = d.Update(in);
    Check("drop: a game move leaves it there", out.state == State::Dropped);
    // A grip near it: back in the hand, from the ground, over its pull.
    in = Step(true, false, -30.0f);
    in.pickUp = true;
    in.pickTime = 0.5f;
    out = d.Update(in);
    Check("pick up: in the hand again", out.state == State::Held && out.event == Event::PickedUp &&
                                            out.hold && out.fromGround && out.turn == 0.0f);
    for (int i = 0; i < 18; ++i) {
        out = d.Update(Step(true, false, -30.0f));
    }
    Check("pick up: over its pull (0.5 s), not the draw's 0.16", out.turn < 1.0f && out.fromGround);
    for (int i = 0; i < 30; ++i) {
        out = d.Update(Step(true, false, -30.0f));
    }
    Check("pick up: in the hand", out.turn == 1.0f && !out.fromGround);
    {
        // The snap: taken within reach (or caught), in the hand within 80 ms, not the 0.16 s
        // turn it once had at the least.
        Draw s = Drawn();
        Draw::Output o = s.Update(Step(false, false, -30.0f));
        Check("snap: dropped first", o.state == State::Dropped);
        Draw::Input snap = Step(true, false, -30.0f);
        snap.pickUp = true;
        snap.pickTime = PullSeconds(20.0f, 290.0f, 1.5f);
        o = s.Update(snap);
        int images = 0;
        while (o.turn < 1.0f && images < 100) {
            o = s.Update(Step(true, false, -30.0f));
            ++images;
        }
        Check("snap: picked up from 20 cm, in the hand within 80 ms",
              o.turn == 1.0f && images * (1.0f / 72.0f) <= 0.08f + 1.0f / 72.0f);
    }
    // A grip that is not near it does nothing.
    d.Update(Step(false, false, -30.0f));
    out = d.Update(Step(true, false, -30.0f));
    Check("drop: a grip away from it takes nothing", out.state == State::Dropped);
    // Given back (a death that reloads, fast travel): in its sheath.
    in = Step(false, false, 0.0f);
    in.giveBack = true;
    out = d.Update(in);
    Check("drop: given back, home", out.state == State::Stored && out.event == Event::Home);
    // Riding: home too.
    Draw r = Drawn();
    r.Update(Step(false, false, -30.0f));
    in = Step(false, false, 0.0f);
    in.away = true;
    out = r.Update(in);
    Check("drop: riding, home", out.state == State::Stored);
    // Jin dies with it in the hand: it falls.
    Draw k = Drawn();
    in = Step(true, false, -30.0f);
    in.dead = true;
    out = k.Update(in);
    Check("death: it falls from his hand", out.state == State::Dropped && out.event == Event::Dropped);
    // Dying while it slides out: back in its sheath.
    Draw m;
    m.Update(Step(true, true, 0.0f));
    in = Step(true, false, -5.0f);
    in.dead = true;
    out = m.Update(in);
    Check("death: sliding, back in", out.state == State::Returning || out.state == State::Stored);
    // Let go while it still turns into the hand: back to its sheath, never a drop.
    Draw n;
    n.Update(Step(true, true, 0.0f));
    n.Update(Step(true, false, -20.0f));
    out = n.Update(Step(false, false, -20.0f));
    Check("drop: not before it is in the hand", out.state == State::Returning);
}

void TestAnchor() {
    float w = 0.0f;
    for (int i = 0; i < 3; ++i) {
        w = AnchorWeight(State::Sliding, 0.0f, w, 0.05f);
    }
    Check("anchor: on the handle while it slides", w == 1.0f);
    Check("anchor: eased in (0.06 s, 2026-12-10)", AnchorWeight(State::Sliding, 0.0f, 0.0f, 0.03f) == 0.5f);
    Check("anchor: kept while it turns, then gone", AnchorWeight(State::Held, 0.25f, 1.0f, 0.01f) == 0.75f &&
                                                       AnchorWeight(State::Held, 1.0f, 0.75f, 0.01f) == 0.0f);
    Check("anchor: not taken back as it turns", AnchorWeight(State::Held, 0.0f, 0.2f, 0.01f) == 0.2f);
    Check("anchor: on the way in", AnchorWeight(State::Inserting, 1.0f, 0.0f, 0.12f) == 1.0f);
    Check("anchor: let go", AnchorWeight(State::Returning, 0.0f, 1.0f, 0.12f) == 0.0f &&
                                AnchorWeight(State::Stored, 0.0f, 0.0f, 1.0f) == 0.0f);
    Check("anchor: a bad dt changes nothing", AnchorWeight(State::Sliding, 0.0f, 0.3f, NAN) == 0.3f);
}

void TestHits() {
    Check("hits: half of the katana's", HitAmount(25.0f, 0.5f) == 12.5f);
    Check("hits: 0 is none", HitAmount(25.0f, 0.0f) == 0.0f);
    Check("hits: at most double", HitAmount(10.0f, 5.0f) == 20.0f);
    Check("hits: NAN is none", HitAmount(NAN, 0.5f) == 0.0f);
    Check("hits: a stab does tanto.txt's stab (1.0), a cut its damage (0.5)",
          HitAmount(18.0f, 0.5f, 1.0f, true) == 18.0f && HitAmount(18.0f, 0.5f, 1.0f, false) == 9.0f);
    Check("hits: stab 0 is no stab", HitAmount(18.0f, 0.5f, 0.0f, true) == 0.0f);
    Check("stab: the default", Parse(true, "").stab == kStabDefault && kStabDefault == 1.0f);
    Check("stab: read", Parse(true, "stab 0.75").stab == 0.75f && Parse(true, "damage 0.3 stab 1.5").damage == 0.3f &&
                            Parse(true, "damage 0.3 stab 1.5").stab == 1.5f);
    Check("stab: out of range keeps the default", Parse(true, "stab 3").stab == kStabDefault &&
                                                    Parse(true, "stab -1").stab == kStabDefault);
    Check("stab: not the backstab's words", Parse(true, "backstab cut 600").stab == kStabDefault);
    Check("hits: no finishers with the tanto", !AllowsGameMove(true) && AllowsGameMove(false));
}

void TestAssassination() {
    AssassinGate gate;
    Foe foe;
    foe.id = 7;
    foe.alive = true;
    foe.aware = false;
    foe.neck = 40.0f;
    const char* why = "";
    Check("neck: too far", gate.Update(1000, true, &foe, 1, 20.0f, &why) == 0);
    foe.neck = 19.0f;
    Check("neck: within reach, but not armed (standing)", gate.Update(1010, false, &foe, 1, 20.0f) == 0);
    Check("neck: within reach, armed: once", gate.Update(1020, true, &foe, 1, 20.0f) == 7);
    // The latch: held there, nothing more; moved a little away (still near), nothing.
    bool again = false;
    for (uint64_t t = 1030; t < 6000; t += 14) {
        foe.neck = t % 2 ? 19.0f : 30.0f;  // within neck + kRearmExtra
        again = again || gate.Update(t, true, &foe, 1, 20.0f) != 0;
    }
    Check("latch: once an approach, however long it stays", !again && gate.latched());
    // Away (past the extra) for less than kRearmMs, then back: still latched.
    foe.neck = 60.0f;
    gate.Update(6000, true, &foe, 1, 20.0f);
    gate.Update(6300, true, &foe, 1, 20.0f);
    foe.neck = 10.0f;
    Check("latch: a short step back is the same approach", gate.Update(6350, true, &foe, 1, 20.0f) == 0);
    // Away long enough: a new approach fires again.
    foe.neck = 60.0f;
    gate.Update(6400, true, &foe, 1, 20.0f);
    gate.Update(7000, true, &foe, 1, 20.0f);
    Check("latch: away for long, re-armed", !gate.latched());
    foe.neck = 10.0f;
    Check("latch: the next approach fires", gate.Update(7010, true, &foe, 1, 20.0f) == 7);

    // Never on an aware enemy, however long and near.
    AssassinGate aware;
    Foe seen = foe;
    seen.aware = true;
    bool fired = false;
    for (uint64_t t = 0; t < 10000; t += 14) {
        seen.neck = static_cast<float>(t % 30);
        fired = fired || aware.Update(t, true, &seen, 1, 20.0f, &why) != 0;
    }
    Check("aware: never", !fired);
    seen.neck = 5.0f;
    aware.Update(20000, true, &seen, 1, 20.0f, &why);
    Check("aware: says so", std::string(why) == "he is aware");
    // Dead: never. Two near: the unaware one, and the nearest.
    Foe two[3];
    two[0] = {1, 5.0f, true, true};     // aware, nearer
    two[1] = {2, 15.0f, false, true};   // unaware
    two[2] = {3, 8.0f, false, false};   // dead
    AssassinGate pick;
    Check("several: the unaware living one", pick.Update(100, true, two, 3, 20.0f) == 2);
    Foe both[2] = {{4, 18.0f, false, true}, {5, 9.0f, false, true}};
    AssassinGate nearest;
    Check("several: the nearest neck", nearest.Update(100, true, both, 2, 20.0f) == 5);
    // From behind (Sneak.h BehindExtra): his own extra reach counts; others keep `neck`.
    AssassinGate behind;
    Foe back{12, 27.0f, false, true};
    Check("behind: 27 cm is out of reach with no extra", behind.Update(100, true, &back, 1, 20.0f) == 0);
    AssassinGate behind2;
    back.extra = 10.0f;
    Check("behind: 27 cm is within 20 + 10 from behind", behind2.Update(100, true, &back, 1, 20.0f) == 12);
    AssassinGate behind3;
    back.extra = std::nanf("");
    Check("behind: a bad extra is none", behind3.Update(100, true, &back, 1, 20.0f) == 0);
    Foe dead{9, 2.0f, false, false};
    AssassinGate none;
    Check("dead: never", none.Update(100, true, &dead, 1, 20.0f) == 0);
    // Cooldown: even a new approach soon after waits.
    AssassinGate cool;
    Foe f{11, 10.0f, false, true};
    Check("cooldown: the first", cool.Update(1000, true, &f, 1, 20.0f) == 11);
    f.neck = 80.0f;
    cool.Update(1010, true, &f, 1, 20.0f);
    cool.Update(1700, true, &f, 1, 20.0f);  // re-armed by distance
    f.neck = 10.0f;
    Check("cooldown: too soon after the last", cool.Update(1800, true, &f, 1, 20.0f, &why) == 0 &&
                                                   std::string(why) == "too soon");
    Check("cooldown: then it may", cool.Update(3600, true, &f, 1, 20.0f) == 11);
}

}  // namespace

// Bouts 163 and 164: the tanto's joint is chosen as it leaves its sheath and kept while it is
// out; it never shares 637 with the katana; the hands are exclusive.
void TestJointChoice() {
    const Config c = Parse(true, "");
    // The katana's thing is on 637 whenever the game has it drawn, Sheathed included.
    Check("katana joint: drawn in the game (Sheathed) is on 637", KatanaOnItsJoint(1, false));
    Check("katana joint: out of its scabbard is on 637", KatanaOnItsJoint(-1, true));
    Check("katana joint: put away in the game is not", !KatanaOnItsJoint(0, false));
    Check("katana joint: not read and in its scabbard is not", !KatanaOnItsJoint(-1, false));

    // Bout 164: taken with the katana drawn in the game but shown in its scabbard: 639.
    AttachLatch latch;
    Check("latch: in its sheath it has none", latch.Update(c, State::Stored, true) == 639 &&
                                                  latch.joint() == kNoJoint);
    Check("latch: taken with the katana Sheathed (on 637): the spare",
          latch.Update(c, State::Sliding, KatanaOnItsJoint(1, false)) == 639);
    Check("latch: kept in the hand when the katana is put away in the game",
          latch.Update(c, State::Held, false) == 639);
    // Bout 163: taken with the katana out, dropped, the katana sheathed: it stays on 639.
    latch = AttachLatch{};
    latch.Update(c, State::Stored, false);
    Check("latch: taken with the katana in (game too): 637",
          latch.Update(c, State::Sliding, false) == 637);
    Check("latch: kept while held though the katana comes out",
          latch.Update(c, State::Held, true) == 637);
    Check("latch: kept while dropped", latch.Update(c, State::Dropped, true) == 637);
    Check("latch: kept while going in", latch.Update(c, State::Inserting, false) == 637);
    Check("latch: kept while going back", latch.Update(c, State::Returning, false) == 637);
    Check("latch: chosen again only once home",
          latch.Update(c, State::Stored, true) == 639 && latch.joint() == kNoJoint &&
              latch.Update(c, State::Sliding, true) == 639 &&
              latch.Update(c, State::Dropped, false) == 639);
    // Another `attach` than the katana's: no spare needed. 0: its own joint.
    latch = AttachLatch{};
    Check("latch: attach 640 stays 640 with the katana out",
          latch.Update(Parse(true, "attach 640"), State::Sliding, true) == 640);
    latch = AttachLatch{};
    Check("latch: attach 0 is its own joint",
          latch.Update(Parse(true, "attach 0"), State::Sliding, true) == 0);

    // Never both on 637 while both are out: the tanto goes home instead of switching.
    Check("shared: dropped on 637 and the katana drawn", SharesWithKatana(State::Dropped, 637, true));
    Check("shared: not on 639", !SharesWithKatana(State::Held, 639, true));
    Check("shared: not with the katana away", !SharesWithKatana(State::Held, 637, false));
    Check("shared: not in its sheath", !SharesWithKatana(State::Stored, 637, true));
    Draw d;
    Draw::Input in;
    in.known = true;
    in.dt = 0.016f;
    in.take = in.grip = in.handValid = true;  // take it, pull it free, let go: it falls
    in.hand[2] = 0.0f;
    d.Update(in);
    in.take = false;
    in.hand[2] = -30.0f;
    for (int i = 0; i < 30; ++i) {
        d.Update(in);
    }
    in.grip = false;
    d.Update(in);
    Check("shared: the drop for the check", d.state() == State::Dropped);
    in.giveBack = in.away = SharesWithKatana(d.state(), 637, true);
    const Draw::Output home = d.Update(in);
    Check("shared: a dropped tanto on 637 goes home",
          home.event == Event::Home && d.state() == State::Stored);

    // The hands are exclusive.
    Check("hands: the tanto with the katana in its scabbard", TantoMayBeTaken(false, false));
    Check("hands: no tanto with the katana drawn", !TantoMayBeTaken(true, false));
    Check("hands: no tanto with the right hand on the hilt", !TantoMayBeTaken(false, true));
    Check("hands: the katana with the tanto in its sheath", KatanaMayBeTaken(State::Stored));
    Check("hands: the katana with the tanto lying where it fell", KatanaMayBeTaken(State::Dropped));
    Check("hands: no katana with the tanto in the hand",
          !KatanaMayBeTaken(State::Held) && !KatanaMayBeTaken(State::Sliding) &&
              !KatanaMayBeTaken(State::Inserting) && !KatanaMayBeTaken(State::Returning));
}

// The owner, bout 219 (2026-12-06): "assassinations can only happen with the Tanto in your
// hand." The game's stealth kills (bouts 213 to 219) are refused unless the tanto is in the
// hand, the mod presses for one itself, or no VR pose feeds the hands; nothing else is touched.
void TestGameAssassinationGate() {
    const uint64_t kill = 0x0F2E52D49C0F3A98ull;   // bouts 213 to 219, X at unaware enemies
    const uint64_t kill2 = 0x0F2E52D4830016D5ull;  // bout 214
    Check("gate: the two stealth kills are assassinations",
          IsGameAssassination(kill) && IsGameAssassination(kill2));
    Check("gate: the light combo, the dive, the end-suffering are not",
          !IsGameAssassination(0x74BF08798839B183ull) &&
              !IsGameAssassination(0xC35806AF2D079700ull) &&
              !IsGameAssassination(kEndSufferingAbility) && !IsGameAssassination(0));
    Check("gate: the katana in the hand (Mushin's X): refused",
          JudgeGameAssassination(kill, false, false, true) == AssassinVerdict::Refused);
    Check("gate: an empty hand: refused",
          JudgeGameAssassination(kill2, false, false, true) == AssassinVerdict::Refused);
    Check("gate: the tanto in the hand: the game's assassination",
          JudgeGameAssassination(kill, true, false, true) == AssassinVerdict::TantoInHand);
    Check("gate: the mod's own press (neck touch, Kage-Kubi): allowed",
          JudgeGameAssassination(kill, false, true, true) == AssassinVerdict::ModsOwn);
    Check("gate: no VR pose (flat play): the game's rules",
          JudgeGameAssassination(kill, false, false, false) == AssassinVerdict::NoHands);
    Check("gate: anything else is never refused",
          JudgeGameAssassination(0x74BF08798839B183ull, false, false, true) ==
                  AssassinVerdict::NotOne &&
              JudgeGameAssassination(kEndSufferingAbility, false, false, true) ==
                  AssassinVerdict::NotOne);
    Check("gate: every verdict has a text",
          std::string(AssassinVerdictText(AssassinVerdict::Refused)) == "refused" &&
              std::string(AssassinVerdictText(AssassinVerdict::TantoInHand)).find("tanto") !=
                  std::string::npos);
    Check("gate: the hidden tanto's thing is type 5, not the tanto at his waist (6)",
          kAssassinationThing == 5 && kAssassinationThing != kType);
}

// The owner, 2026-12-06: "Tanto needs force pull". Bout 163 took the 2 m pull out: "a re-grip
// after sheathing force-pulled the dropped tanto from 1.3 m".
LooseThing Thing(float distance, float aimDeg, bool needsAim) {
    LooseThing t;
    t.available = true;
    t.distance = distance;
    t.aim = aimDeg < 0.0f ? -2.0f : std::cos(aimDeg * 3.14159265f / 180.0f);
    t.needsAim = needsAim;
    return t;
}

void TestForcePull() {
    PullRules r;
    r.aimCos = AimCos(kAimDefault);
    LooseThing t[kLooseKinds];
    Check("pull: nothing loose, nothing", ChoosePull(t, r) == Loose::None);
    t[static_cast<int>(Loose::Tanto)] = Thing(130.0f, 10.0f, true);
    Check("pull: the tanto 1.3 m away, pointed at: pulled", ChoosePull(t, r) == Loose::Tanto);
    t[static_cast<int>(Loose::Tanto)] = Thing(130.0f, 60.0f, true);
    const char* why = "";
    Check("pull: not pointed at (60 deg): not pulled (bout 163)",
          ChoosePull(t, r) == Loose::None && !Pullable(t[2], r, &why) &&
              std::string(why).find("point") != std::string::npos);
    t[static_cast<int>(Loose::Tanto)] = Thing(130.0f, -1.0f, true);
    Check("pull: the hand's way not known: not pulled", ChoosePull(t, r) == Loose::None);
    t[static_cast<int>(Loose::Tanto)] = Thing(40.0f, 120.0f, true);
    Check("pull: within 45 cm any grip takes it, as before", ChoosePull(t, r) == Loose::Tanto);
    t[static_cast<int>(Loose::Tanto)] = Thing(130.0f, 30.0f, true);
    r.bodyDistance = 6.0f;
    Check("pull: the hand on the belt, not clearly pointing (a re-grip): never a pull (bout 163)",
          ChoosePull(t, r) == Loose::None);
    t[static_cast<int>(Loose::Tanto)] = Thing(130.0f, 10.0f, true);
    Check("pull: the hand on the belt, pointing clearly at it: pulled", ChoosePull(t, r) == Loose::Tanto);
    // Bout 229: stuck at his feet, the hand by the hip 20 cm from the hilt, pointed at: pulled.
    t[static_cast<int>(Loose::Tanto)] = Thing(110.0f, 30.0f, true);
    r.bodyDistance = 20.0f;
    Check("pull: bout 229: the hand by the hip, pointing at the tanto at his feet: pulled",
          ChoosePull(t, r) == Loose::Tanto);
    r.bodyDistance = -1.0f;
    t[static_cast<int>(Loose::Tanto)] = Thing(130.0f, 10.0f, true);
    r.realistic = true;
    Check("pull: realistic_grab.txt: within 45 cm only", ChoosePull(t, r) == Loose::None);
    r.realistic = false;
    r.pull = false;
    Check("pull: nopull: within 45 cm only", ChoosePull(t, r) == Loose::None);
    r.pull = true;
    t[static_cast<int>(Loose::Tanto)] = Thing(260.0f, 0.0f, true);
    Check("pull: further than 2.5 m: not", ChoosePull(t, r) == Loose::None);
    // The katana's own pull: no aim needed, as before.
    LooseThing k[kLooseKinds];
    k[static_cast<int>(Loose::Katana)] = Thing(150.0f, 90.0f, false);
    Check("pull: the katana alone, not pointed at: pulled as before", ChoosePull(k, r) == Loose::Katana);
    r.bodyDistance = 5.0f;
    Check("pull: the katana alone, the hand at his body: as before", ChoosePull(k, r) == Loose::Katana);
    r.bodyDistance = -1.0f;
    // Both loose: the one the hand points at.
    k[static_cast<int>(Loose::Tanto)] = Thing(120.0f, 8.0f, true);
    k[static_cast<int>(Loose::Katana)] = Thing(150.0f, 50.0f, false);
    Check("pull: both loose, pointed at the tanto: the tanto", ChoosePull(k, r) == Loose::Tanto);
    k[static_cast<int>(Loose::Katana)] = Thing(150.0f, 5.0f, false);
    k[static_cast<int>(Loose::Tanto)] = Thing(120.0f, 30.0f, true);
    Check("pull: both loose, pointed at the katana: the katana", ChoosePull(k, r) == Loose::Katana);
    k[static_cast<int>(Loose::Katana)] = Thing(150.0f, 20.0f, false);
    k[static_cast<int>(Loose::Tanto)] = Thing(120.0f, 20.3f, true);
    Check("pull: a tie: the katana's", ChoosePull(k, r) == Loose::Katana);
    k[static_cast<int>(Loose::Katana)] = Thing(150.0f, -1.0f, false);
    k[static_cast<int>(Loose::Tanto)] = Thing(120.0f, 10.0f, true);
    Check("pull: the katana's aim unknown, the tanto pointed at: the tanto",
          ChoosePull(k, r) == Loose::Tanto);
    k[static_cast<int>(Loose::Katana)] = Thing(30.0f, 90.0f, false);
    Check("pull: the katana at hand beats a pull of the tanto", ChoosePull(k, r) == Loose::Katana);
    // The tanto and its sheath: the one pointed at; a tie, the nearer.
    LooseThing b[kLooseKinds];
    b[static_cast<int>(Loose::Tanto)] = Thing(150.0f, 25.0f, true);
    b[static_cast<int>(Loose::Sheath)] = Thing(100.0f, 10.0f, true);
    Check("pull: the sheath pointed at more nearly", ChoosePull(b, r) == Loose::Sheath);
    b[static_cast<int>(Loose::Sheath)] = Thing(100.0f, 25.0f, true);
    Check("pull: a tie between the tanto's two: the nearer", ChoosePull(b, r) == Loose::Sheath);
    b[static_cast<int>(Loose::Sheath)].available = false;
    Check("pull: the sheath not there: the tanto", ChoosePull(b, r) == Loose::Tanto);
    // Lighter than the katana: faster, by the katana's time law.
    const float katana = 170.0f / 290.0f;
    Check("pull: 1.5 times the katana's speed",
          std::fabs(PullSeconds(170.0f, 290.0f, 1.5f) - katana / 1.5f) < 1e-4f);
    Check("pull: as long from 46 cm as from 68 cm, from far as from 170",
          PullSeconds(46.0f, 290.0f, 1.5f) == PullSeconds(68.0f, 290.0f, 1.5f) &&
              PullSeconds(199.0f, 290.0f, 1.5f) == PullSeconds(170.0f, 290.0f, 1.5f));
    // The snap (2026-12-07: "a little quicker when you hit the grab button"): within 45 cm it
    // comes in 50 to 80 ms, whatever the pull's speed.
    Check("snap: at the hand 50 ms", std::fabs(PullSeconds(0.0f, 290.0f, 1.5f) - 0.05f) < 1e-5f);
    Check("snap: at 45 cm 80 ms", std::fabs(PullSeconds(45.0f, 290.0f, 1.5f) - 0.08f) < 1e-5f);
    Check("snap: at 20 cm under 70 ms, faster than the old 0.16 s",
          PullSeconds(20.0f, 290.0f, 1.5f) < 0.07f && PullSeconds(20.0f, 20.0f, 0.1f) < 0.07f);
    Check("pull: a bad speed is the katana's default", PullSeconds(100.0f, NAN, 1.0f) == 100.0f / 290.0f);
}

// tanto_impale.txt (TantoImpale.h): a tanto perfect parry -> the dive.
void TestImpale() {
    namespace ti = tsv::tantoimpale;
    namespace gm = tsv::gamemove;
    ti::Config c = ti::Parse(false, "on");
    Check("impale: no file is off", c.mode == ti::Mode::Off);
    c = ti::Parse(true, "");
    Check("impale: an empty file is on, with the defaults",
          c.mode == ti::Mode::On && c.speed == 500.0f && c.reach == 500.0f && c.cone == 45.0f &&
              c.grace == 300.0f && !c.thrustOnly && c.key == 0);
    Check("impale: probe and off", ti::Parse(true, "probe").mode == ti::Mode::Probe &&
                                       ti::Parse(true, "off").mode == ti::Mode::Off &&
                                       ti::Parse(true, "probe\non").mode == ti::Mode::On);
    c = ti::Parse(true, "speed 650, reach 420 cone 60 grace 500 thrust_only key 0xC35806AF2D079700");
    Check("impale: every word", c.speed == 650.0f && c.reach == 420.0f && c.cone == 60.0f &&
                                    c.grace == 500.0f && c.thrustOnly &&
                                    c.key == 0xC35806AF2D079700ull);
    c = ti::Parse(true, "speed 1 reach 9000 cone 1 grace 99999 key zz");
    Check("impale: clamped, a bad key ignored", c.speed == 100.0f && c.reach == 1000.0f &&
                                                    c.cone == 10.0f && c.grace == 1500.0f &&
                                                    c.key == 0);

    // The window: a parry's opens it, a dodge's never; grace after; one ask spends it.
    ti::Window w;
    Check("window: a dodge's does not open it",
          w.Update(1000, true, true) == ti::Window::Event::None && !w.Live(1000, 300.0f));
    Check("window: a parry's opens it", w.Update(2000, true, false) == ti::Window::Event::Opened &&
                                            w.Live(2000, 300.0f) && w.count() == 1);
    Check("window: no event while it stays open", w.Update(2100, true, false) ==
                                                      ti::Window::Event::None);
    Check("window: closes with the slow motion", w.Update(3400, false, false) ==
                                                     ti::Window::Event::Closed && !w.open());
    Check("window: the grace", w.Live(3700, 300.0f) && !w.Live(3701, 300.0f) &&
                                   !w.Live(3401, 0.0f));
    w.Update(5000, true, false);
    w.Use();
    Check("window: one ask spends it", !w.Live(5001, 300.0f) && w.used() && w.count() == 2);
    w.Update(6000, false, false);
    Check("window: spent stays spent in the grace", !w.Live(6100, 300.0f));
    Check("window: a new parry opens it fresh", w.Update(7000, true, false) ==
                                                    ti::Window::Event::Opened &&
                                                    w.Live(7000, 300.0f) && !w.used());
    Check("window: a counted window turning into a dodge's closes it",
          w.Update(7100, true, true) == ti::Window::Event::Closed);

    // The gate.
    const ti::Config on = ti::Parse(true, "");
    Check("gate: a thrust in the window with the tanto asks",
          ti::Gate(on, true, true, false, false, false, 825.0f, true) == ti::Why::Ask);
    Check("gate: a cut asks too", ti::Gate(on, true, true, false, false, false, 3638.0f, false) ==
                                      ti::Why::Ask);
    Check("gate: thrust_only refuses a cut",
          ti::Gate(ti::Parse(true, "thrust_only"), true, true, false, false, false, 900.0f, false) ==
              ti::Why::NotThrust);
    Check("gate: off", ti::Gate(ti::Parse(true, "off"), true, true, false, false, false, 900.0f,
                                true) == ti::Why::Off);
    Check("gate: probe still judges (the caller logs only)",
          ti::Gate(ti::Parse(true, "probe"), true, true, false, false, false, 900.0f, true) ==
              ti::Why::Ask);
    Check("gate: no window", ti::Gate(on, false, true, false, false, false, 900.0f, true) ==
                                 ti::Why::NoWindow);
    Check("gate: the katana is not the tanto's", ti::Gate(on, true, false, false, false, false,
                                                          900.0f, true) == ti::Why::NotTanto);
    Check("gate: once a swing", ti::Gate(on, true, true, true, false, false, 900.0f, true) ==
                                    ti::Why::Asked);
    Check("gate: a slow swing waits",
          ti::Gate(on, true, true, false, false, false, 400.0f, true) == ti::Why::Slow &&
              ti::Gate(on, true, true, false, false, false, NAN, true) == ti::Why::Slow);
    Check("gate: not in a game move", ti::Gate(on, true, true, false, true, false, 900.0f, true) ==
                                          ti::Why::Moving);
    Check("gate: not dead", ti::Gate(on, true, true, false, false, true, 900.0f, true) ==
                                ti::Why::Dead);
    Check("gate: the quiet ones", ti::Quiet(ti::Why::NoWindow) && ti::Quiet(ti::Why::Slow) &&
                                      ti::Quiet(ti::Why::Asked) && ti::Quiet(ti::Why::NotTanto) &&
                                      !ti::Quiet(ti::Why::Moving) && !ti::Quiet(ti::Why::NotThrust) &&
                                      !ti::Quiet(ti::Why::Ask));
    Check("fallback: X only in the slow motion", ti::FallbackX(true) && !ti::FallbackX(false));
    char text[400];
    Check("impale: described", ti::Describe(on, text, sizeof(text)) > 0 &&
                                   ti::Describe(ti::Parse(true, "probe"), text, sizeof(text)) > 0 &&
                                   ti::Describe(ti::Config{}, text, sizeof(text)) > 0);

    // The move: asked by key as the dive, not Mushin's; the tanto's hit path still makes none.
    Check("move: the impale is a dive asked by key, not Mushin's",
          gm::AskedByKey(gm::Kind::TantoImpale) && gm::IsDive(gm::Kind::TantoImpale) &&
              gm::IsDive(gm::Kind::MushinDive) && !gm::IsDive(gm::Kind::IaiCounter) &&
              !gm::IsMushin(gm::Kind::TantoImpale) && gm::EndsWithJinsMove(gm::Kind::TantoImpale));
    const gm::Profile p = gm::ProfileOf(gm::Kind::TantoImpale);
    const gm::Profile d = gm::ProfileOf(gm::Kind::MushinDive);
    Check("move: the dive's timing, no pull", !p.pulls && p.startMs == 300 &&
                                                  p.landMs == d.landMs && p.afterMs == d.afterMs);
    Check("move: the tanto's own rule stands", !AllowsGameMove(true) && AllowsGameMove(false));
}

// The left hand's loose draw across the body (bout 230): its whole pull out of the mouth.
void TestLooseDraw() {
    const float along[3] = {0.0f, 0.0f, -10.0f}, aside[3] = {9.0f, 0.0f, -4.0f};
    const float back[3] = {0.0f, 5.0f, 3.0f}, square[3] = {10.0f, 0.0f, -1.0f};
    Check("loose: along the line counts the same", tsv::tanto::DrawTravel(along, false) == 10.0f &&
                                                       tsv::tanto::DrawTravel(along, true) == 10.0f);
    Check("loose: the right hand counts only along the line", tsv::tanto::DrawTravel(aside, false) == 4.0f);
    Check("loose: the left hand counts its whole pull out",
          std::fabs(tsv::tanto::DrawTravel(aside, true) - std::hypot(9.0f, 4.0f)) < 1e-4f);
    Check("loose: never into the sheath", tsv::tanto::DrawTravel(back, true) == 0.0f);
    Check("loose: nearly square to the line counts only the line", tsv::tanto::DrawTravel(square, true) == 1.0f);
    // The machine: a left hand pulled out to its side comes free.
    Draw d;
    Draw::Input in = Step(true, true, 0.0f);
    in.loose = true;
    d.Update(in);
    in = Step(true, false, 0.0f);
    in.loose = true;
    in.hand[0] = 20.0f;
    in.hand[2] = -12.0f;
    const Draw::Output out = d.Update(in);
    Check("loose: a left pull to its side frees it", out.state == State::Held && out.event == Event::Freed);
    Draw r;
    r.Update(Step(true, true, 0.0f));
    in.loose = false;
    Check("loose: the same pull by the right hand does not", r.Update(in).state == State::Sliding);
}

// The pinch's snatch (bout 230): out of its sheath straight into a hand that holds the katana.
void TestSnatch() {
    Draw d;
    Draw::Input in = Step(true, false, 0.0f);
    in.snatch = true;
    Draw::Output out = d.Update(in);
    Check("snatch: out into the hand at once", out.state == State::Held && out.event == Event::Snatched &&
                                                   out.turn < 1.0f && out.hold);
    for (int i = 0; i < 30; ++i) {
        out = d.Update(Step(true, false, -30.0f));
    }
    Check("snatch: turned into the hand", out.state == State::Held && out.turn == 1.0f);
    Draw e;
    in.grip = false;
    Check("snatch: not without the grip", e.Update(in).state == State::Stored);
}

// The magnetic sheathe (2026-12-10: "a little bit more magnetic" when held upright): wider catch,
// a looser line (still some twist), drawn in once caught; and tanto.txt's words.
void TestMagnet() {
    const auto drawn = [](Draw& d) {
        d.Update(Step(true, true, 0.0f));
        d.Update(Step(true, false, -20.0f));
        for (int i = 0; i < 20; ++i) {
            d.Update(Step(true, false, -30.0f));
        }
    };
    const auto at = [](float radial, float deg) {
        Draw::Input in = Step(true, false, -30.0f);
        in.bladeKnown = true;
        in.tip[0] = radial;
        in.tip[2] = 0.5f;
        in.along[2] = std::cos(deg * 3.14159265f / 180.0f);
        in.along[0] = std::sin(deg * 3.14159265f / 180.0f);
        return in;
    };
    {
        Draw d;
        drawn(d);
        Check("magnet: 7 cm off the line and 40 deg turned: caught now", d.Update(at(7.0f, 40.0f)).state == State::Inserting);
        Check("magnet: the catch is told", std::fabs(d.caughtMouth() - 7.0f) < 1e-3f && std::fabs(d.caughtAlign() - 40.0f) < 0.1f);
    }
    {
        Draw d(tsv::weapon::TuneSheathe(kSheathe, 6.0f, 35.0f, 0.0f));  // the old numbers
        drawn(d);
        Check("magnet: the old catch refused that", d.Update(at(7.0f, 40.0f)).state == State::Held);
    }
    {
        Draw d;
        drawn(d);
        Check("magnet: still some twist: 60 deg off is refused", d.Update(at(2.0f, 60.0f)).state == State::Held);
    }
    {
        // Caught, the hand held still at the mouth: drawn all the way in by itself.
        Draw d;
        drawn(d);
        d.Update(at(1.0f, 10.0f));
        Draw::Output out{};
        bool home = false;
        for (int i = 0; i < 72 * 2 && !home; ++i) {
            out = d.Update(Step(true, false, -30.0f));
            home = out.event == Event::Sheathed;
        }
        Check("magnet: held still at the mouth, it is drawn in", home);
        // Pulled back out against it, it comes out.
        Draw e;
        drawn(e);
        e.Update(at(1.0f, 10.0f));
        out = e.Update(Step(true, false, -30.0f - 12.0f));
        Check("magnet: pulled out against it, it comes out", out.state == State::Held);
    }
    {
        Draw d(tsv::weapon::TuneSheathe(kSheathe, NAN, NAN, 0.0f));
        drawn(d);
        d.Update(at(1.0f, 10.0f));
        const Draw::Output out = d.Update(Step(true, false, -30.0f));
        Check("magnet: sheathe_pull 0: the hand alone", out.state == State::Inserting && std::fabs(out.travel - 26.0f) < 1e-3f);
    }
    const Config c = Parse(true, "sheathe_mouth 10 sheathe_align 50 sheathe_pull 45 spot");
    Check("config: the sheathe words", c.sheatheMouth == 10.0f && c.sheatheAlign == 50.0f && c.sheathePull == 45.0f && c.spot);
    const Config bad = Parse(true, "sheathe_mouth 99 sheathe_align 1 sheathe_pull -3");
    Check("config: out of range keeps the defaults", std::isnan(bad.sheatheMouth) && std::isnan(bad.sheatheAlign) &&
                                                         std::isnan(bad.sheathePull) && !bad.spot);
    const tsv::weapon::SheatheDef t = tsv::weapon::TuneSheathe(kSheathe, c.sheatheMouth, c.sheatheAlign, c.sheathePull);
    Check("config: tuned", t.mouth == 10.0f && t.mouthHeld == 16.0f && std::fabs(t.align - std::cos(50.0f * 0.0174532925f)) < 1e-5f &&
                               t.pullIn == 45.0f);
    Check("defaults: looser than before", kSheathe.mouth == 8.0f && kSheathe.align < 0.82f && kSheathe.pullIn == 30.0f);
}

// The sheath's anchors (2026-12-10): its grip at the mouth, the holding hand pinned for the
// whole draw by the other hand, and the record-the-spot chord and frame.
void TestSheathAnchors() {
    namespace w = tsv::weapon;
    Check("sheath: the fist's top finger at the mouth", std::fabs(w::TantoSheathDef(26.0f).gripAt - w::kHiltFingerHalf) < 1e-5f);
    Check("sheath: sheath_grip sets it", w::TantoSheathDef(26.0f, 5.0f).gripAt == 5.0f &&
                                             w::TantoSheathDef(26.0f, 40.0f).gripAt == w::kTantoSheathGripAt);
    Check("config: sheath_grip", Parse(true, "sheath_grip 4.5").sheathGrip == 4.5f && std::isnan(Parse(true, "").sheathGrip));
    Check("tighter: the drawing hand onto the handle in 0.06 s", kSheathe.anchorIn == 0.06f);
    using w::DrawPhase;
    Check("pin: the left holds, the right draws: pinned while it slides",
          w::HolderPinned(0, 1, DrawPhase::Sliding, 0.0f) && w::HolderPinned(1, 0, DrawPhase::Sliding, 0.0f));
    Check("pin: and while it turns into the drawing hand", w::HolderPinned(0, 1, DrawPhase::Held, 0.5f));
    Check("pin: not once it is in the hand", !w::HolderPinned(0, 1, DrawPhase::Held, 1.0f));
    Check("pin: not when stored, or with no sheath held, or the same hand",
          !w::HolderPinned(0, 1, DrawPhase::Stored, 0.0f) && !w::HolderPinned(-1, 1, DrawPhase::Sliding, 0.0f) &&
              !w::HolderPinned(1, 1, DrawPhase::Sliding, 0.0f));
    Check("pin: putting it back in too", w::HolderPinned(1, 0, DrawPhase::Inserting, 1.0f));
    tsv::spot::Chord chord;
    Check("spot: not R3 alone", !chord.Update(true, false, false));
    Check("spot: R3 with both triggers, once", chord.Update(true, true, true) && !chord.Update(true, true, true));
    chord.Update(false, true, true);
    Check("spot: again after letting go", chord.Update(true, true, true));
    // A sheath turned a quarter round Z and moved: a wrist 4 cm down its axis reads (0, 0, 4).
    const float frame[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 10, 20, 30, 1};
    const float wrist[3] = {10, 20, 34}, fingers[3] = {0, 1, 0}, thumb[3] = {0, 0, -1};
    const tsv::spot::Local l = tsv::spot::InFrame(frame, wrist, fingers, thumb);
    Check("spot: in its frame", std::fabs(l.wrist[2] - 4.0f) < 1e-5f && std::fabs(l.wrist[0]) < 1e-5f &&
                                    std::fabs(l.fingers[0] - 1.0f) < 1e-5f && std::fabs(l.thumb[2] + 1.0f) < 1e-5f);
    char line[300];
    tsv::spot::Describe("left", "the tanto's sheath", l, line, sizeof(line));
    Check("spot: the line", std::string(line).find("wrist (0.0, 0.0, 4.0)") != std::string::npos);
}

int main() {
    TestSheathAnchors();
    TestMagnet();
    TestConfig();
    TestForcePull();
    TestPriority();
    TestPalm();
    TestReverse();
    TestDrop();
    TestDraw();
    TestLooseDraw();
    TestSnatch();
    TestAnchor();
    TestHits();
    TestAssassination();
    TestJointChoice();
    TestGameAssassinationGate();
    TestImpale();
    std::printf("tanto: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
