// Offline checks for thumb sense (game/ThumbSense.h): "thumb down" and "thumbs off" on
// controllers with a thumb rest and without one (the thumb on the stick). Run:
//   build\bin\thumb_sense_selftest.exe
#include <cstdio>
#include <string>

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
    Check("pick: no file is Yes (the thumb rest)", ParsePick(false, "no\n") == Pick::Yes);
    Check("pick: yes", ParsePick(true, "yes\n") == Pick::Yes);
    Check("pick: no", ParsePick(true, "  NO\r\n") == Pick::No);
    Check("pick: an old auto is Yes", ParsePick(true, "auto\n") == Pick::Yes);
    Check("pick: an empty file is Yes", ParsePick(true, "") == Pick::Yes);
    Check("pick: another word is Yes", ParsePick(true, "nope\n") == Pick::Yes);
}

void TestDecide() {
    // The pick alone: what the runtime bound never changes the mode.
    Check("decide: Yes is the thumb rest", Decide(Pick::Yes, 1) == Mode::Rest);
    Check("decide: Yes even with no stick touch", Decide(Pick::Yes, 0) == Mode::Rest);
    Check("decide: No is the stick", Decide(Pick::No, 1) == Mode::Stick);
    Check("decide: No, stick not known yet: the stick", Decide(Pick::No, -1) == Mode::Stick);
    Check("decide: No with no stick touch either", Decide(Pick::No, 0) == Mode::None);
}

void TestCheck() {
    const int both[2] = {1, 1}, none[2] = {0, 0}, oneMissing[2] = {1, 0}, unknown[2] = {-1, -1}, left[2] = {1, -1};
    Check("controller: Touch (bound on both) has a rest", ControllerOf(Hardware::Unknown, both) == Controller::Rest);
    Check("controller: nothing bound has none", ControllerOf(Hardware::Unknown, none) == Controller::NoRest);
    Check("controller: a hand with none bound has none", ControllerOf(Hardware::Unknown, oneMissing) == Controller::NoRest);
    Check("controller: not known yet", ControllerOf(Hardware::Unknown, unknown) == Controller::Unknown);
    Check("controller: one hand so far", ControllerOf(Hardware::Unknown, left) == Controller::Rest);
    Check("controller: Sense even with a translated binding", ControllerOf(Hardware::NoRest, both) == Controller::NoRest);
    Check("check: Yes on Touch is ok", CheckPick(Pick::Yes, Controller::Rest) == Mismatch::None);
    Check("check: Yes on Sense warns", CheckPick(Pick::Yes, Controller::NoRest) == Mismatch::YesNoRest);
    Check("check: No on Touch warns", CheckPick(Pick::No, Controller::Rest) == Mismatch::NoButRest);
    Check("check: No on Sense is ok", CheckPick(Pick::No, Controller::NoRest) == Mismatch::None);
    Check("check: not known never warns", CheckPick(Pick::Yes, Controller::Unknown) == Mismatch::None &&
                                              CheckPick(Pick::No, Controller::Unknown) == Mismatch::None);
    // The names.
    Check("names: Sense", HardwareOf(true, "Meta Quest 3", "") == Hardware::NoRest);
    Check("names: the owner's Quest 3 says nothing",
          HardwareOf(false, "Meta Quest 3", "/user/hand/left/input/thumbrest/touch (Touch Controller Thumbrest Touch); ") ==
              Hardware::Unknown);
    Check("names: Index", HardwareOf(false, "SteamVR/OpenXR : lighthouse", "Index Controller Thumbstick Touch") == Hardware::NoRest);
    Check("names: WMR", HardwareOf(false, "Windows Mixed Reality", "") == Hardware::NoRest);
    Check("names: Vive wands", HardwareOf(false, "Vive Cosmos", "") == Hardware::NoRest);
    Check("names: Vive Focus 3 has a rest", HardwareOf(false, "VIVE Focus 3", "") == Hardware::Unknown);
    // The state file the launcher reads.
    Check("state: rest", ControllerFromState("guide_seen=1\nthumb_rest_controller=rest\r\n") == Controller::Rest);
    Check("state: no_rest", ControllerFromState("thumb_rest_controller=no_rest\nthumb_rest_check=ok\n") == Controller::NoRest);
    Check("state: none", ControllerFromState("guide_seen=1\n") == Controller::Unknown);
    Check("state: the values read back",
          ControllerFromState(std::string(kControllerKey) + "=" + ControllerValue(Controller::NoRest) + "\n") ==
              Controller::NoRest);
}

void TestRest() {
    Sense s;
    Check("rest: down at once", s.Update(Mode::Rest, At(0, 1, 0)).state == State::Down);
    Check("rest: off at once", s.Update(Mode::Rest, At(10, 0, 1)).state == State::Off);
    // On a controller with a thumb rest the stick never counts.
    const Reading r = s.Update(Mode::Rest, At(500, 0, 1));
    Check("rest: a thumb on the stick is not down there", r.state == State::Off && r.mode == Mode::Rest);
    // A thumb rest that does not answer is not known: never moved to the stick by itself.
    Sense t;
    t.Update(Mode::Rest, At(1000, -1, 1));
    const Reading u = t.Update(Mode::Rest, At(1100, -1, 1));
    Check("rest: not answering is not known (no switch)", u.mode == Mode::None && u.state == State::Unknown);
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

// The regression (2026-12-14, the owner's Quest 3): the old Auto moved a thumb rest nobody had
// touched for 3 minutes, while the stick was used, to the stick, and the horse call broke.
// Yes keeps the thumb rest however long it goes untouched.
void TestNoUsageSwitch() {
    for (const bool fileThere : {false, true}) {
        const Pick pick = ParsePick(fileThere, "yes\n");
        const Mode mode = Decide(pick, 1);
        Hand h;
        Reading r;
        uint64_t t = 0;
        bool moved = false;
        for (int i = 0; t <= 5 * 60 * 1000; ++i, t += 250) {  // 5 minutes, the stick touched on and off
            r = h.Update(mode, At(t, 0, i % 2, (i % 4) ? 0.6f : 0.0f));
            moved = moved || r.mode != Mode::Rest;
        }
        Check(fileThere ? "no switch: 5 minutes untouched keeps the thumb rest (yes)"
                        : "no switch: 5 minutes untouched keeps the thumb rest (no file)",
              !moved && r.state == State::Off);
        r = h.Update(mode, At(t + 10, 1, 0));
        Check("no switch: the thumb on the rest after 5 minutes is down at once", r.mode == Mode::Rest && r.state == State::Down);
        r = h.Update(mode, At(t + 20, 0, 1));
        Check("no switch: the thumb on the stick is not down", r.state == State::Off);
    }
}

void TestOverrideOnQuest() {
    // The owner's Quest 3 with thumb_rest.txt No: the thumb rest is ignored, the stick counts.
    Hand h;
    const Mode mode = Decide(Pick::No, 1);
    h.Update(mode, At(0, 1, 0));
    const Reading r = h.Update(mode, At(200, 1, 0));
    Check("quest No: the thumb rest alone is not down", r.mode == Mode::Stick && r.state == State::Off);
    h.Update(mode, At(300, 0, 1));
    Check("quest No: the thumb on the stick is down", h.Update(mode, At(400, 0, 1)).state == State::Down);
}
}  // namespace

int main() {
    TestPick();
    TestDecide();
    TestCheck();
    TestRest();
    TestStick();
    TestNoUsageSwitch();
    TestOverrideOnQuest();
    std::printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed ? 1 : 0;
}
