// Offline checks for the moves asked of the game by key (DirectAsk.h). Run:
// build\bin\direct_ask_selftest.exe
#include <cstdio>
#include <string>

#include "game/DirectAsk.h"
#include "xr/PadInject.h"

namespace {
int g_failed = 0;
void Check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}
}  // namespace

int main() {
    using namespace tsv::directask;
    const int horse = static_cast<int>(Action::HorseCall);
    const int heal = static_cast<int>(Action::Heal);
    const int kill = static_cast<int>(Action::Assassinate);

    // The switches: on with no file, no word, or anything but off.
    Config c = Parse("");
    Check("no file: all on", c.on[horse] && c.on[heal] && c.on[kill]);
    c = Parse("direct\nignore_blocked\n");
    Check("the pad's words alone: all on", c.on[horse] && c.on[heal] && c.on[kill]);
    c = Parse("horse_call_direct off\nheal_direct 0\nassassinate_direct on\n");
    Check("off and 0 turn off", !c.on[horse] && !c.on[heal] && c.on[kill]);
    c = Parse("HEAL_DIRECT OFF");
    Check("case does not matter", c.on[horse] && !c.on[heal]);
    c = Parse("heal_direct\nhorse_call_direct off");
    Check("a word with no value after it keeps on", c.on[heal] && !c.on[horse]);
    c = Parse("assassinate_direct maybe");
    Check("an unknown value keeps on", c.on[kill]);
    c = Parse("heal_direct off heal_direct on");
    Check("the last word wins", c.on[heal]);
    Check("the shipped text: all on",
          Parse("horse_call_direct on\nheal_direct on\nassassinate_direct on\n") == Config{});
    // The pad's own parser does not read "direct" out of the new words.
    const tsv::padinject::Settings pad = tsv::padinject::ParseSettings(
        true, "horse_call_direct on\nheal_direct on\nassassinate_direct on\n");
    Check("the new words do not turn the pad's direct way on", !pad.direct && !pad.vigem);

    SetConfig(Parse("heal_direct off"));
    Check("SetConfig: the switches for any thread", On(Action::HorseCall) && !On(Action::Heal) &&
                                                         On(Action::Assassinate));
    SetConfig(Config{});
    Check("all on again", On(Action::HorseCall) && On(Action::Heal) && On(Action::Assassinate));

    // The table: the logged keys and things.
    Check("horse call: the Whistle (28), ED5ABA468B4030E4",
          SpecOf(Action::HorseCall).thing == 28 &&
              SpecOf(Action::HorseCall).keys[0] == 0xED5ABA468B4030E4ull);
    Check("heal: the Heal thing (23), D0B59EE13A332E10 first",
          SpecOf(Action::Heal).thing == 23 && SpecOf(Action::Heal).keys[0] == 0xD0B59EE13A332E10ull);
    Check("assassination: the hidden tanto (5)", SpecOf(Action::Assassinate).thing == 5);
    Check("reason 123 first, then the game's own 117", kReasons[0] == 123 && kReasons[1] == 117);

    // The decision: what falls back to the button.
    Check("a yes presses nothing", !FallsBack(Answer::Yes));
    Check("no answer yet: wait", !FallsBack(Answer::None));
    Check("a no, unavailable or a throw: the button",
          FallsBack(Answer::No) && FallsBack(Answer::Unavailable) && FallsBack(Answer::Threw));

    // The flow: direct off is the old press at once.
    {
        Flow f;
        Check("off: no ask", !f.Start(false, 1000, 150));
        Check("off: the button at once", f.Update(1000, Answer::None) && f.event() == Event::Nothing);
        Check("off: down for its time", f.Update(1149, Answer::None));
        Check("off: then up", !f.Update(1150, Answer::None) && !f.busy());
    }
    // Direct, and the game takes it: never the button.
    {
        Flow f;
        Check("on: the ask", f.Start(true, 1000, 150) && f.asking());
        Check("on: no button while it waits", !f.Update(1010, Answer::None) && f.asking());
        Check("on: a yes, no button", !f.Update(1020, Answer::Yes) && f.event() == Event::Took);
        Check("on: done", !f.busy() && !f.Update(1100, Answer::None));
    }
    // Direct, and the game says no: the button then, for its whole time.
    {
        Flow f;
        f.Start(true, 1000, 150);
        Check("refused: the button", f.Update(1030, Answer::No) && f.event() == Event::FellBack &&
                                         f.fallbackAnswer() == Answer::No);
        Check("refused: down for its time from the answer", f.Update(1179, Answer::None));
        Check("refused: then up", !f.Update(1180, Answer::None) && !f.busy());
    }
    // Direct, but it could not be asked (no Jin, no thing): the button.
    {
        Flow f;
        f.Start(true, 1000, 150);
        Check("unavailable: the button",
              f.Update(1016, Answer::Unavailable) && f.event() == Event::FellBack);
    }
    {
        Flow f;
        f.Start(true, 1000, 150);
        Check("threw: the button", f.Update(1016, Answer::Threw) && f.event() == Event::FellBack);
    }
    // Direct, and no answer comes (the game's thread paused): the button after kAnswerMs.
    {
        Flow f;
        f.Start(true, 1000, 150);
        Check("no answer: still waiting before the limit", !f.Update(1000 + kAnswerMs - 1, Answer::None));
        Check("no answer: the button at the limit",
              f.Update(1000 + kAnswerMs, Answer::None) && f.event() == Event::TimedOut);
        Check("no answer: up after its time", !f.Update(1000 + kAnswerMs + 150, Answer::None));
    }

    // The mailbox between the XR thread and the game's.
    {
        Mailbox box;
        Check("nothing waits at first", !box.Waiting(Action::Heal));
        const uint32_t n = box.Post(Action::Heal);
        Check("an ask waits", box.Waiting(Action::Heal) && !box.Waiting(Action::HorseCall));
        Check("no answer before the game's", box.Take(Action::Heal, n) == Answer::None);
        box.Reply(Action::Heal, Answer::No);
        Check("answered", !box.Waiting(Action::Heal) && box.Take(Action::Heal, n) == Answer::No);
        const uint32_t m = box.Post(Action::Heal);
        Check("a new ask does not read the old answer", box.Take(Action::Heal, m) == Answer::None);
        box.Reply(Action::Heal, Answer::Yes);
        Check("the new answer", box.Take(Action::Heal, m) == Answer::Yes);
        const uint32_t a = box.Post(Action::HorseCall);
        const uint32_t b = box.Post(Action::HorseCall);
        box.Reply(Action::HorseCall, Answer::Unavailable);
        Check("one answer serves both asks waiting",
              box.Take(Action::HorseCall, a) == Answer::Unavailable &&
                  box.Take(Action::HorseCall, b) == Answer::Unavailable);
    }

    std::printf("%s (%d failed)\n", g_failed ? "FAILED" : "all passed", g_failed);
    return g_failed ? 1 : 0;
}
