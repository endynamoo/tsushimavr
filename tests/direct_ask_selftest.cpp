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
    Check("horse mount: the type-25 thing, 000000F72E79D0C9, the game's 117 first, RT after",
          SpecOf(Action::Mount).thing == 25 && SpecOf(Action::Mount).keys[0] == 0xF72E79D0C9ull &&
              ReasonAt(SpecOf(Action::Mount), 0) == 117 && ReasonAt(SpecOf(Action::Mount), 1) == 123 &&
              ReasonAt(SpecOf(Action::Heal), 0) == 123 &&
              std::string(SpecOf(Action::Mount).button) == "RT");
    Check("horse mount: mount_direct is its word, on with no file",
          Parse("").on[static_cast<int>(Action::Mount)] &&
              !Parse("mount_direct off").on[static_cast<int>(Action::Mount)]);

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

    // --- Step 4: the mod's own X and Y, asked with a target ---
    using tsv::gamemove::Kind;
    {
        Config d = Parse("");
        bool all = true;
        for (int i = 0; i < kSwitches; ++i) all = all && d.on[i];
        Check("step 4: no file, every move on", all);
        const std::string shipped =
            "horse_call_direct on\nheal_direct on\nassassinate_direct on\nfinisher_direct on\n"
            "counter_direct on\ndodge_counter_direct on\nexecution_direct on\n"
            "end_suffering_direct on\nmushin_x_direct on\nheavy_direct on\n";
        Check("step 4: the shipped text, all on", Parse(shipped) == Config{});
        const tsv::padinject::Settings pad = tsv::padinject::ParseSettings(true, shipped);
        Check("step 4: the new words do not turn the pad's direct way on",
              !pad.direct && !pad.vigem);
        d = Parse("finisher_direct off\ncounter_direct 0\nheavy_direct false\n");
        Check("step 4: each word its own switch",
              !d.on[SwitchOf(XMove::Finisher)] && !d.on[SwitchOf(XMove::Counter)] &&
                  !d.on[SwitchOf(XMove::Heavy)] && d.on[SwitchOf(XMove::DodgeDash)] &&
                  d.on[SwitchOf(XMove::MushinX)] && d.on[SwitchOf(Action::HorseCall)]);
        SetConfig(d);
        Check("step 4: On() reads them", !On(XMove::Finisher) && !On(XMove::Counter) &&
                                             On(XMove::EndSuffering) && On(Action::Heal));
        SetConfig(Config{});
        Check("step 4: all on again", On(XMove::Finisher) && On(XMove::Heavy));
        bool unique = true;
        for (int i = 0; i < kSwitches; ++i)
            for (int j = i + 1; j < kSwitches; ++j)
                unique = unique && std::string(SwitchWord(i)) != SwitchWord(j);
        Check("step 4: every switch has its own word", unique);
    }
    // Step 1 (docs/OPENXR-ONLY.md): crouch_direct, on with no file or no word, its own switch.
    {
        Check("crouch_direct: on with no file", Parse("").on[kCrouchSwitch]);
        Config c = Parse("crouch_direct off\n");
        Check("crouch_direct: off", !c.on[kCrouchSwitch] && c.on[kBlockSwitch] &&
                                        c.on[SwitchOf(Action::Heal)]);
        c = Parse("block_direct off\n");
        Check("crouch_direct: block_direct off leaves it on", c.on[kCrouchSwitch]);
        Check("crouch_direct: its word and name",
              std::string(SwitchWord(kCrouchSwitch)) == "crouch_direct" &&
                  std::string(SwitchName(kCrouchSwitch)).find("crouch") != std::string::npos);
        SetConfig(Parse("crouch_direct 0"));
        Check("crouch_direct: OnCrouch() reads it", !OnCrouch() && OnBlock());
        SetConfig(Config{});
        Check("crouch_direct: on again", OnCrouch());
        Check("crouch_direct: the switches fit the bits", kSwitches <= 31);
        const tsv::padinject::Settings pad = tsv::padinject::ParseSettings(true, "crouch_direct on\n");
        Check("crouch_direct: not the pad's `direct`", !pad.direct);
    }
    // Which presses are asked.
    {
        XMove m = XMove::Heavy;
        Check("finisher -> the finisher", XMoveOf(Kind::Finisher, false, &m) && m == XMove::Finisher);
        Check("parry counter -> the counter", XMoveOf(Kind::Counter, false, &m) && m == XMove::Counter);
        Check("dodge dash -> the dash strike",
              XMoveOf(Kind::DodgeDash, false, &m) && m == XMove::DodgeDash);
        Check("execution", XMoveOf(Kind::Execution, false, &m) && m == XMove::Execution);
        Check("end of suffering", XMoveOf(Kind::EndSuffering, false, &m) && m == XMove::EndSuffering);
        Check("Mushin's X (and the refused dive's X)",
              XMoveOf(Kind::Mushin, false, &m) && m == XMove::MushinX);
        Check("Kage-Kubi pair finisher: the finisher",
              XMoveOf(Kind::KageKubi, false, &m) && m == XMove::Finisher);
        Check("Kage-Kubi pair heavy: the heavy", XMoveOf(Kind::KageKubi, true, &m) && m == XMove::Heavy);
        Check("the assassination stays step 3's", !XMoveOf(Kind::Assassination, false, &m));
        Check("the kinds already asked press nothing",
              !XMoveOf(Kind::MushinDive, false, &m) && !XMoveOf(Kind::IaiCounter, false, &m) &&
                  !XMoveOf(Kind::TantoImpale, false, &m) && !XMoveOf(Kind::Backstab, false, &m));
        Check("the standoff is its own", !XMoveOf(Kind::Standoff, false, &m));
    }
    // The keys, things and order.
    {
        Check("counter: C35806AF769BB7FF on the katana",
              SpecOf(XMove::Counter).keys[0] == 0xC35806AF769BB7FFull &&
                  SpecOf(XMove::Counter).thing == kKatana);
        Check("dash strike: the dive's ask C35806AF2D079700 on the katana",
              SpecOf(XMove::DodgeDash).keys[0] == 0xC35806AF2D079700ull &&
                  SpecOf(XMove::DodgeDash).thing == kKatana);
        Check("end of suffering: 7C81438F87D68CB5 on the hidden tanto",
              SpecOf(XMove::EndSuffering).keys[0] == 0x7C81438F87D68CB5ull &&
                  SpecOf(XMove::EndSuffering).thing == kHiddenTanto);
        Check("Mushin's X: the light combo 83 then 84",
              SpecOf(XMove::MushinX).keys[0] == 0x74BF08798839B183ull &&
                  SpecOf(XMove::MushinX).keys[1] == 0x74BF08798839B184ull);
        Check("heavy: 522BABA1B8C7943C, D, E", SpecOf(XMove::Heavy).keys[2] == 0x522BABA1B8C7943Eull);
        uint64_t k[4] = {};
        Check("finisher: the known key before one is learned",
              KeysToAsk(XMove::Finisher, 0, k) == 1 && k[0] == 0x74BF0C27C640EF4Eull);
        Check("no key is the X at once", !AsksFirst(true, 0));
        Check("off: the button at once", !AsksFirst(false, 2));
        Check("on with a key: asked first", AsksFirst(true, 1));
        Check("finisher: the learned key first, then the known one",
              KeysToAsk(XMove::Finisher, 0x816916C8CE2857B1ull, k) == 2 && k[0] == 0x816916C8CE2857B1ull &&
                  k[1] == 0x74BF0C27C640EF4Eull);
        Check("counter: its key only (a learned key is not taken for it)",
              KeysToAsk(XMove::Counter, 0x1234ull, k) == 1 && k[0] == 0xC35806AF769BB7FFull);
        Check("heavy: three keys in order", KeysToAsk(XMove::Heavy, 0, k) == 3 &&
                                                k[0] == 0x522BABA1B8C7943Cull &&
                                                k[2] == 0x522BABA1B8C7943Eull);
    }
    // Learning the finisher's key from the plan the game took for the mod's X.
    {
        Check("the light combo is never learned", !Learnable(XMove::Finisher, 0x74BF08798839B183ull));
        Check("0 is never learned", !Learnable(XMove::Finisher, 0));
        Check("only the learning moves learn", !Learnable(XMove::Counter, 0x816916C8CE2857B1ull));
        Check("no window: nothing learned", !NoteXPlan(1000, 0x816916C8CE2857B1ull, 7, false));
        ExpectX(XMove::Counter, 2000);
        Check("a non-learning move opens no window",
              !NoteXPlan(1000, 0x816916C8CE2857B1ull, 7, false) && LearnedKey(XMove::Counter) == 0);
        ExpectX(XMove::Finisher, 2000);
        Check("the mod's own ask is not the X", !NoteXPlan(1000, 0x816916C8CE2857B1ull, 7, true));
        Check("the light combo plan: not learned, the window stays",
              !NoteXPlan(1000, 0x74BF08798839B184ull, 7, false));
        Check("past the window: not learned", !NoteXPlan(2001, 0x816916C8CE2857B1ull, 7, false));
        Check("in the window: learned", NoteXPlan(1500, 0x816916C8CE2857B1ull, 7, false));
        int type = 0;
        Check("the key and its thing kept",
              LearnedKey(XMove::Finisher, &type) == 0x816916C8CE2857B1ull && type == 7);
        Check("the window closes once learned", !NoteXPlan(1600, 0x27432D28FAF7FCE4ull, 7, false));
        Check("the execution's own key apart", LearnedKey(XMove::Execution) == 0);
        ExpectX(XMove::Finisher, 3000);
        Check("the same key again: not news", !NoteXPlan(2500, 0x816916C8CE2857B1ull, 7, false));
        ExpectX(XMove::Finisher, 4000);
        Check("a new key replaces it", NoteXPlan(3500, 0x27432D28FAF7FCE4ull, 7, false) &&
                                           LearnedKey(XMove::Finisher) == 0x27432D28FAF7FCE4ull);
    }

    std::printf("%s (%d failed)\n", g_failed ? "FAILED" : "all passed", g_failed);
    return g_failed ? 1 : 0;
}
