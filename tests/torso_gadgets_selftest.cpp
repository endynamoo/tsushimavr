// Offline checks for the gadgets on Jin's body (src/game/TorsoGadgets.h): the places, the
// settings, taking with the grips, what the sword and the bow keep, drinking at the mouth,
// throwing and putting back, the buttons the game gets, and the hand's speed.
//
//   build\bin\torso_gadgets_selftest.exe

#include <cmath>
#include <cstdio>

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
    bool bowHeld = false;
    bool bowPlace[2] = {};
    bool tracked = true;
    int count[tg::kItems] = {-1, -1, -1, -1, -1, -1, -1};
    int events[2][16] = {};
    int rbPresses = 0;
    int healPresses = 0;
    bool wasRB = false;
    bool wasHeal = false;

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
        }
        in.now = now;
        last = machine.Update(config, in);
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
    // The kunai: on the chest, forward and to his left.
    Check("place: chest anchor known", tg::PlacePoint(body, tg::kPlaces[Index(Item::Kunai)], at));
    Check("place: kunai in front", at[0] > 10.0f);
    Check("place: kunai to the left", at[1] > 5.0f);
    Check("place: kunai below the chest joint", at[2] < 135.0f && at[2] > 120.0f);
    // The gourd: on the belt, in front, to his right.
    tg::PlacePoint(body, tg::kPlaces[Index(Item::Gourd)], at);
    Check("place: gourd in front", at[0] > 10.0f);
    Check("place: gourd to the right", at[1] < -5.0f);
    Check("place: gourd at the belt", Near(at[2], 99.0f, 0.01f));

    // Turned 90 degrees to his left: the places turn with the chest.
    body.forward[0] = 0.0f;
    body.forward[1] = 1.0f;
    body.left[0] = -1.0f;
    body.left[1] = 0.0f;
    tg::PlacePoint(body, tg::kPlaces[Index(Item::Gourd)], at);
    Check("place: turned gourd ahead along +Y", Near(at[1], 16.0f, 0.01f));
    Check("place: turned gourd right along +X", Near(at[0], 9.0f, 0.01f));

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
    Check("place: leaning, the gourd stays level", Near(at[2], 99.0f, 0.01f));
    Check("place: leaning, the gourd 16 cm ahead", Near(at[0], 16.0f, 0.01f));
    tg::PlacePoint(body, tg::kPlaces[Index(Item::Kunai)], at);
    Check("place: leaning, the kunai lower", at[2] < 128.0f);

    // Bent right over (the chest's forward straight down): the belt still has a heading.
    body.forward[0] = 0.0f;
    body.forward[2] = -1.0f;
    body.up[0] = 1.0f;
    body.up[2] = 0.0f;
    tg::PlacePoint(body, tg::kPlaces[Index(Item::Gourd)], at);
    Check("place: bent over, the gourd ahead", Near(at[0], 16.0f, 0.01f) && std::isfinite(at[1]));

    // The forearm: only with the wrist.
    Check("place: no wrist, no darts",
          !tg::PlacePoint(body, tg::kPlaces[Index(Item::Darts)], at));
    body.wristKnown = true;
    body.wrist[0] = 30.0f;
    body.wrist[1] = 10.0f;
    body.wrist[2] = 110.0f;
    Check("place: darts behind the left wrist",
          tg::PlacePoint(body, tg::kPlaces[Index(Item::Darts)], at) && Near(at[0], 22.0f, 0.01f));

    // The map keeps its places apart, and only the first two are built.
    int built = 0;
    for (int i = 0; i < tg::kItems; ++i) {
        built += tg::kPlaces[i].built ? 1 : 0;
        Check("place: in the order of the items", tg::kPlaces[i].item == static_cast<Item>(i));
    }
    Check("place: the gourd and the kunai are built", built == 2 &&
                                                      tg::kPlaces[Index(Item::Gourd)].built &&
                                                      tg::kPlaces[Index(Item::Kunai)].built);
}

void TestConfig() {
    const float none[1] = {};
    tg::Config config = tg::Parse(false, none, 0);
    Check("config: off without the file", !config.on);
    config = tg::Parse(true, none, 0);
    Check("config: on with the file", config.on);
    Check("config: defaults", config.reach == 12.0f && config.throwSpeed == 1.8f &&
                                  config.drinkSeconds == 0.5f &&
                                  config.heal == tg::HealButton::Up && config.mouthRadius == 14.0f);
    const float numbers[5] = {18.0f, 2.5f, 0.8f, 1.0f, 20.0f};
    config = tg::Parse(true, numbers, 5);
    Check("config: read", config.reach == 18.0f && config.throwSpeed == 2.5f &&
                              config.drinkSeconds == 0.8f &&
                              config.heal == tg::HealButton::Down && config.mouthRadius == 20.0f);
    const float wrong[5] = {200.0f, 0.0f, -1.0f, 7.0f, 1.0f};
    config = tg::Parse(true, wrong, 5);
    Check("config: out of range keeps the defaults",
          config.reach == 12.0f && config.throwSpeed == 1.8f && config.drinkSeconds == 0.5f &&
              config.heal == tg::HealButton::Up && config.mouthRadius == 14.0f);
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
    // Coming near the gourd: one tick; a second update there, none.
    player.At(1, Item::Gourd, 8.0f);
    player.Step();
    Check("near: tick", player.last.hand[1].event == Event::Near &&
                            player.last.hand[1].item == Item::Gourd);
    player.Step();
    Check("near: once", player.Count(1, Event::Near) == 1);
    // Out of reach and back: again.
    player.Away(1);
    player.Step();
    player.At(1, Item::Gourd, 8.0f);
    player.Step();
    Check("near: again after leaving", player.Count(1, Event::Near) == 2);

    // Take it.
    player.grip[1] = true;
    player.Step();
    Check("take: took the gourd", player.last.hand[1].event == Event::Took &&
                                      player.last.hand[1].held == Item::Gourd);
    Check("take: the grip is taken", player.last.hand[1].take);
    Check("take: distance", Near(player.last.hand[1].distance, 8.0f, 0.01f));
    Check("take: the other hand is free", !player.last.hand[0].take);

    // To the mouth (the head at 1.6 m, the mouth 9 cm down and 7 forward).
    player.hand[1][0] = 0.02f;
    player.hand[1][1] = 1.52f;
    player.hand[1][2] = -0.10f;
    player.Step();
    Check("drink: at the mouth", player.last.hand[1].event == Event::AtMouth);
    Check("drink: how far", player.last.hand[1].mouth < 5.0f);
    player.Wait(300);
    Check("drink: not yet", player.Count(1, Event::Drank) == 0 && !player.last.heal);
    Check("drink: part way", player.last.hand[1].drink > 0.5f && player.last.hand[1].drink < 1.0f);
    player.Wait(250);
    Check("drink: drank", player.Count(1, Event::Drank) == 1);
    Check("drink: heal pressed", player.healPresses == 1);
    player.Wait(300);
    Check("drink: the heal is let go", !player.last.heal);
    Check("drink: once per gourd", player.Count(1, Event::Drank) == 1);
    // Away and back: no second drink from the same gourd.
    player.hand[1][1] = 1.2f;
    player.Step();
    player.hand[1][1] = 1.52f;
    player.Wait(800);
    Check("drink: an empty gourd gives nothing", player.Count(1, Event::Drank) == 1 &&
                                                     player.Count(1, Event::AtMouth) == 1);
    // Let go: put back, the grip is free again.
    player.grip[1] = false;
    player.Step();
    Check("drink: put back", player.last.hand[1].event == Event::PutBack &&
                                 player.last.hand[1].held == Item::None && !player.last.hand[1].take);
    Check("drink: no RB from the gourd", player.rbPresses == 0);

    // A second gourd at once: drunk, but too soon after the first, so not pressed.
    player.hand[1][1] = 1.0f;
    player.At(1, Item::Gourd, 5.0f);
    player.Step();
    player.grip[1] = true;
    player.Step();
    player.hand[1][1] = 1.52f;
    player.Wait(600);
    Check("drink: too soon", player.Count(1, Event::Drank) == 2 && player.healPresses == 1);
    player.grip[1] = false;
    player.Step();
    // Later, it works again.
    player.Wait(1500);
    player.hand[1][1] = 1.0f;
    player.Step();
    player.grip[1] = true;
    player.Step();
    player.hand[1][1] = 1.52f;
    player.Wait(600);
    Check("drink: after the gap", player.healPresses == 2);
    player.grip[1] = false;
    player.Step();

    // Left before the drink ends.
    player.hand[1][1] = 1.0f;
    player.Step();
    player.grip[1] = true;
    player.Step();
    player.hand[1][1] = 1.52f;
    player.Wait(200);
    player.hand[1][1] = 1.2f;
    player.Step();
    Check("drink: left the mouth", player.last.hand[1].event == Event::LeftMouth);
    player.grip[1] = false;
    player.Step();
}

void TestThrow() {
    Player player;
    player.At(0, Item::Kunai, 6.0f);
    player.Step();
    player.grip[0] = true;  // the left hand may take one too
    player.Step();
    Check("throw: LG took a kunai", player.last.hand[0].event == Event::Took &&
                                        player.last.hand[0].held == Item::Kunai);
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
    player.At(0, Item::Kunai, 6.0f);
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

    // Not tracked when let go: put back.
    player.At(1, Item::Kunai, 6.0f);
    player.Step();
    player.grip[1] = true;
    player.Step();
    player.Swing(1, 0.4f, 110);
    player.tracked = false;
    player.grip[1] = false;
    player.Step();
    Check("throw: lost tracking puts back", player.last.hand[1].event == Event::PutBack);
    player.tracked = true;

    // None left: a dry grip, taken (no RB) and nothing held.
    player.count[Index(Item::Kunai)] = 0;
    player.Step();
    player.grip[1] = true;
    player.Step();
    Check("dry: none left", player.last.hand[1].event == Event::Dry &&
                                player.last.hand[1].held == Item::None && player.last.hand[1].take);
    player.Swing(1, 0.4f, 110);
    player.grip[1] = false;
    player.Step();
    player.Wait(200);
    Check("dry: nothing thrown", player.rbPresses == 3 && player.Count(1, Event::Thrown) == 2);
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
    Check("first: the sword's", player.last.hand[1].event == Event::None &&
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
    player.At(1, Item::Kunai, 13.0f);
    player.grip[1] = true;
    player.Step();
    Check("first: out of reach", !player.last.hand[1].take);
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
    player.At(1, Item::Sticky, 3.0f);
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

}  // namespace

int main() {
    TestPlaces();
    TestConfig();
    TestMath();
    TestTakeAndDrink();
    TestThrow();
    TestWhoComesFirst();
    std::printf("torso_gadgets_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
