// Offline checks for Mushin's native locomotion (src/game/MushinLoco.h; the owner, 2026-12-08,
// bout 231: "Mushin still needs to be less sticky ... figure out how we can manipulate it for
// that skill, and then reset it back when we're done"): each dt site's bytes decode to a load of
// the game's dt into the register its hook scales, hooked right after it; the scope's dt; the
// state machine (begin, end on every way out, a load, a fault latched); the snapshot's restore
// check; what native turns off; and mushin.txt's "locomotion" words.
//
//   build\bin\mushin_loco_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/Mushin.h"
#include "game/MushinLoco.h"

using namespace tsv::mushinloco;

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

bool Near(float a, float b, float tolerance = 1e-6f) { return std::fabs(a - b) < tolerance; }

void TestSites() {
    for (int i = 0; i < kSiteCount; ++i) {
        const Site& s = kSites[i];
        char name[160];
        Load load;
        const bool decoded = DecodeLoad(s.check, s.bytes, &load);
        std::snprintf(name, sizeof(name), "site %s: a RIP-relative movss", s.what);
        Check(name, decoded);
        if (!decoded) continue;
        std::snprintf(name, sizeof(name), "site %s: it reads the game's dt", s.what);
        Check(name, load.target == kGameDt);
        std::snprintf(name, sizeof(name), "site %s: into the register its hook scales", s.what);
        Check(name, load.reg == RegIndex(s.reg));
        std::snprintf(name, sizeof(name), "site %s: hooked on the next instruction", s.what);
        Check(name, s.hook == s.check + static_cast<uintptr_t>(load.length));
        for (int j = 0; j < i; ++j) {
            std::snprintf(name, sizeof(name), "site %s: one hook per place", s.what);
            Check(name, kSites[j].hook != s.hook && kSites[j].check != s.check);
        }
    }
    // The move solve's own sites (MoveSolve.h) are not hooked twice.
    const uintptr_t solveSites[] = {0x6A17A4, 0x6A2D5D, 0x6A2D06, 0xC152E8, 0xC155D6, 0xC1575E};
    bool apart = true;
    for (const Site& s : kSites) {
        for (uintptr_t h : solveSites) apart = apart && s.hook != h;
    }
    Check("sites: none of the move solve's hooks taken again", apart);
    // A known load decodes, an unknown one does not.
    const uint8_t rex[16] = {0xF3, 0x44, 0x0F, 0x10, 0x0D, 0x10, 0x9B, 0x88, 0x00};
    Load l;
    Check("decode: +0xC152DF movss xmm9, [game dt]",
          DecodeLoad(0xC152DF, rex, &l) && l.reg == 9 && l.length == 9 && l.target == kGameDt);
    const uint8_t mul[16] = {0xF3, 0x0F, 0x59, 0x05, 0, 0, 0, 0};
    Check("decode: a mulss is not a load", !DecodeLoad(0x1000, mul, &l));
    const uint8_t reg[16] = {0xF3, 0x0F, 0x10, 0xC1};
    Check("decode: a register move is not a load", !DecodeLoad(0x1000, reg, &l));
    // The walks' first bytes are the ones the research read.
    Check("walks: think +0x88BB90 starts sub rsp, 0x28",
          kThinkWalk.bytes[0] == 0x48 && kThinkWalk.bytes[3] == 0x28 && kThinkWalk.ownerOffset == 0x20);
    Check("walks: move +0x88C8F0 starts push rbx", kMoveWalk.bytes[0] == 0x40 &&
                                                       kMoveWalk.bytes[1] == 0x53 &&
                                                       kMoveWalk.ownerOffset == 0x48);
}

void TestScopeDt() {
    const float dt = 0.0011f, real = 0.011f;
    Check("dt: in scope x10", Near(ScopeDt(true, true, 10.0f, dt, dt, real), 0.011f));
    Check("dt: out of scope left", ScopeDt(false, true, 10.0f, dt, dt, real) == dt);
    Check("dt: native off left", ScopeDt(true, false, 10.0f, dt, dt, real) == dt);
    Check("dt: not the game's dt as loaded left", ScopeDt(true, true, 10.0f, 0.5f, dt, real) == 0.5f);
    Check("dt: a clock of 1 left", ScopeDt(true, true, 1.0f, dt, dt, real) == dt);
    Check("dt: a clock not sane left", ScopeDt(true, true, NAN, dt, dt, real) == dt);
    Check("dt: zero left", ScopeDt(true, true, 10.0f, 0.0f, 0.0f, real) == 0.0f);
    // Held to 3 real dts (a hitch is no bigger step than the game would make).
    Check("dt: held to 3 real dts", Near(ScopeDt(true, true, 20.0f, 0.004f, 0.004f, 0.01f), 0.03f));
    Check("dt: held to kDtMost", Near(ScopeDt(true, true, 20.0f, 0.009f, 0.009f, NAN), kDtMost));
    Check("dt: the clock held to kClockMost",
          Near(ScopeDt(true, true, 100.0f, 0.001f, 0.001f, 1.0f), 0.001f * kClockMost));
    Check("dt: never under the game's",
          ScopeDt(true, true, 10.0f, 0.2f, 0.2f, 0.01f) == 0.2f);
    Check("owner: Jin's walk", JinsWalk(0x40000, 0x40000));
    Check("owner: another's", !JinsWalk(0x50000, 0x40000));
    Check("owner: no Jin", !JinsWalk(0, 0));
}

Inputs In(bool focus, bool wanted, bool ready, uintptr_t jin, bool fault = false) {
    Inputs in;
    in.focus = focus;
    in.wanted = wanted;
    in.ready = ready;
    in.jin = jin;
    in.fault = fault;
    return in;
}

void TestMachine() {
    const uintptr_t jin = 0x7000000, other = 0x8000000;
    {
        Machine m;
        Step s = m.Update(In(false, true, true, jin));
        Check("machine: no focus, off", s.state == State::Off && !s.begin && !s.end);
        s = m.Update(In(true, false, true, jin));
        Check("machine: focus but not asked, off", s.state == State::Off && !s.begin);
        s = m.Update(In(true, true, false, jin));
        Check("machine: not ready, off", s.state == State::Off && !s.begin);
        s = m.Update(In(true, true, true, 0));
        Check("machine: no Jin, off", s.state == State::Off && !s.begin);
        s = m.Update(In(true, true, true, jin));
        Check("machine: begins", s.state == State::On && s.begin && !s.end && s.why == Why::Began);
        s = m.Update(In(true, true, true, jin));
        Check("machine: stays on, no second begin", s.state == State::On && !s.begin && !s.end);
        s = m.Update(In(false, true, true, jin));
        Check("machine: the focus ends (sheathe, toggle, death)",
              s.state == State::Off && s.end && s.why == Why::FocusEnded);
        s = m.Update(In(false, true, true, jin));
        Check("machine: one end only", !s.end && s.state == State::Off);
        s = m.Update(In(true, true, true, jin));
        Check("machine: the next focus begins again", s.begin && s.state == State::On);
    }
    {
        Machine m;
        m.Update(In(true, true, true, jin));
        Step s = m.Update(In(true, false, true, jin));
        Check("machine: the word removed ends it", s.end && s.why == Why::WordRemoved);
    }
    {
        Machine m;
        m.Update(In(true, true, true, jin));
        Step s = m.Update(In(true, true, false, jin));
        Check("machine: hooks gone ends it", s.end && s.why == Why::NotReady);
    }
    {
        Machine m;
        m.Update(In(true, true, true, jin));
        Step s = m.Update(In(true, true, true, other));
        Check("machine: a load ends it", s.end && s.why == Why::NewJin && s.state == State::Off);
        s = m.Update(In(true, true, true, other));
        Check("machine: then begins on the new Jin", s.begin && m.jin() == other);
    }
    {
        Machine m;
        m.Update(In(true, true, true, jin));
        Step s = m.Update(In(true, true, true, jin, true));
        Check("machine: a fault ends it, tripped", s.end && s.why == Why::Fault &&
                                                       s.state == State::Tripped);
        s = m.Update(In(false, true, true, jin));
        s = m.Update(In(true, true, true, jin));
        Check("machine: tripped stays off", s.state == State::Tripped && !s.begin);
    }
    {
        Machine m;
        Step s = m.Update(In(false, false, true, jin, true));
        Check("machine: a fault while off trips without an end", s.state == State::Tripped && !s.end);
    }
}

Snapshot Snap() {
    Snapshot s;
    s.valid = true;
    s.skill = 0x1000;
    s.data = 0x2000;
    s.accel = 1200.0f;
    s.turn[0] = 3.14f;
    s.turn[1] = 6.28f;
    s.turn[2] = 1.0f;
    s.turn[3] = 2.0f;
    s.speed[0] = 600.0f;
    s.speed[1] = 150.0f;
    s.speed[2] = 900.0f;
    s.subMode = 1;
    s.ctlMode = 1;
    return s;
}

void TestSnapshot() {
    const Snapshot a = Snap();
    Snapshot b = a;
    Check("snapshot: the same", Compare(a, b) == kDiffNone && RestoredExactly(a, b));
    b.subMode = 6;
    b.ctlMode = 16;
    Check("snapshot: modes change with play, still exact",
          Compare(a, b) == (kDiffSubMode | kDiffCtlMode) && RestoredExactly(a, b));
    b = a;
    b.accel = 3600.0f;
    Check("snapshot: a written acceleration is caught", (Compare(a, b) & kDiffAccel) &&
                                                         !RestoredExactly(a, b));
    b = a;
    b.turn[2] = 9.0f;
    Check("snapshot: a written turn rate is caught", !RestoredExactly(a, b));
    b = a;
    b.speed[0] = 1200.0f;
    Check("snapshot: a written speed is caught", !RestoredExactly(a, b));
    b = a;
    b.data = 0x3000;
    b.speed[0] = 250.0f;
    Check("snapshot: the game's new movement set is the game's", RestoredExactly(a, b) &&
                                                                    (Compare(a, b) & kDiffData));
    b = a;
    b.valid = false;
    Check("snapshot: unreadable after is no exact restore", !RestoredExactly(a, b));
    Snapshot n1, n2;
    Check("snapshot: two unread are equal", Compare(n1, n2) == kDiffNone);
    b = a;
    b.accel = NAN;
    Snapshot c = b;
    Check("snapshot: NaN equals NaN", Compare(b, c) == kDiffNone);
    Check("snapshot: described", Describe(a).find("accel 1200") != std::string::npos &&
                                     Describe(n1).find("not read") != std::string::npos);
    Check("snapshot: diff names", DiffNames(kDiffAccel | kDiffSpeed) ==
                                      "the acceleration, the speeds" &&
                                      DiffNames(kDiffNone) == "nothing");
}

void TestLayers() {
    Layers layered;
    layered.grip = 3.0f;
    layered.turn = 2.0f;
    layered.stop = 0.08f;
    layered.top = 900.0f;
    layered.momentum = true;
    layered.paceInFocus = false;
    const Layers n = Effective(true, layered);
    Check("layers: native has no grip", n.grip == 1.0f);
    Check("layers: native has no extra turn", n.turn == 1.0f);
    Check("layers: native has no stop brake", n.stop == 0.0f);
    Check("layers: native has no top hold", n.top >= 3000.0f);
    Check("layers: native has no momentum", !n.momentum);
    Check("layers: native keeps the combat pace in the focus", n.paceInFocus);
    const Layers l = Effective(false, layered);
    Check("layers: layered keeps mushin.txt's", l.grip == 3.0f && l.turn == 2.0f &&
                                                    l.stop == 0.08f && l.top == 900.0f &&
                                                    l.momentum && !l.paceInFocus);
}

void TestWords() {
    Mode m = Mode::Layered;
    Check("words: native", ParseMode("native", &m) && m == Mode::Native);
    Check("words: layered", ParseMode("layered", &m) && m == Mode::Layered);
    Check("words: old is layered", ParseMode("old", &m) && m == Mode::Layered);
    m = Mode::Native;
    Check("words: other left", !ParseMode("fast", &m) && m == Mode::Native);
    Check("words: names", std::string(ModeName(Mode::Native)) == "native" &&
                              std::string(ModeName(Mode::Layered)) == "layered");
    using tsv::mushin::Parse;
    Check("mushin.txt: the default is layered", Parse(true, "").loco == Mode::Layered);
    Check("mushin.txt: locomotion native", Parse(true, "locomotion native").loco == Mode::Native);
    Check("mushin.txt: locomotion layered",
          Parse(true, "locomotion layered").loco == Mode::Layered);
    Check("mushin.txt: with other words",
          Parse(true, "slow 0.1\ngrip 3 locomotion native top 900").loco == Mode::Native &&
              Parse(true, "slow 0.1\ngrip 3 locomotion native top 900").move.top == 900.0f);
    Check("mushin.txt: a wrong word leaves the default",
          Parse(true, "locomotion sideways slow 0.2").loco == Mode::Layered &&
              Near(Parse(true, "locomotion sideways slow 0.2").slow, 0.2f));
    Check("mushin.txt: the word alone at the end", Parse(true, "locomotion").loco == Mode::Layered);
}

}  // namespace

int main() {
    TestSites();
    TestScopeDt();
    TestMachine();
    TestSnapshot();
    TestLayers();
    TestWords();
    std::printf("mushin_loco_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
