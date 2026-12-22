// Offline checks for "Create your samurai" at the spirit start (src/game/SpiritCreator.h,
// docs/SPIRIT-CREATOR.md): spirit_creator.txt, the moment's stages (the spirit start's edge, the
// delay, the asks, the page shown, Rise or another close, the title, the test word), the wake's hold
// and the Samurai page's line and Rise row.
//   build\bin\spirit_creator_selftest.exe

#include <cstdio>
#include <string>

#include "core/ShippedDefaults.h"
#include "game/InGameMenu.h"
#include "game/SpiritCreator.h"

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

using namespace tsv::spiritcreator;

void TestParse() {
    Config c = Parse("", false);
    Check("parse: no file is off", !c.on && c.bad == 0);
    c = Parse("", true);
    Check("parse: an empty file is on, the defaults",
          c.on && c.delayMs == kDefaultDelayMs && c.holdWake && !c.test && c.bad == 0);
    c = Parse("off\n", true);
    Check("parse: off", !c.on);
    c = Parse("on\ndelay 500\nwake free\ntest # a comment\n", true);
    Check("parse: the words", c.on && c.delayMs == 500 && !c.holdWake && c.test && c.bad == 0);
    c = Parse("delay 99999\nwake maybe\nfly\n", true);
    Check("parse: out of range and unknown words keep the defaults",
          c.on && c.delayMs == kDefaultDelayMs && c.holdWake && c.bad == 3);
    c = Parse("delay 12x", true);
    Check("parse: a broken number", c.delayMs == kDefaultDelayMs && c.bad == 1);
    c = Parse("# off\non", true);
    Check("parse: a comment is not a word", c.on);
    Check("parse: the ragdoll on by default, `ragdoll off` lays the body out",
          Parse("", true).ragdoll && !Parse("ragdoll off", true).ragdoll && Parse("ragdoll on", true).ragdoll &&
              Parse("ragdoll maybe", true).bad == 1);
    Check("describe: the ragdoll", Describe(Parse("body jin", true)).find("ragdoll") != std::string::npos &&
                                       Describe(Parse("body jin\nragdoll off", true)).find("laid out") != std::string::npos);
    Check("describe: off", Describe(Parse("off", true)).rfind("off", 0) == 0);
    Check("describe: on", Describe(Parse("", true)).find("Rise") != std::string::npos);
}

Seen At(uint64_t now, bool done, bool play = true) {
    Seen s;
    s.now = now;
    s.spiritDone = done;
    s.play = play;
    return s;
}

void TestMoment() {
    const Config c = Parse("", true);
    Moment m;
    Check("moment: holds the wake before the spirit start", m.HoldsWake(c));
    Act a = m.Update(c, At(1000, false));
    Check("moment: idle before the spirit start", m.stage() == Stage::Idle && !a.ask && a.line.empty());
    a = m.Update(c, At(1500, true));
    Check("moment: the spirit start's edge starts it", m.stage() == Stage::Wait && !a.ask && !a.line.empty());
    Check("moment: waiting holds the wake", m.HoldsWake(c) && !m.WantsRise());
    a = m.Update(c, At(1500 + kDefaultDelayMs - 1, true));
    Check("moment: the delay", m.stage() == Stage::Wait && !a.ask);
    a = m.Update(c, At(1500 + kDefaultDelayMs, true, false));
    Check("moment: no play view: no ask", m.stage() == Stage::Wait && !a.ask);
    a = m.Update(c, At(1500 + kDefaultDelayMs + 400, true));
    Check("moment: asked", m.stage() == Stage::Asked && a.ask && m.asks() == 1 && m.WantsRise());
    Check("moment: the ask says the world is held", a.line.find("held") != std::string::npos);
    Seen s = At(4500, true);
    s.panelShown = true;
    s.pageShown = true;
    a = m.Update(c, s);
    Check("moment: the page shown opens it", m.stage() == Stage::Open && !a.ask && m.WantsRise());
    s.now = 30000;
    s.pageShown = false;  // the player looked at another page: still open
    a = m.Update(c, s);
    Check("moment: another page, the panel up: still open", m.stage() == Stage::Open && a.line.empty());
    Check("moment: Rise taken", m.Rise() && m.rose());
    s.now = 30500;
    s.panelShown = false;
    a = m.Update(c, s);
    Check("moment: the menu closed: done (Rise)", m.stage() == Stage::Done && a.line.find("Rise") != std::string::npos);
    Check("moment: done lets the wake go", !m.HoldsWake(c) && !m.WantsRise() && !m.Rise());
    a = m.Update(c, At(60000, true));
    Check("moment: once per new game (no second edge)", m.stage() == Stage::Done && !a.ask);

    // The title, then another new game.
    a = m.Update(c, At(70000, false));
    Check("moment: the title resets it", m.stage() == Stage::Idle && !a.line.empty() && m.HoldsWake(c));
    a = m.Update(c, At(80000, true));
    Check("moment: the next new game gets it again", m.stage() == Stage::Wait);
}

void TestAsks() {
    const Config c = Parse("delay 0", true);
    Moment m;
    m.Update(c, At(0, false));
    m.Update(c, At(100, true));
    Act a = m.Update(c, At(200, true));
    Check("asks: first", a.ask && m.asks() == 1);
    a = m.Update(c, At(200 + kAskMs - 1, true));
    Check("asks: not again too soon", !a.ask);
    a = m.Update(c, At(200 + kAskMs, true, false));
    Check("asks: again, the play view not needed", a.ask && m.asks() == 2);
    a = m.Update(c, At(200 + 2 * kAskMs, true));
    Check("asks: third", a.ask && m.asks() == 3);
    a = m.Update(c, At(200 + 3 * kAskMs, true));
    Check("asks: given up, loudly", m.stage() == Stage::GaveUp && a.loud && !a.ask);
    Check("asks: given up lets the wake go", !m.HoldsWake(c));

    // Closed another way (no Rise).
    Moment n;
    n.Update(c, At(0, false));
    n.Update(c, At(100, true));
    n.Update(c, At(200, true));
    Seen s = At(300, true);
    s.panelShown = s.pageShown = true;
    n.Update(c, s);
    s.now = 900;
    s.panelShown = s.pageShown = false;
    a = n.Update(c, s);
    Check("close: another way is done too", n.stage() == Stage::Done && !n.rose() &&
                                                a.line.find("another way") != std::string::npos);

    // Rise before a pass saw the page shown: done, never asked again.
    Moment r;
    r.Update(c, At(0, false));
    r.Update(c, At(100, true));
    r.Update(c, At(200, true));
    Check("rise early: taken while asked", r.Rise());
    a = r.Update(c, At(700, true));
    Check("rise early: done, no ask again", r.stage() == Stage::Done && !a.ask && a.line.find("Rise") != std::string::npos);
    a = r.Update(c, At(200 + kAskMs, true));
    Check("rise early: stays done", r.stage() == Stage::Done && !a.ask);

    // No play view at all.
    Moment p;
    p.Update(c, At(0, false));
    p.Update(c, At(100, true));
    a = p.Update(c, At(100 + kMostWaitMs - 1, true, false));
    Check("no play: still waiting", p.stage() == Stage::Wait);
    a = p.Update(c, At(100 + kMostWaitMs, true, false));
    Check("no play: given up", p.stage() == Stage::GaveUp && a.loud);

    // The page not in the menu.
    Moment q;
    q.Update(c, At(0, false));
    q.Update(c, At(100, true));
    s = At(200, true);
    s.pageAdded = false;
    a = q.Update(c, s);
    Check("no page: given up, no ask", q.stage() == Stage::GaveUp && a.loud && !a.ask);
}

// The Man / Woman choice made on the page (creator::BodyChanging): the page closes for a dark load and
// comes back; the moment and the wake's hold go on over it.
void TestBodySwap() {
    const Config c = Parse("delay 0", true);
    const auto open = [&](Moment* m) {
        m->Update(c, At(0, false));
        m->Update(c, At(100, true));
        m->Update(c, At(200, true));
        Seen s = At(300, true);
        s.panelShown = s.pageShown = true;
        m->Update(c, s);
    };
    Moment m;
    open(&m);
    Seen s = At(1000, true);
    s.bodySwap = true;
    Act a = m.Update(c, s);
    Check("swap: the page closed for it: the moment stays open", m.stage() == Stage::Open && !a.line.empty() &&
                                                                       m.HoldsWake(c) && m.WantsRise());
    s.now = 1500;
    s.play = false;  // the load
    a = m.Update(c, s);
    Check("swap: said once", m.stage() == Stage::Open && a.line.empty());
    s = At(6000, true);
    a = m.Update(c, s);
    Check("swap: over: the page asked again, not as the moment's first ask", a.ask && m.stage() == Stage::Asked && m.asks() == 2);
    s.now = 6500;
    s.panelShown = s.pageShown = true;
    m.Update(c, s);
    Check("swap: open again", m.stage() == Stage::Open && m.Rise());
    s.now = 7000;
    s.panelShown = s.pageShown = false;
    m.Update(c, s);
    Check("swap: Rise ends it as ever", m.stage() == Stage::Done && !m.HoldsWake(c));
    // Rise right after the choice: the wake waits for the body, then the moment is over (no page again).
    Moment r;
    open(&r);
    r.Rise();
    s = At(1000, true);
    s.bodySwap = true;
    r.Update(c, s);
    Check("swap: Rise at once: held until the body came", r.stage() == Stage::Open && r.HoldsWake(c));
    a = r.Update(c, At(6000, true));
    Check("swap: Rise at once: then done", r.stage() == Stage::Done && !a.ask);
    // A start whose own body change is under way: the page after it.
    Moment w;
    w.Update(c, At(0, false));
    w.Update(c, At(100, true));
    s = At(200, true);
    s.bodySwap = true;
    a = w.Update(c, s);
    Check("swap: before the page: it waits", w.stage() == Stage::Wait && !a.ask);
    a = w.Update(c, At(5000, true));
    Check("swap: before the page: asked after it", a.ask && w.asks() == 1);
}

void TestOffAndWake() {
    const Config off = Parse("off", true);
    const Config on = Parse("", true);
    Moment m;
    Check("off: never holds the wake", !m.HoldsWake(off) && !m.HoldsWake(Parse("", false)));
    Check("wake free: never holds it", !m.HoldsWake(Parse("wake free", true)));
    m.Update(off, At(0, false));
    Act a = m.Update(off, At(100, true));
    Check("off: no moment at the edge", m.stage() == Stage::Idle && !a.ask);
    Check("off then on: the done world releases the wake", !m.HoldsWake(on));
    // Turned off mid-way: dropped.
    Moment n;
    n.Update(on, At(0, false));
    n.Update(on, At(100, true));
    a = n.Update(off, At(200, true));
    Check("off mid-way: dropped", n.stage() == Stage::Idle && !a.line.empty());
    // The first pass seeing the flag already set is no edge (a load never opens it).
    Moment f;
    a = f.Update(on, At(0, true));
    Check("first pass: no edge", f.stage() == Stage::Idle && !f.HoldsWake(on));
}

void TestTestWord() {
    const Config c = Parse("test\ndelay 0", true);
    Moment m;
    Act a = m.Update(c, At(0, false, false));
    Check("test: waits for a play image", m.stage() == Stage::Idle);
    a = m.Update(c, At(100, false));
    Check("test: starts without the spirit start", m.stage() == Stage::Wait && a.line.find("TEST") != std::string::npos);
    a = m.Update(c, At(200, false));
    Check("test: asks", a.ask && a.line.find("TEST") != std::string::npos);
    Seen s = At(300, false);
    s.panelShown = s.pageShown = true;
    m.Update(c, s);
    s.now = 400;
    s.panelShown = s.pageShown = false;
    m.Update(c, s);
    Check("test: done", m.stage() == Stage::Done);
    a = m.Update(c, At(500, false));
    Check("test: once per start", m.stage() == Stage::Done && a.line.empty());
    a = m.Update(c, At(600, true));
    Check("test: the real spirit start still gets it", m.stage() == Stage::Wait);
}

void TestPage() {
    namespace igm = tsv::ingamemenu;
    igm::PageContent p;
    p.side = true;
    p.lines = {"a", "b"};
    for (const char* r : {"Head", "Look", "Mask", "Helmet", "Sounds", "Reset"}) {
        igm::PageRow row;
        row.id = r;
        row.label = r;
        p.rows.push_back(row);
    }
    Decorate(&p);
    Check("page: the line first", !p.lines.empty() && p.lines[0] == kLine && p.lines.size() == 3);
    Check("page: Rise last", p.rows.size() == 7 && p.rows.back().id == kRiseRow && p.rows.back().label == kRiseLabel);
    Check("page: Rise is one word", igm::OneWord(kRiseLabel));
    igm::PageContent full;
    full.side = true;
    for (int i = 0; i < igm::kMaxLines; ++i) full.lines.push_back("x");
    for (int i = 0; i < igm::kSideRows; ++i) {
        igm::PageRow row;
        row.id = "r" + std::to_string(i);
        row.label = "Row";
        full.rows.push_back(row);
    }
    Decorate(&full);
    Check("page: the lines kept to the most", full.lines.size() == static_cast<size_t>(igm::kMaxLines) &&
                                                   full.lines[0] == kLine);
    Check("page: Rise shown in a full column", full.rows[igm::kSideRows - 1].id == kRiseRow);
    Decorate(nullptr);
    Check("page: no page, nothing", true);
}

void TestShipped() {
    bool found = false;
    for (const tsv::shipped::Default& d : tsv::shipped::All()) {
        if (std::wstring(d.file) == L"spirit_creator.txt") found = std::string(d.text) == "on\n";
    }
    // Seen working in the headset 2026-12-18 (bouts 396-398): shipped on.
    Check("shipped: spirit_creator.txt shipped on (verified in the headset 2026-12-18)", found);
}

}  // namespace

int main() {
    TestParse();
    TestMoment();
    TestAsks();
    TestBodySwap();
    TestOffAndWake();
    TestTestWord();
    TestPage();
    TestShipped();
    std::printf("spirit_creator_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
