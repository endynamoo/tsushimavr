// Offline checks for Legends' real scene behind the title (src/game/TitleScene.h):
// title_scene.txt, the names behind the hashes the research found, the request's layout as
// Legends' own warp builds it, what is done with each warp request, the hash stored for the
// island while it is the title, and when it gets its own back.
//
//   build\bin\title_scene_selftest.exe

#include <cstdio>
#include <cstring>
#include <string>

#include "game/TitleScene.h"

using namespace tsv::titlescene;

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

Settings Of(const char* text, int* bad = nullptr) {
    int b = 0;
    const Settings s = Parse(text, &b);
    if (bad) *bad = b;
    return s;
}

void TestFile() {
    int bad = -1;
    Check("file: no file is off", Settings{}.mode == Mode::Off);
    Check("file: empty is off", Of("", &bad).mode == Mode::Off && bad == 0);
    Check("file: blank lines are off", Of("\r\n\n \t\n", &bad).mode == Mode::Off && bad == 0);
    Check("file: probe", Of("probe", &bad).mode == Mode::Probe && bad == 0);
    Check("file: legends", Of("legends\r\n", &bad).mode == Mode::Legends && bad == 0);
    Check("file: mission", Of("  MISSION ", &bad).mode == Mode::Mission && bad == 0);
    Check("file: off", Of("legends\noff\n", &bad).mode == Mode::Off && bad == 0);
    Check("file: a comment after the word", Of("legends # the island", &bad).mode == Mode::Legends && bad == 0);
    Check("file: a comment line changes nothing", Of("# legends", &bad).mode == Mode::Off && bad == 0);
    Check("file: the last mode wins", Of("probe\nlegends\n", &bad).mode == Mode::Legends && bad == 0);
    Check("file: an unknown word is counted", Of("red\n", &bad).mode == Mode::Off && bad == 1);
    Check("file: a word that only starts the same is not it",
          Of("legend\nprobes\n", &bad).mode == Mode::Off && bad == 2);
    Check("file: two modes on a line are not understood",
          Of("probe legends\n", &bad).mode == Mode::Off && bad == 1);

    const Settings d;
    Check("file: the defaults: title's flags, 3 tries, bounce 20 s",
          d.flags == FlagsFrom::Title && d.tries == 3 && d.bounceS == 20);
    Settings s = Of("legends\nflags legends\ntries 5\nbounce 30\n", &bad);
    Check("file: flags legends, tries, bounce", s.mode == Mode::Legends &&
                                                    s.flags == FlagsFrom::Legends &&
                                                    s.tries == 5 && s.bounceS == 30 && bad == 0);
    s = Of("flags 0x6622011\n", &bad);
    Check("file: flags as hex", s.flags == FlagsFrom::Custom && s.customFlags == 0x6622011 && bad == 0);
    s = Of("flags legends\nflags title\n", &bad);
    Check("file: flags title", s.flags == FlagsFrom::Title && bad == 0);
    s = Of("flags 123\nflags red\nflags 0x\nflags 0x1FFFFFFFF\n", &bad);
    Check("file: flags must be title, legends or hex in 32 bits", s.flags == FlagsFrom::Title && bad == 4);
    s = Of("tries 0\ntries 11\ntries two\n", &bad);
    Check("file: tries 1 to 10", s.tries == 3 && bad == 3);
    s = Of("bounce 0\n", &bad);
    Check("file: bounce 0 turns the rule off", s.bounceS == 0 && bad == 0);
    s = Of("bounce -1\nbounce 601\n", &bad);
    Check("file: bounce 0 to 600", s.bounceS == 20 && bad == 2);
    s = Of("tries 2 3\n", &bad);
    Check("file: three words on a line are not understood", s.tries == 3 && bad == 1);
    Check("file: names", std::string(ModeName(Mode::Off)) == "off" &&
                             std::string(ModeName(Mode::Probe)) == "probe" &&
                             std::string(ModeName(Mode::Legends)) == "legends" &&
                             std::string(ModeName(Mode::Mission)) == "mission" &&
                             std::string(FlagsName(FlagsFrom::Legends)) == "legends");
}

// The hashes are +0x4E0870's (MainMenu.h NameHash), as the game stores them.
void TestNames() {
    using tsv::mainmenu::NameHash;
    Check("names: the title world", NameHash("ghost_title") == kTitleWorldHash);
    Check("names: the island", NameHash("tsu") == kIslandHash);
    Check("names: Legends' menu mission", NameHash("m_lm_menu") == kMenuMissionHash);
    Check("names: its task", NameHash("t_menu") == kMenuTaskHash);
    Check("names: the training mission", NameHash("m_lm_training") == kTrainingHash);
    Check("names: known names", std::string(KnownName(kIslandHash)) == "tsu" &&
                                    std::string(KnownName(kMenuMissionHash)) == "m_lm_menu" &&
                                    KnownName(12345) == nullptr);
}

// The layout +0x864B30 builds: a path of two hashes, count at +0x28; the warp states.
void TestLayout() {
    const Path p = MenuPath();
    Check("layout: a path is 0x38 bytes", sizeof(Path) == 0x38);
    Check("layout: Legends' menu path is m_lm_menu > t_menu",
          p.count == 2 && p.hashes[0] == kMenuMissionHash && p.hashes[1] == kMenuTaskHash &&
              p.hashes[2] == 0 && p.hashes[3] == 0 && p.hashes[4] == 0);
    Check("layout: the request's world after its package",
          kReqWorld == kReqPackage + 8 && kReqPathCount == kReqPaths + 8);
    Check("layout: the warp copies the request to +0x30", kWarpWorld == 0x30 + kReqWorld);
    Check("layout: 44 states, LoadWorld and Done by name",
          kStateCount == 44 && std::string(StateName(kStateLoadWorld)) == "LoadWorld" &&
              std::string(StateName(kStateDone)) == "Done" &&
              std::string(StateName(0x19)) == "SpawnHero" && std::string(StateName(-1)) == "?" &&
              std::string(StateName(44)) == "?");
}

void TestFlags() {
    Settings s;
    Check("flags: the title's are kept", SwapFlags(s) == kTitleFlags);
    Check("flags: the title's are queued and load their world",
          (kTitleFlags & kQueued) && (kTitleFlags & kLoadsWorld));
    s.flags = FlagsFrom::Legends;
    Check("flags: Legends', queued as the title's", SwapFlags(s) == (kLegendsFlags | kQueued));
    s.flags = FlagsFrom::Custom;
    s.customFlags = 0x40;
    Check("flags: custom always queued and loading the world", SwapFlags(s) == 0x141);
    Check("flags: the scene changes for legends and mission only",
          ChangesScene(Mode::Legends) && ChangesScene(Mode::Mission) && !ChangesScene(Mode::Probe) &&
              !ChangesScene(Mode::Off));
}

Request TitleRequest() {
    Request r;
    r.fromTitle = true;
    r.worldIsTitle = true;
    r.worldStatic = true;
    r.paths = 0;
    r.flags = kTitleFlags;
    return r;
}

void TestDecide() {
    Settings legends;
    legends.mode = Mode::Legends;
    Settings mission;
    mission.mode = Mode::Mission;
    Settings probe;
    probe.mode = Mode::Probe;
    const History fresh;

    Decision d = Decide(legends, true, TitleRequest(), fresh);
    Check("decide: legends swaps the title's warp", d.act == Act::Legends && d.flags == kTitleFlags);
    legends.flags = FlagsFrom::Legends;
    d = Decide(legends, true, TitleRequest(), fresh);
    Check("decide: with Legends' flags", d.act == Act::Legends && d.flags == (kLegendsFlags | kQueued));
    legends.flags = FlagsFrom::Title;
    d = Decide(mission, true, TitleRequest(), fresh);
    Check("decide: mission adds the path, the flags stay", d.act == Act::Mission && d.flags == kTitleFlags);
    Check("decide: probe changes nothing", Decide(probe, true, TitleRequest(), fresh).act == Act::None);
    Check("decide: off changes nothing", Decide(Settings{}, true, TitleRequest(), fresh).act == Act::None);
    Check("decide: not without the checks", Decide(legends, false, TitleRequest(), fresh).act == Act::None);

    Request r = TitleRequest();
    r.fromTitle = false;
    Check("decide: only WarpForTitleWorld's warp", Decide(legends, true, r, fresh).act == Act::None &&
                                                     Decide(mission, true, r, fresh).act == Act::None);
    r = TitleRequest();
    r.worldIsTitle = false;
    Check("decide: only when the world is ghost_title's literal", Decide(legends, true, r, fresh).act == Act::None);
    r = TitleRequest();
    r.worldStatic = false;
    Check("decide: legends needs the literal's refcount 0", Decide(legends, true, r, fresh).act == Act::None);
    Check("decide: mission does not (the world is not touched)",
          Decide(mission, true, r, fresh).act == Act::Mission);
    r = TitleRequest();
    r.paths = 1;
    Check("decide: a title warp with paths already is left", Decide(legends, true, r, fresh).act == Act::None);
    r.paths = -1;
    Check("decide: unreadable paths are left", Decide(mission, true, r, fresh).act == Act::None);
    r = TitleRequest();
    r.flags = 0x200302;
    Check("decide: other flags are left", Decide(legends, true, r, fresh).act == Act::None);

    History h;
    h.swaps = 2;
    Check("decide: the third swap of a launch", Decide(legends, true, TitleRequest(), h).act == Act::Legends);
    h.swaps = 3;
    Check("decide: not a fourth (tries 3)", Decide(legends, true, TitleRequest(), h).act == Act::None);
    h.swaps = 0;
    h.bounced = true;
    Check("decide: never after a bounce", Decide(legends, true, TitleRequest(), h).act == Act::None &&
                                              Decide(mission, true, TitleRequest(), h).act == Act::None);
}

void TestBounce() {
    Settings s;
    Check("bounce: not loaded since the swap is not a bounce", !Bounced(s, -1));
    Check("bounce: 5 s after the island loaded", Bounced(s, 5000));
    Check("bounce: 19.9 s", Bounced(s, 19900));
    Check("bounce: 20 s is a quit to the title, not a bounce", !Bounced(s, 20000));
    s.bounceS = 0;
    Check("bounce: 0 turns it off", !Bounced(s, 10));
}

void TestHash() {
    Check("hash: the island after a swap is stored as the title",
          StoredHash(kIslandHash, true) == kTitleWorldHash);
    Check("hash: the island without a swap is the island", StoredHash(kIslandHash, false) == kIslandHash);
    Check("hash: another world after a swap is itself", StoredHash(kTitleWorldHash, true) == kTitleWorldHash &&
                                                            StoredHash(77, true) == 77);

    Check("give back: at the next warp's LoadWorld", GiveBack(true, true, kStateLoadWorld, kTitleWorldHash));
    Check("give back: or any later state", GiveBack(true, true, kStateDone, kTitleWorldHash));
    Check("give back: not before LoadWorld (the title is still up)",
          !GiveBack(true, true, kStateLoadWorld - 1, kTitleWorldHash));
    Check("give back: not while the title's own warp runs", !GiveBack(true, false, kStateDone, kTitleWorldHash));
    Check("give back: not when the island is not the title", !GiveBack(false, true, kStateDone, kTitleWorldHash));
    Check("give back: not over another hash (the game stored its own)",
          !GiveBack(true, true, kStateDone, kIslandHash));
    Check("give back: not past Done", !GiveBack(true, true, kStateDone + 1, kTitleWorldHash));
}

void TestLobby() {
    // When a line is due.
    Check("lobby: nothing before a world loads", !LobbyDue(5000, 0, 0, 0, 0));
    Check("lobby: the first line at once", LobbyDue(5000, 5000, 0, 0, 0));
    Check("lobby: not again within 2 s", !LobbyDue(6999, 5000, 5000, 1, 1));
    Check("lobby: again after 2 s", LobbyDue(7000, 5000, 5000, 1, 1));
    Check("lobby: not past the 40 s window", !LobbyDue(5000 + kLobbyWindowMs + 1, 5000, 44000, 3, 3));
    Check("lobby: at most 20 lines a world", !LobbyDue(9000, 5000, 6000, kLobbyLinesPerWorld, 20));
    Check("lobby: at most 100 lines a launch", !LobbyDue(9000, 5000, 6000, 1, kLobbyLineBudget));
    Check("lobby: a clock before the load is not due", !LobbyDue(4000, 5000, 0, 0, 0));

    // The line.
    LobbyReading r;
    r.sinceWorldS = 4.0;
    r.world = "ghost_title";
    r.title = true;
    std::string line = LobbyLine(r);
    Check("lobby line: the head", line.rfind("title scene: lobby 4.0 s after \"ghost_title\" loaded (title): ", 0) == 0);
    Check("lobby line: nothing read", line.find("camera not read") != std::string::npos &&
                                          line.find("main view poses not read") != std::string::npos &&
                                          line.find("Jin not read") != std::string::npos &&
                                          line.find("bank ?, session ?, Legends gate ?") != std::string::npos);
    r.camOk = true;
    r.camPos[0] = 100.0f;
    r.camFwd[1] = 1.0f;
    r.camAgeMs = 12;
    r.poses = 0;
    r.jinRead = true;
    r.jin = 0x1234;
    r.jinPosOk = true;
    r.jinPos[0] = 103.0f;
    r.jinPos[2] = 4.0f;
    r.bank = 0;
    r.session = 2;
    r.gate = 3;
    line = LobbyLine(r);
    Check("lobby line: the camera", line.find("camera (100.0 0.0 0.0) looking (0.0 1.0 0.0), 12 ms old") !=
                                        std::string::npos);
    Check("lobby line: no poses is the floating screen",
          line.find("posed 0 times since the last line (the game's own camera") != std::string::npos);
    Check("lobby line: Jin and his distance", line.find("Jin 0x1234 at (103.0 0.0 4.0), 5.0 units from the camera") !=
                                                  std::string::npos);
    Check("lobby line: the globals", line.find("bank 0, session 2, Legends gate 3") != std::string::npos);
    r.poses = 30;
    r.islandAsTitle = true;
    r.jin = 0;
    line = LobbyLine(r);
    Check("lobby line: poses are the VR view", line.find("posed 30 times since the last line (the mod's camera hook") !=
                                                   std::string::npos);
    Check("lobby line: the island as the title", line.find("loaded (the island as the title): ") != std::string::npos);
    Check("lobby line: no Jin", line.find("; no Jin;") != std::string::npos);
}

}  // namespace

int main() {
    TestFile();
    TestNames();
    TestLayout();
    TestFlags();
    TestDecide();
    TestBounce();
    TestHash();
    TestLobby();
    std::printf("title_scene_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
