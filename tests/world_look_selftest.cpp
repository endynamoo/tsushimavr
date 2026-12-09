// Offline checks for the world look's gate (src/game/WorldLook.h) and sunshine's keeping of the
// game's own clock (src/game/Sunshine.h GameClock), from bouts 254-256: the intro's cutscene of
// Adachi and the Khan went white under sunshine's noon clock.
//
//   build\bin\world_look_selftest.exe

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "game/StoryStamp.h"
#include "game/Sunshine.h"
#include "game/WorldLook.h"

using namespace tsv::worldlook;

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

bool Near(float a, float b, float tolerance = 1e-3f) { return std::fabs(a - b) < tolerance; }

Inputs Play() {
    Inputs in;
    in.play = true;
    return in;
}

void TestDecide() {
    bool hold = false;
    Check("decide: play is open", Decide(Play(), &hold) == Why::None && !hold);
    Inputs in = Play();
    in.prologue = true;
    Check("decide: a prologue mission Active closes", Decide(in, &hold) == Why::Prologue);
    in.spiritDone = true;
    Check("decide: the spirit start done: the prologue no longer closes",
          Decide(in, &hold) == Why::None);
    in = Play();
    in.spiritRuns = true;
    Check("decide: the spirit start running closes", Decide(in, &hold) == Why::SpiritStart);
    in.spiritDone = true;
    Check("decide: running wins over done", Decide(in, &hold) == Why::SpiritStart);
    in = Play();
    in.cutscene = true;
    Check("decide: a cutscene closes (anywhere in the game)", Decide(in, &hold) == Why::Cutscene);
    in = Play();
    in.title = true;
    Check("decide: the title closes", Decide(in, &hold) == Why::Title);
    in = Inputs{};
    Check("decide: no image of play, a cutscene or a menu: a load",
          Decide(in, &hold) == Why::Load && !hold);
    in.menu = true;
    Check("decide: a menu alone holds", Decide(in, &hold) == Why::None && hold);
    in = Inputs{};
    in.prologue = true;
    in.cutscene = true;
    Check("decide: the prologue is named before its cutscenes", Decide(in, &hold) == Why::Prologue);
}

void TestGate() {
    Gate g;
    Check("gate: starts closed", !g.open() && g.why() == Why::Starting);
    Why from = Why::None;
    Check("gate: play, not yet open (waits)", !g.Update(Play(), 1000, &from) && !g.open());
    Check("gate: play for less than the wait: still closed",
          !g.Update(Play(), 1000 + kOpenAfterMs - 1, &from) && !g.open());
    Check("gate: opens after the wait", g.Update(Play(), 1000 + kOpenAfterMs, &from) && g.open() &&
                                            from == Why::Starting && g.why() == Why::None);
    Inputs cut = Play();
    cut.cutscene = true;
    Check("gate: a cutscene closes it at once", g.Update(cut, 3000) && !g.open() &&
                                                    g.why() == Why::Cutscene);
    Check("gate: closed again is no change", !g.Update(cut, 3010));
    // Between a cutscene's shots: a moment of play, then the cutscene again: never opens.
    Check("gate: a moment of play", !g.Update(Play(), 3100) && !g.open());
    Check("gate: the cutscene again", !g.Update(cut, 3500) && !g.open());
    Check("gate: play again, the wait starts afresh", !g.Update(Play(), 3600) && !g.open());
    Check("gate: still waiting", !g.Update(Play(), 3600 + kOpenAfterMs - 1) && !g.open());
    from = Why::None;
    Check("gate: opens after the cutscene", g.Update(Play(), 3600 + kOpenAfterMs, &from) &&
                                                g.open() && from == Why::Cutscene);
    Inputs menu;
    menu.menu = true;
    Check("gate: the pause menu keeps it open", !g.Update(menu, 6000) && g.open());
    Check("gate: a load closes it", g.Update(Inputs{}, 7000) && !g.open() && g.why() == Why::Load);
    Check("gate: a menu while closed keeps it closed", !g.Update(menu, 7100) && !g.open());
    Check("gate: play after the menu waits", !g.Update(Play(), 7200) && !g.open());
    Check("gate: then opens", g.Update(Play(), 7200 + kOpenAfterMs) && g.open());
}

// The new game's intro, as bouts 254-256 had it: the prologue from the start, its cutscenes,
// the spirit start, then play on the shore.
void TestIntro() {
    Gate g;
    Inputs in;
    in.prologue = true;
    in.cutscene = true;  // the opening cinematic
    g.Update(in, 1000);
    Check("intro: closed in the opening cutscene", !g.open() && g.why() == Why::Prologue);
    in.cutscene = false;
    in.play = true;  // the beach ride
    for (uint64_t t = 2000; t < 60000; t += 500) g.Update(in, t);
    Check("intro: stays closed on the ride (the prologue)", !g.open() && g.why() == Why::Prologue);
    in.cutscene = true;  // Adachi and the Khan
    g.Update(in, 61000);
    Check("intro: closed in Adachi's cutscene", !g.open());
    in.cutscene = false;
    in.spiritRuns = true;  // the spirit start armed, fading, stamping
    for (uint64_t t = 62000; t < 70000; t += 500) g.Update(in, t);
    Check("intro: closed while the spirit start runs", !g.open() && g.why() == Why::SpiritStart);
    // The stamp completes the prologue; a mission still reads Active for a moment: done wins.
    in.spiritRuns = false;
    in.spiritDone = true;
    Why from = Why::None;
    bool opened = false;
    for (uint64_t t = 70000; t < 72000 && !opened; t += 100) opened = g.Update(in, t, &from);
    Check("intro: opens after the spirit start's done", opened && g.open() &&
                                                         from == Why::SpiritStart);
    // A normal save: no prologue, play resumes after the load.
    Gate n;
    n.Update(Inputs{}, 100);
    Check("save: closed in the load", !n.open() && n.why() == Why::Load);
    opened = false;
    for (uint64_t t = 200; t < 2000 && !opened; t += 100) opened = n.Update(Play(), t, &from);
    Check("save: opens once play resumes", opened && from == Why::Load);
}

void TestPrologueList() {
    using tsv::storystamp::kMissions;
    // Every prologue mission of the stamp's list but the systemics switch, the same ids.
    bool same = kPrologueCount == 8;
    for (int i = 0; i < kPrologueCount && same; ++i) {
        same = kMissions[i].id == kPrologue[i] && std::strcmp(kMissions[i].name, kPrologueNames[i]) == 0;
    }
    Check("prologue: the stamp's missions, in order, without the systemics switch", same);
    Check("prologue: m_gp_invasion Active is the prologue",
          ActivePrologue(0x72FE562F15BBF931ull, kActive) == 0);
    Check("prologue: m_gp_storm Active is the prologue",
          ActivePrologue(0x84D36725E9255C7Bull, kActive) == 7);
    Check("prologue: complete is not", ActivePrologue(0x72FE562F15BBF931ull, 4) < 0);
    Check("prologue: the systemics switch is not",
          ActivePrologue(0xA1F900CAD6C260E9ull, kActive) < 0);
    Check("prologue: another mission is not", ActivePrologue(0x1234ull, kActive) < 0);
}

void TestGameClock() {
    using namespace tsv::sunshine;
    GameClock c;
    float out = 0.0f;
    Check("clock: nothing kept, nothing to give back", !c.kept() && !c.Release(12.0f, &out));
    // Bout 255: the cutscene's world loads at 18:42; ours writes 12:00.
    c.Note(18.7f);
    c.Wrote(12.0f);
    Check("clock: the game's 18:42 kept", c.kept() && Near(c.hour(), 18.7f));
    // The game's clock runs a minute, ours writes it back, ten times.
    for (int i = 0; i < 10; ++i) {
        c.Note(12.0f + 1.5f / 60.0f);
        c.Wrote(12.0f);
    }
    Check("clock: the game's run followed (15 min)", Near(c.hour(), 18.7f + 0.25f));
    Check("clock: given back to the game's hour", c.Release(12.01f, &out) &&
                                                      Near(out, 18.7f + 0.25f + 0.01f) && !c.kept());
    // The game sets its own hour (a load, a cutscene's own) while ours holds: that is the game's.
    GameClock d;
    d.Note(9.0f);
    d.Wrote(12.0f);
    d.Note(18.7f);  // the game jumped
    Check("clock: a jump is the game's own", Near(d.hour(), 18.7f));
    d.Wrote(12.0f);
    // The game set its hour just before the release: already its own, nothing written.
    GameClock e;
    e.Note(17.2f);
    e.Wrote(12.0f);
    Check("clock: set by the game before the release: nothing to write", !e.Release(19.0f, &out) &&
                                                                         !e.kept());
    // Across midnight.
    GameClock f;
    f.Note(23.9f);
    f.Wrote(12.0f);
    f.Note(12.2f);
    Check("clock: the run wraps midnight", Near(f.hour(), 0.1f));
    Check("clock: signed differences", Near(Signed(0.1f, 23.9f), 0.2f) &&
                                           Near(Signed(23.9f, 0.1f), -0.2f));
}

}  // namespace

int main() {
    TestDecide();
    TestGate();
    TestIntro();
    TestPrologueList();
    TestGameClock();
    std::printf("world_look_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
