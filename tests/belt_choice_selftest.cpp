// Offline checks for what the right grip takes at his waist (src/game/BeltChoice.h).
//
//   build\bin\belt_choice_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/BeltChoice.h"

using namespace tsv;
using namespace tsv::beltchoice;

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

Thing Make(int id, Kind kind, float cm, float reach, float along = 0.0f, float facing = 1.0f) {
    Thing t;
    t.id = id;
    t.kind = kind;
    t.cm = cm;
    t.reach = reach;
    t.along = along;
    t.facing = facing;
    return t;
}
Thing Hilt(float cm, float along = 0.9f) { return Make(grabsys::kKatana, Kind::Blade, cm, 16.0f, along); }
Thing Tanto(float cm, float along = 0.9f) { return Make(grabsys::kTanto, Kind::Blade, cm, 9.0f, along); }
Thing Bomb(float cm) { return Make(grabsys::kSticky, Kind::Bomb, cm, 12.0f); }
Thing Gourd(float cm) { return Make(grabsys::kGourd, Kind::Other, cm, 12.0f); }
Thing Scroll(float cm) { return Make(kScroll, Kind::Other, cm, 10.0f); }
Thing Sheath(float cm) { return Make(grabsys::kSheath, Kind::Sheath, cm, 9.0f, 0.9f); }

template <int N>
Choice Pick(const Thing (&things)[N], int last = -1, float speed = 20.0f, const Settings& s = Settings{}) {
    return Choose(s, things, N, last, speed);
}

void TestNearest() {
    const Thing far[] = {Hilt(20.0f), Tanto(12.0f), Bomb(15.0f)};
    Check("out of everyone's reach: nothing", Pick(far).id == -1 && Pick(far).why == Why::Nothing);
    const Thing one[] = {Hilt(30.0f), Tanto(6.0f), Bomb(20.0f)};
    Check("one in reach: it", Pick(one).id == grabsys::kTanto && Pick(one).why == Why::Only);
    const Thing two[] = {Hilt(14.0f), Tanto(2.0f), Bomb(9.0f)};
    const Choice c = Pick(two);
    Check("the nearest wins", c.id == grabsys::kTanto && c.why == Why::Nearest);
    Check("and the next one is said", c.over == grabsys::kSticky && c.overCm == 9.0f);
    const Thing bomb[] = {Hilt(15.0f), Tanto(9.0f), Bomb(1.0f)};
    Check("a hand on the bomb takes the bomb", Pick(bomb).id == grabsys::kSticky);
    const Thing onWay[] = {Hilt(9.0f, 0.2f), Gourd(7.0f)};
    Check("the hilt counts a little nearer than it is", Pick(onWay).id == grabsys::kKatana);
    const Thing between[] = {Hilt(4.0f), Tanto(2.0f)};
    Check("but between the blades the nearer is the nearer", Pick(between).id == grabsys::kTanto);
    const Thing scroll[] = {Hilt(15.0f), Scroll(2.0f), Gourd(9.0f)};
    Check("the scroll is one of them", Pick(scroll).id == kScroll);
    const Thing unknown[] = {Hilt(NAN), Tanto(-1.0f), Bomb(3.0f)};
    Check("what is not known does not count", Pick(unknown).id == grabsys::kSticky);
    // Never a refusal while something is in reach, whatever the numbers.
    bool always = true;
    for (int h = 0; h <= 20; ++h) {
        for (int t = 0; t <= 12; ++t) {
            for (int b = 0; b <= 14; ++b) {
                const Thing all[] = {Hilt(static_cast<float>(h)), Tanto(static_cast<float>(t)), Bomb(static_cast<float>(b))};
                const bool in = h <= 16 || t <= 9 || b <= 12;
                for (const float speed : {10.0f, 300.0f}) {
                    always = always && (Pick(all, -1, speed).id >= 0) == in;
                }
            }
        }
    }
    Check("something in reach: never nothing", always);
}

void TestTies() {
    // Bout 369: "a gadget 1.07, the tanto 1.08: nothing".
    const Thing near[] = {Tanto(6.0f), Bomb(4.0f)};
    Check("a near tie: the blade the fingers close round", Pick(near).id == grabsys::kTanto && Pick(near).why == Why::Fingers);
    Check("even with the bomb last", Pick(near, grabsys::kSticky).id == grabsys::kTanto);
    const Thing across[] = {Tanto(6.0f, 0.2f), Bomb(4.0f)};
    Check("a fist across the handle does not close round it", Pick(across).id == grabsys::kSticky);
    Check("then the last one", Pick(across, grabsys::kTanto).id == grabsys::kTanto &&
                                   Pick(across, grabsys::kTanto).why == Why::Last);
    const Thing away[] = {Make(grabsys::kTanto, Kind::Blade, 6.0f, 9.0f, 0.9f, -0.8f), Bomb(4.0f)};
    Check("nor a palm turned away", Pick(away).id == grabsys::kSticky);
    const Thing touching[] = {Make(grabsys::kTanto, Kind::Blade, 1.0f, 9.0f, 0.9f, -0.8f), Bomb(0.5f)};
    Check("on the handle the palm's way does not matter", Pick(touching).id == grabsys::kTanto);
    const Thing reversed[] = {Tanto(5.0f, -0.83f), Gourd(4.0f)};
    Check("either grip closes round it", Pick(reversed).id == grabsys::kTanto);
    const Thing blades[] = {Hilt(3.0f), Tanto(5.0f)};
    Check("two blades: the nearer", Pick(blades).id == grabsys::kKatana);
    Thing crouched[] = {Hilt(3.0f), Tanto(4.0f)};
    crouched[1].first = true;
    Check("crouched: the tanto", Pick(crouched).id == grabsys::kTanto && Pick(crouched).why == Why::Crouched);
    crouched[0].cm = 0.0f;
    crouched[1].cm = 7.0f;
    Check("but not over a hand on the hilt", Pick(crouched).id == grabsys::kKatana);
    const Thing sheath[] = {Tanto(4.0f, 0.1f), Sheath(1.0f)};
    Check("the sheath counts further than it is", Pick(sheath).id == grabsys::kTanto);
    const Thing onSheath[] = {Tanto(9.0f, 0.1f), Sheath(0.0f)};
    Check("down on the sheath: the sheath", Pick(onSheath, grabsys::kSheath).id == grabsys::kSheath);
}

void TestDraw() {
    // A draw sweeping past the bombs (bout 71), the hilt still 20 cm off: the blade.
    const Thing draw[] = {Hilt(20.0f), Bomb(2.0f)};
    Check("a fast hand takes no bomb with the hilt near", Pick(draw, -1, 180.0f).id == grabsys::kKatana &&
                                                              Pick(draw, -1, 180.0f).why == Why::Draw);
    Check("a slow one does", Pick(draw, -1, 60.0f).id == grabsys::kSticky);
    const Thing alone[] = {Hilt(40.0f), Bomb(2.0f)};
    Check("with no blade near a fast hand takes the bomb", Pick(alone, -1, 180.0f).id == grabsys::kSticky);
    const Thing gourd[] = {Hilt(20.0f), Gourd(2.0f)};
    Check("the gourd is not a bomb", Pick(gourd, -1, 180.0f).id == grabsys::kGourd);
}

// Through the grab core's own items: a hand with its palm on the tanto's handle on the belt.
void TestCollect() {
    float frame[16];
    grabsys::Identity(frame);
    frame[12] = 14.0f;
    frame[13] = -10.0f;
    frame[14] = 100.0f;
    grabsys::Reaches r;
    grabsys::Item items[grabsys::kItemCount];
    for (int i = 0; i < grabsys::kItemCount; ++i) items[i].id = i;
    items[grabsys::kTanto] = grabsys::Tanto(frame, grabsys::State::InSlot, -5.0f, false, r);
    items[grabsys::kSheath] = grabsys::Sheath(frame, grabsys::State::InSlot, 26.0f, r);
    float scabbard[16];
    std::memcpy(scabbard, frame, sizeof(scabbard));
    items[grabsys::kScabbard] = grabsys::Scabbard(scabbard, grabsys::State::InSlot, r);
    const float bombAt[3] = {14.0f, -13.0f, 95.0f};
    float identity[16];
    grabsys::Identity(identity);
    items[grabsys::kSticky] = grabsys::AtPlace(grabsys::kSticky, identity, grabsys::State::InSlot,
                                               grabsys::Body::Belt, 12.0f, 0.5f, grabsys::kEitherHand, bombAt, bombAt);
    const float fist[3] = {14.0f, -13.0f, 95.0f}, axis[3] = {0.0f, 0.0f, -1.0f}, wrist[3] = {14.0f, -21.0f, 95.0f};
    grabsys::Hand hand;
    Check("the hand", grabsys::MakeHand(1, fist, axis, wrist, &hand));
    Thing things[kMost];
    int n = Collect(hand, items, grabsys::kItemCount, false, things);
    bool scabbardSeen = false, sheathSeen = false;
    for (int i = 0; i < n; ++i) {
        scabbardSeen = scabbardSeen || things[i].id == grabsys::kScabbard;
        sheathSeen = sheathSeen || things[i].id == grabsys::kSheath;
    }
    Check("the katana's scabbard is never the right hand's", !scabbardSeen && sheathSeen);
    Check("a fist round the tanto beats the bomb in the palm's middle",
          Choose(Settings{}, things, n, -1, 10.0f).id == grabsys::kTanto);
    n = Collect(hand, items, grabsys::kItemCount, true, things);
    sheathSeen = false;
    for (int i = 0; i < n; ++i) sheathSeen = sheathSeen || things[i].id == grabsys::kSheath;
    Check("in the saddle the sheath stays on the belt", !sheathSeen && n == 2);
    hand.holding = grabsys::kKatana;
    Check("a hand that holds something takes nothing", Collect(hand, items, grabsys::kItemCount, false, things) == 0);
}

void TestWords() {
    Check("no words: on", Parse("") == Settings{});
    Check("belt_score", !Parse("belt_score").on && Parse("belt_nearest").on);
    const Settings s = Parse("hilt 18 belt_tie 6 belt_round 0.7 belt_fast 150, belt_guard 5 belt_hilt 0");
    Check("the numbers", s.tie == 6.0f && s.round == 0.7f && s.fast == 150.0f && s.guard == 5.0f && s.hilt == 0.0f);
    Check("out of range: as it is", Parse("belt_tie 90 belt_round x") == Settings{});
    // Its words are none of the core's: the selection stays as the file had it.
    Check("the core's words are not touched", grabsys::Parse(true, "belt_score belt_tie 6").select);
    char line[200];
    const Thing near[] = {Tanto(6.0f), Bomb(4.0f)};
    Describe(Pick(near), line, sizeof(line));
    Check("the line", std::strcmp(line, "the tanto (6 cm) over the sticky (4 cm): a near tie: the fingers close round its handle") == 0);
}

}  // namespace

int main() {
    TestNearest();
    TestTies();
    TestDraw();
    TestCollect();
    TestWords();
    std::printf("belt choice: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
