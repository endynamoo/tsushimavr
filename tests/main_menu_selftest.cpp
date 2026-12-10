// Offline checks for the title menu (src/game/MainMenu.h): main_menu.txt, the label rules and
// what is done to each label.
//
//   build\bin\main_menu_selftest.exe

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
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

    s = Parse("vr on\nyard on\nyard off\n", &bad);
    Check("parse: the VR menu's `vr` and `yard` words are understood", bad == 0);
    s = Parse("yard maybe\n", &bad);
    Check("parse: `yard` takes only on or off", bad == 1);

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

void TestRelaid() {
    // Bout 251: Back from the game's Options lays the title's rows out again as before.
    const std::vector<RowKey> plan = {{1, 10, false}, {2, 11, true}, {3, 0, false}, {4, 12, false}, {5, 13, true}};
    std::vector<RowKey> seen = {{1, 10, false}, {2, 11, true}, {4, 12, false}, {5, 13, true}};
    Check("relaid: the same rows keep the plan at once", RelaidAsBefore(plan, seen));
    Check("relaid: in another order too",
          RelaidAsBefore(plan, {{5, 13, true}, {4, 12, false}, {2, 11, true}, {1, 10, false}}));
    Check("relaid: not all seen yet waits", !RelaidAsBefore(plan, {{1, 10, false}, {2, 11, true}}));
    seen[1].blanked = false;
    Check("relaid: a row no longer blanked builds again", !RelaidAsBefore(plan, seen));
    seen[1] = {9, 11, true};
    Check("relaid: another row object builds again", !RelaidAsBefore(plan, seen));
    seen[1] = {2, 11, true};
    seen.push_back({6, 14, false});
    Check("relaid: an extra row builds again", !RelaidAsBefore(plan, seen));
    Check("relaid: no plan builds", !RelaidAsBefore({}, {}));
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

// --- The title with Options in the corner (the owner, after bout 195) ----------------------
// A fake title: the eight rows in the decoded order; the game moves its cursor one row on each
// new push of a way (it wraps), 8 ms later; Options' box is not known, so its highlight is
// inferred as SkipTick does. The player's pushes reach the game unless the mod keeps them
// (holdSides for Left and Right, holdAll for every way, as armed the image before); the mod's
// presses always do. With the Options screen open, the title's cursor does not move.
constexpr int kOptions = 5;
const char* const kNames[8] = {"Start", "New Game", "Legends", "Load", "Sign in", "Options", "Credits", "Quit"};

struct Title {
    MenuNav nav;
    uint64_t now = 1000;
    int cursor = 0;
    int options = kOptions;  // -1: Options in its row (no corner)
    std::vector<std::pair<uint64_t, int>> moves;  // the game's pending moves (when, +1 / -1)
    uint64_t playerNav = 0;
    NavPush push = NavPush::None;
    bool confirm = false;
    bool holdSides = false, holdAll = false, holdA = false;
    bool optionsOpen = false;
    bool dropNextPress = false;  // the game misses the mod's next press
    int modPresses = 0;
    int keptFromGame = 0;   // the player's pushes the mod kept
    int aHeld = 0;          // the player's A kept from the game
    int picked = -1;        // the row the player's A picked
    uint64_t blankSince = 0;
    uint64_t longestBlank = 0;  // the longest the cursor stayed on a blanked row
    uint64_t passedSince = 0;
    uint64_t longestPassed = 0;  // on Options while not brought there by Right
    std::vector<NavOut> events;
    std::vector<int> rests;  // the shown rows the cursor came to rest on, in order

    int High() const {  // as SkipTick
        if (cursor != kOptions) return cursor;
        const int last = nav.Skip().Last();
        return last == kOptions || StepWay(last, kOptions, 8) != 0 ? kOptions : -1;
    }
    void Step() {
        for (size_t i = 0; i < moves.size();) {
            if (moves[i].first <= now) {
                if (!optionsOpen) cursor = (cursor + moves[i].second + 8) % 8;
                moves.erase(moves.begin() + static_cast<long long>(i));
            } else {
                ++i;
            }
        }
        const NavOut o = nav.Tick(now, High(), kBlanked, options, push, confirm, playerNav, true, true);
        push = NavPush::None;
        confirm = false;
        holdSides = o.holdSides;
        holdAll = o.holdAll;
        holdA = o.holdA;
        if (o.press != 0) {
            ++modPresses;
            if (dropNextPress) {
                dropNextPress = false;
            } else {
                moves.push_back({now + 8, o.press});
            }
        }
        if (o.corner.event != CornerEvent::None || o.skip.event != SkipEvent::None) events.push_back(o);
        const bool onBlank = kBlanked[static_cast<size_t>(cursor)];
        blankSince = onBlank ? (blankSince ? blankSince : now) : 0;
        if (blankSince) longestBlank = std::max<uint64_t>(longestBlank, now - blankSince);
        const bool passed = options >= 0 && cursor == kOptions && nav.Corner().State() != CornerState::AtOptions &&
                            nav.Corner().State() != CornerState::Opened;
        passedSince = passed ? (passedSince ? passedSince : now) : 0;
        if (passedSince) longestPassed = std::max<uint64_t>(longestPassed, now - passedSince);
        now += 6;
    }
    void Run(uint64_t ms) {
        const uint64_t end = now + ms;
        while (now < end) Step();
        if (rests.empty() || rests.back() != cursor) rests.push_back(cursor);
    }
    // The player pushes a way and holds it `holdMs`, then lets go and waits `restMs`.
    void Flick(NavPush p, uint64_t holdMs = 150, uint64_t restMs = 1200) {
        push = p;
        const bool side = p == NavPush::Left || p == NavPush::Right;
        const bool kept = holdAll || (side && holdSides);
        if (kept) {
            ++keptFromGame;
        } else if (!side) {
            moves.push_back({now + 8, p == NavPush::Down ? 1 : -1});
        }
        const uint64_t end = now + holdMs;
        while (now < end) {
            playerNav = now;
            Step();
        }
        Run(restMs);
    }
    void PressA() {
        if (holdA) {
            ++aHeld;
        } else if (cursor == kOptions) {
            optionsOpen = true;
        } else {
            picked = cursor;
        }
        confirm = true;
        Step();
    }
    int Count(CornerEvent e) const {
        int c = 0;
        for (const NavOut& o : events) c += o.corner.event == e ? 1 : 0;
        return c;
    }
    const NavOut* Last(CornerEvent e) const {
        for (size_t i = events.size(); i-- > 0;) {
            if (events[i].corner.event == e) return &events[i];
        }
        return nullptr;
    }
};

bool NeverOnBlank(const Title& t) { return t.longestBlank < 700 && t.longestPassed < 700; }

void TestBout195Replay() {
    // Bout 195's nine pushes (22:38:22 .. 34.8): Down, Down, Up, Up, Down, Up, Down, Down, Down.
    // Then Options sat between Load and Quit: Load -> Down -> Options (a push "too many").
    // Now each push moves exactly one shown row: Start, Load, Quit only.
    Title t;
    t.Run(500);
    const NavPush bout[9] = {NavPush::Down, NavPush::Down, NavPush::Up,   NavPush::Up,  NavPush::Down,
                             NavPush::Up,   NavPush::Down, NavPush::Down, NavPush::Down};
    const int want[9] = {3, 7, 3, 0, 3, 0, 3, 7, 0};  // Load, Quit, Load, Start, ... Quit, Start
    bool all = true;
    for (int i = 0; i < 9; ++i) {
        t.Flick(bout[i]);
        if (t.cursor != want[i]) {
            all = false;
            std::printf("  push %d: on %s, want %s\n", i + 1, kNames[t.cursor], kNames[want[i]]);
        }
    }
    Check("bout 195 replay: each push one shown row (Load, Quit, Load, Start, Load, Start, Load, Quit, Start)", all);
    Check("bout 195 replay: never resting on a blank or on Options", NeverOnBlank(t));
    Check("bout 195 replay: no corner move without Right", t.Count(CornerEvent::Started) == 0);
    // Load -> Quit: the player's push lands on Sign in, then 3 presses: Options, Credits, Quit.
    Title u;
    u.cursor = 3;
    u.Run(300);
    const int before = u.modPresses;
    u.Flick(NavPush::Down);
    Check("Load -> Quit: 3 presses past Sign in, Options, Credits", u.cursor == 7 && u.modPresses - before == 3);
    const int mid = u.modPresses;
    u.Flick(NavPush::Up);
    Check("Quit -> Load: 3 presses back", u.cursor == 3 && u.modPresses - mid == 3);
    Check("Load <-> Quit: the confirm held back on the way", NeverOnBlank(u));
    // The A while the skip passes Options: held back.
    Title v;
    v.cursor = 3;
    v.Run(300);
    v.push = NavPush::Down;
    v.moves.push_back({v.now + 8, 1});
    for (int i = 0; i < 40 && v.cursor != kOptions; ++i) v.Step();
    Check("A while passing Options: on Options mid-skip", v.cursor == kOptions && v.holdA);
    v.PressA();
    Check("A while passing Options: held back, Options not opened", v.aHeld == 1 && !v.optionsOpen);
    v.Run(1500);
    Check("A while passing Options: on to Quit", v.cursor == 7);
}

void TestCornerFromEachRow() {
    struct Case {
        int from;
        NavPush back;
        int presses;
        int way;
        const char* name;
    };
    const Case cases[3] = {{0, NavPush::Left, 5, 1, "Start"},
                           {3, NavPush::Down, 2, 1, "Load"},
                           {7, NavPush::Up, 2, -1, "Quit"}};
    for (const Case& c : cases) {
        Title t;
        t.cursor = c.from;
        t.Run(300);
        const int before = t.modPresses;
        char label[160];
        Check((std::snprintf(label, sizeof(label), "corner %s: Right on the row is the mod's", c.name), label),
              t.holdSides && !t.holdAll);
        t.Flick(NavPush::Right, 150, 1800);
        const NavOut* started = t.Last(CornerEvent::Started);
        std::snprintf(label, sizeof(label), "corner %s: Right kept from the game, %d presses to Options", c.name,
                      c.presses);
        Check(label, t.keptFromGame == 1 && started && started->corner.presses == c.presses &&
                         t.modPresses - before == c.presses && t.cursor == kOptions);
        std::snprintf(label, sizeof(label), "corner %s: the presses go %s, through the order", c.name,
                      c.way > 0 ? "down" : "up");
        bool ways = true;
        for (const NavOut& o : t.events) {
            if (o.corner.event == CornerEvent::Pressed) ways = ways && o.corner.press == c.way;
        }
        Check(label, ways);
        std::snprintf(label, sizeof(label), "corner %s: on Options, at rest, A free", c.name);
        Check(label, t.nav.Corner().State() == CornerState::AtOptions && !t.holdA && t.holdAll &&
                         t.Count(CornerEvent::Arrived) == 1);
        std::snprintf(label, sizeof(label), "corner %s: the skip does nothing meanwhile", c.name);
        bool quiet = true;
        for (const NavOut& o : t.events) quiet = quiet && o.skip.event == SkipEvent::None;
        Check(label, quiet);
        t.Run(2000);
        std::snprintf(label, sizeof(label), "corner %s: stays on Options", c.name);
        Check(label, t.cursor == kOptions && t.modPresses - before == c.presses);
        const int mid = t.modPresses;
        t.Flick(c.back, 150, 1800);
        std::snprintf(label, sizeof(label), "corner %s: back (kept from the game), %d presses home", c.name,
                      c.presses);
        const NavOut* home = t.Last(CornerEvent::Arrived);
        // Back from Options always goes to Start (bout 198): kOptions presses up.
        Check(label, t.cursor == 0 && t.modPresses - mid == kOptions && t.keptFromGame == 2 && home &&
                         home->corner.backHome && t.nav.Corner().State() == CornerState::Idle);
        std::snprintf(label, sizeof(label), "corner %s: never resting on a blank", c.name);
        Check(label, NeverOnBlank(t) && t.longestBlank < 400);
        std::snprintf(label, sizeof(label), "corner %s: then the skip again, Right free to go again", c.name);
        Check(label, !t.holdAll && t.holdSides);
    }
    {
        // Up or Down on Options goes home whichever row it came from; Right there does nothing.
        Title t;
        t.cursor = 0;
        t.Run(300);
        t.Flick(NavPush::Right, 150, 1800);
        const int at = t.modPresses;
        t.Flick(NavPush::Right);
        Check("corner: Right on Options does nothing", t.cursor == kOptions && t.modPresses == at);
        t.Flick(NavPush::Down, 150, 1800);
        Check("corner: Down on Options back to Start (where it came from)", t.cursor == 0);
        t.Flick(NavPush::Left);
        Check("corner: Left on a row: kept, nothing", t.cursor == 0 && t.keptFromGame == 4);
    }
    {
        // A during the jump is held back; A on Options opens it; the Options screen gets every
        // input; back on the title, Down moves on past the blanks.
        Title t;
        t.cursor = 0;
        t.Run(300);
        t.push = NavPush::Right;
        ++t.keptFromGame;
        for (int i = 0; i < 50; ++i) t.Step();  // mid-jump
        Check("corner A: mid-jump the confirm is held", t.holdA && t.nav.Corner().State() == CornerState::Going);
        t.PressA();
        Check("corner A: held back, nothing picked", t.aHeld == 1 && t.picked == -1);
        t.Run(1800);
        Check("corner A: still on to Options", t.cursor == kOptions);
        t.PressA();
        t.Run(100);
        Check("corner A: opens Options", t.optionsOpen && t.aHeld == 1 &&
                                             t.nav.Corner().State() == CornerState::Opened);
        Check("corner A: the Options screen gets Left, Right and the rest", !t.holdSides && !t.holdAll && !t.holdA);
        const int presses = t.modPresses;
        t.Flick(NavPush::Right);
        t.Flick(NavPush::Down);
        Check("corner A: no presses while it is open", t.modPresses == presses && t.cursor == kOptions);
        t.optionsOpen = false;  // B: back on the title, the cursor on Options
        t.Flick(NavPush::Down, 150, 1500);
        Check("corner A: back on the title, Down goes past the blanks to Quit",
              t.cursor == 7 && t.Count(CornerEvent::Closed) == 1 && t.nav.Corner().State() == CornerState::Idle);
        Check("corner A: Right is the mod's again", t.holdSides);
    }
    {
        // Right while the skip is still moving the cursor: queued, then the jump from where it
        // arrives.
        Title t;
        t.cursor = 0;
        t.Run(300);
        t.push = NavPush::Down;
        t.moves.push_back({t.now + 8, 1});
        for (int i = 0; i < 5; ++i) t.Step();  // on New Game, the skip about to press
        t.Flick(NavPush::Right, 100, 2500);
        Check("corner queued: Right during the skip, then to Options from Load",
              t.Count(CornerEvent::Queued) == 1 && t.Last(CornerEvent::Started) &&
                  t.Last(CornerEvent::Started)->corner.row == 3 && t.cursor == kOptions);
        t.Flick(NavPush::Left, 150, 1500);
        Check("corner queued: Left back to Start", t.cursor == 0);
    }
    {
        // A press the game misses: sent again, still to Options.
        Title t;
        t.cursor = 3;
        t.Run(300);
        t.dropNextPress = true;
        t.Flick(NavPush::Right, 150, 2500);
        Check("corner miss: again after a miss, on to Options",
              t.Count(CornerEvent::Missed) == 1 && t.cursor == kOptions && t.modPresses == 3);
    }
    {
        // Options in its row ("options in place"): Down visits it as before; Right is the game's.
        Title t;
        t.options = -1;
        t.cursor = 3;
        t.Run(300);
        Check("no corner: Left and Right are the game's", !t.holdSides);
        t.Flick(NavPush::Down);
        Check("no corner: Down from Load to Options", t.cursor == kOptions);
        t.Flick(NavPush::Right);
        Check("no corner: Right does nothing of the mod's", t.cursor == kOptions && t.keptFromGame == 0 &&
                                                                t.Count(CornerEvent::Started) == 0);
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

// --- The boot menu (boot_menu.txt) ------------------------------------------------------------

void TestBootParse() {
    int bad = -1;
    BootSettings s = ParseBoot("", &bad);
    Check("boot: defaults", bad == 0 && !s.afterAny && s.delayMs == 400 && s.tries == 3 && s.trim && s.tabs &&
                                !s.probe && s.log && s.start == "Save Game" && s.show.size() == 3);
    s = ParseBoot("after any\ndelay 1.5\ntries 5\ntrim 0\ntabs keep\nprobe\nlog 0\n", &bad);
    Check("boot: every line", bad == 0 && s.afterAny && s.delayMs == 1500 && s.tries == 5 && !s.trim && !s.tabs &&
                                  s.probe && !s.log);
    s = ParseBoot("start Restart From Last Checkpoint  # a comment\nshow Exit to Title Screen\nshow load game\n", &bad);
    Check("boot: start and show keep the label's case", bad == 0 && s.start == "Restart From Last Checkpoint" &&
                                                            s.show.size() == 4 && s.show[3] == "Exit to Title Screen");
    s = ParseBoot("show none\nshow Quit Game\nstart none\n", &bad);
    Check("boot: show none, then one; start none", bad == 0 && s.show.size() == 1 && s.start.empty());
    s = ParseBoot("after later\ndelay 11\ntries 0\ntries 2.5\ntabs gone\nlog\nstart\nwhat\n", &bad);
    Check("boot: bad lines", bad == 8 && !s.afterAny && s.delayMs == 400 && s.tries == 3 && s.tabs && s.log &&
                                 s.start == "Save Game");
    s = ParseBoot("AFTER ANY\r\nTabs Keep\r\n", &bad);
    Check("boot: any case, CRLF", bad == 0 && s.afterAny && !s.tabs);
}

void TestBootKinds() {
    const BootSettings s;
    Check("boot kind: Save Game is Start", BootKind(s, "Save Game") == BootRowKind::Start);
    Check("boot kind: any case, spaces", BootKind(s, "  LOAD game ") == BootRowKind::Shown);
    Check("boot kind: Options, Quit Game", BootKind(s, "Options") == BootRowKind::Shown &&
                                               BootKind(s, "Quit Game") == BootRowKind::Shown);
    Check("boot kind: others", BootKind(s, "Restart From Last Checkpoint") == BootRowKind::Other &&
                                   BootKind(s, "Map") == BootRowKind::Other && BootKind(s, "") == BootRowKind::Other);
    BootSettings none = s;
    none.start.clear();
    Check("boot kind: start none", BootKind(none, "Save Game") == BootRowKind::Other);
    // The tabs' text ids, as bout 188 logged them, and the package's rows.
    Check("boot: the tabs", IsPauseTab(0x493A7ABD1845E903ull) && IsPauseTab(0xC83EE0348AC55DD8ull) &&
                                IsPauseTab(0xFD3923112661BFF4ull) && IsPauseTab(0x113439B29E483399ull) &&
                                IsPauseTab(0xCB06802232AB2FD8ull) && IsPauseTab(0xD4B4D13338C497EEull) &&
                                IsPauseTab(0x105B1A3C2ECCF631ull) && IsPauseTab(0xD88FC7A84A16A3C1ull) &&
                                IsPauseTab(0x1FDE31EF928F2DCEull) && IsPauseTab(0xCDFC7200E8E5DA70ull) &&
                                IsPauseTab(0x8817E24295D48521ull));
    Check("boot: rows and the title are no tabs", !IsPauseTab(kTbidOptions) && !IsPauseTab(kTbidLoadGame) &&
                                                      !IsPauseTab(kTbidSaveGame) && !IsPauseTab(kTbidContinue) &&
                                                      !IsPauseTab(kTbidPauseQuitGame));
}

BootRowIn Row(bool seen, BootRowKind k, float y) {
    BootRowIn r;
    r.seen = seen;
    r.kind = k;
    r.y = y;
    return r;
}

void TestBootPlan() {
    using K = BootRowKind;
    // A list as the Options tab may have it: Save Game, Load Game, Restart, Options, Quit Game.
    std::vector<BootRowIn> rows = {Row(true, K::Start, 200), Row(true, K::Shown, 150), Row(true, K::Other, 100),
                                   Row(true, K::Shown, 50), Row(true, K::Shown, 0)};
    BootPlanOut p = PlanBootRows(rows, true);
    Check("boot plan: ok", p.ok && p.compact && p.start == 0 && p.shown == 4);
    Check("boot plan: Restart out", !p.blanked[0] && !p.blanked[1] && p.blanked[2] && !p.blanked[3] && !p.blanked[4]);
    Check("boot plan: the rest moved up", p.ys[0] == 200 && p.ys[1] == 150 && p.ys[3] == 100 && p.ys[4] == 50 &&
                                              p.ys[2] == 100);
    p = PlanBootRows(rows, false);
    Check("boot plan: no collapse", p.ok && !p.compact && p.ys[3] == 50 && p.blanked[2]);
    // A row never seen: nothing moves (it may be anything), the others still go.
    rows[1].seen = false;
    p = PlanBootRows(rows, true);
    Check("boot plan: one not seen", p.ok && !p.compact && p.ys[4] == 0 && p.blanked[2] && !p.blanked[1] &&
                                         std::string(p.why).find("not seen") != std::string::npos);
    // Uneven slots: nothing moves.
    rows[1].seen = true;
    rows[4].y = -10;
    p = PlanBootRows(rows, true);
    Check("boot plan: uneven slots", p.ok && !p.compact && p.blanked[2]);
    // The Map tab's labels: none of ours, no plan.
    p = PlanBootRows({Row(true, K::Other, 10), Row(true, K::Other, 0)}, true);
    Check("boot plan: no row of ours", !p.ok && p.shown == 0);
    p = PlanBootRows({Row(true, K::Shown, 10)}, true);
    Check("boot plan: one row", !p.ok);
    // No Save Game: no Start, the rest still cut down.
    p = PlanBootRows({Row(true, K::Shown, 82), Row(true, K::Other, 0), Row(true, K::Shown, -82)}, true);
    Check("boot plan: no Start", p.ok && p.start == -1 && p.ys[2] == 0 && p.blanked[1]);
}

// Runs the machine over a script of images; each step: the time, and what the images say.
struct BootRun {
    BootSettings s;
    BootMachine m;
    std::vector<BootOut> outs;
    BootOut Step(uint64_t now, bool armed, bool gameplay, bool up, bool title = false, bool close = false) {
        const BootOut o = m.Tick(s, now, armed, gameplay, up, title, close);
        outs.push_back(o);
        return o;
    }
    int Opens() const {
        int n = 0;
        for (const BootOut& o : outs) n += o.pressOpen ? 1 : 0;
        return n;
    }
    int Closes() const {
        int n = 0;
        for (const BootOut& o : outs) n += o.pressClose ? 1 : 0;
        return n;
    }
};

void TestBootMachine() {
    {
        BootRun r;  // the owner's flow: load, first gameplay, START, open, Start, closed
        Check("boot: nothing on the title", r.Step(1000, true, false, false, true).event == BootEvent::None);
        Check("boot: nothing on the loading screen", r.Step(5000, true, false, false).event == BootEvent::None);
        Check("boot: armed at the first gameplay image", r.Step(6000, true, true, false).event == BootEvent::Armed);
        Check("boot: waits the delay", !r.Step(6300, true, true, false).pressOpen);
        BootOut o = r.Step(6400, true, true, false);
        Check("boot: START after the delay", o.pressOpen && o.event == BootEvent::Pressed && o.tries == 1);
        Check("boot: no second press while it opens", !r.Step(6450, true, false, false).pressOpen);
        o = r.Step(6520, true, false, true);
        Check("boot: opened", o.event == BootEvent::Opened && o.session && o.ms == 120);
        Check("boot: session while open", r.Step(9000, true, false, true).session);
        o = r.Step(9100, true, false, true, false, true);
        Check("boot: Start closes", o.pressClose && o.event == BootEvent::ClosePressed && o.session);
        Check("boot: closing", r.Step(9200, true, false, true).session);
        Check("boot: a moment down is not closed", r.Step(9900, true, true, false).event == BootEvent::None);
        o = r.Step(10200, true, true, false);
        Check("boot: closed", o.event == BootEvent::Closed && !o.session && o.ms == 1100);
        Check("boot: once a launch", r.Step(20000, true, false, true).event == BootEvent::None &&
                                         r.m.Phase() == BootPhase::Done && r.Opens() == 1 && r.Closes() == 1);
    }
    {
        BootRun r;  // no auto-continue load this launch
        Check("boot: not armed", r.Step(6000, false, true, false).event == BootEvent::NotArmed &&
                                     r.m.Phase() == BootPhase::Done);
        r.Step(7000, false, true, false);
        Check("boot: not armed: never pressed", r.Opens() == 0);
    }
    {
        BootRun r;  // after any
        r.s.afterAny = true;
        Check("boot: after any", r.Step(6000, false, true, false).event == BootEvent::Armed);
    }
    {
        BootRun r;  // the menu does not open: tries, then gives up
        r.Step(6000, true, true, false);
        r.Step(6400, true, true, false);
        Check("boot: no press before the wait", !r.Step(7800, true, true, false).pressOpen);
        BootOut o = r.Step(7900, true, true, false);
        Check("boot: second try", o.pressOpen && o.tries == 2);
        r.Step(9400, true, true, false);
        r.Step(10900, true, true, false);
        Check("boot: gave up after 3", r.outs.back().event == BootEvent::GaveUp && r.Opens() == 3);
    }
    {
        BootRun r;  // the player opened it first
        r.Step(6000, true, true, false);
        Check("boot: player opened", r.Step(6200, true, false, true).event == BootEvent::PlayerOpened &&
                                         r.Opens() == 0);
    }
    {
        BootRun r;  // a menu up from the first gameplay image on: waited out, never pressed into
        r.Step(6000, true, true, true);
        Check("boot: busy: no press", !r.Step(7000, true, false, true).pressOpen && r.m.Phase() == BootPhase::Delay);
        Check("boot: busy, then down: the delay from then", !r.Step(7100, true, true, false).pressOpen &&
                                                                 !r.Step(7400, true, true, false).pressOpen);
        BootOut o = r.Step(7500, true, true, false);
        Check("boot: busy, then down: pressed", o.pressOpen && r.Opens() == 1);
    }
    {
        BootRun r;  // a menu that never goes
        r.Step(6000, true, true, true);
        Check("boot: busy gives up", r.Step(16000, true, false, true).event == BootEvent::MenuBusy && r.Opens() == 0);
    }
    {
        BootRun r;  // closed by the player (B)
        r.Step(6000, true, true, false);
        r.Step(6400, true, true, false);
        r.Step(6500, true, false, true);
        r.Step(7000, true, false, false);
        BootOut o = r.Step(7300, true, true, false);
        Check("boot: closed by the player", o.event == BootEvent::ClosedByPlayer && !o.session && r.Closes() == 0);
    }
    {
        BootRun r;  // the close does not take: again after the wait, then gives up
        r.Step(6000, true, true, false);
        r.Step(6400, true, true, false);
        r.Step(6500, true, false, true);
        r.Step(7000, true, false, true, false, true);
        Check("boot: no second close during the menu's close", !r.Step(9000, true, false, true).pressClose);
        BootOut o = r.Step(9600, true, false, true);
        Check("boot: second close", o.pressClose && o.tries == 2);
        r.Step(12200, true, false, true);
        r.Step(14800, true, false, true);
        Check("boot: close gave up", r.outs.back().event == BootEvent::CloseGaveUp && r.Closes() == 3 &&
                                         !r.outs.back().session);
    }
    {
        BootRun r;  // the title came back before it opened
        r.Step(6000, true, true, false);
        Check("boot: cancelled", r.Step(6100, true, false, false, true).event == BootEvent::Cancelled);
    }
    {
        BootRun r;  // gameplay while the title world is still loaded: not yet
        Check("boot: not on the title", r.Step(6000, true, true, false, true).event == BootEvent::None &&
                                            r.m.Phase() == BootPhase::Waiting);
    }
}

// The boot menu's cursor: the skip (SkipMachine) over a cut-down list, Restart taken out.
void TestBootSkip() {
    SkipMachine m;
    const std::vector<bool> blanked = {false, false, true, false, false};
    SkipOut o = m.Tick(0, 0, blanked, 0, true);
    o = m.Tick(100, 1, blanked, 90, true);
    o = m.Tick(200, 2, blanked, 190, true);
    Check("boot skip: landed on Restart", o.event == SkipEvent::Landed && o.target == 3 && o.presses == 1 && o.onBlank);
    o = m.Tick(300, 2, blanked, 190, true);
    Check("boot skip: pressed on", o.press == 1 && o.event == SkipEvent::Pressed);
    o = m.Tick(320, 3, blanked, 190, true);
    Check("boot skip: arrived on Options", o.event == SkipEvent::Arrived && !o.onBlank);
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
    TestRelaid();
    TestNextShown();
    TestSkipMachine();
    TestBout195Replay();
    TestCornerFromEachRow();
    TestRowSettings();
    TestBootParse();
    TestBootKinds();
    TestBootPlan();
    TestBootMachine();
    TestBootSkip();
    std::printf("main_menu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
