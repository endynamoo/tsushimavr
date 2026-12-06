// Offline checks for the title menu (src/game/MainMenu.h): main_menu.txt, the label rules and
// what is done to each label.
//
//   build\bin\main_menu_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "game/MainMenu.h"

using namespace tsv::mainmenu;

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

std::vector<std::string> None() { return {}; }

void TestKey() {
    Check("key: upper case", Key("New Game") == "NEW GAME");
    Check("key: outer spaces off", Key("  Options \t") == "OPTIONS");
    Check("key: inner spaces kept", Key("Load  Game") == "LOAD  GAME");
    Check("key: empty", Key("   ").empty());
}

void TestDefaults() {
    const Settings s = Defaults();
    Decision d = Decide(s, "Continue", None());
    Check("default: Continue renamed Start", d.action == Action::Rename && d.to == "Start");
    d = Decide(s, "New Game", None());
    Check("default: New Game is Start with no Continue", d.action == Action::Rename && d.to == "Start");
    d = Decide(s, "New Game", {Key("Continue")});
    Check("default: New Game blanked when Continue is in the menu", d.action == Action::Hide);
    d = Decide(s, "NEW GAME", None());
    Check("default: any case", d.action == Action::Rename);
    Check("default: Legends blanked", Decide(s, "Legends", None()).action == Action::Hide);
    Check("default: Enter Legends Mode blanked",
          Decide(s, "Enter Legends Mode", None()).action == Action::Hide);
    Check("default: Iki Island blanked", Decide(s, "Iki Island", None()).action == Action::Hide);
    Check("default: New Game+ blanked, not taken for New Game",
          Decide(s, "New Game+", None()).action == Action::Hide);
    d = Decide(s, "Options", None());
    Check("default: Options small", d.action == Action::Small && std::fabs(d.scale - 0.7f) < 1e-6f);
    Check("default: Load Game kept", Decide(s, "Load Game", None()).action == Action::Keep);
    Check("default: Quit Game kept", Decide(s, "Quit Game", None()).action == Action::Keep);
    Check("default: other text kept", Decide(s, "Hiyoshi Springs", None()).action == Action::Keep);
    Check("default: empty kept", Decide(s, "", None()).action == Action::Keep);
    Check("default: a label inside a longer text is not it",
          Decide(s, "Continue to the next area", None()).action == Action::Keep);
}

void TestParse() {
    int bad = -1;
    Settings s = Parse("", &bad);
    Check("parse: empty is the defaults", bad == 0 && s.rules.size() == Defaults().rules.size() && s.log);

    s = Parse("# nothing\n\n   \n", &bad);
    Check("parse: comments and blanks", bad == 0 && s.rules.size() == Defaults().rules.size());

    s = Parse("rename Continue = Begin\n", &bad);
    Decision d = Decide(s, "continue", None());
    Check("parse: rename replaces the default", bad == 0 && d.action == Action::Rename && d.to == "Begin");
    Check("parse: rename keeps the rule count", s.rules.size() == Defaults().rules.size());

    s = Parse("rename New Game = Play unless Continue  # comment\n", &bad);
    d = Decide(s, "New Game", None());
    Check("parse: rename with unless", bad == 0 && d.action == Action::Rename && d.to == "Play");
    Check("parse: unless blanks", Decide(s, "New Game", {Key("CONTINUE")}).action == Action::Hide);

    s = Parse("hide Load Game\nkeep Options\nkeep Legends\n", &bad);
    Check("parse: hide", bad == 0 && Decide(s, "Load Game", None()).action == Action::Hide);
    Check("parse: keep drops a default", Decide(s, "Options", None()).action == Action::Keep &&
                                             Decide(s, "Legends", None()).action == Action::Keep);

    s = Parse("small Quit Game 0.5\r\n", &bad);
    d = Decide(s, "Quit Game", None());
    Check("parse: small with a CR", bad == 0 && d.action == Action::Small && std::fabs(d.scale - 0.5f) < 1e-6f);

    s = Parse("defaults off\nhide Legends\n", &bad);
    Check("parse: defaults off", bad == 0 && s.rules.size() == 1 &&
                                     Decide(s, "Continue", None()).action == Action::Keep &&
                                     Decide(s, "Legends", None()).action == Action::Hide);
    s = Parse("defaults off\ndefaults on\n", &bad);
    Check("parse: defaults on again", bad == 0 && s.rules.size() == Defaults().rules.size());

    s = Parse("log 0\n", &bad);
    Check("parse: log 0", bad == 0 && !s.log);

    s = Parse("small Options 0.1\nsmall Options 2\nsmall Options\nrename Continue\nrename = x\n"
              "rename Continue =\nhide\nfly away\nlog 2\ndefaults maybe\n",
              &bad);
    Check("parse: bad lines counted", bad == 10);
    Check("parse: bad lines change nothing", s.rules.size() == Defaults().rules.size() && s.log &&
                                                 Decide(s, "Options", None()).scale == 0.7f);

    s = Parse("rename Continue = " + std::string(65, 'x') + "\n", &bad);
    Check("parse: a new text over 64 refused", bad == 1 && Decide(s, "Continue", None()).to == "Start");

    s = Parse("hide Legends", &bad);
    Check("parse: no last newline", bad == 0 && Decide(s, "Legends", None()).action == Action::Hide);
}

void TestActionText() {
    Check("action text", std::string(ActionText(Action::Hide)) == "blanked" &&
                             std::string(ActionText(Action::Keep)) == "kept");
    Check("blank is not empty", std::string(kBlank).size() == 1);
}


void TestTitleRows() {
    const Settings s = Defaults();
    Check("default: Sign in to PlayStation blanked",
          Decide(s, "Sign in to PlayStation", None()).action == Action::Hide);
    Check("default: Play Credits blanked", Decide(s, "Play Credits", None()).action == Action::Hide);
    Check("default: the sign-in notice is not the row",
          Decide(s, "Sign in to PlayStation to start earning Trophies for PlayStation.", None())
                  .action == Action::Keep);
    Check("title rows: the eight",
          IsTitleRow(kTbidContinue) && IsTitleRow(kTbidNewGame) && IsTitleRow(kTbidLegends) &&
              IsTitleRow(kTbidLoadGame) && IsTitleRow(kTbidSignIn) && IsTitleRow(kTbidOptions) &&
              IsTitleRow(kTbidCredits) && IsTitleRow(kTbidQuitGame));
    Check("title rows: not the pause menu's (Play, Map, Exit)",
          !IsTitleRow(0x105B1A3C2ECCF631ull) && !IsTitleRow(0x493A7ABD1845E903ull) &&
              !IsTitleRow(0x500F4B68959FDA46ull) && !IsTitleRow(~0ull));
    Check("title-only rows: Continue and New Game, not Options, Load or Quit",
          IsTitleOnlyRow(kTbidContinue) && IsTitleOnlyRow(kTbidNewGame) &&
              !IsTitleOnlyRow(kTbidOptions) && !IsTitleOnlyRow(kTbidLoadGame) &&
              !IsTitleOnlyRow(kTbidQuitGame));
    Check("title world: the hash of ghost_title", NameHash("ghost_title") == kTitleWorldHash);
    Check("title world: any case", NameHash("Ghost_Title") == kTitleWorldHash);
    Check("title world: nil is not it", NameHash("ghost_tsushima") != kTitleWorldHash);
}

void TestProbe() {
    int bad = -1;
    Settings s = Parse("probe\n", &bad);
    Check("parse: probe", bad == 0 && s.probe && s.rules.size() == Defaults().rules.size());
    s = Parse("probe 0\n", &bad);
    Check("parse: probe 0", bad == 0 && !s.probe);
    s = Parse("probe 2\n", &bad);
    Check("parse: probe 2 refused", bad == 1 && !s.probe);
    Check("parse: probe off by default", !Parse("", &bad).probe);

    const uint8_t code[6] = {0xB8, 0xFD, 0x00, 0x00, 0x00, 0xC3};
    uint32_t id = 0;
    Check("type id: mov eax, 0xFD; ret", TypeIdOf(code, &id) && id == 0xFD);
    const uint8_t other[6] = {0x48, 0x8B, 0x01, 0xC3, 0x00, 0x00};
    Check("type id: other code refused", !TypeIdOf(other, &id));

    uint8_t a[16] = {}, b[16] = {};
    Check("changed: none", Changed(a, b, 16, 3).empty());
    b[2] = 1;
    b[4] = 1;
    b[12] = 1;
    const std::vector<Span> c = Changed(a, b, 16, 3);
    Check("changed: near ranges joined, far kept apart",
          c.size() == 2 && c[0].from == 2 && c[0].to == 5 && c[1].from == 12 && c[1].to == 13);
    Check("changed: no join", Changed(a, b, 16, 0).size() == 3);
    const uint8_t h[3] = {0x00, 0xAB, 0x7F};
    Check("hex", Hex(h, 3) == "00 ab 7f" && Hex(h, 0).empty());
}

void TestAutoParse() {
    int bad = -1;
    AutoSettings a = ParseAuto("", &bad);
    Check("auto: empty is the defaults",
          bad == 0 && a.delayMs == 2500 && a.presses == 2 && a.gapMs == 3000 && a.key == ConfirmKey::Enter);
    a = ParseAuto("delay 4\npresses 3 # comment\ngap 1.5\nkey space\r\n", &bad);
    Check("auto: numbers and key",
          bad == 0 && a.delayMs == 4000 && a.presses == 3 && a.gapMs == 1500 && a.key == ConfirmKey::Space);
    a = ParseAuto("KEY E", &bad);
    Check("auto: key e, any case, no newline", bad == 0 && a.key == ConfirmKey::E);
    a = ParseAuto("delay 0.1\ndelay 30\npresses 0\npresses 2.5\ngap 0\nkey a\nfly\ndelay\n", &bad);
    Check("auto: bad lines counted", bad == 8);
    Check("auto: bad lines change nothing", a.delayMs == 2500 && a.presses == 2 && a.gapMs == 3000 &&
                                                a.key == ConfirmKey::Enter);
    Check("auto: key text", std::string(KeyText(ConfirmKey::Enter)) == "Enter");
}

void TestAutoSteps() {
    const AutoSettings s;  // 2.5 s, 2 presses, 3 s apart
    AutoState st;
    Check("auto: waits for Continue", AutoNext(s, &st, 1000, true, false, 0) == AutoStep::Wait);
    st.continueAt = 1000;
    Check("auto: waits for the delay", AutoNext(s, &st, 3000, true, false, 500) == AutoStep::Wait);
    Check("auto: presses after the delay",
          AutoNext(s, &st, 3500, true, false, 500) == AutoStep::Press && st.pressed == 1);
    Check("auto: own press is not the player's (within 0.5 s)",
          AutoNext(s, &st, 4000, true, false, 3550) == AutoStep::Wait);
    Check("auto: second try after the gap",
          AutoNext(s, &st, 6600, true, false, 3550) == AutoStep::Press && st.pressed == 2);
    Check("auto: no third try", AutoNext(s, &st, 20000, true, false, 6650) == AutoStep::Done &&
                                    st.finished);
    Check("auto: done stays done", AutoNext(s, &st, 30000, true, false, 0) == AutoStep::Done);

    AutoState loading;
    loading.continueAt = 1000;
    AutoNext(s, &loading, 3500, true, false, 0);
    Check("auto: the title gone after a press: done",
          AutoNext(s, &loading, 4000, false, false, 0) == AutoStep::Done);

    AutoState early;
    early.continueAt = 1000;
    Check("auto: not on the title yet, no press: waits",
          AutoNext(s, &early, 5000, false, false, 0) == AutoStep::Wait && !early.finished);

    AutoState back;
    back.continueAt = 1000;
    Check("auto: never after gameplay (back at the title)",
          AutoNext(s, &back, 5000, true, true, 0) == AutoStep::Done && back.pressed == 0);

    AutoState touched;
    touched.continueAt = 1000;
    Check("auto: the player's own input first cancels it",
          AutoNext(s, &touched, 2000, true, false, 1500) == AutoStep::Done && touched.pressed == 0);

    AutoState after;
    after.continueAt = 1000;
    AutoNext(s, &after, 3500, true, false, 0);
    Check("auto: the player's input after a press stops the tries",
          AutoNext(s, &after, 7000, true, false, 5000) == AutoStep::Done && after.pressed == 1);
}


void TestAutoQueued() {
    const AutoSettings s;
    AutoState st;
    st.continueAt = 1000;
    AutoNext(s, &st, 3500, true, false, 0, false);
    Check("auto: a load queued after the press: no second press (bout 191)",
          AutoNext(s, &st, 6600, true, false, 0, true) == AutoStep::Done && st.pressed == 1 &&
              std::string(st.why).find("load is queued") != std::string::npos);
    AutoState first;
    first.continueAt = 1000;
    Check("auto: a load queued before any press does not count as ours",
          AutoNext(s, &first, 3500, true, false, 0, true) == AutoStep::Press && first.pressed == 1);
    int bad = -1;
    AutoSettings a = ParseAuto("", &bad);
    Check("auto: how is auto by default", a.how == AutoHow::Auto);
    a = ParseAuto("how native\n", &bad);
    Check("auto: how native", bad == 0 && a.how == AutoHow::Native);
    a = ParseAuto("HOW Input", &bad);
    Check("auto: how input, any case", bad == 0 && a.how == AutoHow::Input);
    a = ParseAuto("how fast", &bad);
    Check("auto: how bad", bad == 1 && a.how == AutoHow::Auto);
    Check("auto: how text", std::string(HowText(AutoHow::Native)) == "native");
}

void TestSaves() {
    // +0x531060: 0 auto, 1..10 backup_00..09, 11 + N manual_NNNN.
    Check("slot: auto", SaveNameOfSlot(0) == "auto");
    Check("slot: backup", SaveNameOfSlot(1) == "backup_00" && SaveNameOfSlot(10) == "backup_09");
    Check("slot: manual", SaveNameOfSlot(11) == "manual_0000" && SaveNameOfSlot(41) == "manual_0030");
    Check("slot: debug", SaveNameOfSlot(0x271B) == "debug_0");
    Check("slot: negative", SaveNameOfSlot(-1) == "unknown_-1");
    Check("file: auto", SlotOfSaveFile("auto.sav") == 0 && SlotOfSaveFile("AUTO.SAV") == 0);
    Check("file: manual", SlotOfSaveFile("manual_0030.sav") == 41 && SlotOfSaveFile("manual_0000.sav") == 11);
    Check("file: round trip", SlotOfSaveFile(SaveNameOfSlot(23) + ".sav") == 23);
    Check("file: backups are not Continue's", SlotOfSaveFile("backup_00.sav") == -1);
    Check("file: copies are not slots", SlotOfSaveFile("auto_before_intro_test.sav") == -1 &&
                                            SlotOfSaveFile("manual_12.sav") == -1 &&
                                            SlotOfSaveFile("manual_00x1.sav") == -1 &&
                                            SlotOfSaveFile("user.sav") == -1 && SlotOfSaveFile("auto") == -1);
    std::vector<SaveFile> files = {{"manual_0030.sav", 500}, {"auto.sav", 900}, {"backup_00.sav", 950},
                                   {"auto_oldsave_backup.sav", 990}, {"user.sav", 999}};
    std::string name;
    Check("newest: auto by its time, backups and copies skipped",
          NewestSlot(files, &name) == 0 && name == "auto.sav");
    files[0].writeTime = 1000;
    Check("newest: a newer manual", NewestSlot(files, &name) == 41 && name == "manual_0030.sav");
    Check("newest: none", NewestSlot({{"user.sav", 5}}) == -1 && NewestSlot({}) == -1);
    Check("load kinds: 2..6", !IsLoadKind(1) && IsLoadKind(2) && IsLoadKind(kKindLoadSlot) &&
                                  IsLoadKind(6) && !IsLoadKind(7) && !IsLoadKind(0));
}

void TestRows() {
    Check("rank: the order", RowRank(kTbidContinue) == 0 && RowRank(kTbidOptions) == 5 &&
                                 RowRank(kTbidQuitGame) == 7 && RowRank(0x1234) == -1);
    // Bout 190: the eight rows' y (local, +0x124).
    const std::vector<float> ys = {287, 205, 123, 41, -41, -123, -205, -287};
    Check("slots: bout 190's are even", EvenSlots(ys));
    Check("slots: a gap is not", !EvenSlots({287, 205, 41}));
    Check("slots: upside down is not", !EvenSlots({-287, -205}));
    Check("slots: one is not", !EvenSlots({287}));
    // Start, New Game (blank), Legends (blank), Load, Sign in (blank), Options (corner),
    // Credits (blank), Quit: three stay.
    const std::vector<bool> stays = {true, false, false, true, false, false, false, true};
    const std::vector<float> to = CompactYs(ys, stays);
    Check("compact: Start keeps the top", to[0] == 287);
    Check("compact: Load moves up to the 2nd slot", to[3] == 205);
    Check("compact: Quit to the 3rd slot", to[7] == 123);
    Check("compact: the others keep theirs", to[1] == 205 && to[5] == -123);
    // Bout 190's colours (+0x1FC): d2 d9 d4 normal, 00 00 00 (or ff ff ff on Legends) lit.
    const uint32_t n = 0xFFD4D9D2u, lit = 0xFF000000u, white = 0xFFFFFFFFu;
    Check("highlight: the first", HighlightOf({lit, n, n, n, n, n, n}) == 0);
    Check("highlight: Legends' white", HighlightOf({n, n, white, n, n, n, n}) == 2);
    Check("highlight: the last", HighlightOf({n, n, n, n, n, n, lit}) == 6);
    Check("highlight: none (on the row with no box)", HighlightOf({n, n, n, n, n, n, n}) == -1);
    Check("highlight: two lit is not clear", HighlightOf({lit, lit, n, n, n}) == -2);
    Check("highlight: alpha ignored", HighlightOf({0x00D4D9D2u, n, n, lit}) == 3);
    Check("highlight: too few", HighlightOf({lit, n}) == -2);
    Check("way: down", StepWay(0, 1, 8) == 1);
    Check("way: up", StepWay(4, 3, 8) == -1);
    Check("way: down wraps", StepWay(7, 0, 8) == 1);
    Check("way: up wraps", StepWay(0, 7, 8) == -1);
    Check("way: a jump is not known", StepWay(0, 3, 8) == 0 && StepWay(-1, 3, 8) == 0 &&
                                          StepWay(2, 2, 8) == 0);
    // The corner: bout 190's list at world (-332, 151), boxes 512 each side; the rows' text
    // starts at pixel (116, 102 + 82 k), so Continue's place comes back.
    float x = 0, y = 0;
    CornerLocal(116.0f, 102.0f, 512.0f, -332.0f, 151.0f, &x, &y);
    Check("corner: bout 190's first row comes back", std::fabs(x - 0.0f) < 1.0f && std::fabs(y - 287.0f) < 1.0f);
    CornerLocal(1690.0f, 1020.0f, 512.0f, -332.0f, 151.0f, &x, &y);
    Check("corner: bottom right", std::fabs(x - 1574.0f) < 0.5f && std::fabs(y - (-631.0f)) < 0.5f);
}

// The title's eight rows with the defaults and a save: Start, New Game (blank), Legends
// (blank), Load, Sign in (blank), Options, Credits (blank), Quit.
const std::vector<bool> kBlanked = {false, true, true, false, true, false, true, false};

void TestNextShown() {
    int presses = -1;
    Check("next shown: Start down -> Load, 3 presses",
          NextShown(kBlanked, 0, 1, &presses) == 3 && presses == 3);
    Check("next shown: from New Game down -> Load, 2", NextShown(kBlanked, 1, 1, &presses) == 3 && presses == 2);
    Check("next shown: from Legends up -> Start, 2", NextShown(kBlanked, 2, -1, &presses) == 0 && presses == 2);
    Check("next shown: from Sign in down -> Options, 1", NextShown(kBlanked, 4, 1, &presses) == 5 && presses == 1);
    Check("next shown: from Credits down -> Quit", NextShown(kBlanked, 6, 1, &presses) == 7 && presses == 1);
    Check("next shown: wraps down", NextShown({true, false, true}, 2, 1, &presses) == 1 && presses == 2);
    Check("next shown: wraps up", NextShown({false, true, false}, 0, -1, &presses) == 2 && presses == 1);
    Check("next shown: all others blanked", NextShown({true, true, true}, 1, 1, &presses) == -1 && presses == 0);
    Check("next shown: no way", NextShown(kBlanked, 0, 0, &presses) == -1);
    Check("step row: wraps", StepRow(7, 1, 8) == 0 && StepRow(0, -1, 8) == 7 && StepRow(3, 1, 8) == 4);
}

// Ticks the machine every 6 ms (the game's ~170 images a second) from `from` to `to`, with the
// highlight at `high` and the player's last push at `nav`; the presses sent are collected.
struct Run {
    SkipMachine m;
    uint64_t now = 1000;
    std::vector<SkipOut> events;
    std::vector<SkipOut> presses;
    bool onBlank = false;
    void Until(uint64_t to, int high, uint64_t nav = 0, bool on = true) {
        for (; now < to; now += 6) {
            const SkipOut out = m.Tick(now, high, kBlanked, nav, on);
            onBlank = out.onBlank;
            if (out.event != SkipEvent::None) events.push_back(out);
            if (out.press != 0) presses.push_back(out);
        }
    }
    int Count(SkipEvent e) const {
        int c = 0;
        for (const SkipOut& o : events) c += o.event == e ? 1 : 0;
        return c;
    }
};

void TestSkipMachine() {
    {
        // Bout 193's failure: the player pushes Down from Start and holds the stick for 200 ms.
        // The old skip pressed 28 ms in, under the push. Now: no press while it is held.
        Run r;
        r.Until(1100, 0);
        Check("skip: nothing on a shown row", r.events.empty() && r.presses.empty() && !r.onBlank);
        const uint64_t pushEnd = 1300;
        r.Until(1130, 1, 1100);  // the push (the pad sees the stick held)
        Check("skip: landed on New Game, 2 presses to Load",
              r.Count(SkipEvent::Landed) == 1 && r.events[0].row == 1 && r.events[0].target == 3 &&
                  r.events[0].presses == 2);
        Check("skip: the confirm held back on a blank", r.onBlank);
        for (uint64_t t = 1130; t < pushEnd; t += 14) r.Until(t + 14, 1, t);
        Check("skip: no press while the player holds the stick", r.presses.empty());
        r.Until(pushEnd + 59, 1, pushEnd);
        Check("skip: none in the 60 ms after it is let go", r.presses.empty());
        r.Until(pushEnd + 66, 1, pushEnd);
        Check("skip: then one D-pad Down", r.presses.size() == 1 && r.presses[0].press == 1 &&
                                               r.presses[0].kind == PressKind::Dpad &&
                                               r.presses[0].presses == 1);
        // It moves 10 ms later to Legends (blanked): the second press only after the first is
        // let go (held 100 ms, 80 ms apart).
        const uint64_t first = r.now - 6;  // the image the press went out on
        r.Until(first + 10, 1, pushEnd);
        r.Until(first + 16, 2, pushEnd);
        Check("skip: stepped to Legends", r.Count(SkipEvent::Stepped) == 1);
        r.Until(first + 179, 2, pushEnd);
        Check("skip: the next press waits for the first to be let go", r.presses.size() == 1);
        r.Until(first + 186, 2, pushEnd);
        Check("skip: the second press", r.presses.size() == 2 && r.presses[1].press == 1 &&
                                            r.presses[1].presses == 2);
        r.Until(r.now + 12, 2, pushEnd);
        r.Until(r.now + 30, 3, pushEnd);
        Check("skip: arrived at Load", r.Count(SkipEvent::Arrived) == 1 && !r.m.Active() && !r.onBlank);
        r.Until(r.now + 1000, 3, pushEnd);
        Check("skip: nothing more", r.presses.size() == 2);
    }
    {
        // Up from Load: Legends, New Game, to Start.
        Run r;
        r.Until(1100, 3);
        r.Until(1200, 2);
        Check("skip up: landed, 2 presses to Start", r.Count(SkipEvent::Landed) == 1 && r.events[0].target == 0);
        Check("skip up: pressed Up", !r.presses.empty() && r.presses[0].press == -1);
    }
    {
        // A press that does not move it: again on the D-pad, then the stick, then it stops.
        Run r;
        r.Until(1100, 3);
        r.Until(5000, 4);  // Sign in (blanked), and the highlight never moves
        Check("skip miss: 4 presses", r.presses.size() == 4);
        Check("skip miss: D-pad twice, then the stick",
              r.presses.size() == 4 && r.presses[0].kind == PressKind::Dpad && r.presses[1].kind == PressKind::Dpad &&
                  r.presses[2].kind == PressKind::Stick && r.presses[3].kind == PressKind::Stick);
        Check("skip miss: missed 3 times, then gave up",
              r.Count(SkipEvent::Missed) == 3 && r.Count(SkipEvent::GaveUp) == 1 && !r.m.Active());
        Check("skip miss: the confirm still held back there", r.onBlank);
        r.Until(5100, 5);  // the player moves on, to Options
        Check("skip miss: off the blank row", !r.onBlank && r.presses.size() == 4);
    }
    {
        // The player moves it while the mod waits: the skip starts over from there.
        Run r;
        r.Until(1100, 0);
        r.Until(1110, 1, 1100);  // New Game, the stick held
        r.Until(1200, 2, 1200);  // the player's own repeat: Legends, still held
        Check("skip player: started over on Legends", r.Count(SkipEvent::Landed) == 2 && r.presses.empty());
        r.Until(1260, 3, 1250);  // and on to Load: done, with no press
        Check("skip player: on Load with no press", !r.m.Active() && r.presses.empty() &&
                                                       r.Count(SkipEvent::PlayerMoved) == 1);
    }
    {
        // The player goes back up while the press is out: the skip follows the new way.
        Run r;
        r.Until(1100, 0);
        r.Until(1200, 1);  // New Game: a press Down at about 1106
        Check("skip back: a press out", r.presses.size() == 1 && r.presses[0].press == 1);
        r.Until(1220, 0);  // back to Start (the player's Up), a row the press does not go to
        Check("skip back: the player's move ends it", !r.m.Active() && r.Count(SkipEvent::PlayerMoved) == 1);
    }
    {
        // A stick resting off centre (pushed past 0.2 for the pad, not for the menu): the press
        // goes out after 1.5 s anyway.
        Run r;
        r.Until(1100, 0);
        for (uint64_t t = 1100; t < 2590; t += 14) r.Until(t + 14, 1, t);
        Check("skip drift: waits", r.presses.empty());
        for (uint64_t t = 2590; t < 2700; t += 14) r.Until(t + 14, 1, t);
        Check("skip drift: then presses", r.presses.size() == 1 && r.presses[0].waitedMs >= 1500);
    }
    {
        // A jump (the mouse): which way is not known, no press.
        Run r;
        r.Until(1100, 0);
        r.Until(1200, 4);
        Check("skip jump: no press", r.presses.empty() && r.Count(SkipEvent::Jumped) == 1);
    }
    {
        // "skip 0": nothing, and no confirm held back.
        Run r;
        r.Until(1100, 0, 0, false);
        r.Until(1500, 1, 0, false);
        Check("skip off: nothing", r.presses.empty() && r.events.empty() && !r.onBlank);
    }
    {
        // The menu opens on a blanked row: Down.
        Run r;
        r.Until(1100, 1);
        Check("skip open: Down from the first image on", !r.presses.empty() && r.presses[0].press == 1);
    }
    {
        // Not clear for a few images (-1): nothing changes.
        Run r;
        r.Until(1100, 0);
        r.Until(1200, -1);
        Check("skip unclear: nothing", r.events.empty() && r.presses.empty());
    }
}

void TestRowSettings() {
    int bad = -1;
    Settings s = Parse("", &bad);
    Check("rows: defaults", s.collapse && s.skip && s.corner && s.cornerX == 1690.0f && s.cornerY == 1020.0f);
    s = Parse("collapse 0\nskip 0\noptions in place\n", &bad);
    Check("rows: all off", bad == 0 && !s.collapse && !s.skip && !s.corner);
    s = Parse("options at 1500 980\nskip\n", &bad);
    Check("rows: options at", bad == 0 && s.corner && s.cornerX == 1500.0f && s.cornerY == 980.0f && s.skip);
    s = Parse("options at 3000 10\noptions at 10\noptions at x y\noptions sideways\ncollapse 2\n", &bad);
    Check("rows: bad lines", bad == 5 && s.cornerX == 1690.0f);
    s = Parse("OPTIONS CORNER", &bad);
    Check("rows: options corner", bad == 0 && s.corner);
}

}  // namespace

int main() {
    TestKey();
    TestDefaults();
    TestParse();
    TestActionText();
    TestTitleRows();
    TestProbe();
    TestAutoParse();
    TestAutoSteps();
    TestAutoQueued();
    TestSaves();
    TestRows();
    TestNextShown();
    TestSkipMachine();
    TestRowSettings();
    std::printf("main_menu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
