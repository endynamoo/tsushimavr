// Offline checks for the gadgets on Jin's body (src/game/TorsoGadgets.h): the places, the
// settings, taking with the grips, what the sword and the bow keep, drinking at the mouth,
// throwing and putting back, the buttons the game gets, the hand's speed, the tool the game
// must take before RB, and the throw's aim along the hand.
//
//   build\bin\torso_gadgets_selftest.exe

#include <array>
#include <cmath>
#include <cstdio>
#include <string>

#include "game/TorsoGadgets.h"

namespace tg = tsv::torsogadgets;
using tg::Event;
using tg::Item;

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

int Index(Item item) { return static_cast<int>(item); }

// A player at 90 updates a second. Hands in the room in metres; the head at 1.6 m looking
// along -Z; the mouth where MouthPoint puts it.
struct Player {
    tg::Config config;
    tg::Gadgets machine;
    tg::Output last;
    uint64_t now = 1000;
    bool grip[2] = {};
    float hand[2][3] = {{-0.2f, 1.3f, -0.2f}, {0.2f, 1.3f, -0.2f}};
    float distance[2][tg::kItems] = {};
    bool known = true;
    bool busy[2] = {};
    bool swordFirst[2] = {};
    bool settled[2] = {true, true};
    bool bowHeld = false;
    bool bowPlace[2] = {};
    bool tracked = true;
    int count[tg::kItems] = {-1, -1, -1, -1, -1, -1, -1};
    bool unpaid[tg::kItems] = {};  // too little Ki for one
    int quickFire = -2;  // the game's tool, -2 not known
    bool follow = false;  // the game takes the tool asked for on the next update
    bool direct = false;  // the direct throw can be made (SmokeAtPointGame ThrowReady)
    int events[2][16] = {};
    int rbPresses = 0;
    int healPresses = 0;
    bool wasRB = false;
    bool wasHeal = false;
    float trig[2] = {};   // the player's LT, RT
    bool bowTrig[2] = {};  // the bow has that trigger

    Player() {
        config.on = true;
        Away(0);
        Away(1);
    }

    void Away(int side) {
        for (int i = 0; i < tg::kItems; ++i) {
            distance[side][i] = 60.0f;
        }
    }

    void At(int side, Item item, float cm = 5.0f) {
        Away(side);
        distance[side][Index(item)] = cm;
    }

    tg::Output Step(int ms = 11) {
        now += static_cast<uint64_t>(ms);
        tg::Input in;
        for (int side = 0; side < 2; ++side) {
            in.hand[side].grip = grip[side];
            in.hand[side].tracked = tracked;
            for (int k = 0; k < 3; ++k) {
                in.hand[side].position[k] = hand[side][k];
            }
            for (int i = 0; i < tg::kItems; ++i) {
                in.reach.distance[side][i] = distance[side][i];
            }
            in.reach.busy[side] = busy[side];
            in.reach.swordFirst[side] = swordFirst[side];
            in.reach.settled[side] = settled[side];
            in.bowPlace[side] = bowPlace[side];
        }
        in.reach.known = known;
        in.bowHeld = bowHeld;
        const float head[3] = {0.0f, 1.6f, 0.0f};
        const float q[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        tg::MouthPoint(head, q, in.mouth);
        in.mouthKnown = true;
        for (int i = 0; i < tg::kItems; ++i) {
            in.count[i] = count[i];
            in.unpaid[i] = unpaid[i];
        }
        in.now = now;
        in.quickFire = quickFire;
        in.direct = direct;
        in.trigger[0] = trig[0];
        in.trigger[1] = trig[1];
        in.bowTrigger[0] = bowTrig[0];
        in.bowTrigger[1] = bowTrig[1];
        last = machine.Update(config, in);
        if (follow && last.select >= 0) {
            quickFire = last.select;
        }
        for (int side = 0; side < 2; ++side) {
            ++events[side][static_cast<int>(last.hand[side].event)];
        }
        if (last.rb && !wasRB) {
            ++rbPresses;
        }
        if (last.heal && !wasHeal) {
            ++healPresses;
        }
        wasRB = last.rb;
        wasHeal = last.heal;
        return last;
    }

    void Wait(int ms) {
        for (int t = 0; t < ms; t += 11) {
            Step();
        }
    }

    // The hand moves `metres` along -Z (forward) in `ms`, in steps.
    void Swing(int side, float metres, int ms) {
        const int steps = ms / 11;
        for (int s = 0; s < steps; ++s) {
            hand[side][2] -= metres / static_cast<float>(steps);
            Step();
        }
    }

    int Count(int side, Event event) const { return events[side][static_cast<int>(event)]; }
};

void TestPlaces() {
    tg::Body body;
    body.chest[0] = 0.0f;
    body.chest[1] = 0.0f;
    body.chest[2] = 135.0f;
    body.hips[2] = 97.0f;
    float at[3];
    // The kunai: on the left forearm (bout 107), only with the wrist known.
    Check("place: no wrist, no kunai", !tg::PlacePoint(body, tg::kPlaces[Index(Item::Kunai)], at));
    // The gourd: on the belt, in front, to his right.
    const float gourdAhead = tg::kPlaces[Index(Item::Gourd)].offset[0];
    // Bout 121: where the owner's grip pressed for it, low on his right hip.
    tg::PlacePoint(body, tg::kPlaces[Index(Item::Gourd)], at);
    Check("place: gourd a little in front", at[0] > 0.0f && at[0] < 10.0f);
    Check("place: gourd to the right", at[1] < -20.0f);
    Check("place: gourd low on the hip", Near(at[2], 91.3f, 0.01f));

    // Turned 90 degrees to his left: the places turn with the chest.
    body.forward[0] = 0.0f;
    body.forward[1] = 1.0f;
    body.left[0] = -1.0f;
    body.left[1] = 0.0f;
    tg::PlacePoint(body, tg::kPlaces[Index(Item::Gourd)], at);
    Check("place: turned gourd ahead along +Y", Near(at[1], gourdAhead, 0.01f));
    Check("place: turned gourd right along +X",
          Near(at[0], -tg::kPlaces[Index(Item::Gourd)].offset[1], 0.01f));

    // Leaning forward 30 degrees: the chest places lean, the belt's stay level.
    const float s = std::sin(0.5236f), c = std::cos(0.5236f);
    body.forward[0] = c;
    body.forward[1] = 0.0f;
    body.forward[2] = -s;
    body.left[0] = 0.0f;
    body.left[1] = 1.0f;
    body.left[2] = 0.0f;
    body.up[0] = s;
    body.up[1] = 0.0f;
    body.up[2] = c;
    tg::PlacePoint(body, tg::kPlaces[Index(Item::Gourd)], at);
    Check("place: leaning, the gourd stays level", Near(at[2], 91.3f, 0.01f));
    Check("place: leaning, the gourd as far ahead", Near(at[0], gourdAhead, 0.01f));

    // Bent right over (the chest's forward straight down): the belt still has a heading.
    body.forward[0] = 0.0f;
    body.forward[2] = -1.0f;
    body.up[0] = 1.0f;
    body.up[2] = 0.0f;
    tg::PlacePoint(body, tg::kPlaces[Index(Item::Gourd)], at);
    Check("place: bent over, the gourd ahead", Near(at[0], gourdAhead, 0.01f) && std::isfinite(at[1]));

    // A place is its offset in its anchor's frame (AnchorPoint, which the bow's and the
    // quivers' spots use too).
    for (int i = 0; i < tg::kItems; ++i) {
        float viaPlace[3], viaAnchor[3];
        const bool a = tg::PlacePoint(body, tg::kPlaces[i], viaPlace);
        const bool b =
            tg::AnchorPoint(body, tg::kPlaces[i].anchor, tg::kPlaces[i].offset, viaAnchor);
        Check("place: the same as its anchor's point",
              a == b && (!a || tg::Distance(viaPlace, viaAnchor) < 1e-4f));
    }

    // At rest (RestBody, as logged in bouts 98 to 100): the gourd 25 cm in front of the hips,
    // 20 to their right, at the belt; the kunai in front of the chest, high, at its middle.
    // (Bout 106: all of them moved to his right, away from the hilt.)
    {
        const tg::Body rest = tg::RestBody();
        float gourd[3];
        tg::PlacePoint(rest, tg::kPlaces[Index(Item::Gourd)], gourd);
        Check("place: at rest, the gourd at (10.7, -23.3, 92.3)",
              Near(gourd[0], 10.7f, 1e-3f) && Near(gourd[1], -23.3f, 1e-3f) &&
                  Near(gourd[2], 92.3f, 1e-3f));
        Check("place: at rest, the eye above the chest and in front of it",
              tg::kRestEye[2] > rest.chest[2] + 30.0f && tg::kRestEye[0] > rest.chest[0]);
    }

    // The forearm: only with the wrist.
    Check("place: no wrist, no darts",
          !tg::PlacePoint(body, tg::kPlaces[Index(Item::Darts)], at));
    body.wristKnown = true;
    body.wrist[0] = 30.0f;
    body.wrist[1] = 10.0f;
    body.wrist[2] = 110.0f;
    Check("place: darts behind the left wrist",
          tg::PlacePoint(body, tg::kPlaces[Index(Item::Darts)], at) && Near(at[0], 22.0f, 0.01f));

    // The map keeps its places apart; the gourd, the kunai, the sticky and the smoke bombs
    // are built.
    int built = 0;
    for (int i = 0; i < tg::kItems; ++i) {
        built += tg::kPlaces[i].built ? 1 : 0;
        Check("place: in the order of the items", tg::kPlaces[i].item == static_cast<Item>(i));
    }
    Check("place: four are built", built == 4 && tg::kPlaces[Index(Item::Gourd)].built &&
                                       tg::kPlaces[Index(Item::Kunai)].built &&
                                       tg::kPlaces[Index(Item::Sticky)].built &&
                                       tg::kPlaces[Index(Item::Smoke)].built &&
                                       !tg::kPlaces[Index(Item::Powder)].built);
    // Built places in front, at least 15 cm apart from each other (the reach is 12).
    body = tg::Body();
    body.chest[2] = 135.0f;
    body.hips[2] = 97.0f;
    float points[tg::kItems][3];
    for (int i = 0; i < tg::kItems; ++i) {
        tg::PlacePoint(body, tg::kPlaces[i], points[i]);
    }
    bool apart = true, front = true;
    for (int i = 0; i < tg::kItems; ++i) {
        if (!tg::kPlaces[i].built || tg::kPlaces[i].anchor == tg::Anchor::Wrist) {
            continue;  // a forearm's place moves with the arm
        }
        front = front && points[i][0] > 10.0f;
        for (int j = i + 1; j < tg::kItems; ++j) {
            // 2026-12-14: the gourd and the two bombs side by side on the belt, about 12 cm
            // apart, each bomb's reach two thirds of the base (TorsoGadgets.h PlaceReach).
            if (tg::kPlaces[j].built && tg::Distance(points[i], points[j]) < 11.0f) {
                apart = false;
            }
        }
    }
    // Bout 121: where the owner reaches, not all in front any more (the smoke bomb is over
    // his right shoulder); all on his right, away from the hilt.
    (void)front;
    Check("place: the built ones on his right", [&] {
        for (int i = 0; i < tg::kItems; ++i) {
            if (tg::kPlaces[i].built && tg::kPlaces[i].anchor != tg::Anchor::Wrist &&
                !(points[i][1] < -2.0f)) {
                return false;
            }
        }
        return true;
    }());
    Check("place: the built ones apart", apart);
    tg::PlacePoint(body, tg::kPlaces[Index(Item::Sticky)], at);
    // 2026-12-14 (the owner): from the right hip going left, the gourd, the smoke bomb, the
    // sticky bomb, all on the belt at the gourd's height.
    float gourd[3];
    tg::PlacePoint(body, tg::kPlaces[Index(Item::Gourd)], gourd);
    tg::PlacePoint(body, tg::kPlaces[Index(Item::Sticky)], at);
    Check("place: the sticky bomb on the belt, front right", at[1] < -2.0f && at[0] > 10.0f &&
                                                                 std::fabs(at[2] - gourd[2]) < 2.0f);
    float smoke[3];
    tg::PlacePoint(body, tg::kPlaces[Index(Item::Smoke)], smoke);
    Check("place: the smoke bomb on the belt between them", gourd[1] < smoke[1] && smoke[1] < at[1] &&
                                                                 std::fabs(smoke[2] - gourd[2]) < 2.0f);
}

void TestConfig() {
    const float none[1] = {};
    tg::Config config = tg::Parse(false, none, 0);
    Check("config: off without the file", !config.on);
    config = tg::Parse(true, none, 0);
    Check("config: on with the file", config.on);
    Check("config: defaults", config.reach == 12.0f && config.throwSpeed == 1.2f &&
                                  config.heal == tg::HealButton::Down && config.mouthRadius == 14.0f &&
                                  config.aim && config.keepDegrees == 12.0f &&
                                  config.selectMs == 150);
    const float numbers[5] = {18.0f, 2.5f, 0.8f, 2.0f, 20.0f};
    config = tg::Parse(true, numbers, 5);
    Check("config: read (the 3rd number is ignored)", config.reach == 18.0f && config.throwSpeed == 2.5f &&
                              config.heal == tg::HealButton::Left && config.mouthRadius == 20.0f);
    const float wrong[7] = {200.0f, 0.0f, -1.0f, 7.0f, 1.0f, 2.0f, 60.0f};
    config = tg::Parse(true, wrong, 7);
    Check("config: out of range keeps the defaults",
          config.reach == 12.0f && config.throwSpeed == 1.2f &&
              config.heal == tg::HealButton::Down && config.mouthRadius == 14.0f && config.aim &&
              config.keepDegrees == 12.0f);
    const float aim[7] = {12.0f, 1.2f, 0.5f, 0.0f, 14.0f, 0.0f, 0.0f};
    config = tg::Parse(true, aim, 7);
    Check("config: the game's aim, nothing kept", !config.aim && config.keepDegrees == 0.0f);
    Check("config: the direct throw by default", config.direct);
    const float old[10] = {12.0f, 1.2f, 0.5f, 1.0f, 14.0f, 1.0f, 12.0f, 14.0f, 120.0f, 0.0f};
    config = tg::Parse(true, old, 10);
    Check("config: 10th number 0, the game's RB throw", !config.direct);
    const float odd[10] = {12.0f, 1.2f, 0.5f, 1.0f, 14.0f, 1.0f, 12.0f, 14.0f, 120.0f, 0.5f};
    config = tg::Parse(true, odd, 10);
    Check("config: 10th number neither 0 nor 1 keeps it", config.direct);
    Check("config: names", tg::HealButtonName(tg::HealButton::Left)[0] == 'D');
}

void TestMath() {
    // The mouth: below and in front of the head, also with the head turned.
    const float head[3] = {1.0f, 1.6f, 2.0f};
    const float ahead[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float mouth[3];
    tg::MouthPoint(head, ahead, mouth);
    Check("mouth: below", Near(mouth[1], 1.51f, 0.001f));
    Check("mouth: in front", Near(mouth[2], 1.93f, 0.001f) && Near(mouth[0], 1.0f, 0.001f));
    // Turned 90 degrees to the left (about +Y): forward (-Z) becomes -X.
    const float h = std::sqrt(0.5f);
    const float left[4] = {0.0f, h, 0.0f, h};
    tg::MouthPoint(head, left, mouth);
    Check("mouth: turned left", Near(mouth[0], 0.93f, 0.001f) && Near(mouth[2], 2.0f, 0.001f));

    // A throw's line against the view.
    float right = 0.0f, up = 0.0f;
    const float view[3] = {0.0f, 0.0f, -1.0f};
    const float straight[3] = {0.0f, 0.0f, -1.0f};
    tg::ThrowAngles(straight, view, &right, &up);
    Check("angles: straight", Near(right, 0.0f, 0.01f) && Near(up, 0.0f, 0.01f));
    const float toRight[3] = {1.0f, 0.0f, -1.0f};
    tg::ThrowAngles(toRight, view, &right, &up);
    Check("angles: 45 right", Near(right, 45.0f, 0.01f));
    const float rising[3] = {0.0f, 1.0f, -1.0f};
    tg::ThrowAngles(rising, view, &right, &up);
    Check("angles: 45 up", Near(up, 45.0f, 0.01f) && Near(right, 0.0f, 0.01f));
    const float behind[3] = {-0.1f, 0.0f, 1.0f};
    tg::ThrowAngles(behind, view, &right, &up);
    Check("angles: behind wraps", right < -170.0f && right >= -180.0f);

    // The hand's speed: 3 m/s forward, then stopping; the fastest still counts just after.
    tg::Motion motion;
    float p[3] = {0.0f, 1.0f, 0.0f};
    uint64_t t = 1000;
    float dir[3];
    Check("motion: nothing yet", motion.Peak(t, dir) == 0.0f);
    for (int i = 0; i < 20; ++i) {
        motion.Add(p, t);
        p[2] -= 0.033f;
        t += 11;
    }
    float speed = motion.Peak(t - 11, dir);
    Check("motion: 3 m/s", Near(speed, 3.0f, 0.15f));
    Check("motion: forward", Near(dir[2], -1.0f, 0.01f));
    for (int i = 0; i < 5; ++i) {  // stopped for 55 ms
        motion.Add(p, t);
        t += 11;
    }
    speed = motion.Peak(t - 11, dir);
    Check("motion: the fastest still counts 55 ms later", speed > 2.5f);
    for (int i = 0; i < 20; ++i) {
        motion.Add(p, t);
        t += 11;
    }
    speed = motion.Peak(t - 11, dir);
    Check("motion: forgotten after the window", speed < 0.1f);
}

void TestTakeAndDrink() {
    Player player;
    // Coming near the gourd with the left hand: one tick; a second update there, none.
    player.At(0, Item::Gourd, 8.0f);
    player.Step();
    Check("near: tick", player.last.hand[0].event == Event::Near &&
                            player.last.hand[0].item == Item::Gourd);
    player.Step();
    Check("near: once", player.Count(0, Event::Near) == 1);
    player.Away(0);
    player.Step();
    player.At(0, Item::Gourd, 8.0f);
    player.Step();
    Check("near: again after leaving", player.Count(0, Event::Near) == 2);

    // The right hand may take the gourd too (its own RT heals): RG takes it, LG then cannot.
    player.At(1, Item::Gourd, 6.0f);
    player.Step();
    player.grip[1] = true;
    player.Step();
    Check("gourd: RG takes it", player.last.hand[1].held == Item::Gourd);
    player.hand[1][0] = 0.02f;
    player.hand[1][1] = 1.52f;
    player.hand[1][2] = -0.10f;
    player.Step();
    player.trig[1] = 1.0f;
    player.Step();
    Check("gourd: RT heals the right hand's gourd", player.healPresses == 1 &&
                                                       player.last.keepTrigger[1] &&
                                                       !player.last.keepTrigger[0]);
    player.trig[0] = 1.0f;
    player.Step();
    Check("gourd: LT is not the right hand's gourd's", !player.last.keepTrigger[0]);
    player.trig[0] = player.trig[1] = 0.0f;
    player.grip[1] = false;
    player.hand[1][0] = 0.2f;
    player.hand[1][1] = 1.3f;
    player.hand[1][2] = -0.2f;
    player.Away(1);
    player.Step();
    player.Wait(1100);  // past the heal gap
    const int healsBefore = player.healPresses;

    // LG takes it.
    player.grip[0] = true;
    player.Step();
    Check("take: LG took the gourd", player.last.hand[0].event == Event::Took &&
                                         player.last.hand[0].held == Item::Gourd);
    Check("take: the grip is taken", player.last.hand[0].take);

    // To the mouth (the head at 1.6 m, the mouth 9 cm down and 7 forward).
    player.hand[0][0] = 0.02f;
    player.hand[0][1] = 1.52f;
    player.hand[0][2] = -0.10f;
    player.Step();
    Check("drink: at the mouth", player.last.hand[0].event == Event::AtMouth);
    Check("drink: how far", player.last.hand[0].mouth < 5.0f);
    Check("drink: RT is the gourd's there", player.last.keepTrigger[0]);
    player.Wait(800);
    Check("drink: held there alone heals nothing", player.Count(0, Event::Drank) == 0 &&
                                                       player.healPresses == healsBefore);
    // RT pressed: one heal.
    player.trig[0] = 1.0f;
    player.Step();
    Check("drink: RT heals", player.Count(0, Event::Drank) == 1 && player.healPresses == healsBefore + 1);
    Check("drink: RT kept from the game", player.last.keepTrigger[0] && player.last.triggerHeldBack[0]);
    player.Wait(300);
    Check("drink: held RT is one press", player.Count(0, Event::Drank) == 1);
    Check("drink: the heal is let go", !player.last.heal);
    // A wavering trigger is still one press (down from 0.6, up below 0.3).
    player.trig[0] = 0.4f;
    player.Step();
    player.trig[0] = 0.8f;
    player.Step();
    Check("drink: wavering is one press", player.Count(0, Event::Drank) == 1);
    // Let go and press again too soon: no second heal.
    player.trig[0] = 0.0f;
    player.Step();
    player.trig[0] = 1.0f;
    player.Step();
    Check("drink: too soon", player.Count(0, Event::Drank) == 2 && player.healPresses == healsBefore + 1);
    player.trig[0] = 0.0f;
    player.Wait(1100);
    player.trig[0] = 1.0f;
    player.Step();
    Check("drink: after the gap", player.healPresses == healsBefore + 2);
    // Away from the mouth with RT still down: still kept until let go.
    player.hand[0][1] = 1.2f;
    player.Step();
    Check("drink: left the mouth", player.Count(0, Event::LeftMouth) == 1);
    Check("drink: RT stays kept until let go", player.last.keepTrigger[0]);
    player.trig[0] = 0.0f;
    player.Step();
    Check("drink: RT free again", !player.last.keepTrigger[0]);
    // RT away from the mouth heals nothing and reaches the game.
    player.trig[0] = 1.0f;
    player.Step();
    Check("drink: RT elsewhere is the game's", !player.last.keepTrigger[0] && player.healPresses == healsBefore + 2);
    player.trig[0] = 0.0f;
    player.Step();
    // The bow has RT: the gourd neither heals nor keeps it.
    player.hand[0][1] = 1.52f;
    player.Step();
    player.bowTrig[0] = true;
    player.trig[0] = 1.0f;
    player.Wait(1100);
    Check("drink: the bow comes first", !player.last.keepTrigger[0] &&
                                            player.Count(0, Event::Drank) == 3);
    player.bowTrig[0] = false;
    player.trig[0] = 0.0f;
    player.Step();
    // Let go: put back, no RB.
    player.grip[0] = false;
    player.Step();
    Check("drink: put back", player.last.hand[0].event == Event::PutBack &&
                                 player.last.hand[0].held == Item::None && !player.last.hand[0].take);
    Check("drink: no RB from the gourd", player.rbPresses == 0);
}

// Too little Ki for one (GadgetKi.h): it is there, but the grip takes nothing, says so once, and is
// kept from the game; let go, nothing is thrown.
void TestUnpaid() {
    Player player;
    player.unpaid[Index(Item::Sticky)] = true;
    player.At(0, Item::Sticky, 6.0f);
    player.Step();
    Check("unpaid: still there (the tick)", player.last.hand[0].event == Event::Near);
    player.grip[0] = true;
    player.Step();
    Check("unpaid: not taken, said", player.last.hand[0].event == Event::Dry &&
                                         player.last.hand[0].item == Item::Sticky &&
                                         player.last.hand[0].held == Item::None && player.last.hand[0].take);
    player.Step();
    Check("unpaid: said once", player.last.hand[0].event == Event::None && player.last.hand[0].take);
    player.Swing(0, 3.0f, 110);
    player.grip[0] = false;
    player.Step();
    player.Wait(400);
    Check("unpaid: nothing thrown", player.Count(0, Event::Thrown) == 0 && player.rbPresses == 0);
    player.unpaid[Index(Item::Sticky)] = false;
    player.At(0, Item::Sticky, 6.0f);
    player.Step();
    player.grip[0] = true;
    player.Step();
    Check("unpaid: Ki again, taken", player.last.hand[0].event == Event::Took);
}

void TestThrow() {
    Player player;
    player.At(0, Item::Sticky, 6.0f);
    player.Step();
    player.grip[0] = true;  // the left hand may take a bomb (the kunai, on its own forearm, not)
    player.Step();
    Check("throw: LG took a sticky bomb", player.last.hand[0].event == Event::Took &&
                                              player.last.hand[0].held == Item::Sticky);
    // A slow move and a let-go: put back, no RB.
    player.Swing(0, 0.05f, 110);
    player.grip[0] = false;
    player.Step();
    Check("throw: slow is put back", player.last.hand[0].event == Event::PutBack &&
                                         player.last.hand[0].speed < 1.0f);
    player.Wait(100);
    Check("throw: no RB for a put-back", player.rbPresses == 0);

    // A real throw: 0.4 m in 110 ms forward, let go at the end.
    player.At(1, Item::Kunai, 6.0f);
    player.Step();
    player.grip[1] = true;
    player.Step();
    Check("throw: RG took a kunai", player.last.hand[1].held == Item::Kunai);
    player.Swing(1, 0.4f, 110);
    player.grip[1] = false;
    player.Step();
    Check("throw: thrown", player.last.hand[1].event == Event::Thrown);
    Check("throw: its speed", player.last.hand[1].speed > 3.0f);
    Check("throw: straight at the view", Near(player.last.hand[1].right, 0.0f, 1.0f));
    Check("throw: RB at once", player.last.rb && player.rbPresses == 1);
    player.Wait(200);
    Check("throw: RB let go", !player.last.rb);

    // Two throws close together: two presses, one after the other.
    player.At(0, Item::Sticky, 6.0f);  // the kunai is the right hand's
    player.At(1, Item::Kunai, 6.0f);
    player.Step();
    player.grip[0] = player.grip[1] = true;
    player.Step();
    for (int s = 0; s < 10; ++s) {
        player.hand[0][2] -= 0.04f;
        player.hand[1][2] -= 0.04f;
        player.Step();
    }
    player.grip[0] = player.grip[1] = false;
    player.Step();
    Check("throw: both thrown", player.Count(0, Event::Thrown) == 1 &&
                                    player.Count(1, Event::Thrown) == 2);
    player.Wait(400);
    Check("throw: two more presses", player.rbPresses == 3);

    // Not tracked when let go, right after a fast swing: a kunai is still thrown (the owner,
    // 2026-12-15: "no dud throws"), on the last tracked speed and line.
    player.At(1, Item::Kunai, 6.0f);
    player.Step();
    player.grip[1] = true;
    player.Step();
    player.Swing(1, 0.4f, 110);
    player.tracked = false;
    player.Step();
    player.grip[1] = false;
    player.Step();
    Check("throw: a kunai let go untracked is thrown", player.last.hand[1].event == Event::Thrown &&
                                                          !player.last.hand[1].tracked &&
                                                          player.last.hand[1].speed > 3.0f);
    player.tracked = true;
    player.Wait(400);

    // A bomb let go untracked is still put back (only the kunai changed).
    player.At(0, Item::Sticky, 6.0f);
    player.Step();
    player.grip[0] = true;
    player.Step();
    player.Swing(0, 0.4f, 110);
    player.tracked = false;
    player.grip[0] = false;
    player.Step();
    Check("throw: a bomb let go untracked is put back", player.last.hand[0].event == Event::PutBack);
    player.tracked = true;
    player.Wait(400);

    // A late let-go: the grip opens 250 ms after the fast part of the throw: still thrown
    // (at 200 ms of window it was put back, a dud).
    player.At(1, Item::Kunai, 6.0f);
    player.Step();
    player.grip[1] = true;
    player.Step();
    player.Swing(1, 0.4f, 110);
    player.Wait(250);
    player.grip[1] = false;
    player.Step();
    Check("throw: a late let-go still throws the kunai", player.last.hand[1].event == Event::Thrown);
    player.Wait(400);

    // A kunai let go slowly drops (never put back).
    player.At(1, Item::Kunai, 6.0f);
    player.Step();
    player.grip[1] = true;
    player.Step();
    player.Wait(500);
    player.grip[1] = false;
    player.Step();
    Check("throw: a kunai let go slowly drops", player.last.hand[1].event == Event::Dropped &&
                                                   player.last.hand[1].item == Item::Kunai &&
                                                   player.last.hand[1].held == Item::None);
    Check("throw: no RB for a drop", player.last.press == tg::Press::None);
    player.Wait(400);

    // None left (the owner, 2026-12-05: "must not be grabbable, until he gets more"): the
    // place is not there. Nothing taken, no tick, and the grip still reaches the game.
    player.count[Index(Item::Kunai)] = 0;
    player.Step();
    Check("none left: no tick", player.last.hand[1].event == Event::None);
    player.grip[1] = true;
    player.Step();
    Check("none left: not taken", player.last.hand[1].event == Event::None &&
                                      player.last.hand[1].held == Item::None &&
                                      !player.last.hand[1].take);
    player.Swing(1, 0.4f, 110);
    player.grip[1] = false;
    player.Step();
    player.Wait(200);
    Check("none left: nothing thrown",
          player.rbPresses == 5 && player.Count(1, Event::Thrown) == 4 &&
              player.Count(1, Event::Dry) == 0);
    // More picked up: there again.
    player.count[Index(Item::Kunai)] = 2;
    player.Step();
    Check("more: a tick again", player.last.hand[1].event == Event::Near);
    player.grip[1] = true;
    player.Step();
    Check("more: taken again", player.last.hand[1].event == Event::Took &&
                                   player.last.hand[1].held == Item::Kunai);
    player.grip[1] = false;
    player.Step();
    // Another hand's thing with none left holds no press back either (Miss::OtherHand).
    player.count[Index(Item::Kunai)] = 0;
    player.At(0, Item::Kunai, 5.0f);
    player.Step();
    player.grip[0] = true;
    player.Step();
    Check("none left: the other hand's press reaches the game",
          !player.last.hand[0].take && player.last.hand[0].event == Event::None);
    player.grip[0] = false;
    player.Step();
    player.count[Index(Item::Kunai)] = -1;
}

// The owner, 2026-12-06: "All gadgets need to be dejanked and release/trigger when you let go
// of the grip button. Right now it happens very delayed for all gadgets." The old way waited
// up to selectMs (150) for a tool the game never took (bouts b181 and live2: RB 156 to 157 ms
// after the let-go, "the game did NOT take the tool in time"), then held RB for 90 ms before the
// game's own throw animation. The direct throw is thrown on the let-go's own update: nothing to
// select, no RB.
void TestDirect() {
    const Item kinds[3] = {Item::Kunai, Item::Sticky, Item::Smoke};
    for (const Item item : kinds) {
        Player player;
        player.direct = true;
        player.quickFire = 0;  // the game's tool Arrow, as every bout logged it
        player.At(1, item, 6.0f);
        player.Step();
        player.grip[1] = true;
        player.Step();
        const std::string name = std::string("direct ") + tg::Noun(item);
        Check((name + ": taken").c_str(), player.last.hand[1].held == item);
        player.Swing(1, 0.4f, 110);
        player.grip[1] = false;
        player.Step();
        Check((name + ": thrown on the let-go's own update").c_str(),
              player.last.hand[1].event == Event::Thrown && player.last.hand[1].direct);
        Check((name + ": its line and speed").c_str(),
              player.last.hand[1].speed > 3.0f && player.last.hand[1].dir[2] < -0.9f);
        Check((name + ": nothing selected, no RB").c_str(),
              player.last.select < 0 && !player.last.rb && player.last.press == tg::Press::None);
        player.Wait(400);
        Check((name + ": no RB, ever").c_str(), player.rbPresses == 0);
    }
    {
        // A slow let-go of a kunai drops it (not put back, not thrown).
        Player player;
        player.direct = true;
        player.At(1, Item::Kunai, 6.0f);
        player.Step();
        player.grip[1] = true;
        player.Step();
        player.Swing(1, 0.02f, 110);
        player.grip[1] = false;
        player.Step();
        Check("direct: slow kunai drops", player.last.hand[1].event == Event::Dropped &&
                                              !player.last.hand[1].direct);
    }
    {
        // Both hands at once: two direct throws, no RB.
        Player player;
        player.direct = true;
        player.At(0, Item::Sticky, 6.0f);
        player.At(1, Item::Kunai, 6.0f);
        player.Step();
        player.grip[0] = player.grip[1] = true;
        player.Step();
        for (int s = 0; s < 10; ++s) {
            player.hand[0][2] -= 0.04f;
            player.hand[1][2] -= 0.04f;
            player.Step();
        }
        player.grip[0] = player.grip[1] = false;
        player.Step();
        Check("direct: both hands", player.last.hand[0].direct && player.last.hand[1].direct);
        player.Wait(300);
        Check("direct: both hands, no RB", player.rbPresses == 0);
    }
    {
        // The game made nothing for it: thrown the old way after all (RB at once, its tool not
        // known here).
        Player player;
        player.direct = true;
        player.machine.Fallback(tg::kAmmoKunai);
        player.Step();
        Check("direct: the fallback presses RB", player.last.rb && player.rbPresses == 1 &&
                                                     player.last.pressAmmo == tg::kAmmoKunai);
    }
    {
        // torso_gadgets.txt's 10th number 0: the old way, and how late it is when the game
        // never takes the tool (every bout so far): RB selectMs after the let-go.
        Player player;
        player.direct = true;
        player.config.direct = false;
        player.quickFire = 0;
        player.At(1, Item::Kunai, 6.0f);
        player.Step();
        player.grip[1] = true;
        player.Step();
        player.Swing(1, 0.4f, 110);
        player.grip[1] = false;
        player.Step();
        const uint64_t letGo = player.now;
        Check("old way: thrown, not direct", player.last.hand[1].event == Event::Thrown &&
                                                 !player.last.hand[1].direct &&
                                                 player.last.select == tg::kAmmoKunai);
        uint64_t pressed = 0;
        for (int t = 0; t < 40 && !pressed; ++t) {
            player.Step();
            if (player.last.press != tg::Press::None) pressed = player.now;
        }
        Check("old way: RB only after the 150 ms wait for the tool",
              pressed >= letGo + player.config.selectMs &&
                  player.last.press == tg::Press::TimedOut);
    }
    {
        // Not ready (the game's code not found): the old way.
        Player player;
        player.At(1, Item::Smoke, 6.0f);
        player.Step();
        player.grip[1] = true;
        player.Step();
        player.Swing(1, 0.4f, 110);
        player.grip[1] = false;
        player.Step();
        Check("not ready: the old way", player.last.hand[1].event == Event::Thrown &&
                                            !player.last.hand[1].direct && player.last.rb);
    }
}

void TestCounts() {
    Check("counts: craft items", tg::CraftKind(Item::Kunai) == 15 &&
                                     tg::CraftKind(Item::Smoke) == 16 &&
                                     tg::CraftKind(Item::Sticky) == 17 &&
                                     tg::CraftKind(Item::Gourd) == -1);
    Check("counts: none left is not on him", !tg::OnHim(0) && tg::OnHim(1) && tg::OnHim(-1));
    tg::CountWatch watch;
    int was = 0;
    Check("counts: the first reading", watch.Update(Item::Kunai, 3, &was) ==
                                           tg::CountChange::First);
    Check("counts: the same", watch.Update(Item::Kunai, 3, &was) == tg::CountChange::None);
    Check("counts: one thrown", watch.Update(Item::Kunai, 2, &was) == tg::CountChange::Other &&
                                    was == 3);
    Check("counts: the last thrown", watch.Update(Item::Kunai, 0, &was) ==
                                         tg::CountChange::Hidden);
    Check("counts: still none", watch.Update(Item::Kunai, 0, &was) == tg::CountChange::None);
    Check("counts: picked up", watch.Update(Item::Kunai, 1, &was) == tg::CountChange::Shown &&
                                   was == 0);
    Check("counts: not known is shown", watch.Update(Item::Kunai, 0, &was) ==
                                                tg::CountChange::Hidden &&
                                            watch.Update(Item::Kunai, -1, &was) ==
                                                tg::CountChange::Shown);
    Check("counts: each thing its own", watch.Update(Item::Smoke, 0, &was) ==
                                            tg::CountChange::First);
}

void TestWhoComesFirst() {
    // The sword's reach: the grip is the sword's.
    Player player;
    player.At(1, Item::Kunai, 5.0f);
    player.busy[1] = true;
    player.Step();
    Check("first: no tick in the sword's reach", player.Count(1, Event::Near) == 0);
    player.grip[1] = true;
    player.Step();
    Check("first: the sword's", player.last.hand[1].event == Event::Missed &&
                                    player.last.hand[1].miss == tg::Miss::Sword &&
                                    !player.last.hand[1].take);
    player.grip[1] = false;
    player.busy[1] = false;
    player.Step();

    // The bow held: neither hand.
    player.bowHeld = true;
    player.At(0, Item::Kunai, 5.0f);
    player.grip[0] = player.grip[1] = true;
    player.Step();
    Check("first: the bow's", !player.last.hand[0].take && !player.last.hand[1].take);
    player.grip[0] = player.grip[1] = false;
    player.bowHeld = false;
    player.Step();

    // The quiver's reach: the right hand's grip is the bow's.
    player.bowPlace[1] = true;
    player.At(1, Item::Gourd, 5.0f);
    player.grip[1] = true;
    player.Step();
    Check("first: the quiver's", !player.last.hand[1].take);
    player.grip[1] = false;
    player.bowPlace[1] = false;
    player.Step();

    // Not known (the pose stopped): nothing is taken.
    player.known = false;
    player.grip[1] = true;
    player.Step();
    Check("first: not known", !player.last.hand[1].take);
    player.grip[1] = false;
    player.known = true;
    player.Step();

    // A grip already held when the hand reaches a place: no take until it is pressed again.
    player.Away(1);
    player.grip[1] = true;
    player.Step();
    player.At(1, Item::Kunai, 5.0f);
    player.Step();
    Check("first: a held grip does not take", !player.last.hand[1].take);
    player.grip[1] = false;
    player.Step();

    // Out of reach: the grip is the game's.
    player.At(1, Item::Kunai, 16.0f);
    player.grip[1] = true;
    player.Step();
    Check("first: out of reach, kept from the game (bout 112)", player.last.hand[1].take &&
                                                                   !player.machine.taken(1));
    player.grip[1] = false;
    player.Step();

    // Two places in reach: the nearer.
    player.Away(1);
    player.distance[1][Index(Item::Kunai)] = 9.0f;
    player.distance[1][Index(Item::Gourd)] = 7.0f;
    player.grip[1] = true;
    player.Step();
    Check("first: the nearer place", player.last.hand[1].held == Item::Gourd);
    player.grip[1] = false;
    player.Step();

    // A place on the map that is not built: the grip is the game's.
    player.At(1, Item::Powder, 3.0f);
    player.grip[1] = true;
    player.Step();
    Check("first: not built", !player.last.hand[1].take && player.Count(1, Event::Took) == 1);
    player.grip[1] = false;
    player.Step();

    // A held thing stays held if the sword's reach comes to it.
    player.At(1, Item::Kunai, 5.0f);
    player.grip[1] = true;
    player.Step();
    player.busy[1] = true;
    player.Step();
    Check("first: held through the sword's reach", player.last.hand[1].held == Item::Kunai);
    player.grip[1] = false;
    player.Step();
}

void TestTools() {
    Check("tools: the kunai's", tg::QuickFireAmmo(Item::Kunai) == 18);
    Check("tools: the smoke bomb's", tg::QuickFireAmmo(Item::Smoke) == 19);
    Check("tools: the sticky bomb's", tg::QuickFireAmmo(Item::Sticky) == 20);
    Check("tools: none for the gourd and the black powder bomb",
          tg::QuickFireAmmo(Item::Gourd) == -1 && tg::QuickFireAmmo(Item::Powder) == -1);
    Check("tools: names", std::string(tg::AmmoName(18)) == "ThrowingDagger" &&
                              std::string(tg::AmmoName(19)) == "SmokeBomb" &&
                              std::string(tg::AmmoName(20)) == "StickyBomb" &&
                              std::string(tg::AmmoName(21)) == "FireBlade" &&
                              std::string(tg::AmmoName(-1)) == "none" &&
                              std::string(tg::AmmoName(31)) == "?");
}

// Throws one `item` with the right hand, 0.4 m forward in 110 ms.
void ThrowOne(Player& player, Item item) {
    player.At(1, item, 5.0f);
    player.Step();
    player.grip[1] = true;
    player.Step();
    player.Swing(1, 0.4f, 110);
    player.grip[1] = false;
}

void TestSelect() {
    // The game's tool known and right: RB at once, "selected".
    Player player;
    player.quickFire = 20;
    ThrowOne(player, Item::Sticky);
    player.Step();
    Check("select: thrown", player.last.hand[1].event == Event::Thrown &&
                                player.last.hand[1].item == Item::Sticky);
    Check("select: already the tool", player.last.press == tg::Press::Selected &&
                                          player.last.pressAmmo == 20 && player.last.rb &&
                                          player.last.waited == 0);
    player.Wait(200);

    // Another tool selected: RB waits while the tool is asked for, then goes down.
    player.quickFire = 18;
    ThrowOne(player, Item::Smoke);
    player.Step();
    Check("select: asks for the smoke bomb", player.last.select == 19 && !player.last.rb &&
                                                 player.last.press == tg::Press::None);
    player.Step();
    Check("select: still waiting", player.last.select == 19 && !player.last.rb);
    player.quickFire = 19;  // the game took it
    player.Step();
    Check("select: RB once the game took it", player.last.rb &&
                                                  player.last.press == tg::Press::Selected &&
                                                  player.last.pressAmmo == 19 &&
                                                  player.last.waited == 22);
    Check("select: no longer asked", player.last.select == -1);
    player.Wait(200);
    Check("select: two presses", player.rbPresses == 2);

    // The game never takes it (not unlocked, or the address wrong): pressed anyway in 150 ms.
    player.quickFire = 18;
    ThrowOne(player, Item::Sticky);
    int waits = 0;
    for (int i = 0; i < 30 && !player.last.rb; ++i) {
        player.Step();
        waits += player.last.select == 20 ? 1 : 0;
    }
    Check("select: timed out", player.last.press == tg::Press::TimedOut && player.last.rb &&
                                   player.last.waited >= 150 && player.last.waited < 165);
    Check("select: asked for all that time", waits >= 13);
    player.Wait(200);

    // Not known (-2): at once, as before.
    player.quickFire = -2;
    ThrowOne(player, Item::Kunai);
    player.Step();
    Check("select: not known, at once", player.last.press == tg::Press::AtOnce && player.last.rb);
    player.Wait(200);
    Check("select: four presses", player.rbPresses == 4);

    // Two throws of different tools together: each waits for its own.
    Player two;
    two.quickFire = 18;
    two.follow = true;  // the game takes what is asked for, one update later
    two.At(0, Item::Sticky, 5.0f);  // the kunai is the right hand's
    two.At(1, Item::Smoke, 5.0f);
    two.Step();
    two.grip[0] = two.grip[1] = true;
    two.Step();
    for (int s = 0; s < 10; ++s) {
        two.hand[0][2] -= 0.04f;
        two.hand[1][2] -= 0.04f;
        two.Step();
    }
    two.grip[0] = two.grip[1] = false;
    int asked[32] = {};
    int pressed[32] = {};
    for (int i = 0; i < 60; ++i) {
        two.Step();
        if (two.last.select >= 0) {
            ++asked[two.last.select];
        }
        if (two.last.press != tg::Press::None) {
            ++pressed[two.last.pressAmmo];
        }
    }
    Check("select: two thrown", two.Count(0, Event::Thrown) == 1 && two.Count(1, Event::Thrown) == 1);
    Check("select: each its own press", pressed[20] == 1 && pressed[19] == 1 && two.rbPresses == 2);
    Check("select: the smoke bomb asked for", asked[19] >= 1);
}

void TestAim() {
    // Game space: X forward, Z up. The game lobs at 1500 cm/s ahead and a little up.
    const float game[3] = {1450.0f, 0.0f, 380.0f};
    float out[3], apart = 0.0f;
    // The hand threw 40 degrees to the left: turned, at the game's speed.
    const float left[3] = {0.766f, 0.643f, 0.0f};
    const float speed = tg::ThrowSpeed(tg::Length(game), 0.0f, 1400.0f);
    Check("aim: along the hand",
          tg::AimThrow(game, left, 12.0f, speed, out, &apart) == tg::Aim::Hand);
    Check("aim: the game's speed", Near(tg::Length(out), tg::Length(game), 0.5f));
    Check("aim: the hand's line", Near(out[1] / tg::Length(out), 0.643f, 0.001f) &&
                                      Near(out[2], 0.0f, 0.001f));
    Check("aim: how far apart", apart > 40.0f && apart < 45.0f);
    // Close to the game's line (its target): kept.
    const float close[3] = {0.97f, 0.05f, 0.24f};
    Check("aim: close is kept",
          tg::AimThrow(game, close, 12.0f, speed, out) == tg::Aim::Kept &&
              Near(out[0], game[0], 0.5f) && Near(out[2], game[2], 0.5f));
    Check("aim: nothing kept with 0",
          tg::AimThrow(game, close, 0.0f, speed, out) == tg::Aim::Hand);
    // No game line: the hand's, at the least speed. No hand line: left alone.
    const float none[3] = {0.0f, 0.0f, 0.0f};
    Check("aim: no game speed: the hand's",
          tg::AimThrow(none, left, 12.0f, 1400.0f, out) == tg::Aim::Hand &&
              Near(tg::Length(out), 1400.0f, 0.5f));
    Check("aim: no hand line", tg::AimThrow(game, none, 12.0f, speed, out) == tg::Aim::Unusable &&
                                   out[0] == game[0]);
    // Bout 68: untargeted, the game's line was straight down at 980 cm/s (its gravity, read
    // as the velocity). The throw goes along the hand, at least at the least speed.
    const float down[3] = {0.0f, 0.0f, -980.0f};
    const float ahead[3] = {0.9f, -0.4f, 0.13f};
    const float least = tg::ThrowSpeed(980.0f, 0.0f, 1400.0f);
    Check("aim: untargeted: the least speed", Near(least, 1400.0f, 0.01f));
    Check("aim: untargeted: along the hand",
          tg::AimThrow(down, ahead, 12.0f, least, out) == tg::Aim::Hand &&
              Near(tg::Length(out), 1400.0f, 0.5f) && out[2] > 0.0f);
    Check("aim: a faster game kept", Near(tg::ThrowSpeed(2100.0f, 1800.0f, 1400.0f), 2100.0f, 0.01f));
    Check("aim: the throw's speed", Near(tg::ThrowSpeed(900.0f, 1800.0f, 1400.0f), 1800.0f, 0.01f));
    Check("aim: junk ignored",
          Near(tg::ThrowSpeed(NAN, 1.0e9f, 1400.0f), 1400.0f, 0.01f));
    tg::Config eight = tg::Parse(true, std::array<float, 8>{15, 1.2f, 0.5f, 0, 14, 1, 12, 20}.data(), 8);
    Check("config: 8th number, the least throw", Near(eight.leastSpeed, 2000.0f, 0.01f));

    // The room to the game: forward (-Z) is +X with no turn; up is +Z; right (+X) is -Y.
    float g[3];
    const float forward[3] = {0.0f, 0.0f, -1.0f};
    tg::RoomToGame(forward, 0.0f, g);
    Check("room: forward", Near(g[0], 1.0f, 1e-5f) && Near(g[1], 0.0f, 1e-5f));
    const float up[3] = {0.0f, 1.0f, 0.0f};
    tg::RoomToGame(up, 0.7f, g);
    Check("room: up stays up", Near(g[2], 1.0f, 1e-5f) && Near(g[0], 0.0f, 1e-5f));
    const float right[3] = {1.0f, 0.0f, 0.0f};
    tg::RoomToGame(right, 0.0f, g);
    Check("room: right is -Y", Near(g[1], -1.0f, 1e-5f));
    // Turned 90 degrees (the stage faces the world's +Y): forward is +Y.
    tg::RoomToGame(forward, 1.5707963f, g);
    Check("room: turned", Near(g[1], 1.0f, 1e-5f) && Near(g[0], 0.0f, 1e-5f));

    // A throw's line comes out of the machine with the throw.
    Player player;
    ThrowOne(player, Item::Kunai);
    player.Step();
    Check("aim: the throw's line", player.last.hand[1].event == Event::Thrown &&
                                       Near(player.last.hand[1].dir[2], -1.0f, 0.01f));
}

void TestLanding() {
    float at[3], t = -1.0f;
    // Dropped from 100 cm with nothing else: down in sqrt(2 * 100 / 980) s, right below.
    const float high[3] = {50.0f, -20.0f, 100.0f};
    const float still[3] = {0.0f, 0.0f, 0.0f};
    Check("landing: a drop",
          tg::LandingPoint(high, still, -980.0f, 0.0f, 10.0f, at, &t) && Near(t, 0.4518f, 0.001f) &&
              Near(at[0], 50.0f, 0.01f) && Near(at[1], -20.0f, 0.01f) && Near(at[2], 0.0f, 0.01f));
    // Thrown level at 1000 cm/s from 100 cm: 4.52 m on.
    const float level[3] = {1000.0f, 0.0f, 0.0f};
    Check("landing: level", tg::LandingPoint(high, level, -980.0f, 0.0f, 10.0f, at, &t) &&
                                Near(at[0], 50.0f + 451.8f, 0.5f));
    // Bout 103's smoke bomb: from 98 cm over Jin's feet at 2500 cm/s, 33 degrees down along
    // the hand. It comes down about 1.5 m on (the log saw it 2.4 m on, sliding, 156 ms after).
    const float start[3] = {0.0f, 0.0f, 98.0f};
    const float down33[3] = {2500.0f * 0.8387f, 0.0f, -2500.0f * 0.5446f};
    Check("landing: thrown down", tg::LandingPoint(start, down33, -980.0f, 0.0f, 10.0f, at, &t) &&
                                      at[0] > 140.0f && at[0] < 155.0f && t > 0.06f && t < 0.08f);
    // The game's own drop: straight down at 2500 cm/s, at Jin's feet in 39 ms.
    const float drop[3] = {0.0f, 0.0f, -2500.0f};
    Check("landing: the game's drop", tg::LandingPoint(start, drop, -980.0f, 0.0f, 10.0f, at, &t) &&
                                          Near(at[0], 0.0f, 0.01f) && t > 0.035f && t < 0.04f);
    // Thrown up from below the ground's height: the way down counts, not the way up.
    const float low[3] = {0.0f, 0.0f, -50.0f};
    const float up[3] = {0.0f, 0.0f, 980.0f};
    Check("landing: from below, the way down",
          tg::LandingPoint(low, up, -980.0f, 0.0f, 10.0f, at, &t) && t > 1.0f &&
              Near(at[2], 0.0f, 0.01f));
    // Never up to it, no pull down, too late, or junk: no point.
    const float weak[3] = {0.0f, 0.0f, 100.0f};
    Check("landing: never up to the ground",
          !tg::LandingPoint(low, weak, -980.0f, 0.0f, 10.0f, at));
    Check("landing: no gravity", !tg::LandingPoint(high, level, 0.0f, 0.0f, 10.0f, at));
    Check("landing: gravity up", !tg::LandingPoint(high, level, 980.0f, 0.0f, 10.0f, at));
    Check("landing: later than most", !tg::LandingPoint(high, level, -980.0f, 0.0f, 0.2f, at));
    const float junk[3] = {NAN, 0.0f, 0.0f};
    Check("landing: junk", !tg::LandingPoint(high, junk, -980.0f, 0.0f, 10.0f, at) &&
                               !tg::LandingPoint(junk, level, -980.0f, 0.0f, 10.0f, at));
    Check("landing: no seconds asked", tg::LandingPoint(high, level, -980.0f, 0.0f, 10.0f, at));
}

void TestChoiceKeeper() {
    using Step = tg::ChoiceKeeper::Step;
    int back = -9;
    // Bout 103: the player's own choice was the kunai (18); the mod wrote the smoke bomb (19),
    // pressed RB, and the launch was found 625 ms later. 300 ms after that, the kunai is put
    // back, and only once.
    tg::ChoiceKeeper keeper;
    Check("choice: nothing to do at first", keeper.Update(false, 18, 1000, &back) == Step::None &&
                                                back == -1);
    keeper.Asked(18, 19, 1000);
    Check("choice: remembers the player's", keeper.active() && keeper.own() == 18 &&
                                                keeper.mine() == 19);
    Check("choice: not while busy", keeper.Update(true, 19, 9000, &back) == Step::None);
    keeper.Pressed(1150);
    keeper.Launched(1775);
    Check("choice: not at once after the launch",
          keeper.Update(false, 19, 1800, &back) == Step::None && back == -1);
    Check("choice: put back after the launch",
          keeper.Update(false, 19, 2075, &back) == Step::PutBack && back == 18);
    Check("choice: only once",
          keeper.Update(false, 18, 2100, &back) == Step::None && !keeper.active());

    // No launch found: put back 2.5 s after the press.
    tg::ChoiceKeeper late;
    late.Asked(18, 20, 1000);
    late.Pressed(1150);
    Check("choice: waits without a launch", late.Update(false, 20, 3600, &back) == Step::None);
    Check("choice: put back late",
          late.Update(false, 20, 3650, &back) == Step::PutBack && back == 18);

    // Two throws: the first write's own choice is kept, the last tool is the mod's.
    tg::ChoiceKeeper two;
    two.Asked(18, 20, 1000);
    two.Pressed(1150);
    two.Asked(20, 19, 1300);  // the game's choice is still the mod's sticky bomb
    Check("choice: two throws keep the first own", two.own() == 18 && two.mine() == 19);
    two.Pressed(1450);
    two.Launched(2100);
    Check("choice: two throws, put back",
          two.Update(false, 19, 2500, &back) == Step::PutBack && back == 18);
    // A launch found before the next press does not count for it.
    tg::ChoiceKeeper order;
    order.Asked(18, 19, 1000);
    order.Launched(1050);
    order.Pressed(1100);
    Check("choice: a launch before the press does not count",
          order.Update(false, 19, 1500, &back) == Step::None);

    // The player picked another tool on the wheel meanwhile: left alone.
    tg::ChoiceKeeper wheel;
    wheel.Asked(18, 19, 1000);
    wheel.Pressed(1150);
    wheel.Launched(1700);
    Check("choice: the player's new pick is theirs",
          wheel.Update(false, 20, 2100, &back) == Step::Theirs && back == -1 && !wheel.active());

    // The player's own was the thrown tool: nothing to change.
    tg::ChoiceKeeper same;
    same.Asked(19, 19, 1000);
    same.Launched(1600);
    Check("choice: own is the thrown one", same.Update(false, 19, 2000, &back) == Step::None &&
                                               back == -1 && !same.active());

    // Not readable before the write: nothing is put back.
    tg::ChoiceKeeper unknown;
    unknown.Asked(-2, 19, 1000);
    Check("choice: not known, nothing", !unknown.active() &&
                                           unknown.Update(false, 19, 9000, &back) == Step::None);
    // Not readable now: waits, and puts back when it can be read again.
    tg::ChoiceKeeper loading;
    loading.Asked(18, 19, 1000);
    Check("choice: not readable now, waits", loading.Update(false, -2, 9000, &back) == Step::None &&
                                                 loading.active());
    Check("choice: then put back", loading.Update(false, 19, 9100, &back) == Step::PutBack &&
                                       back == 18);
    // A request for no tool changes nothing.
    tg::ChoiceKeeper none;
    none.Asked(18, -1, 1000);
    Check("choice: no tool asked", !none.active());
}

void TestSlowThrow() {
    // 1.4 m/s, which threw nothing at 1.8 on 2026-12-02: a throw now.
    Player player;
    ThrowOne(player, Item::Kunai);  // sets up; replace its swing with a slower one
    player.Wait(300);
    player.rbPresses = 0;
    player.At(1, Item::Kunai, 5.0f);
    player.Step();
    player.grip[1] = true;
    player.Step();
    player.Swing(1, 0.154f, 110);  // 1.4 m/s
    // The let-go comes 150 ms after the fastest part (the hand already still).
    for (int i = 0; i < 14; ++i) {
        player.Step();
    }
    player.grip[1] = false;
    player.Step();
    Check("slow: 1.4 m/s let go late throws", player.last.hand[1].event == Event::Thrown &&
                                                  player.last.hand[1].speed > 1.2f);
}

void TestMissed() {
    // Pressed 14 cm from the sticky bomb (its reach 8, twice that 16): missed, out of reach,
    // with how far.
    Player player;
    player.At(1, Item::Sticky, 14.0f);
    player.Step();
    player.grip[1] = true;
    player.Step();
    Check("missed: far", player.last.hand[1].event == Event::Missed &&
                             player.last.hand[1].miss == tg::Miss::Far &&
                             player.last.hand[1].item == Item::Sticky &&
                             Near(player.last.hand[1].distance, 14.0f, 0.01f));
    // Bout 112: near a gadget, a grip that took nothing is not the game's RB (its quick-fire).
    Check("missed: the grip is not the game's", player.last.hand[1].take);
    player.grip[1] = false;
    player.Step();
    // In reach but at the quiver: the bow's place comes first.
    player.At(1, Item::Sticky, 5.0f);
    player.bowPlace[1] = true;
    player.Step();
    player.grip[1] = true;
    player.Step();
    Check("missed: the quiver", player.last.hand[1].event == Event::Missed &&
                                    player.last.hand[1].miss == tg::Miss::BowPlace);
    player.grip[1] = false;
    player.bowPlace[1] = false;
    player.Step();
    // The sword's hand.
    player.busy[1] = true;
    player.Step();
    player.grip[1] = true;
    player.Step();
    Check("missed: the sword", player.last.hand[1].event == Event::Missed &&
                                   player.last.hand[1].miss == tg::Miss::Sword);
    player.grip[1] = false;
    player.busy[1] = false;
    player.Step();
    // Far from every place (more than twice the reach): no line at all.
    player.Away(1);
    player.Step();
    player.grip[1] = true;
    player.Step();
    Check("missed: nothing near, nothing said", player.last.hand[1].event == Event::None);
    player.grip[1] = false;
    player.Step();
    // In reach and free: taken, not missed.
    player.At(1, Item::Smoke, 7.5f);  // its reach 8 (2026-12-14, the belt)
    player.Step();
    player.grip[1] = true;
    player.Step();
    Check("missed: 7.5 cm is taken", player.last.hand[1].event == Event::Took &&
                                        player.last.hand[1].held == Item::Smoke);
    player.grip[1] = false;
    player.Step();
}

void TestSwordFirst() {
    // Bout 71: the right hand on its way to the hilt took the bombs.
    Check("sword: within its reach, the gadget out of its own",
          tg::SwordFirst(18.0f, 19.8f, 14.0f, 12.0f));
    Check("sword: nearer than the gadget", tg::SwordFirst(25.0f, 19.8f, 30.0f, 12.0f));
    Check("sword: the gadget nearer and the hilt out of reach",
          !tg::SwordFirst(30.0f, 19.8f, 8.0f, 12.0f));
    Check("sword: cannot be taken", !tg::SwordFirst(-1.0f, 19.8f, 8.0f, 12.0f));
    Check("sword: no gadget known", tg::SwordFirst(40.0f, 19.8f, -1.0f, 12.0f));
    // Bout 103: the kunai on the chest strap, the hilt 18 cm away (in its reach): the kunai,
    // 9 cm away and in its own reach, is nearer, so it is taken.
    Check("sword: nearest wins, the kunai", !tg::SwordFirst(18.0f, 19.8f, 9.0f, 12.0f));
    Check("sword: nearest wins, the hilt", tg::SwordFirst(8.0f, 19.8f, 10.0f, 12.0f));
    Player player;
    player.At(1, Item::Smoke, 6.0f);
    player.swordFirst[1] = true;
    player.Step();
    player.grip[1] = true;
    player.Step();
    Check("sword: the bomb not taken", !player.last.hand[1].take &&
                                           player.last.hand[1].held == Item::None &&
                                           player.last.hand[1].event == Event::Missed &&
                                           player.last.hand[1].miss == tg::Miss::SwordFirst);
    player.grip[1] = false;
    player.swordFirst[1] = false;
    player.Step();
    // Passing by: in reach, but not for long enough (7.5 cm, in the belt bomb's 8: nearer than
    // kSureCm a press always takes, bout 122).
    player.At(1, Item::Smoke, 7.5f);
    player.settled[1] = false;
    player.Step();
    player.grip[1] = true;
    player.Step();
    Check("sword: passing takes nothing (nor reaches the game)",
          player.last.hand[1].take && !player.machine.taken(1) &&
              player.last.hand[1].miss == tg::Miss::Passing);
    player.grip[1] = false;
    player.Step();
    player.At(1, Item::Smoke, 3.0f);  // as bout 122's presses over the shoulder
    player.settled[1] = false;
    player.Step();
    player.grip[1] = true;
    player.Step();
    Check("sure: 3 cm away a fast hand takes it", player.last.hand[1].held == Item::Smoke ||
                                                      player.machine.taken(1));
    player.grip[1] = false;
    player.settled[1] = true;
    player.Step();
    player.grip[1] = true;
    player.Step();
    Check("sword: settled takes", player.last.hand[1].event == Event::Took);
    // The settling itself.
    tg::Settle settle;
    Check("settle: out", !settle.Update(false, 1000, 120));
    Check("settle: just in", !settle.Update(true, 1010, 120));
    Check("settle: not yet", !settle.Update(true, 1100, 120));
    Check("settle: long enough", settle.Update(true, 1130, 120));
    Check("settle: a break starts again",
          !settle.Update(false, 1140, 120) && !settle.Update(true, 1150, 120));
    Check("settle: 0 takes at once", tg::Settle().Update(true, 5, 0));
    const float nine[9] = {12, 1.2f, 0.5f, 0, 14, 1, 12, 14, 200};
    Check("config: 9th number, the settle", tg::Parse(true, nine, 9).settleMs == 200);
    Check("config: settle default", tg::Parse(true, nine, 0).settleMs == 120);
}

void TestMarker() {
    tg::Reaches reach;
    reach.known = true;
    tg::Unknown(&reach);
    const Item none[2] = {Item::None, Item::None};
    tg::Marker m = tg::MarkerFor(reach, none, 15.0f, 30.0f);
    Check("marker: nothing near", m.item == Item::None && m.strength == 0.0f);
    reach.distance[1][Index(Item::Sticky)] = 25.0f;
    m = tg::MarkerFor(reach, none, 15.0f, 30.0f);
    Check("marker: faint on the way", m.item == Item::Sticky && m.side == 1 && !m.held &&
                                          m.strength > 0.0f && m.strength < 0.5f);
    reach.distance[0][Index(Item::Gourd)] = 10.0f;
    m = tg::MarkerFor(reach, none, 15.0f, 30.0f);
    Check("marker: the nearest, strong in reach", m.item == Item::Gourd && m.side == 0 &&
                                                      m.strength == 1.0f);
    reach.distance[0][Index(Item::Powder)] = 2.0f;
    m = tg::MarkerFor(reach, none, 15.0f, 30.0f);
    Check("marker: not for a place not built", m.item == Item::Gourd);
    reach.busy[0] = true;
    m = tg::MarkerFor(reach, none, 15.0f, 30.0f);
    Check("marker: not for the sword's hand", m.item == Item::Sticky && m.side == 1);
    const Item held[2] = {Item::None, Item::Smoke};
    m = tg::MarkerFor(reach, held, 15.0f, 30.0f);
    Check("marker: what a hand holds first", m.item == Item::Smoke && m.side == 1 && m.held);
    reach.known = false;
    m = tg::MarkerFor(reach, none, 15.0f, 30.0f);
    Check("marker: not known, nothing", m.item == Item::None);
}

}  // namespace

void TestWorn() {
    tg::Body body;
    body.chest[2] = 135.0f;
    body.hips[2] = 97.0f;
    tg::Frame belt, chest;
    Check("worn: belt frame", tg::AnchorFrame(body, tg::Anchor::Belt, &belt));
    Check("worn: chest frame", tg::AnchorFrame(body, tg::Anchor::Chest, &chest));
    float place[3];
    tg::PlacePoint(body, tg::kPlaces[Index(Item::Gourd)], place);
    tg::Pose pose;
    Check("worn: gourd pose", tg::WornPose(Item::Gourd, belt, place, &pose));
    Check("worn: the gourd upright", Near(pose.z[2], 1.0f, 1e-4f));
    Check("worn: its loop out in front (its -Y is his forward)", Near(-pose.y[0], 1.0f, 1e-4f));
    const float handed = pose.x[0] * (pose.y[1] * pose.z[2] - pose.y[2] * pose.z[1]) -
                         pose.x[1] * (pose.y[0] * pose.z[2] - pose.y[2] * pose.z[0]) +
                         pose.x[2] * (pose.y[0] * pose.z[1] - pose.y[1] * pose.z[0]);
    Check("worn: the gourd's axes right-handed", Near(handed, 1.0f, 1e-3f));
    // The kunai on the left forearm (bout 107): along it, points toward the elbow.
    tg::Body armed = body;
    armed.wristKnown = true;
    armed.wrist[0] = 30.0f;
    armed.wrist[1] = 10.0f;
    armed.wrist[2] = 110.0f;
    armed.wristForward[0] = 1.0f;
    armed.wristForward[1] = 0.0f;
    armed.wristForward[2] = 0.0f;
    tg::Frame wrist;
    Check("worn: wrist frame", tg::AnchorFrame(armed, tg::Anchor::Wrist, &wrist));
    Check("worn: kunai on the forearm", tg::PlacePoint(armed, tg::kPlaces[Index(Item::Kunai)], place));
    Check("worn: the kunai behind the wrist, round the forearm 30 deg to his left",
          place[0] < 30.0f && place[1] > 11.5f && place[2] > 113.5f);
    // Its flat face's normal, out of the forearm where it lies.
    const auto outward = [](const tg::Frame& fr, float n[3]) {
        for (int i = 0; i < 3; ++i) {
            n[i] = tg::kKunaiRoundCos * fr.up[i] + tg::kKunaiRoundSin * fr.left[i];
        }
    };
    const auto along = [](const float a[3], const float b[3]) {
        return std::fabs(a[0] * b[0] + a[1] * b[1] + a[2] * b[2]);
    };
    {
        // Bout 109: "anchored completely to the arms": the hand turned thumb up (its back to
        // his left), the kunai turns with it, onto the arm's left side, still flat on it.
        tg::Body rolled = armed;
        rolled.wristUpKnown = true;
        rolled.wristUp[0] = 0.0f;
        rolled.wristUp[1] = 1.0f;
        rolled.wristUp[2] = 0.0f;
        tg::Frame turned;
        float side[3];
        tg::Pose flat;
        float n[3];
        const bool framed = tg::AnchorFrame(rolled, tg::Anchor::Wrist, &turned);
        outward(turned, n);
        Check("worn: rolled with the hand",
              framed && turned.up[1] > 0.99f &&
                  tg::PlacePoint(rolled, tg::kPlaces[Index(Item::Kunai)], side) &&
                  side[1] > 13.5f && side[2] < 108.5f &&
                  tg::WornPose(Item::Kunai, turned, side, &flat) && along(flat.y, n) > 0.99f);
    }
    {
        // Bout 108: "anchored on both ends": with the elbow known the forearm's own line is its
        // forward, whichever way the hand bends.
        tg::Body bent = armed;
        bent.elbowKnown = true;
        bent.elbow[0] = 10.0f;  // 24 cm behind the wrist and 10 below it
        bent.elbow[1] = 10.0f;
        bent.elbow[2] = 100.0f;
        bent.wristForward[0] = 0.0f;  // the hand bent straight down
        bent.wristForward[2] = -1.0f;
        tg::Frame line;
        Check("worn: the forearm's line", tg::AnchorFrame(bent, tg::Anchor::Wrist, &line) &&
                                              line.forward[0] > 0.85f && line.forward[2] > 0.3f);
        float onArm[3];
        tg::PlacePoint(bent, tg::kPlaces[Index(Item::Kunai)], onArm);
        tg::Pose worn;
        Check("worn: the kunai along the forearm, both ends on it",
              tg::WornPose(Item::Kunai, line, onArm, &worn) && worn.z[0] < -0.85f &&
                  [&] {
                      float n[3];
                      outward(line, n);
                      return along(worn.y, n) > 0.99f;
                  }());
        bent.elbow[0] = 29.0f;  // 1 cm from the wrist: not a forearm, the fingers again
        bent.elbow[2] = 110.0f;
        Check("worn: no forearm, the fingers",
              tg::AnchorFrame(bent, tg::Anchor::Wrist, &line) && line.forward[2] < -0.99f);
    }
    Check("worn: kunai pose", tg::WornPose(Item::Kunai, wrist, place, &pose));
    Check("worn: the kunai points toward the elbow", pose.z[0] < -0.99f);
    // The pivot: no hand, none; a hand at it, some, toward it, never past the most.
    tg::Pivot pivot;
    const float far[2][3] = {{100, 100, 100}, {100, 100, 100}};
    const bool both[2] = {true, true};
    float axis[3];
    tg::PlacePoint(body, tg::kPlaces[Index(Item::Gourd)], place);
    Check("pivot: no hand near, no turn", pivot.Update(belt, place, far, both, 0.02f, axis) == 0.0f);
    const float near[2][3] = {{100, 100, 100}, {place[0] + 2.0f, place[1] - 3.0f, place[2]}};
    float angle = 0.0f;
    for (int i = 0; i < 60; ++i) {
        angle = pivot.Update(belt, place, near, both, 0.02f, axis);
    }
    Check("pivot: a hand at it turns it", angle > 0.1f);
    Check("pivot: never past the most", angle <= tg::kPivotMost + 1e-4f);
    tg::Pose turned;
    tg::WornPose(Item::Gourd, belt, place, &turned);
    tg::PivotPose(belt, Item::Gourd, axis, angle, &turned);
    Check("pivot: its bottom swings toward the hand (to his right, -Y)",
          turned.at[1] < place[1] - 0.1f);
    // A hand straight behind it (in toward him): it does not swing into the armour.
    tg::Pivot inward;
    const float behind[2][3] = {{place[0] - 5.0f, place[1], place[2]}, {100, 100, 100}};
    for (int i = 0; i < 60; ++i) {
        angle = inward.Update(belt, place, behind, both, 0.02f, axis);
    }
    tg::WornPose(Item::Gourd, belt, place, &turned);
    tg::PivotPose(belt, Item::Gourd, axis, angle, &turned);
    Check("pivot: never in toward him", turned.at[0] >= place[0] - 0.01f);
    // The kunai is taken anywhere along it: a hand on its blades, 12 cm from the place,
    // is near it.
    {
        tg::Frame c2;
        tg::AnchorFrame(armed, tg::Anchor::Wrist, &c2);
        float kp[3];
        tg::PlacePoint(armed, tg::kPlaces[Index(Item::Kunai)], kp);
        tg::Pose kpose;
        tg::WornPose(Item::Kunai, c2, kp, &kpose);
        float from[3], to[3];
        Check("grab: the kunai is long", tg::GrabStretch(Item::Kunai, kpose, from, to));
        Check("grab: the gourd is not", !tg::GrabStretch(Item::Gourd, kpose, from, to));
        const float onBlades[3] = {kp[0] + 12.0f * kpose.z[0], kp[1] + 12.0f * kpose.z[1],
                                   kp[2] + 12.0f * kpose.z[2]};
        Check("grab: a hand on the blades is near the kunai",
              tg::DistanceToSegment(onBlades, from, to) < 0.1f &&
                  tg::Distance(onBlades, kp) > 11.0f);
        const float away[3] = {kp[0] + 30.0f, kp[1], kp[2]};
        Check("grab: a hand 30 cm out is not", tg::DistanceToSegment(away, from, to) > 25.0f);
    }
    // Gone again when the hand leaves.
    for (int i = 0; i < 100; ++i) {
        angle = pivot.Update(belt, place, far, both, 0.02f, axis);
    }
    Check("pivot: back when the hand leaves", angle < 0.01f);
}

// fix/belt-height: the belt raised from the hip joint to the waist (BeltLift), the places' order
// and spacing kept, belt_up and calibration.ini read.
void TestBeltLine() {
    // Jin's own proportions: 71 cm eye to hips at rest, the belt 0.36 of 169 below the eye.
    Check("belt: Jin's own lift about 10 cm", Near(tg::BeltLift(0.0f, 0.0f), 71.0f - 0.36f * 169.0f, 0.01f));
    Check("belt: a 166.2 cm eye height lifts 11.2", Near(tg::BeltLift(166.2f, 0.0f), 11.17f, 0.05f));
    Check("belt: a short player's never below the hip joint", tg::BeltLift(120.0f, 0.0f) >= 10.0f);
    Check("belt: a very tall player's lift no lower than 0", tg::BeltLift(229.0f, 0.0f) >= 0.0f);
    Check("belt: out-of-range eye heights use Jin's", tg::BeltLift(20.0f, 0.0f) == tg::BeltLift(0.0f, 0.0f) &&
                                                           tg::BeltLift(500.0f, 0.0f) == tg::BeltLift(0.0f, 0.0f));
    Check("belt: belt_up adds", Near(tg::BeltLift(0.0f, 5.0f), tg::BeltLift(0.0f, 0.0f) + 5.0f, 1e-4f));
    Check("belt: belt_up lowers", Near(tg::BeltLift(0.0f, -4.0f), tg::BeltLift(0.0f, 0.0f) - 4.0f, 1e-4f));
    Check("belt: belt_up clamped", Near(tg::BeltLift(0.0f, 99.0f), tg::BeltLift(0.0f, 30.0f), 1e-4f));
    Check("belt: belt_up NaN ignored", Near(tg::BeltLift(0.0f, NAN), tg::BeltLift(0.0f, 0.0f), 1e-4f));
    // The rest belt line for Jin's own eye sits at 0.64 of it over his feet.
    Check("belt: the line at 0.64 of the eye", Near(tg::kRestHipsUp + tg::BeltLift(0.0f, 0.0f), 0.64f * 169.0f, 0.01f));

    // The switch word.
    Check("belt_up: absent", tg::ParseBeltUp("12 1.2") == 0.0f);
    Check("belt_up: null", tg::ParseBeltUp(nullptr) == 0.0f);
    Check("belt_up: after the numbers", tg::ParseBeltUp("12 1.2 0 1 belt_up 6.5") == 6.5f);
    Check("belt_up: alone, negative", tg::ParseBeltUp("belt_up -3") == -3.0f);
    Check("belt_up: with =", tg::ParseBeltUp("belt_up=4") == 4.0f);
    Check("belt_up: out of range", tg::ParseBeltUp("belt_up 45") == 0.0f);
    Check("belt_up: no number", tg::ParseBeltUp("belt_up high") == 0.0f);
    Check("belt_up: not a longer word", tg::ParseBeltUp("my_belt_up 5 belt_upper 3") == 0.0f);
    Check("belt_up: on its own line", tg::ParseBeltUp("12\nbelt_up 8\n") == 8.0f);

    // calibration.ini.
    Check("calibration: eye height", tg::CalibratedEyeHeight("time=x\neye_height_cm=166.2\nheight_from_span_cm=154\n") == 166.2f);
    Check("calibration: from the span", Near(tg::CalibratedEyeHeight("height_from_span_cm=170\n"), 170.0f * 0.936f, 0.01f));
    Check("calibration: none", tg::CalibratedEyeHeight("ipd_mm=60\n") == 0.0f);
    Check("calibration: null", tg::CalibratedEyeHeight(nullptr) == 0.0f);
    Check("calibration: a key only at a line's start", tg::CalibratedEyeHeight("jin_eye_height_cm=150\n") == 0.0f);
    Check("calibration: nonsense eye height", tg::CalibratedEyeHeight("eye_height_cm=9000\n") == 0.0f);

    // The places: the three belt gadgets lifted together, nothing else.
    tg::Body rest = tg::RestBody();
    tg::Body lifted = rest;
    lifted.beltLift = tg::BeltLift(166.2f, 0.0f);
    for (int i = 0; i < tg::kItems; ++i) {
        float a[3], b[3];
        const bool ka = tg::PlacePoint(rest, tg::kPlaces[i], a);
        const bool kb = tg::PlacePoint(lifted, tg::kPlaces[i], b);
        if (!ka || !kb) continue;
        const bool belt = tg::kPlaces[i].anchor == tg::Anchor::Belt && tg::OnBelt(tg::kPlaces[i].item);
        Check("belt: only the belt gadgets rise, straight up",
              Near(b[0], a[0], 1e-4f) && Near(b[1], a[1], 1e-4f) &&
                  Near(b[2] - a[2], belt ? lifted.beltLift : 0.0f, 1e-4f));
    }
    float gourd[3], smoke[3], sticky[3];
    tg::PlacePoint(lifted, tg::kPlaces[Index(Item::Gourd)], gourd);
    tg::PlacePoint(lifted, tg::kPlaces[Index(Item::Smoke)], smoke);
    tg::PlacePoint(lifted, tg::kPlaces[Index(Item::Sticky)], sticky);
    Check("belt: right to left, the gourd, the smoke bomb, the sticky bomb", gourd[1] < smoke[1] && smoke[1] < sticky[1]);
    Check("belt: the three at the waist (100 to 112 cm over his feet)",
          gourd[2] > 100.0f && gourd[2] < 112.0f && smoke[2] > 100.0f && smoke[2] < 112.0f &&
              sticky[2] > 100.0f && sticky[2] < 112.0f);
    // Crouched 20 cm: the belt comes down with the hips.
    tg::Body low = lifted;
    low.hips[2] -= 20.0f;
    float at[3];
    tg::PlacePoint(low, tg::kPlaces[Index(Item::Gourd)], at);
    Check("belt: crouched, the gourd 20 cm lower", Near(at[2], gourd[2] - 20.0f, 1e-3f));
}

int main() {
    TestWorn();
    TestPlaces();
    TestBeltLine();
    TestConfig();
    TestMath();
    TestTakeAndDrink();
    TestUnpaid();
    TestThrow();
    TestDirect();
    TestCounts();
    TestWhoComesFirst();
    TestTools();
    TestSelect();
    TestAim();
    TestLanding();
    TestChoiceKeeper();
    TestSlowThrow();
    TestMissed();
    TestMarker();
    TestSwordFirst();
    std::printf("torso_gadgets_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
