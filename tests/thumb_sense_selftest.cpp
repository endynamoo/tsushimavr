// Offline checks for thumb sense (game/ThumbSense.h): "thumb down" and "thumbs off" on
// controllers with a thumb rest and without one (the thumb on the stick). Run:
//   build\bin\thumb_sense_selftest.exe
#include <cstdio>

#include "game/ThumbSense.h"

namespace {
int g_failed = 0;
void Check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}

using namespace tsv::thumbsense;

Sample At(uint64_t now, int rest, int stickTouch, float stick = 0.0f, bool click = false) {
    Sample s;
    s.now = now;
    s.rest = rest;
    s.stickTouch = stickTouch;
    s.stick = stick;
    s.stickClick = click;
    return s;
}

void TestPick() {
    Check("pick: no file is Auto", ParsePick(false, "no\n") == Pick::Auto);
    Check("pick: yes", ParsePick(true, "yes\n") == Pick::Yes);
    Check("pick: no", ParsePick(true, "  NO\r\n") == Pick::No);
    Check("pick: auto", ParsePick(true, "auto\n") == Pick::Auto);
    Check("pick: an empty file is Auto", ParsePick(true, "") == Pick::Auto);
    Check("pick: another word is Auto", ParsePick(true, "nope\n") == Pick::Auto);
}

void TestDecide() {
    // Auto: from the bound sources.
    Check("decide: a bound thumb rest", Decide(Pick::Auto, 1, 1) == Mode::Rest);
    Check("decide: no thumb rest, a stick touch", Decide(Pick::Auto, 0, 1) == Mode::Stick);
    Check("decide: neither sensor", Decide(Pick::Auto, 0, 0) == Mode::None);
    Check("decide: not known yet keeps the thumb rest", Decide(Pick::Auto, -1, -1) == Mode::Rest);
    Check("decide: no thumb rest, stick not known: the stick", Decide(Pick::Auto, 0, -1) == Mode::Stick);
    // The player's word wins over the detection.
    Check("override: No on a Quest (thumb rest bound)", Decide(Pick::No, 1, 1) == Mode::Stick);
    Check("override: Yes without a bound thumb rest", Decide(Pick::Yes, 0, 1) == Mode::Rest);
    Check("override: No with no stick touch either", Decide(Pick::No, 1, 0) == Mode::None);
}

void TestRest() {
    Sense s;
    Check("rest: down at once", s.Update(Mode::Rest, At(0, 1, 0)).state == State::Down);
    Check("rest: off at once", s.Update(Mode::Rest, At(10, 0, 1)).state == State::Off);
    // On a controller with a thumb rest the stick never counts.
    const Reading r = s.Update(Mode::Rest, At(500, 0, 1));
    Check("rest: a thumb on the stick is not down there", r.state == State::Off && r.mode == Mode::Rest);
    // A thumb rest that does not answer is no thumb rest: the stick.
    Sense t;
    t.Update(Mode::Rest, At(1000, -1, 1));
    const Reading u = t.Update(Mode::Rest, At(1100, -1, 1));
    Check("rest: not answering reads the stick", u.mode == Mode::Stick && u.state == State::Down);
    Sense n;
    const Reading v = n.Update(Mode::Rest, At(0, -1, -1));
    Check("rest: no sensor at all: not known", v.state == State::Unknown && v.mode == Mode::None);
    Check("ints: down", DownOf(State::Down) == 1 && OnOf(State::Down) == 1);
    Check("ints: off", DownOf(State::Off) == 0 && OnOf(State::Off) == 0);
    Check("ints: between is neither down nor off", DownOf(State::Between) == 0 && OnOf(State::Between) == 1);
    Check("ints: not known", DownOf(State::Unknown) == -1 && OnOf(State::Unknown) == -1);
}

void TestStick() {
    Sense s;
    Check("stick: touched, not settled yet", s.Update(Mode::Stick, At(1000, 0, 1)).state == State::Between);
    Check("stick: 79 ms not yet", s.Update(Mode::Stick, At(1079, 0, 1)).state == State::Between);
    Check("stick: 80 ms down", s.Update(Mode::Stick, At(1080, 0, 1)).state == State::Down);
    // The thumb rest's reading is not asked on the stick.
    Check("stick: the rest reading does not matter", s.Update(Mode::Stick, At(1090, 1, 1)).state == State::Down);
    // Pushed past the dead zone: walking, not resting.
    Check("stick: pushed is not down", s.Update(Mode::Stick, At(1100, 0, 1, 0.3f)).state == State::Between);
    Check("stick: a small push inside the dead zone",
          s.Update(Mode::Stick, At(1200, 0, 1, 0.1f)).state == State::Between &&
              s.Update(Mode::Stick, At(1280, 0, 1, 0.2f)).state == State::Down);
    Check("stick: clicked is not down", s.Update(Mode::Stick, At(1300, 0, 1, 0.0f, true)).state == State::Between);
    // Lifted: off after 80 ms.
    Check("stick: lifted, not settled", s.Update(Mode::Stick, At(1400, 0, 0)).state == State::Between);
    Check("stick: off after 80 ms", s.Update(Mode::Stick, At(1480, 0, 0)).state == State::Off);
    // A thumb sliding across (touched 50 ms) never counts as down.
    Sense slide;
    slide.Update(Mode::Stick, At(0, 0, 0));
    slide.Update(Mode::Stick, At(100, 0, 0));
    bool down = false;
    for (uint64_t t = 110; t <= 160; t += 10) down = down || slide.Update(Mode::Stick, At(t, 0, 1)).state == State::Down;
    down = down || slide.Update(Mode::Stick, At(170, 0, 0)).state == State::Down;
    Check("stick: a 50 ms touch is no rest", !down);
    Check("stick: StickNow", StickNow(-1, 0, false) == State::Unknown && StickNow(0, 0, false) == State::Off &&
                                 StickNow(1, 0.1f, false) == State::Down && StickNow(1, 0.25f, false) == State::Between &&
                                 StickNow(1, 0.0f, true) == State::Between);
}

void TestDeadRest() {
    // Auto, a thumb rest bound to a dead source: 0 for 3 minutes while the stick's touch changes.
    Hand h;
    bool demoted = false, ever = false;
    uint64_t t = 0;
    for (int i = 0; i < 30; ++i, t += 1000) {
        h.Update(Pick::Auto, Mode::Rest, At(t, 0, i % 2), &demoted);
        ever = ever || demoted;
    }
    Check("dead rest: not before 3 minutes", !ever && !h.deadRest().dead());
    Reading r;
    for (; t <= kDeadRestMs + 1000; t += 1000) {
        r = h.Update(Pick::Auto, Mode::Rest, At(t, 0, 1), &demoted);
        ever = ever || demoted;
    }
    Check("dead rest: after 3 minutes and 20 changes, the stick", ever && h.deadRest().dead() && r.mode == Mode::Stick);
    Check("dead rest: the thumb on the stick is down now", r.state == State::Down);
    // A rest that read 1 once is alive: never moved.
    Hand alive;
    alive.Update(Pick::Auto, Mode::Rest, At(0, 1, 1));
    for (uint64_t u = 1000; u <= kDeadRestMs + 5000; u += 500) {
        r = alive.Update(Pick::Auto, Mode::Rest, At(u, 0, static_cast<int>((u / 500) % 2)));
    }
    Check("dead rest: a rest that answered is kept", !alive.deadRest().dead() && r.mode == Mode::Rest);
    // Too few stick changes: kept.
    Hand still;
    for (uint64_t u = 0; u <= kDeadRestMs + 5000; u += 1000) {
        r = still.Update(Pick::Auto, Mode::Rest, At(u, 0, u < 10000 ? static_cast<int>((u / 1000) % 2) : 0));
    }
    Check("dead rest: few stick changes keep the rest", !still.deadRest().dead() && r.mode == Mode::Rest);
    // Yes: the player says there is a rest; no check.
    Hand yes;
    for (uint64_t u = 0; u <= kDeadRestMs + 5000; u += 1000) {
        r = yes.Update(Pick::Yes, Mode::Rest, At(u, 0, static_cast<int>((u / 1000) % 2)));
    }
    Check("dead rest: Yes keeps the rest", r.mode == Mode::Rest);
    // A new controller looks again.
    h.NewController();
    Check("dead rest: a new controller starts over",
          !h.deadRest().dead() && h.Update(Pick::Auto, Mode::Rest, At(t, 1, 0)).mode == Mode::Rest);
}

void TestOverrideOnQuest() {
    // The owner's Quest 3 with thumb_rest.txt No: the thumb rest is ignored, the stick counts.
    Hand h;
    const Mode mode = Decide(Pick::No, 1, 1);
    h.Update(Pick::No, mode, At(0, 1, 0));
    const Reading r = h.Update(Pick::No, mode, At(200, 1, 0));
    Check("quest No: the thumb rest alone is not down", r.mode == Mode::Stick && r.state == State::Off);
    h.Update(Pick::No, mode, At(300, 0, 1));
    Check("quest No: the thumb on the stick is down", h.Update(Pick::No, mode, At(400, 0, 1)).state == State::Down);
}
}  // namespace

int main() {
    TestPick();
    TestDecide();
    TestRest();
    TestStick();
    TestDeadRest();
    TestOverrideOnQuest();
    std::printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed ? 1 : 0;
}
