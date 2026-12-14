// Offline checks for the practice yard (src/game/PracticeYard.h): the posts ahead of Jin, the
// hold (attack and close-in orders become hold back), who may be a dummy, and the yard's state
// machine (armed, settled, the dummies made, fallen and back, the end), and the spawn system's
// Yard caller.
//
//   build\bin\practice_yard_selftest.exe

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "game/PracticeYard.h"
#include "game/SpawnSystem.h"

namespace py = tsv::practiceyard;
namespace ss = tsv::spawnsys;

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

bool Near(float a, float b, float within = 1.0f) { return std::fabs(a - b) <= within; }

void TestPosts() {
    const float jin[2] = {1000.0f, -2000.0f};
    float posts[py::kDummies][2] = {};
    Check("posts: made", py::Posts(jin, 0.0f, posts));
    Check("posts: the middle one straight ahead (+X)", Near(posts[1][0], 1500.0f) && Near(posts[1][1], -2000.0f));
    Check("posts: one to each side", posts[0][1] < -2000.0f && posts[2][1] > -2000.0f);
    bool band = true, ahead = true;
    for (int yawStep = 0; yawStep < 16; ++yawStep) {
        const float yaw = -3.1416f + yawStep * 0.3927f;
        py::Posts(jin, yaw, posts);
        for (int i = 0; i < py::kDummies; ++i) {
            const float d = py::FlatCm(posts[i], jin);
            band = band && d >= py::kNearestCm && d <= py::kFarthestCm;
            const float dot = (posts[i][0] - jin[0]) * std::cos(yaw) + (posts[i][1] - jin[1]) * std::sin(yaw);
            ahead = ahead && dot > 0.7f * d;
        }
    }
    Check("posts: all 4 to 6 m from Jin, whatever the yaw", band);
    Check("posts: all ahead of him (within 45 degrees)", ahead);
    py::Posts(jin, 1.0f, posts);
    Check("posts: at least 2.5 m apart", py::FlatCm(posts[0], posts[1]) >= 250.0f &&
                                             py::FlatCm(posts[1], posts[2]) >= 250.0f &&
                                             py::FlatCm(posts[0], posts[2]) >= 250.0f);
    const float bad[2] = {NAN, 0.0f};
    Check("posts: not numbers: none", !py::Posts(bad, 0.0f, posts) && !py::Posts(jin, INFINITY, posts));
}

void TestHold() {
    Check("hold: attack now becomes hold back", py::Held(py::kAttackNow) == py::kHoldBack);
    Check("hold: close in becomes hold back", py::Held(py::kCloseIn) == py::kHoldBack);
    Check("hold: hold back stays", py::Held(py::kHoldBack) == py::kHoldBack);
    Check("hold: not an attacker stays", py::Held(py::kNotAttacker) == py::kNotAttacker);
    Check("hold: none (-1) stays", py::Held(-1) == -1);
    Check("hold: attacking, shot and 6 are left", py::Held(4) == 4 && py::Held(5) == 5 && py::Held(6) == 6);
}

void TestDummyKinds() {
    Check("kinds: Skirmisher", py::DummyArchetype(0));
    Check("kinds: Shieldman", py::DummyArchetype(1));
    Check("kinds: Spearman", py::DummyArchetype(2));
    Check("kinds: Brute", py::DummyArchetype(10));
    Check("kinds: DualSword", py::DummyArchetype(25));
    Check("kinds: no Archer", !py::DummyArchetype(3));
    Check("kinds: no Grenadier", !py::DummyArchetype(26));
    Check("kinds: no dog, deer or horse", !py::DummyArchetype(4) && !py::DummyArchetype(5) && !py::DummyArchetype(11));
    Check("kinds: no Khan or Samurai (named)", !py::DummyArchetype(7) && !py::DummyArchetype(13));
    Check("kinds: no villagers", !py::DummyArchetype(14) && !py::DummyArchetype(15));
    Check("kinds: no Hero", !py::DummyArchetype(12));
    Check("kinds: unknown: no", !py::DummyArchetype(-1) && !py::DummyArchetype(500));
}

py::In Playing(uint64_t now, uintptr_t jin = 0x1000, float x = 0.0f, float y = 0.0f) {
    py::In in;
    in.now = now;
    in.on = true;
    in.playing = true;
    in.jin = jin;
    in.jinAt[0] = x;
    in.jinAt[1] = y;
    in.jinAtKnown = true;
    in.yaw = 0.0f;
    return in;
}

void TestYardStart() {
    py::Yard y;
    Check("yard: off at first", y.phase() == py::Phase::Off);
    Check("yard: off does nothing", y.Step(Playing(1000)).event == py::Event::None);
    y.Arm(1000);
    Check("yard: armed", y.phase() == py::Phase::Armed);
    py::In title = Playing(2000);
    title.playing = false;
    title.jin = 0;
    Check("yard: the title: waits", y.Step(title).event == py::Event::None && y.phase() == py::Phase::Armed);
    py::In menu = Playing(3000);
    menu.menuUp = true;
    y.Step(menu);
    Check("yard: the menu's realm up: waits", y.phase() == py::Phase::Armed);
    y.Step(Playing(10000));
    Check("yard: Jin just in: settling", y.phase() == py::Phase::Armed);
    py::In paused = Playing(12000);
    paused.playing = false;
    y.Step(paused);
    Check("yard: a pause restarts the settling", y.Step(Playing(13000)).event == py::Event::None &&
                                                     y.Step(Playing(16000)).event == py::Event::None);
    const py::Out o = y.Step(Playing(17000, 0x1000, 100.0f, 200.0f));
    Check("yard: settled: started", o.event == py::Event::Started && y.phase() == py::Phase::Running);
    Check("yard: the centre is Jin's place", Near(y.centre()[0], 100.0f) && Near(y.centre()[1], 200.0f));
    Check("yard: the middle post 5 m ahead", Near(y.post(1)[0], 600.0f) && Near(y.post(1)[1], 200.0f));

    py::Yard late;
    late.Arm(1000);
    py::In never = Playing(1000 + py::kArmMs + 1);
    never.playing = false;
    const py::Out e = late.Step(never);
    Check("yard: the load never came: ended, nothing to let go",
          e.event == py::Event::Ended && !e.release && late.phase() == py::Phase::Off);

    py::Yard offAgain;
    offAgain.Arm(1000);
    py::In off = Playing(2000);
    off.on = false;
    const py::Out f = offAgain.Step(off);
    Check("yard: switched off while armed: ended", f.event == py::Event::Ended && !f.release);
}

py::Yard Running(uint64_t* now) {
    py::Yard y;
    y.Arm(1);
    y.Step(Playing(1000));
    y.Step(Playing(1000 + py::kSettleMs));
    *now = 1000 + py::kSettleMs;
    return y;
}

void TestYardDummies() {
    uint64_t now = 0;
    py::Yard y = Running(&now);
    Check("dummies: running", y.phase() == py::Phase::Running);
    // One asked a tick, in order.
    py::Out o = y.Step(Playing(now += 100));
    Check("dummies: the first post asked", o.spawn == 0);
    y.Made(0, 0xA0, now);
    o = y.Step(Playing(now += 100));
    Check("dummies: then the second", o.spawn == 1);
    y.Refused(1, now);
    o = y.Step(Playing(now += 100));
    Check("dummies: a refusal moves on to the third", o.spawn == 2 && y.refusals() == 1);
    y.Made(2, 0xA2, now);
    o = y.Step(Playing(now += 100));
    Check("dummies: the refused one waits kRetryMs", o.spawn == -1);
    o = y.Step(Playing(now += py::kRetryMs));
    Check("dummies: then is asked again", o.spawn == 1);
    y.Made(1, 0xA1, now);
    Check("dummies: all asked", y.Step(Playing(now += 100)).spawn == -1);
    Check("dummies: waiting", y.slot(0).life == py::Life::Waiting && y.slot(1).made == 1);
    Check("dummies: notes of others are not ours", !y.Appeared(0xBB, 0x5000, now) && !y.Died(0xBB, now));
    Check("dummies: appeared", y.Appeared(0xA0, 0x5000, now) && y.slot(0).life == py::Life::Alive &&
                                   y.slot(0).person == 0x5000);
    Check("dummies: its person is known", y.PostOfPerson(0x5000) == 0 && y.PostOf(0xA2) == 2);
    // Fallen and back.
    Check("dummies: fell", y.Died(0xA0, now) && y.slot(0).life == py::Life::Down && y.falls() == 1);
    Check("dummies: a fallen person is no dummy now", y.PostOfPerson(0x5000) < 0);
    Check("dummies: not back at once", y.Step(Playing(now += 1000)).spawn == -1);
    o = y.Step(Playing(now += py::kRespawnMs));
    Check("dummies: back after kRespawnMs", o.spawn == 0);
    y.Made(0, 0xA3, now);
    Check("dummies: the same post, a second member", y.slot(0).made == 2 && y.slot(0).member == 0xA3);
    // Never appeared: asked again.
    Check("dummies: lost", y.Lost(0xA2, now) && y.slot(2).life == py::Life::Empty);
    Check("dummies: asked again after kRetryMs", y.Step(Playing(now += 100)).spawn == -1 &&
                                                     y.Step(Playing(now += py::kRetryMs)).spawn == 2);
    // No spawns in a cutscene.
    y.Lost(0xA1, now);
    py::In cut = Playing(now += py::kRetryMs * 2);
    cut.playing = false;
    Check("dummies: none made in a cutscene", y.Step(cut).spawn == -1 && y.phase() == py::Phase::Running);
}

void TestYardEnd() {
    uint64_t now = 0;
    py::Yard y = Running(&now);
    py::Out o = y.Step(Playing(now += 100, 0x1000, 3000.0f, 0.0f));
    Check("end: 30 m away: still the yard", o.event != py::Event::Ended);
    o = y.Step(Playing(now += 100, 0x1000, 20000.0f, 0.0f));
    Check("end: 200 m away: Jin left, the dummies let go", o.event == py::Event::Ended && o.release &&
                                                              y.phase() == py::Phase::Off);
    y = Running(&now);
    o = y.Step(Playing(now += 100, 0x2000));
    Check("end: a new Jin (a load): ended, the world went with them", o.event == py::Event::Ended && !o.release);
    y = Running(&now);
    py::In loading = Playing(now += 100, 0);
    loading.jinAtKnown = false;
    loading.playing = false;
    Check("end: no Jin a moment: kept", y.Step(loading).event == py::Event::None && y.phase() == py::Phase::Running);
    py::In off = Playing(now += 100);
    off.on = false;
    o = y.Step(off);
    Check("end: switched off while running: let go", o.event == py::Event::Ended && o.release);
    Check("end: off stays off", y.Step(Playing(now += 100)).event == py::Event::None);
    y.Arm(now);
    Check("end: armed again", y.phase() == py::Phase::Armed && y.falls() == 0 && y.slot(0).made == 0);
}

// The training yard's additions (docs/TRAINING-YARD-RESEARCH.md): the yard where you stand (no
// load), Leave, Reset dummies, the far post, and who is held.
void TestTrainingYard() {
    // Started from the in-game menu: no load, a short settle.
    py::Yard y;
    y.StartHere(5000);
    Check("here: armed", y.phase() == py::Phase::Armed && y.here());
    Check("here: settling", y.Step(Playing(6000)).event == py::Event::None);
    const py::Out o = y.Step(Playing(6000 + py::kHereSettleMs, 0x1000, 100.0f, 200.0f));
    Check("here: started after the short settle (no load)", o.event == py::Event::Started &&
                                                               y.phase() == py::Phase::Running);
    Check("here: the far post 15 m straight ahead", Near(y.post(py::kFarPost)[0], 1600.0f) &&
                                                       Near(y.post(py::kFarPost)[1], 200.0f));
    Check("here: the near posts as before", Near(y.post(1)[0], 600.0f));
    uint64_t now = 6000 + py::kHereSettleMs;
    // The far post only when wanted.
    int asked[py::kPosts] = {};
    for (int k = 0; k < 6; ++k) {
        const py::Out s = y.Step(Playing(now += 100, 0x1000, 100.0f, 200.0f));
        if (s.spawn >= 0) {
            ++asked[s.spawn];
            y.Made(s.spawn, 0xB0 + static_cast<uintptr_t>(s.spawn), now);
        }
    }
    Check("far: the three near posts asked", asked[0] == 1 && asked[1] == 1 && asked[2] == 1);
    Check("far: the far post not asked without the bow lesson", asked[py::kFarPost] == 0);
    py::In bow = Playing(now += 100, 0x1000, 100.0f, 200.0f);
    bow.farWanted = true;
    Check("far: asked in the bow lesson", y.Step(bow).spawn == py::kFarPost);
    y.Made(py::kFarPost, 0xB3, now);
    Check("far: its member is the yard's", y.PostOf(0xB3) == py::kFarPost);
    // Reset dummies.
    Check("reset: done while running", y.ClearSlots(now) && y.resets() == 1);
    Check("reset: every post empty", y.slot(0).life == py::Life::Empty && y.slot(py::kFarPost).life == py::Life::Empty &&
                                         y.PostOf(0xB1) < 0);
    Check("reset: made again at once", y.Step(Playing(now += 100, 0x1000, 100.0f, 200.0f)).spawn == 0);
    Check("reset: the count kept", y.slot(1).made == 1);
    // Leave.
    const py::Out left = y.Stop("Leave");
    Check("leave: ended, the dummies let go", left.event == py::Event::Ended && left.release &&
                                                  y.phase() == py::Phase::Off);
    Check("leave: again does nothing", y.Stop("Leave").event == py::Event::None);
    Check("reset: not running: refused", !y.ClearSlots(now));
    py::Yard armed;
    armed.StartHere(1);
    const py::Out early = armed.Stop("Leave");
    Check("leave: before it started: ended, nothing to let go", early.event == py::Event::Ended && !early.release);
    // Who is held.
    Check("held: running, anyone", py::HoldThis(true, false, false) && py::HoldThis(true, false, true));
    Check("held: the partner while not sparring", py::HoldThis(true, true, false));
    Check("held: not the partner while sparring", !py::HoldThis(true, true, true));
    Check("held: nobody when the yard is not running", !py::HoldThis(false, false, false) &&
                                                          !py::HoldThis(false, true, true));
    Check("posts: the partner is the middle one", py::kSparPost == 1 && py::kSparPost < py::kDummies);
}

void TestSpawnCaller() {
    Check("caller: the yard is named", std::strcmp(ss::CallerName(ss::Caller::Yard), "yard") == 0);
    const ss::Policy p = ss::PolicyOf(ss::Caller::Yard);
    Check("caller: the yard is never refused by the limits (asked by the player's pick)", !p.cap && !p.fps && !p.budget);
    ss::Budget empty;
    for (int i = 0; i < 10; ++i) empty.Take();
    Check("caller: admitted at the cap, an empty budget and a low frame rate",
          ss::Admit(ss::Caller::Yard, 999, 10, false, empty, false) == ss::Refusal::None);
    Check("caller: but not with the registry full",
          ss::Admit(ss::Caller::Yard, 0, 10, true, empty, true) == ss::Refusal::Full);
}

}  // namespace

int main() {
    TestPosts();
    TestHold();
    TestDummyKinds();
    TestYardStart();
    TestYardDummies();
    TestYardEnd();
    TestTrainingYard();
    TestSpawnCaller();
    std::printf("practice_yard_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
