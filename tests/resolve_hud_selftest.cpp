// Offline checks for Resolve shown in real time (src/game/ResolveHud.h): mushin.txt's
// `resolve_hud` word, when the mod's change is played through the game's setter (a jump at once,
// a drain at most every 250 ms, nothing when the setter's own value stands), and the pips' text,
// time and linger.
//
//   build\bin\resolve_hud_selftest.exe

#include <cstdio>
#include <cstring>

#include "game/ResolveHud.h"

using namespace tsv::resolvehud;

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

void TestMode() {
    bool bad = true;
    Check("mode: none is on (both)", ParseMode("", &bad) == Mode::Both && !bad);
    Check("mode: Mushin's words alone", ParseMode("slow 0.1 drain 3 resolve 1", &bad) == Mode::Both && !bad);
    Check("mode: off", ParseMode("slow 0.1\nresolve_hud off\n") == Mode::Off);
    Check("mode: game", ParseMode("resolve_hud game") == Mode::Game);
    Check("mode: pips", ParseMode("resolve_hud pips") == Mode::Pips);
    Check("mode: on", ParseMode("resolve_hud off resolve_hud on") == Mode::Both);
    Check("mode: a bad word kept, said", ParseMode("resolve_hud loud", &bad) == Mode::Both && bad);
    Check("mode: nothing after it, said", ParseMode("resolve_hud", &bad) == Mode::Both && bad);
    Check("mode: a comment", ParseMode("# resolve_hud off\nslow 0.1") == Mode::Both);
    Check("mode: a comment after it", ParseMode("resolve_hud pips # not game") == Mode::Pips);
    Check("mode: `resolve` is Mushin's, not ours", ParseMode("resolve off") == Mode::Both);
    Check("mode: the parts", SyncOn(Mode::Both) && PipsOn(Mode::Both) && SyncOn(Mode::Game) &&
                                 !PipsOn(Mode::Game) && !SyncOn(Mode::Pips) && PipsOn(Mode::Pips) &&
                                 !SyncOn(Mode::Off) && !PipsOn(Mode::Off));
    Check("mode: names", std::strncmp(ModeName(Mode::Off), "off", 3) == 0);
}

void TestSync() {
    // The setter stored 3.0; Mushin's start spent 1.0 (a jump): at once.
    Check("sync: a spend of 1 at once", SyncDue(1000, 2.0f, 3.0f, true, 0));
    Check("sync: a spend of 1 just after the last call", SyncDue(1040, 2.0f, 3.0f, true, 1000));
    Check("sync: but not in the same image", !SyncDue(1010, 2.0f, 3.0f, true, 1000));
    // A drain: a little at a time, at most every 250 ms.
    Check("sync: a drain's bit waits", !SyncDue(1100, 2.95f, 3.0f, true, 1000));
    Check("sync: a drain's bit at 250 ms", SyncDue(1250, 2.95f, 3.0f, true, 1000));
    Check("sync: a drain's first bit (no call yet)", SyncDue(1000, 2.95f, 3.0f, true, 0));
    // Nothing to tell.
    Check("sync: the same", !SyncDue(5000, 3.0f, 3.0f, true, 1000));
    Check("sync: within the float's slack", !SyncDue(5000, 3.002f, 3.0f, true, 1000));
    Check("sync: no stored value yet", !SyncDue(5000, 2.0f, 3.0f, false, 0));
    Check("sync: not a Resolve", !SyncDue(5000, -1.0f, 3.0f, true, 0) &&
                                     !SyncDue(5000, 2.0f, 1.0e9f, true, 0));
    // A gain of the mod's (a top-up) too.
    Check("sync: a top-up", SyncDue(5000, 4.0f, 1.0f, true, 0));
}

void TestText() {
    char t[48];
    Text(2.6f, 4.0f, t, sizeof(t));
    Check("text: 2.6 of 4", std::strcmp(t, "Resolve [##+-] 2.6") == 0);
    Text(4.0f, 4.0f, t, sizeof(t));
    Check("text: full", std::strcmp(t, "Resolve [####] 4.0") == 0);
    Text(0.0f, 3.0f, t, sizeof(t));
    Check("text: empty", std::strcmp(t, "Resolve [---] 0.0") == 0);
    Text(1.3f, 5.0f, t, sizeof(t));
    Check("text: 1.3 of 5", std::strcmp(t, "Resolve [#----] 1.3") == 0);
    Text(1.0f, 0.0f, t, sizeof(t));
    Check("text: most not known", std::strcmp(t, "Resolve 1.0") == 0);
    Text(2.0f, 50.0f, t, sizeof(t));
    Check("text: at most 10 pips", std::strcmp(t, "Resolve [##--------] 2.0") == 0);
    Text(-3.0f, 4.0f, t, sizeof(t));
    Check("text: not a Resolve reads 0", std::strcmp(t, "Resolve [----] 0.0") == 0);
    Check("text: fits the banner (27 columns)", std::strlen("Resolve [##########] 10.0") <= 27);
}

void TestReadout() {
    Readout r;
    char t[48];
    ReadoutIn in;
    in.known = true;
    in.most = 4.0f;
    in.resolve = 3.0f;
    in.now = 1000;
    ReadoutOut o = r.Update(in, t, sizeof(t));
    Check("readout: nothing running, no change: hidden", !o.show && !o.began);
    in.running = true;  // Mushin begins
    in.now = 1100;
    o = r.Update(in, t, sizeof(t));
    Check("readout: Mushin: up", o.show && o.began && o.redraw);
    in.now = 1120;
    o = r.Update(in, t, sizeof(t));
    Check("readout: the same text: no redraw yet", o.show && !o.redraw && !o.began);
    in.resolve = 2.9f;
    in.now = 1140;
    o = r.Update(in, t, sizeof(t));
    Check("readout: a new tenth: redraw", o.show && o.redraw && std::strcmp(t, "Resolve [##+-] 2.9") == 0);
    in.now = 1140 + kBannerMs / 2;
    o = r.Update(in, t, sizeof(t));
    Check("readout: its time refreshed", o.show && o.redraw);
    in.running = false;  // Mushin ends
    in.now = 5000;
    o = r.Update(in, t, sizeof(t));
    Check("readout: lingers after the end", o.show);
    in.now = 5000 + kLingerMs - 1;
    o = r.Update(in, t, sizeof(t));
    Check("readout: still lingering", o.show);
    in.now = 5000 + kLingerMs;
    o = r.Update(in, t, sizeof(t));
    Check("readout: down after the linger", !o.show && o.ended);
    in.now = 9000;
    in.modChange = true;  // a Kage-Kubi or Iai cost
    in.resolve = 1.9f;
    o = r.Update(in, t, sizeof(t));
    Check("readout: a mod's change: up", o.show && o.began);
    in.modChange = false;
    in.now = 9000 + kLingerMs + 1;
    o = r.Update(in, t, sizeof(t));
    Check("readout: 2 s after it: down", !o.show && o.ended);
    in.running = true;
    in.known = false;
    in.now = 20000;
    o = r.Update(in, t, sizeof(t));
    Check("readout: Resolve not known: hidden", !o.show);
}

// 2026-12-16 (game_hud.txt health drops the game's own pips): every change, a refused heal, the
// whole pips' ticks, and waiting for Ki's readout.
void TestEveryChange() {
    Check("pips: one gained", WholePips(2.0f, 3.0f) == 1);
    Check("pips: one spent (a heal)", WholePips(3.0f, 2.0f) == -1);
    Check("pips: a share of one: none", WholePips(2.1f, 2.6f) == 0);
    Check("pips: crossing a whole one counts", WholePips(2.9f, 3.1f) == 1);
    Check("pips: a hair under counts as whole", WholePips(2.998f, 4.0f) == 1);
    Check("pips: two at once", WholePips(0.5f, 2.5f) == 2);
    Check("pips: not a Resolve", WholePips(-1.0f, 3.0f) == 0 && WholePips(1.0f, 1.0e9f) == 0);

    Readout r;
    char t[64];
    ReadoutIn in;
    in.known = true;
    in.most = 4.0f;
    in.resolve = 2.0f;
    in.now = 1000;
    ReadoutOut o = r.Update(in, t, sizeof(t));
    Check("every change: nothing yet: hidden", !o.show);
    in.gameChange = true;  // a kill gave one
    in.resolve = 3.0f;
    in.now = 1100;
    o = r.Update(in, t, sizeof(t));
    Check("every change: the game's own change shows it", o.show && o.began &&
                                                             std::strcmp(t, "Resolve [###-] 3.0") == 0);
    in.gameChange = false;
    in.now = 1100 + kLingerMs;
    o = r.Update(in, t, sizeof(t));
    Check("every change: down after the linger", !o.show && o.ended);
    // A heal refused for lack of Resolve.
    in.resolve = 0.4f;
    in.refused = true;
    in.now = 5000;
    o = r.Update(in, t, sizeof(t));
    Check("refused: shown, and why", o.show && std::strcmp(t, "Resolve [----] 0.4: not enough to heal") == 0);
    in.refused = false;
    in.now = 5000 + kLingerMs - 1;
    o = r.Update(in, t, sizeof(t));
    Check("refused: the reason stays with it", o.show && std::strstr(t, "not enough") != nullptr);
    in.now = 5000 + kLingerMs;
    o = r.Update(in, t, sizeof(t));
    Check("refused: then down", !o.show);
    // Ki's readout has the strip: the change waits, its time held.
    in.gameChange = true;
    in.resolve = 1.0f;
    in.yield = true;
    in.now = 9000;
    o = r.Update(in, t, sizeof(t));
    Check("yield: not shown while Ki's readout is up", !o.show);
    in.gameChange = false;
    in.now = 9000 + 3 * kLingerMs;  // Ki's readout stays a long time
    o = r.Update(in, t, sizeof(t));
    Check("yield: still waiting", !o.show);
    in.yield = false;
    in.now += 16;
    o = r.Update(in, t, sizeof(t));
    Check("yield: shown once the strip is free", o.show && o.began);
    in.now += kLingerMs;
    o = r.Update(in, t, sizeof(t));
    Check("yield: for its own time, then down", !o.show);
    Check("text: the refusal fits the readout's buffer",
          std::strlen("Resolve [##########] 10.0: not enough to heal") < 64);
}

}  // namespace

int main() {
    TestMode();
    TestSync();
    TestText();
    TestReadout();
    TestEveryChange();
    std::printf("resolve_hud_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
