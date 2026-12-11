// Offline checks for xrEndFrame's time by layers, the swapchain ledger and the stall guard
// (src/xr/LayerStall.h).
//
//   build\bin\layer_stall_selftest.exe

#include <cstdio>
#include <cstring>
#include <string>

#include "xr/LayerStall.h"

using namespace tsv::layerstall;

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

Set Gameplay(uint32_t hud, bool banner) {
    Set s;
    s.Add(Kind::Projection);
    s.Add(Kind::Hud, hud);
    if (banner) s.Add(Kind::Banner);
    return s;
}

void Sets() {
    const Set a = Gameplay(7, false);
    const Set b = Gameplay(7, true);
    Check("set: total", a.Total() == 8 && b.Total() == 9);
    Check("set: equal and not", a == Gameplay(7, false) && a != b);
    char text[64];
    Describe(b, text, sizeof(text));
    Check("set: described", std::string(text) == "[projection 1 hud 7 banner 1]");
    Describe(Set{}, text, sizeof(text));
    Check("set: none", std::string(text) == "[none]");
    char tiny[6];
    Describe(b, tiny, sizeof(tiny));
    Check("set: a small buffer ends", std::strlen(tiny) < sizeof(tiny));
    Set big;
    big.Add(Kind::Hud, 300);
    Check("set: a count stops at 255", big.n[static_cast<int>(Kind::Hud)] == 255);
}

void Meter() {
    EndMeter m;
    Second s;
    Check("meter: the first roll starts", !m.Roll(1000, &s));
    // The 18:39 session: the HUD's 8 layers stall every frame at 100 ms; the menu's 4 do not.
    for (int i = 0; i < 10; ++i) m.Add(Gameplay(7, false), 99000, true);
    Set menu;
    menu.Add(Kind::Screen);
    menu.Add(Kind::InGame, 3);
    for (int i = 0; i < 5; ++i) m.Add(menu, 1200, false);
    Check("meter: not before a second", !m.Roll(1999, &s));
    Check("meter: a second", m.Roll(2000, &s));
    Check("meter: loops and stalls", s.loops == 15 && s.stalled == 10 && s.inPlay == 10 &&
                                         s.stalledInPlay == 10 && s.mostLayers == 8);
    Check("meter: two sets", s.count == 2 && s.buckets[0].loops == 10 &&
                                 s.buckets[0].stalled == 10 && s.buckets[1].stalled == 0);
    Check("meter: worth a line", WorthLogging(s));
    char line[512];
    Format(s, line, sizeof(line));
    const std::string text(line);
    Check("meter: the line names the stalled set",
          text.find("[projection 1 hud 7] 10 loops, end 99.00/99.0 ms, 10 stalled") != std::string::npos);
    Check("meter: the line names the calm set",
          text.find("[ingame 3 screen 1] 5 loops, end 1.20/1.2 ms, 0 stalled") != std::string::npos ||
              text.find("[screen 1 ingame 3]") != std::string::npos);
    char small[20];
    Format(s, small, sizeof(small));
    Check("meter: a small buffer ends", std::strlen(small) < sizeof(small));
    // A calm second: nothing to log.
    for (int i = 0; i < 72; ++i) m.Add(Gameplay(7, false), 800, true);
    Check("meter: the next second", m.Roll(3000, &s));
    Check("meter: a calm second is not logged", !WorthLogging(s) && s.loops == 72);
    // More sets than buckets: counted apart.
    for (int k = 0; k < kBuckets + 2; ++k) m.Add(Gameplay(static_cast<uint32_t>(k), false), 500, true);
    m.Roll(4000, &s);
    Check("meter: other sets counted", s.count == kBuckets && s.otherLoops == 2);
}

void Ledgers() {
    Ledger l;
    l.Create(Chain::Panel);
    for (int i = 0; i < 3; ++i) {
        l.Acquire(Chain::Eyes);
        l.Acquire(Chain::Eyes);
        l.Release(Chain::Eyes);
        l.Release(Chain::Eyes);
    }
    l.Acquire(Chain::Hud);
    Check("ledger: balanced eyes", l.Of(Chain::Eyes).held == 0 && l.Of(Chain::Eyes).acquired == 6);
    Check("ledger: a held HUD image", l.Of(Chain::Hud).held == 1);
    char text[256];
    l.FormatAndReset(text, sizeof(text));
    const std::string t(text);
    Check("ledger: the line", t.find("eyes 6/6") != std::string::npos &&
                                  t.find("hud 1/0 HELD 1") != std::string::npos &&
                                  t.find("panel 0/0 MADE 1 DESTROYED 0") != std::string::npos);
    Check("ledger: reset, the held kept", l.Of(Chain::Eyes).acquired == 0 && l.Of(Chain::Hud).held == 1);
    l.Destroy(Chain::Hud);
    Check("ledger: destroyed lets go of its images", l.Of(Chain::Hud).held == 0);
    l.FormatAndReset(text, sizeof(text));
    l.FormatAndReset(text, sizeof(text));
    Check("ledger: a quiet second", std::string(text) == "swapchains (acquired/released, held now):");
}

void Guards() {
    const GuardSettings g;
    Guard guard;
    Check("guard: a calm second", guard.Tick(g, true, 0, 8) == Act::None && !guard.Cut());
    Check("guard: one bad second is not enough", guard.Tick(g, true, 10, 8) == Act::None);
    Check("guard: two in a row cut", guard.Tick(g, true, 10, 8) == Act::Cut && guard.Cut() &&
                                         guard.HoldS() == 10);
    // Calm with fewer layers for the hold: the parts come back.
    Act last = Act::None;
    for (uint32_t i = 0; i < 10; ++i) last = guard.Tick(g, true, 0, 3);
    Check("guard: restored after the hold", last == Act::Restore && !guard.Cut());
    // The stalls come back with the parts: cut again, for twice as long.
    guard.Tick(g, true, 10, 8);
    Check("guard: cut again, longer", guard.Tick(g, true, 10, 8) == Act::Cut && guard.HoldS() == 20 &&
                                          guard.Cuts() == 2);
    // Stalls with the fewer layers: not the layers; the guard stops for the session.
    guard.Tick(g, true, 10, 3);
    Check("guard: quits when the stalls go on without the layers",
          guard.Tick(g, true, 10, 3) == Act::Quit && !guard.Cut() && guard.Quit());
    Check("guard: quiet after quitting", guard.Tick(g, true, 10, 8) == Act::None &&
                                             guard.Tick(g, true, 10, 8) == Act::None && !guard.Cut());

    Guard few;
    few.Tick(g, true, 10, 3);
    Check("guard: few layers are never cut", few.Tick(g, true, 10, 3) == Act::None && !few.Cut());
    Guard menu;
    menu.Tick(g, false, 10, 8);
    Check("guard: out of play never cuts", menu.Tick(g, false, 10, 8) == Act::None);
    Guard broken;
    broken.Tick(g, true, 10, 8);
    broken.Tick(g, true, 0, 8);
    Check("guard: a calm second breaks the run", broken.Tick(g, true, 10, 8) == Act::None);
    Guard longest;
    uint32_t hold = 0;
    for (int c = 0; c < 8; ++c) {
        longest.Tick(g, true, 10, 8);
        longest.Tick(g, true, 10, 8);
        hold = longest.HoldS();
        for (uint32_t i = 0; i < hold; ++i) longest.Tick(g, true, 0, 3);
    }
    Check("guard: the hold stops at its most", hold == g.mostHoldS);
}

}  // namespace

int main() {
    Sets();
    Meter();
    Ledgers();
    Guards();
    std::printf("layer_stall_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
