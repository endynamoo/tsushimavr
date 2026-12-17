// Offline checks for the bow with the grips (src/game/BowGrips.h): taking the bow and the
// arrows, nocking, drawing, loosing and letting down, the buttons the game gets, the places
// on the body, the settings and the string.
//
//   build\bin\bow_grips_selftest.exe

#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>

#include "game/BowGrips.h"

namespace grips = tsv::bowgrips;
using grips::Event;
using tsv::vrbow::Stage;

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

// The numbers these checks were made for (bout 193): the nock 14 cm round the string, 20 up
// and down it, RT past 28 cm, 6 past the nearest, full at 52. Bout 197's defaults are 0.7 of
// the draw and a wider nock (bow_anim_selftest checks them).
tsv::vrbow::Config Bout193Bow() {
    tsv::vrbow::Config c;
    c.drawStart = 0.28f;
    c.fullDraw = 0.52f;
    return c;
}

grips::Config Bout193Grips() {
    grips::Config c;
    c.nock.string = 0.14f;
    c.nock.span = 0.20f;
    c.nock.margin = 0.06f;
    return c;
}

float Apart(const float a[3], const float b[3]) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) +
                     (a[2] - b[2]) * (a[2] - b[2]));
}

// The hands along one line, `apart` metres, 90 updates a second.
struct Archer {
    tsv::vrbow::Config bowConfig = Bout193Bow();
    grips::Config config = Bout193Grips();
    grips::Grips machine;
    grips::Output last;
    uint64_t now = 1000;
    bool grip[2] = {};
    bool bowInReach = false;
    bool quiverInReach = false;
    bool swordOut = false;
    bool hiltFirst = false;
    bool bowInFront = false;
    bool quiverInFront = false;
    bool quiverNotHovered = false;  // grab_system.txt: its hover is not on the quiver
    bool unpaid = false;    // too little Ki for an arrow
    bool gameShot = false;  // one update: the game launched an arrow
    bool launchWatched = true;
    bool known = true;
    bool tracked = true;
    float apart = 0.6f;
    int events[24] = {};
    bool everRT = false;
    bool everLT = false;

    grips::Output Step(int ms = 11) {
        now += static_cast<uint64_t>(ms);
        grips::Input in;
        in.grip[0] = grip[0];
        in.grip[1] = grip[1];
        in.reach.known = known;
        in.reach.bow.in = bowInReach;
        in.reach.quiver.in = quiverInReach;
        in.reach.bow.spot = bowInReach ? 10.0f : 60.0f;
        in.reach.quiver.spot = quiverInReach ? 10.0f : 60.0f;
        in.reach.swordOut = swordOut;
        in.reach.hiltFirst = hiltFirst;
        in.reach.bowInFront = bowInFront;
        in.reach.quiverInFront = quiverInFront;
        in.reach.quiverNotHovered = quiverNotHovered;
        in.reach.unpaid = unpaid;
        in.gameShot = gameShot;
        in.launchWatched = launchWatched;
        gameShot = false;
        in.tracked = tracked;
        in.bowHand[0] = 0.0f;
        in.bowHand[1] = 1.4f;
        in.bowHand[2] = -0.5f;
        in.drawHand[0] = 0.0f;
        in.drawHand[1] = 1.4f;
        in.drawHand[2] = -0.5f + apart;
        in.now = now;
        last = machine.Update(bowConfig, config, in);
        ++events[static_cast<int>(last.event)];
        everRT |= last.holdRT;
        everLT |= last.holdLT;
        return last;
    }

    void Run(int ms) {
        for (int t = 0; t < ms; t += 11) {
            Step();
        }
    }

    void Pull(float to, int ms) {
        const float from = apart;
        for (int t = 11; t <= ms; t += 11) {
            apart = from + (to - from) * static_cast<float>(t) / static_cast<float>(ms);
            Step();
        }
        apart = to;
    }

    // The bow from the back, an arrow from the quiver, nocked.
    void Ready() {
        bowInReach = true;
        grip[0] = true;
        Step();
        bowInReach = false;
        quiverInReach = true;
        grip[1] = true;
        Step();
        quiverInReach = false;
        Pull(0.12f, 200);
    }

    int Count(Event event) const { return events[static_cast<int>(event)]; }
};

void TestShot() {
    Archer a;
    a.Run(100);
    Check("nothing held: idle", a.last.stage == Stage::Idle && !a.everLT && !a.everRT &&
                                    !a.last.takeLeft && !a.last.takeRight);
    a.bowInReach = true;
    a.grip[0] = true;
    a.Step();
    Check("left grip at the bow takes it", a.last.event == Event::TookBow && a.last.bow &&
                                               a.last.stage == Stage::Ready);
    Check("the bow holds LT", a.last.holdLT && !a.last.holdRT);
    Check("the left grip does not reach the game", a.last.takeLeft);
    Check("nor the right one, with the bow", a.last.takeRight);
    a.bowInReach = false;
    a.Run(200);
    Check("the bow stays while the grip is held", a.last.bow && a.last.holdLT);
    a.Pull(0.12f, 200);
    Check("no arrow: no nock", a.last.stage == Stage::Ready && a.Count(Event::Nocked) == 0);
    a.Pull(0.6f, 200);
    a.quiverInReach = true;
    a.grip[1] = true;
    a.Step();
    Check("right grip at the quiver takes an arrow",
          a.last.event == Event::TookArrow && a.last.arrow && a.last.stage == Stage::Ready);
    a.quiverInReach = false;
    a.Run(100);
    Check("far from the bow: not nocked", a.last.stage == Stage::Ready);
    a.Pull(0.15f, 300);
    Check("the arrow at the bow nocks", a.last.stage == Stage::Nocked &&
                                            a.Count(Event::Nocked) == 1 && !a.last.holdRT);
    a.Pull(0.40f, 300);
    Check("drawn past 28 cm holds RT", a.last.stage == Stage::Drawing && a.last.holdRT &&
                                           a.Count(Event::Drawing) == 1);
    Check("tension part way", a.last.tension > 0.3f && a.last.tension < 0.5f);
    a.Pull(0.65f, 300);
    Check("full draw", a.last.stage == Stage::Full && a.Count(Event::Full) == 1);
    a.grip[1] = false;
    a.Step();
    Check("letting go of the right grip looses",
          a.last.event == Event::Loose && !a.last.holdRT && !a.last.arrow);
    Check("the loose keeps the bow", a.last.bow && a.last.holdLT && a.last.stage == Stage::Ready);
    Check("the loose remembers the full draw", Near(a.last.loosed, 1.0f, 1e-4f));
    Check("RT was held for the draw", a.last.heldMs > 400 && a.last.heldMs < 1000);
    a.Pull(0.12f, 200);
    Check("no second nock without another arrow", a.Count(Event::Nocked) == 1);
    a.grip[0] = false;
    a.Step();
    Check("letting go of the left grip puts it away",
          a.last.event == Event::PutAway && !a.last.bow && !a.last.holdLT &&
              a.last.stage == Stage::Idle);
    a.Step();
    Check("then the grips are the game's again", !a.last.takeLeft && !a.last.takeRight);
}

void TestQuickShot() {
    Archer a;
    a.Ready();
    a.Pull(0.35f, 33);
    Check("quick: drawing", a.last.holdRT);
    a.grip[1] = false;
    a.Step();
    Check("quick: loose", a.last.event == Event::Loose);
    Check("quick: RT kept to the least hold", a.last.holdRT);
    a.Run(250);
    Check("quick: then RT up", !a.last.holdRT);
}

void TestLetDown() {
    Archer a;
    a.Ready();
    Check("let down: nocked", a.last.stage == Stage::Nocked);
    a.Pull(0.25f, 100);
    a.grip[1] = false;
    a.Step();
    Check("let go before 28 cm: let down, no shot",
          a.last.event == Event::LetDown && !a.everRT && a.last.stage == Stage::Ready);
    // An arrow taken and let go before it reached the bow.
    a.quiverInReach = true;
    a.grip[1] = true;
    a.apart = 0.6f;
    a.Step();
    a.quiverInReach = false;
    a.grip[1] = false;
    a.Step();
    Check("an arrow let go before the nock drops", a.last.event == Event::Dropped && !a.everRT);
}

void TestMisses() {
    {
        Archer a;
        a.grip[0] = true;
        a.Step();
        Check("left grip away from the bow: missed", a.last.event == Event::BowMissed &&
                                                         !a.last.bow && !a.last.takeLeft);
        a.bowInReach = true;
        a.Run(100);
        Check("a grip already held does not take it", !a.last.bow);
    }
    {
        Archer a;
        a.swordOut = true;
        a.bowInReach = true;
        a.grip[0] = true;
        a.Step();
        Check("with the sword in hand the left grip still takes the bow, LT waiting for it",
              a.last.bow && !a.last.holdLT && a.last.waitingSword &&
                  a.last.event == Event::TookBow && a.last.swordOut);
        a.quiverInReach = true;
        a.grip[1] = true;
        a.Step();
        Check("with the sword in hand the right grip still takes an arrow",
              a.last.arrow && a.last.event == Event::TookArrow && a.last.swordOut);
    }
    {
        Archer a;
        a.config.withSword = false;
        a.swordOut = true;
        a.bowInReach = true;
        a.grip[0] = true;
        a.Step();
        Check("8th number 0: with the sword in hand the left grip takes nothing, and says why",
              !a.last.bow && a.last.event == Event::BowMissed &&
                  a.last.refusal == grips::Refusal::SwordOut);
    }
    {
        Archer a;
        a.quiverInReach = false;
        a.grip[1] = true;
        a.Step();
        Check("right grip away from the quiver without the bow: missed, RB reaches the game",
              a.last.event == Event::ArrowMissed && !a.last.takeRight &&
                  a.last.refusal == grips::Refusal::OutOfReach);
    }
    {
        grips::Reaches r;
        grips::Config config;
        grips::Reach at;
        Check("refusal: not measured", grips::Take(r, at, true, config) ==
                                           grips::Refusal::NotKnown);
        r.known = true;
        Check("refusal: hand lost", grips::Take(r, at, true, config) ==
                                        grips::Refusal::HandLost);
        at.spot = 50.0f;
        Check("refusal: out of reach", grips::Take(r, at, true, config) ==
                                           grips::Refusal::OutOfReach);
        Check("near: within twice the reach", grips::Near(at, 30.0f) && !grips::Near(at, 20.0f));
        at.in = true;
        r.scabbardFirst = true;
        Check("refusal: the scabbard first (left only)",
              grips::Take(r, at, true, config) == grips::Refusal::ScabbardFirst &&
                  grips::Take(r, at, false, config) == grips::Refusal::None);
        const float eight[8] = {0, 30, 25, 0, 70, 1, 1, 0};
        const grips::Config parsed = grips::Parse(eight, 8);
        Check("parse: the player's LT and the sword", parsed.playerLT && !parsed.withSword);
        const grips::Config plain = grips::Parse(eight, 6);
        Check("parse: LT kept and the sword allowed by default",
              !plain.playerLT && plain.withSword);
    }
    {
        Archer a;
        a.known = false;
        a.bowInReach = true;
        a.grip[0] = true;
        a.Step();
        Check("old places: nothing taken", !a.last.bow);
    }
    {
        Archer a;
        a.bowInReach = true;
        a.grip[0] = true;
        a.Step();
        a.grip[1] = true;
        a.Step();
        Check("right grip away from the quiver: no arrow",
              a.last.event == Event::ArrowMissed && !a.last.arrow && a.last.takeRight);
        a.Pull(0.12f, 200);
        Check("an empty hand does not nock", a.Count(Event::Nocked) == 0);
    }
    {
        // Bout 108, "as easy as the katana": closed short of the quiver and held, the grip takes
        // the arrow as the hand gets there.
        Archer a;
        a.bowInReach = true;
        a.grip[0] = true;
        a.Step();
        a.grip[1] = true;
        a.Step();
        Check("reaching: missed at first", a.last.event == Event::ArrowMissed && !a.last.arrow);
        a.Step();
        a.quiverInReach = true;
        a.Step();
        Check("reaching: taken as it gets there",
              a.last.event == Event::TookArrow && a.last.arrow && a.Count(Event::TookArrow) == 1);
        // Let go and closed again away from it: armed again, but not once let go.
        Archer b;
        b.bowInReach = true;
        b.grip[0] = true;
        b.Step();
        b.grip[1] = true;
        b.Step();
        b.grip[1] = false;
        b.Step();
        b.quiverInReach = true;
        b.Step();
        Check("reaching: not once the grip is let go", !b.last.arrow && b.Count(Event::TookArrow) == 0);
        // Without the bow: a grip away from the quiver is the game's, never armed.
        Archer c;
        c.grip[1] = true;
        c.Step();
        c.quiverInReach = true;
        c.Step();
        Check("reaching: not without the bow", c.Count(Event::TookArrow) == 0);
    }
    {
        // 2026-12-16 12:19:38 (grab_system.txt's selection): RG closed 17 cm from the quiver's
        // mouth with the hand still sweeping in (109 cm/s): the grab system hovered nothing, the
        // press was refused as "in front", and its hover came to the quiver 200 ms later at 8 cm
        // with the grip still closed: nothing was taken. Now: its own refusal, then taken.
        Archer a;
        a.bowInReach = true;
        a.grip[0] = true;
        a.Step();
        a.quiverInReach = true;
        a.quiverNotHovered = true;
        a.quiverInFront = true;  // the old chooser's word: the grab system's comes first
        a.grip[1] = true;
        a.Step();
        Check("not hovered: refused as not hovered, no buzz",
              a.last.event == Event::ArrowMissed && !a.last.arrow &&
                  a.last.refusal == grips::Refusal::NotHovered &&
                  grips::MeantElsewhere(a.last.refusal));
        a.Run(150);
        Check("not hovered: nothing while the hover stays off", !a.last.arrow && a.Count(Event::TookArrow) == 0);
        a.quiverNotHovered = false;  // the hover comes to the quiver: it clears the old words
        a.quiverInFront = false;
        a.Step();
        Check("not hovered: taken when the hover comes, the grip still closed",
              a.last.event == Event::TookArrow && a.last.arrow && a.Count(Event::TookArrow) == 1);
        // Let go before the hover came: nothing.
        Archer b;
        b.bowInReach = true;
        b.grip[0] = true;
        b.Step();
        b.quiverInReach = true;
        b.quiverNotHovered = true;
        b.grip[1] = true;
        b.Step();
        b.grip[1] = false;
        b.Step();
        b.quiverNotHovered = false;
        b.Step();
        Check("not hovered: not once the grip is let go", !b.last.arrow && b.Count(Event::TookArrow) == 0);
        // The geometric "in front" alone (no grab system) still takes nothing later.
        Archer c;
        c.bowInReach = true;
        c.grip[0] = true;
        c.Step();
        c.quiverInReach = true;
        c.quiverInFront = true;
        c.grip[1] = true;
        c.Step();
        c.quiverInFront = false;
        c.Step();
        Check("in front (no grab system): not armed", c.last.refusal != grips::Refusal::NotHovered &&
                                                          c.Count(Event::TookArrow) == 0);
        grips::Reaches r;
        r.known = true;
        r.quiverNotHovered = true;
        r.hiltFirst = true;
        grips::Reach at;
        at.in = true;
        at.spot = 5.0f;
        Check("not hovered: before the hilt, right hand only",
              grips::Take(r, at, false, grips::Config()) == grips::Refusal::NotHovered &&
                  grips::Take(r, at, true, grips::Config()) != grips::Refusal::NotHovered);
        Check("not hovered: named", std::string(grips::RefusalName(grips::Refusal::NotHovered)).find("grab system") !=
                                        std::string::npos);
    }
    {
        // 2026-12-16 13:14 to 13:18 (the owner: "Bow still bottom-left, needs to be top-left"):
        // the bow taken with the left grip 4 to 7 cm over the chest joint; the presses over the
        // shoulder, 54 to 60 over it, were out of reach. Chest frame: forward, left, up of joint 10.
        namespace tg = tsv::torsogadgets;
        const tg::Body rest = tg::RestBody();
        const auto at = [&](float f, float l, float u, float out[3]) {
            const float o[3] = {f, l, u};
            tg::AnchorPoint(rest, tg::Anchor::Chest, o, out);
        };
        const float low[][3] = {{-29.4f, -8.3f, 7.0f}, {-22.0f, 30.4f, 6.2f}, {6.8f, 20.3f, 4.3f}};
        const float high[][3] = {{-2.6f, 9.8f, 59.1f}, {-4.1f, 7.6f, 57.4f}, {-2.2f, 25.2f, 54.1f}, {5.6f, 16.0f, 59.9f}};
        float spot[3];
        grips::SpotPoint(rest, grips::kBowSpot, spot);
        int lowOut = 0, highIn = 0;
        for (const auto& p : low) {
            float g[3];
            at(p[0], p[1], p[2], g);
            lowOut += grips::BelowShoulder(rest, g) && Apart(g, spot) > 35.0f ? 1 : 0;
        }
        for (const auto& p : high) {
            float g[3];
            at(p[0], p[1], p[2], g);
            highIn += !grips::BelowShoulder(rest, g) && Apart(g, spot) < 27.0f &&
                              !grips::InFront(rest, grips::kBowSpot, g, true)
                          ? 1
                          : 0;
        }
        Check("bow: the low takes of 13:14-13:18 are below the shoulder and out of the grab system's 35 cm",
              lowOut == static_cast<int>(std::size(low)));
        // fix/bow-visible-spot: the spot is the bow's grip as it now sits, 11 cm further back
        // (behind the head, BowPlace.h): 17 to 25 cm from them, in the grab system's 35.
        Check("bow: the presses over the shoulder are within 27 cm of the spot, over it, behind",
              highIn == static_cast<int>(std::size(high)));
        // Below takes nothing, no buzz; over the shoulder it takes as before.
        Archer a;
        a.bowInReach = true;
        a.grip[0] = true;
        grips::Reaches r;
        r.known = true;
        r.bowBelow = true;
        grips::Reach in;
        in.in = true;
        in.spot = 10.0f;
        Check("bow: below the shoulder refused, meant elsewhere",
              grips::Take(r, in, true, grips::Config()) == grips::Refusal::Below &&
                  grips::MeantElsewhere(grips::Refusal::Below));
        Check("bow: the right hand never below", grips::Take(r, in, false, grips::Config()) == grips::Refusal::None);
        r.bowBelow = false;
        Check("bow: over the shoulder taken", grips::Take(r, in, true, grips::Config()) == grips::Refusal::None);
        a.Step();
        Check("bow: the machine still takes it over the shoulder", a.last.bow && a.last.event == Event::TookBow);
    }
    {
        Archer a;
        a.grip[1] = true;
        a.Step();
        Check("right grip with no bow, away from the quiver: the game's", !a.last.takeRight &&
                                                                              !a.last.arrow);
    }
}

void TestOrder() {
    // An arrow first, then the bow.
    Archer a;
    a.quiverInReach = true;
    a.grip[1] = true;
    a.Step();
    Check("an arrow without the bow", a.last.arrow && a.last.stage == Stage::Idle &&
                                          !a.last.holdLT && a.last.takeRight);
    a.quiverInReach = false;
    a.bowInReach = true;
    a.grip[0] = true;
    a.Step();
    a.Step();
    Check("then the bow: ready with the arrow", a.last.bow && a.last.arrow &&
                                                    a.last.stage == Stage::Ready);
    a.Pull(0.12f, 200);
    Check("and it nocks", a.last.stage == Stage::Nocked);
    a.Pull(0.5f, 300);
    Check("and draws", a.last.holdRT);
    a.grip[0] = false;
    a.Step();
    Check("the bow put away while drawn cancels",
          a.last.event == Event::PutAway && !a.last.holdRT && !a.last.holdLT && !a.last.arrow);
    a.grip[1] = false;
    a.Step();
    Check("and the right grip then does nothing", a.last.event == Event::None);
}

void TestNoQuiver() {
    Archer a;
    a.config.quiver = grips::Quiver::None;
    a.bowInReach = true;
    a.grip[0] = true;
    a.Step();
    a.grip[1] = true;
    a.Step();
    Check("no quiver: far from the string, nothing", !a.last.arrow &&
                                                         a.last.event == Event::ArrowMissed);
    a.grip[1] = false;
    a.Step();
    a.apart = 0.1f;
    a.grip[1] = true;
    a.Step();
    Check("no quiver: the right grip at the string nocks",
          a.last.arrow && a.last.stage == Stage::Nocked && a.last.event == Event::Nocked);
    a.Pull(0.45f, 300);
    Check("no quiver: draws", a.last.holdRT);
}

void TestUntracked() {
    Archer a;
    a.Ready();
    a.Pull(0.5f, 300);
    a.tracked = false;
    a.apart = 0.05f;
    a.Run(200);
    Check("untracked: still drawing", a.last.stage == Stage::Drawing && a.last.holdRT &&
                                          Near(a.last.apart, 0.5f, 0.01f));
}


// The spots are children of the gadgets' anchors: at rest where the old offsets from the eye
// put them, and from there they follow the chest and the belt.
void TestSpots() {
    namespace tg = tsv::torsogadgets;
    const tg::Body rest = tg::RestBody();
    // The offsets from the eye they had before (cm forward, left, up along his root's axes).
    struct Old {
        const grips::Spot* spot;
        float fromEye[3];
    };
    // (The hip quiver moved in bout 121 to where the owner reaches for it, and the bow on
    // 2026-12-16 over the left shoulder: "a TOP-LEFT grab anchor".)
    const Old old[1] = {{&grips::kShoulderQuiver, {-12.0f, -16.0f, -22.0f}}};
    for (const Old& o : old) {
        float was[3], now[3];
        for (int i = 0; i < 3; ++i) {
            was[i] = tg::kRestEye[i] + o.fromEye[i];
        }
        Check("spots: anchored", grips::SpotPoint(rest, *o.spot, now));
        Check("spots: at rest where the eye put them (0.5 cm)", Apart(was, now) <= 0.5f);
    }
    Check("spots: the bow and the shoulder quiver on the chest, the hip quiver on the belt",
          grips::kBowSpot.anchor == tg::Anchor::Chest &&
              grips::kShoulderQuiver.anchor == tg::Anchor::Chest &&
              grips::kHipQuiver.anchor == tg::Anchor::Belt);
    Check("spots: the quiver for each choice",
          &grips::QuiverSpot(grips::Quiver::Hip) == &grips::kHipQuiver &&
              &grips::QuiverSpot(grips::Quiver::Shoulder) == &grips::kShoulderQuiver);

    // Beside the gadgets at rest (BowGrips.h's comment): the hip quiver 31 cm from the gourd
    // and 28 from the smoke bomb, the bow 36 from the kunai, the shoulder quiver 35 from the
    // sticky bomb.
    float bow[3], hip[3], shoulder[3], gourd[3], kunai[3], sticky[3], smoke[3];
    grips::SpotPoint(rest, grips::kBowSpot, bow);
    grips::SpotPoint(rest, grips::kHipQuiver, hip);
    grips::SpotPoint(rest, grips::kShoulderQuiver, shoulder);
    tg::PlacePoint(rest, tg::kPlaces[static_cast<int>(tg::Item::Gourd)], gourd);
    tg::PlacePoint(rest, tg::kPlaces[static_cast<int>(tg::Item::Kunai)], kunai);
    tg::PlacePoint(rest, tg::kPlaces[static_cast<int>(tg::Item::Sticky)], sticky);
    tg::PlacePoint(rest, tg::kPlaces[static_cast<int>(tg::Item::Smoke)], smoke);
    // Bout 106: the gadgets moved to his right, away from the hilt (TorsoGadgets.h kPlaces).
    // Bout 121: the gourd low on the right hip, the quiver behind it, higher.
    Check("spots: the hip quiver over 25 cm from the gourd", Apart(hip, gourd) > 25.0f);
    Check("spots: the hip quiver behind the gourd and higher",
          gourd[0] - hip[0] > 15.0f && hip[2] - gourd[2] > 15.0f);
    Check("spots: the hip quiver over 25 cm from the smoke bomb", Apart(hip, smoke) > 25.0f);
    // The kunai is on the left forearm (bout 107): it moves with the arm, not near the bow's spot.
    (void)kunai;
    // Bout 121: the smoke bomb is over his right shoulder now; the shoulder quiver (not the
    // default) shares that place with it.
    Check("spots: the shoulder quiver over 25 cm from the sticky bomb",
          Apart(shoulder, sticky) > 25.0f);
    // 2026-12-16 13:20: the bow over the left shoulder where the owner's left grip goes for it:
    // 5 behind the chest joint, 15 left, 48 up; since fix/bow-visible-spot the bow's grip as it
    // sits there, 16 behind, 15 left, 47 up (behind the head: BowPlace.h).
    Check("spots: the bow over the left shoulder",
          Near(bow[0], rest.chest[0] - 16.0f, 1e-3f) && Near(bow[1], 15.0f, 1e-3f) &&
              Near(bow[2], rest.chest[2] + 47.0f, 1e-3f));
    Check("spots: the bow and the shoulder quiver on either side, the bow further back and higher",
          bow[1] > 0.0f && shoulder[1] < 0.0f && bow[0] < shoulder[0] && bow[2] > shoulder[2]);
    // No gadget place is inside the quiver's reach (30 cm from the wrist since bout 108) but
    // the gourd, 27 cm away: between those two the nearer goes first (tg::GourdFirst).
    for (int i = 0; i < tg::kItems; ++i) {
        float place[3];
        if (tg::kPlaces[i].built && tg::kPlaces[i].item != tg::Item::Gourd &&
            tg::PlacePoint(rest, tg::kPlaces[i], place)) {
            Check("spots: no gadget but the gourd inside the hip quiver's reach",
                  Apart(place, hip) > grips::Config().quiverReach);
        }
    }

    // fix/belt-height: the belt gadgets raised to the waist (Jin's own and a 166 cm eye height,
    // the hip quiver where it was): the gourd still over 25 cm from the quiver, the bombs outside
    // its reach.
    for (const float eyeCm : {0.0f, 166.2f}) {
        tg::Body lifted = rest;
        lifted.beltLift = tg::BeltLift(eyeCm, 0.0f);
        float g[3], q[3];
        grips::SpotPoint(lifted, grips::kHipQuiver, q);
        tg::PlacePoint(lifted, tg::kPlaces[static_cast<int>(tg::Item::Gourd)], g);
        Check("spots: belt raised, the hip quiver over 25 cm from the gourd", Apart(q, g) > 25.0f);
        Check("spots: belt raised, the quiver where it was", Apart(q, hip) < 1e-4f);
        for (int i = 0; i < tg::kItems; ++i) {
            float place[3];
            if (tg::kPlaces[i].built && tg::kPlaces[i].item != tg::Item::Gourd &&
                tg::PlacePoint(lifted, tg::kPlaces[i], place)) {
                Check("spots: belt raised, no gadget but the gourd inside the hip quiver's reach",
                      Apart(place, q) > grips::Config().quiverReach);
            }
        }
    }

    // Crouched 20 cm: every spot comes down with the joints it hangs on.
    tg::Body low = rest;
    low.chest[2] -= 20.0f;
    low.hips[2] -= 20.0f;
    float at[3];
    grips::SpotPoint(low, grips::kBowSpot, at);
    Check("spots: crouched, the bow 20 cm lower", Near(at[2], bow[2] - 20.0f, 1e-3f));
    grips::SpotPoint(low, grips::kHipQuiver, at);
    Check("spots: crouched, the quiver 20 cm lower", Near(at[2], hip[2] - 20.0f, 1e-3f));

    // Turned 90 degrees to his left: they turn with him. His left (+Y) is now forward.
    tg::Body turned = rest;
    turned.forward[0] = 0.0f;
    turned.forward[1] = 1.0f;
    turned.left[0] = -1.0f;
    turned.left[1] = 0.0f;
    grips::SpotPoint(turned, grips::kBowSpot, at);
    Check("spots: turned, the bow still on his left (now -X)",
          Near(at[0], rest.chest[0] - 15.0f, 1e-3f) && Near(at[1], -16.0f, 1e-3f));
    grips::SpotPoint(turned, grips::kHipQuiver, at);
    Check("spots: turned, the quiver still on his right (now +X)",
          Near(at[0], rest.hips[0] + 11.1f, 1e-3f) && Near(at[1], -17.7f, 1e-3f));

    // Leaning forward 30 degrees: the bow leans with the chest, the quiver stays level.
    const float s = std::sin(0.5236f), c = std::cos(0.5236f);
    tg::Body lean = rest;
    lean.forward[0] = c;
    lean.forward[2] = -s;
    lean.up[0] = s;
    lean.up[2] = c;
    grips::SpotPoint(lean, grips::kBowSpot, at);
    // (Behind the chest joint since 2026-12-16, it rises a little as he leans forward.)
    Check("spots: leaning, the bow tips forward with the chest, as far from it",
          at[0] > bow[0] + 5.0f && Near(Apart(at, lean.chest), Apart(bow, rest.chest), 1e-3f));
    grips::SpotPoint(lean, grips::kHipQuiver, at);
    Check("spots: leaning, the quiver stays level", Apart(at, hip) < 1e-3f);
}

void TestPlaces() {
    const float wrist[3] = {0.0f, 0.0f, 100.0f};
    const float object[3] = {0.0f, 0.0f, 130.0f};
    const float near[3] = {0.0f, 10.0f, 100.0f};
    grips::Reach r = grips::Measure(wrist, true, object, true, near, 25.0f);
    Check("reach: the spot in reach", r.in && Near(r.object, 30.0f, 1e-3f) &&
                                          Near(r.spot, 10.0f, 1e-3f));
    r = grips::Measure(wrist, true, object, false, near, 25.0f);
    Check("reach: the object alone out of reach", !r.in && r.spot < 0.0f);
    r = grips::Measure(wrist, false, object, false, near, 25.0f);
    Check("reach: nothing known", !r.in && r.object < 0.0f && r.spot < 0.0f);
}

void TestConfig() {
    const grips::Config plain = grips::Parse(nullptr, 0);
    Check("parse: defaults", plain.quiver == grips::Quiver::Hip &&
                                 Near(plain.bowReach, 45.0f, 1e-4f) &&
                                 Near(plain.quiverReach, 30.0f, 1e-4f) &&
                                 plain.stringJoint == 0 && Near(plain.maxDraw, 70.0f, 1e-4f) &&
                                 plain.arrowInQuiver);
    const float numbers[6] = {1.0f, 40.0f, 20.0f, 3.0f, 60.0f, 0.0f};
    const grips::Config set = grips::Parse(numbers, 6);
    Check("parse: numbers", set.quiver == grips::Quiver::Shoulder &&
                                Near(set.bowReach, 40.0f, 1e-4f) &&
                                Near(set.quiverReach, 20.0f, 1e-4f) && set.stringJoint == 3 &&
                                Near(set.maxDraw, 60.0f, 1e-4f) && !set.arrowInQuiver);
    const float wild[5] = {5.0f, 1.0f, 300.0f, -7.0f, 500.0f};
    const grips::Config kept = grips::Parse(wild, 5);
    Check("parse: out of range keeps defaults",
          kept.quiver == grips::Quiver::Hip && Near(kept.bowReach, 45.0f, 1e-4f) &&
              Near(kept.quiverReach, 30.0f, 1e-4f) && kept.stringJoint == 0 &&
              Near(kept.maxDraw, 70.0f, 1e-4f));
    const float off[4] = {2.0f, 30.0f, 25.0f, -1.0f};
    const grips::Config none = grips::Parse(off, 4);
    Check("parse: no quiver, string off", none.quiver == grips::Quiver::None &&
                                              none.stringJoint == -1);
    Check("parse: the arrow pivots 12 degrees by default", Near(plain.pivot, 12.0f, 1e-4f));
    const float nine[9] = {0.0f, 45.0f, 25.0f, 0.0f, 70.0f, 1.0f, 0.0f, 1.0f, 20.0f};
    Check("parse: 9th number, the pivot", Near(grips::Parse(nine, 9).pivot, 20.0f, 1e-4f));
    const float locked[9] = {0.0f, 45.0f, 25.0f, 0.0f, 70.0f, 1.0f, 0.0f, 1.0f, 0.0f};
    Check("parse: a pivot of 0 keeps the arrow on the bow's line",
          grips::Parse(locked, 9).pivot == 0.0f);
    const float wide[9] = {0.0f, 45.0f, 25.0f, 0.0f, 70.0f, 1.0f, 0.0f, 1.0f, 120.0f};
    Check("parse: a pivot past 90 keeps the default", Near(grips::Parse(wide, 9).pivot, 12.0f, 1e-4f));
    const float bowNumbers[6] = {1.0f, 20.0f, 12.0f, 0.0f, 1.0f, 0.0f};
    Check("vr_bow.txt: grips by default", tsv::vrbow::Parse(true, bowNumbers, 5).grips);
    Check("vr_bow.txt: 6th number 0 is the triggers",
          !tsv::vrbow::Parse(true, bowNumbers, 6).grips);
}

// A bow of 4 joints: the grip, two limb tips and the string's middle at (-15, 0, 0) from the
// grip. The game's draw pulls the middle back 50 cm and bends the tips 3 cm.
void Pose(float* m, float draw) {
    for (int j = 0; j < 4; ++j) {
        for (int k = 0; k < 16; ++k) {
            m[j * 16 + k] = (k % 5 == 0) ? 1.0f : 0.0f;
        }
    }
    m[1 * 16 + 14] = 60.0f;
    m[1 * 16 + 12] = -3.0f * draw;
    m[2 * 16 + 14] = -60.0f;
    m[2 * 16 + 12] = -3.0f * draw;
    m[3 * 16 + 12] = -15.0f - 50.0f * draw;
}

void TestString() {
    grips::StringFinder finder;
    float m[64];
    float moved = 0.0f, secondMoved = 0.0f;
    int second = -1;
    Pose(m, 0.0f);
    finder.Update(m, 4, false);
    Check("string: nothing before a draw", finder.Best(&moved, &second, &secondMoved) < 0);
    for (int i = 1; i <= 10; ++i) {
        Pose(m, static_cast<float>(i) / 10.0f);
        finder.Update(m, 4, true);
    }
    const int best = finder.Best(&moved, &second, &secondMoved);
    Check("string: the joint the draw moves most", best == 3 && Near(moved, 50.0f, 1e-3f));
    Check("string: the next one", (second == 1 || second == 2) && Near(secondMoved, 3.0f, 1e-3f));
    Pose(m, 0.0f);
    finder.Update(m, 4, false);
    float rest[3];
    Check("string: its rest", finder.Rest(3, rest) && Near(rest[0], -15.0f, 1e-4f));
    Check("string: still found after the draw", finder.Best(&moved, &second, &secondMoved) == 3);
    Check("string: no rest for a joint it has not", !finder.Rest(9, rest));

    float out[3];
    const float hand[3] = {-40.0f, 0.0f, 0.0f};
    float pulled = grips::PullString(rest, hand, 70.0f, out);
    Check("pull: to the hand", Near(pulled, 25.0f, 1e-3f) && Near(out[0], -40.0f, 1e-3f));
    const float far[3] = {-15.0f - 90.0f, 0.0f, 0.0f};
    pulled = grips::PullString(rest, far, 70.0f, out);
    Check("pull: no further than the bow's draw",
          Near(pulled, 70.0f, 1e-3f) && Near(out[0], -85.0f, 1e-3f));
    const float bad[3] = {NAN, 0.0f, 0.0f};
    pulled = grips::PullString(rest, bad, 70.0f, out);
    Check("pull: a hand that is not known leaves it", pulled == 0.0f && out[0] == rest[0]);

    grips::StringFinder other;
    other.Update(m, 4, true);
    Check("string: a draw without a rest finds nothing", other.Best(&moved, &second, &secondMoved) < 0);
    grips::StringFinder big;
    big.Update(m, 70, false);
    Check("string: too many joints are ignored", big.count() == 0);
}

}  // namespace

// Bout 23: with the sword out a guard near the shoulder took the bow. Then only within
// 15 cm.
void TestSwordOutTight() {
    using namespace tsv::bowgrips;
    Config config;
    Reaches r;
    r.known = true;
    r.swordOut = true;
    Reach near;
    near.spot = 22.0f;  // within the reach, not within kSwordOutReach
    near.in = true;
    Check("sword out: a guard 22 cm from the spot does not take the bow",
          Take(r, near, true, config) == Refusal::SwordOutNear);
    Reach at;
    at.spot = 12.0f;
    at.in = true;
    Check("sword out: a hand 12 cm from the spot takes it", Take(r, at, true, config) == Refusal::None);
    r.swordOut = false;
    Check("sword away: 22 cm still takes it", Take(r, near, true, config) == Refusal::None);
    r.swordOut = true;
    Check("sword out: the quiver (right hand) is not tightened", Take(r, near, false, config) == Refusal::None);
}

// The owner (bout 23): the bow taken with the sword out waits for RG to let go of the sword
// (it drops), then LT.
void TestBowWaitsForSword() {
    using namespace tsv::bowgrips;
    Config config;
    tsv::vrbow::Config bowConfig;
    Grips grips;
    Input in;
    in.tracked = true;
    in.reach.known = true;
    in.reach.swordOut = true;
    in.reach.bow.spot = 10.0f;
    in.reach.bow.in = true;
    in.grip[1] = true;  // RG holds the sword
    in.now = 1000;
    grips.Update(bowConfig, config, in);
    in.grip[0] = true;  // LG at the bow
    in.now = 1016;
    Output out = grips.Update(bowConfig, config, in);
    Check("sword out: LG takes the bow", out.event == Event::TookBow && out.bow);
    Check("sword out: LT waits for the sword", !out.holdLT && out.waitingSword);
    in.now = 1500;
    out = grips.Update(bowConfig, config, in);
    Check("sword out: still waiting while RG holds it", !out.holdLT);
    in.grip[1] = false;  // RG lets go: the sword drops
    in.reach.swordOut = false;
    in.now = 1516;
    out = grips.Update(bowConfig, config, in);
    Check("sword dropped: LT now", out.holdLT && out.swordGone && !out.waitingSword);
    in.now = 1532;
    out = grips.Update(bowConfig, config, in);
    Check("sword dropped: LT stays", out.holdLT && !out.swordGone);
    // Sword away: LT at once.
    Grips plain;
    Input away = in;
    away.grip[0] = false;
    away.now = 2000;
    plain.Update(bowConfig, config, away);
    away.grip[0] = true;
    away.now = 2016;
    out = plain.Update(bowConfig, config, away);
    Check("sword away: LT at once", out.event == Event::TookBow && out.holdLT);
}

// Ki pays for the arrows (GadgetKi.h) and there is too little for one: none taken, none nocked.
void TestUnpaid() {
    using namespace tsv::bowgrips;
    Config config;
    Reaches r;
    r.known = true;
    r.quiver.spot = 10.0f;
    r.quiver.in = true;
    r.unpaid = true;
    Check("unpaid: nothing at the quiver", Take(r, r.quiver, false, config) == Refusal::Unpaid);
    r.quiverEmpty = true;
    Check("unpaid: said before none left", Take(r, r.quiver, false, config) == Refusal::Unpaid);
    r.quiver.in = false;
    Check("unpaid: out of reach first", Take(r, r.quiver, false, config) == Refusal::OutOfReach);
    r.bow.spot = 10.0f;
    r.bow.in = true;
    Check("unpaid: the bow is still taken", Take(r, r.bow, true, config) == Refusal::None);
    Check("unpaid: it is said, not meant elsewhere", !MeantElsewhere(Refusal::Unpaid));
    // An arrow in the hand and the Ki gone before the string: not nocked, said once, the arrow kept;
    // with Ki again it nocks there.
    Archer a;
    a.bowInReach = true;
    a.grip[0] = true;
    a.Step();
    a.apart = 0.5f;
    a.quiverInReach = true;
    a.grip[1] = true;
    a.Step();
    a.quiverInReach = false;
    Check("unpaid: an arrow in the hand", a.last.arrow && a.last.stage == Stage::Ready);
    a.unpaid = true;
    a.Pull(0.1f, 300);
    a.Run(300);
    Check("unpaid: not nocked at the string", a.last.stage == Stage::Ready && a.last.arrow && !a.everRT);
    Check("unpaid: said once", a.events[static_cast<int>(Event::ArrowMissed)] == 1);
    a.unpaid = false;
    a.Run(50);
    Check("unpaid: Ki again, nocked", a.last.stage == Stage::Nocked);
}

// Bout 193: the game shot the drawn arrow by itself 4.1 s after RT went down, with the right
// grip still closed; the mod held RT 19.5 s and took the next arrow for a drawn one.
void TestGameShot() {
    {
        Archer a;
        a.Ready();
        a.Pull(0.65f, 300);
        Check("game shot: full draw", a.last.stage == Stage::Full && a.last.holdRT);
        a.Run(3000);
        Check("game shot: RT held, counted", a.last.holdRT && a.last.rtMs > 3000);
        a.gameShot = true;  // the launch hook saw Jin's arrow go
        a.Step();
        Check("game shot: the draw ends", a.last.event == Event::GameShot &&
                                              a.last.stage == Stage::Ready && !a.last.arrow);
        Check("game shot: RT up at once", !a.last.holdRT && a.last.rtMs == 0);
        Check("game shot: the bow stays", a.last.bow && a.last.holdLT);
        Check("game shot: how long, how far",
              a.last.heldMs > 3000 && Near(a.last.loosed, 1.0f, 1e-4f));
        Check("game shot: the grip still held keeps RB", a.last.takeRight);
        // The hand still closed goes back to the string: nothing is nocked or drawn.
        a.Pull(0.12f, 300);
        a.Pull(0.65f, 300);
        Check("game shot: no arrow, no nock, no RT",
              a.Count(Event::Nocked) == 1 && a.Count(Event::Drawing) == 1 && !a.last.holdRT &&
                  a.last.stage == Stage::Ready);
        a.grip[1] = false;
        a.Step();
        Check("game shot: letting go then shoots nothing",
              a.Count(Event::Loose) == 0 && a.Count(Event::Dropped) == 0 &&
                  a.Count(Event::LetDown) == 0 && !a.last.holdRT);
        // A new arrow from the quiver, nocked and drawn: the next shot is the player's.
        a.quiverInReach = true;
        a.grip[1] = true;
        a.Step();
        Check("game shot: a new arrow", a.last.event == Event::TookArrow && a.last.arrow);
        a.quiverInReach = false;
        a.Pull(0.12f, 300);
        a.Pull(0.65f, 300);
        Check("game shot: nocked and drawn again", a.Count(Event::Nocked) == 2 && a.last.holdRT);
        a.grip[1] = false;
        a.Step();
        Check("game shot: the next arrow leaves on the release", a.last.event == Event::Loose);
    }
    {
        // The player's own quick release keeps RT down to the least hold; the game's launch
        // that follows is that shot, not another.
        Archer a;
        a.Ready();
        a.Pull(0.35f, 33);
        a.grip[1] = false;
        a.Step();
        Check("own shot: loose", a.last.event == Event::Loose && a.last.holdRT);
        a.gameShot = true;
        a.Step();
        Check("own shot: its launch is no game shot", a.Count(Event::GameShot) == 0);
        a.Run(250);
        Check("own shot: RT up", !a.last.holdRT);
    }
    {
        // A launch while only nocked (RT never down) is not this arrow: nothing changes.
        Archer a;
        a.Ready();
        a.gameShot = true;
        a.Step();
        Check("nocked: a launch changes nothing",
              a.Count(Event::GameShot) == 0 && a.last.stage == Stage::Nocked && a.last.arrow);
    }
    {
        // Watched, the time alone never ends a draw: held 8 s, it is still the player's.
        Archer a;
        a.Ready();
        a.Pull(0.65f, 300);
        a.Run(8000);
        Check("watched: no shot without a launch",
              a.Count(Event::GameShot) == 0 && a.last.holdRT && a.last.arrow);
    }
    {
        // Without the launch hook, the hold limit stands for the shot.
        Archer a;
        a.launchWatched = false;
        a.Ready();
        a.Pull(0.65f, 300);
        a.Run(3600);
        Check("unwatched: still drawn before the limit", a.last.holdRT && a.last.arrow);
        a.Run(800);
        Check("unwatched: taken as shot past the limit",
              a.Count(Event::GameShot) == 1 && !a.last.holdRT && !a.last.arrow);
    }
    Check("game shot: the limit as measured", grips::kGameHoldMs >= 4087 &&
                                                  grips::kGameHoldMs <= 4106 &&
                                                  grips::kHoldWarnMs < grips::kGameHoldMs);
}

// Bouts 100-199: 509 of 518 refused presses (buzzed twice) were meant for the hilt, the
// scabbard or the gourd, in front of him; the bow and the quiver are reached behind him.
void TestMeantElsewhere() {
    {
        Archer a;
        a.quiverInReach = true;
        a.hiltFirst = true;
        a.grip[1] = true;
        a.Step();
        Check("hilt first: no arrow", a.last.event == Event::ArrowMissed && !a.last.arrow &&
                                          a.last.refusal == grips::Refusal::HiltFirst &&
                                          grips::MeantElsewhere(a.last.refusal));
    }
    {
        Archer a;
        a.bowInReach = true;
        a.grip[0] = true;
        a.Step();
        a.bowInReach = false;
        a.quiverInReach = true;
        a.quiverInFront = true;
        a.grip[1] = true;
        a.Step();
        Check("in front: no arrow, even with the bow",
              a.last.event == Event::ArrowMissed && a.last.refusal == grips::Refusal::InFront);
        // Not "reaching" for the quiver: the hand that then passes it takes nothing.
        a.quiverInFront = false;
        a.Run(100);
        Check("in front: no arrow taken on the way",
              !a.last.arrow && a.Count(Event::TookArrow) == 0);
        // Pressed short of it behind him, it is taken as the hand gets there (as before).
        a.grip[1] = false;
        a.quiverInReach = false;
        a.Step();
        a.grip[1] = true;
        a.Step();
        Check("short of it: out of reach", a.last.refusal == grips::Refusal::OutOfReach &&
                                               !grips::MeantElsewhere(a.last.refusal));
        a.quiverInReach = true;
        a.Step();
        Check("short of it: taken on arrival", a.last.event == Event::TookArrow);
    }
    {
        Archer a;
        a.bowInReach = true;
        a.bowInFront = true;
        a.grip[0] = true;
        a.Step();
        Check("bow in front: not taken", a.last.event == Event::BowMissed && !a.last.bow &&
                                             a.last.refusal == grips::Refusal::InFront);
    }
    Check("refusals meant elsewhere", grips::MeantElsewhere(grips::Refusal::ScabbardFirst) &&
                                          grips::MeantElsewhere(grips::Refusal::GourdFirst) &&
                                          grips::MeantElsewhere(grips::Refusal::SwordOutNear) &&
                                          !grips::MeantElsewhere(grips::Refusal::NotKnown) &&
                                          !grips::MeantElsewhere(grips::Refusal::SwordOut));
    Check("hilt first: in its reach", grips::HiltFirst(true, 12.0f, 40.0f));
    Check("hilt first: the quiver nearer wins", !grips::HiltFirst(true, 18.0f, 12.0f));
    Check("hilt first: not in its reach", !grips::HiltFirst(false, 12.0f, 40.0f));
    Check("hilt first: quiver not known", grips::HiltFirst(true, 12.0f, -1.0f));

    // The presses of bouts 100-199 (the "gadget spot" lines: the controller's grip, cm
    // forward, left and up of the belt for the quiver and of the chest for the bow), on Jin
    // at rest.
    namespace tg = tsv::torsogadgets;
    const tg::Body rest = tg::RestBody();
    const auto inFront = [&](tg::Anchor anchor, const float offset[3], const grips::Spot& spot,
                             bool bow) {
        float g[3];
        return tg::AnchorPoint(rest, anchor, offset, g) && grips::InFront(rest, spot, g, bow);
    };
    // Every arrow taken with the bow out, and the spot itself.
    const float arrows[][3] = {
        {-24.8f, -10.8f, 19.9f}, {-23.2f, -17.9f, 19.7f}, {-28.1f, -9.6f, 10.1f},
        {-15.3f, -17.8f, 3.7f},  {-26.1f, -11.6f, 23.6f}, {-17.4f, -22.5f, 21.2f},
        {-27.6f, -11.8f, 3.1f},  {-12.9f, -15.4f, 0.0f},  {-15.0f, -24.2f, 3.0f},
        {-32.5f, -14.8f, 5.8f},  {-1.5f, -12.4f, 19.7f},  {-17.5f, -25.1f, 24.9f},
        {-32.1f, -6.2f, 26.8f},  {-2.3f, -27.2f, 14.9f},  {-0.4f, -32.9f, 22.1f},
        {-17.7f, -11.1f, 13.6f},
    };
    int count = 0;
    for (const auto& p : arrows) {
        count += inFront(tg::Anchor::Belt, p, grips::kHipQuiver, false) ? 0 : 1;
    }
    Check("in front: every arrow taken is behind", count == static_cast<int>(std::size(arrows)));
    // Refused at the belly (the hilt missed), the middle of the hilt takes, and hilt presses
    // that took an arrow too.
    const float belly[][3] = {
        {17.0f, -11.5f, 10.0f}, {14.8f, -12.5f, 16.4f}, {22.0f, -4.4f, 22.2f},
        {5.8f, -0.3f, 29.8f},   {14.3f, -8.7f, 14.6f},  {6.5f, -11.4f, 28.1f},
    };
    count = 0;
    for (const auto& p : belly) {
        count += inFront(tg::Anchor::Belt, p, grips::kHipQuiver, false) ? 1 : 0;
    }
    Check("in front: the hilt presses", count == static_cast<int>(std::size(belly)));
    // The bow taken over the shoulder, and the spot itself.
    const float bows[][3] = {
        {-3.9f, 21.5f, 8.2f}, {5.1f, 25.1f, 22.6f}, {8.5f, 15.3f, 43.0f},
        {0.8f, 18.1f, 46.3f}, {-3.0f, 16.0f, 18.0f},
    };
    count = 0;
    for (const auto& p : bows) {
        count += inFront(tg::Anchor::Chest, p, grips::kBowSpot, true) ? 0 : 1;
    }
    Check("in front: every bow taken is behind", count == static_cast<int>(std::size(bows)));
    // Left presses at the scabbard and the hilt, and the one in front that took the bow.
    const float sword[][3] = {
        {20.3f, 18.9f, 15.0f}, {37.7f, 12.9f, -1.3f}, {16.9f, 15.0f, 10.2f},
        {19.5f, 21.0f, 4.4f},  {33.7f, 14.1f, 0.7f},
    };
    count = 0;
    for (const auto& p : sword) {
        count += inFront(tg::Anchor::Chest, p, grips::kBowSpot, true) ? 1 : 0;
    }
    Check("in front: the sword's left presses", count == static_cast<int>(std::size(sword)));
}

int main() {
    TestSwordOutTight();
    TestBowWaitsForSword();
    TestShot();
    TestQuickShot();
    TestLetDown();
    TestMisses();
    TestOrder();
    TestNoQuiver();
    TestUntracked();
    TestSpots();
    TestPlaces();
    TestConfig();
    TestString();
    TestGameShot();
    TestMeantElsewhere();
    TestUnpaid();
    std::printf("bow_grips_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
