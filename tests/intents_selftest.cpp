// Offline checks for the intent layer (src/xr/Intents.h), the right stick click's outcome
// (src/xr/StickShift.h ClickEnd), the crouch's put-away block (src/game/Crouch.h Sheathing), and
// the crouch END TO END as pure logic: an OpenXR action's edges -> the L3+R3 chord -> StickShift's
// tap -> the Crouch intent -> R3Tap's owner -> the crouch's decision -> the press -> crouch_direct's
// ask -> the game's toggle read answered yes once (xr/PadInject.h CrouchAsk).
//
//   build\bin\intents_selftest.exe

#include <cstdio>
#include <string>

#include "game/Crouch.h"
#include "game/R3Tap.h"
#include "xr/Intents.h"
#include "xr/PadInject.h"
#include "xr/StickChord.h"
#include "xr/StickShift.h"

namespace in = tsv::xr::intents;
using tsv::xr::ClickEnd;
using tsv::xr::Dpad;
using tsv::xr::StickShift;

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

bool Has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

void TestParse() {
    const in::Settings none = in::Parse("");
    Check("parse: on with no word", none.intents && none.edges && none.putAway);
    const in::Settings off = in::Parse("crouch_direct on\nintents off\ninput_edges 0\nCROUCH_PUTAWAY false\n");
    Check("parse: off words", !off.intents && !off.edges && !off.putAway);
    const in::Settings other = in::Parse("vigem off\nheal_direct off\nintents\n");
    Check("parse: other words and a bare word leave the defaults", other.intents && other.edges && other.putAway);
    Check("parse: equality", none == in::Parse("intents on") && none != off);
}

void TestTracker() {
    in::Tracker t;
    std::string line, closed;
    Check("tracker: nothing open ends nothing", !t.End(in::Intent::Crouch, in::Result::Took, "", 0, &line) && line.empty());
    const uint32_t id = t.Begin(in::Intent::Crouch, "the right stick click, a tap of 120 ms", 1000, &closed);
    Check("tracker: begin", id == 1 && t.IsOpen(in::Intent::Crouch) && closed.empty());
    t.Step(in::Intent::Crouch, "the crouch's decision");
    t.Step(in::Intent::Crouch, "crouch_direct asked");
    Check("tracker: end", t.End(in::Intent::Crouch, in::Result::Took, "answered yes", 1062, &line));
    Check("tracker: the one line", Has(line, "intent #1 Crouch: from the right stick click, a tap of 120 ms; "
                                             "route the crouch's decision > crouch_direct asked; result TOOK: "
                                             "answered yes (62 ms)"));
    Check("tracker: closed", !t.IsOpen(in::Intent::Crouch));

    // No step: the route is the intent's way.
    t.Begin(in::Intent::Dodge, "B", 2000, &closed);
    t.End(in::Intent::Dodge, in::Result::Pressed, "B to the game's pad", 2001, &line);
    Check("tracker: a pad intent's route", Has(line, "route its pad button") && Has(line, "PRESSED"));

    // A new one of the same intent ends the old as NO RESULT.
    t.Begin(in::Intent::Crouch, "first", 3000, &closed);
    t.Begin(in::Intent::Crouch, "second", 3100, &closed);
    Check("tracker: a new one ends the old", Has(closed, "from first") && Has(closed, "NO RESULT"));

    // Open too long: NO RESULT, with its last step.
    t.Step(in::Intent::Crouch, "Kage-Kubi's checks");
    Check("tracker: not yet expired", !t.Expire(3100 + in::kOpenMs - 1, &line));
    Check("tracker: expired", t.Expire(3100 + in::kOpenMs, &line) && Has(line, "Kage-Kubi's checks") &&
                                  Has(line, "NO RESULT") && !t.IsOpen(in::Intent::Crouch));

    // The summary: forced, then counted; the window starts again.
    std::string sum;
    Check("tracker: summary forced", t.Summary(9000, &sum, true));
    Check("tracker: summary counts", Has(sum, "Crouch 3 (TOOK 1, NO RESULT 2)") && Has(sum, "Dodge 1 (PRESSED 1)"));
    Check("tracker: summary not due", !t.Summary(9000 + in::kSummaryMs - 1, &sum));
    Check("tracker: summary due and empty", t.Summary(9000 + in::kSummaryMs, &sum) && sum == "none");

    // A fight's B presses: at most kLinesPerWindow lines, all counted.
    int lines = 0;
    for (int i = 0; i < in::kLinesPerWindow + 5; ++i) {
        t.Begin(in::Intent::Dodge, "B", 30000 + i, &closed);
        t.End(in::Intent::Dodge, in::Result::Pressed, "", 30000 + i, &line);
        if (!line.empty()) ++lines;
    }
    Check("tracker: lines rate-limited", lines == in::kLinesPerWindow);
    t.Summary(0, &sum, true);
    Check("tracker: the rest counted", Has(sum, "Dodge 17 (PRESSED 17) [5 not logged one by one]"));
}

void TestRawEdges() {
    in::RawEdges r;
    in::RawEdges::Out o = r.Update(6, true, false, 100);
    Check("raw: first read says active", o.activeChanged && o.active && o.edge == in::RawEdges::Edge::None);
    o = r.Update(6, true, true, 120);
    Check("raw: down", o.edge == in::RawEdges::Edge::Down && o.log);
    o = r.Update(6, true, true, 130);
    Check("raw: held", o.edge == in::RawEdges::Edge::None);
    o = r.Update(6, true, false, 260);
    Check("raw: up with its time", o.edge == in::RawEdges::Edge::Up && o.heldMs == 140);
    o = r.Update(6, false, true, 300);
    Check("raw: not active: no press, said once", o.activeChanged && !o.active && o.edge == in::RawEdges::Edge::None);
    o = r.Update(6, false, true, 310);
    Check("raw: not active again: quiet", !o.activeChanged);
    int logged = 0;
    for (int i = 0; i < 40; ++i) {
        o = r.Update(1, true, i % 2 == 0, 1000 + i);
        if (o.log) ++logged;
    }
    Check("raw: rate-limited", logged == in::RawEdges::kLinesPerWindow && r.unlogged(1) == 40 - logged);
    const std::string w = r.Window([](int k) { return k == 1 ? "B" : k == 6 ? "the right stick click" : "x"; });
    Check("raw: window", Has(w, "B 20 (some not logged)") && Has(w, "the right stick click 1"));
    Check("raw: window starts again", r.Window([](int) { return "x"; }) == "none");
}

void TestDpad() {
    Check("dpad: down is the heal", in::DpadIntent(1) == in::Intent::Heal);
    Check("dpad: left is the horse call", in::DpadIntent(2) == in::Intent::HorseCall);
    Check("dpad: up is the standoff", in::DpadIntent(0) == in::Intent::Standoff);
    Check("dpad: right is the stow", in::DpadIntent(3) == in::Intent::Stow);
    Check("dpad: the heal asked in play", in::AskFirst(in::Intent::Heal, true, true, true));
    Check("dpad: never in a menu", !in::AskFirst(in::Intent::Heal, true, true, false));
    Check("dpad: intents off", !in::AskFirst(in::Intent::HorseCall, false, true, true));
    Check("dpad: its ask off", !in::AskFirst(in::Intent::HorseCall, true, false, true));
    Check("dpad: the standoff is its button", !in::AskFirst(in::Intent::Standoff, true, true, true));
}

void TestClickEnd() {
    StickShift s;
    uint64_t t = 1000;
    StickShift::Output o;
    for (int i = 0; i < 9; ++i) o = s.Update(true, 0.0f, 0.0f, t += 14);
    o = s.Update(false, 0.0f, 0.0f, t += 14);
    Check("click end: a tap", o.ended == ClickEnd::Tap && o.heldMs == 126 && o.r3);
    for (int i = 0; i < 70; ++i) o = s.Update(true, 0.0f, 0.0f, t += 14);
    o = s.Update(false, 0.0f, 0.0f, t += 14);
    Check("click end: the recenter", o.ended == ClickEnd::Recenter && !o.r3);
    o = s.Update(true, 0.0f, 0.0f, t += 14);
    o = s.Update(true, 0.0f, -0.9f, t += 14);
    Check("click end: the D-pad held", o.dpad == Dpad::Down);
    o = s.Update(false, 0.0f, -0.9f, t += 14);
    Check("click end: the D-pad", o.ended == ClickEnd::Dpad && !o.r3);
    o = s.Update(false, 0.0f, 0.0f, t += 14);
    Check("click end: once", o.ended == ClickEnd::None);
}

void TestKatanaBlock() {
    using tsv::crouch::Block;
    using tsv::crouch::KatanaBlock;
    Check("katana: not drawn", KatanaBlock(0, true, true, 0) == Block::None);
    Check("katana: not known", KatanaBlock(-1, true, true, 0) == Block::None);
    Check("katana: in the hand", KatanaBlock(1, false, true, 0) == Block::Katana);
    Check("katana: shown sheathed: put away first", KatanaBlock(1, true, true, 0) == Block::Sheathing);
    Check("katana: crouch_putaway off", KatanaBlock(1, true, false, 0) == Block::Katana);
    Check("katana: the put-away never came",
          KatanaBlock(1, true, true, tsv::crouch::kPutAwayMs) == Block::Katana);
    Check("katana: the put-away holds", !tsv::crouch::Forgets(Block::Sheathing) &&
                                            tsv::crouch::Forgets(Block::Katana));
}

// The crouch's whole way, as the mod runs it each update (HeadTracking.cpp PollActions, the pose
// job's CameraProbe.cpp KeepCrouch, the game's FIsBtnkPressed hook), at 72 updates a second.
struct CrouchChain {
    tsv::xr::stickchord::Chord chord;
    StickShift shift;
    tsv::crouch::Decision decision;
    tsv::crouch::Presser presser;
    tsv::padinject::CrouchAsk ask;
    in::Tracker tracker;
    uint64_t now = 50000;
    bool r3Was = false;
    int taps = 0;           // posted to the decision (sneak::PostTap)
    int asks = 0;           // crouch_direct asks made
    int answered = 0;       // the game's read answered yes
    tsv::crouch::Block block = tsv::crouch::Block::None;
    int read = 0;           // the game's crouch as read: standing
    bool kageOn = false;
    bool tantoAtHip = false;
    std::string line;

    void Update(bool rawL3, bool rawR3, float lx = 0.0f, float ly = 0.0f) {
        now += 14;
        const tsv::xr::stickchord::Output clicks = chord.Update(rawL3, rawR3, now);
        const StickShift::Output out = shift.Update(clicks.r3, lx, ly, now);
        if (out.r3 && !r3Was) {
            std::string closed;
            tracker.Begin(in::Intent::Crouch, "the right stick click (/user/hand/right/input/thumbstick/click)",
                          now, &closed);
            tsv::r3tap::PadIn pin;
            pin.kageOn = kageOn;
            pin.tantoAtHip = tantoAtHip;
            pin.autoDraw = true;
            tsv::r3tap::Why why;
            if (tsv::r3tap::AtPad(pin, &why) == tsv::r3tap::Owner::Crouch) {
                tracker.Step(in::Intent::Crouch, "the crouch's decision");
                ++taps;
            } else {
                tracker.Step(in::Intent::Crouch, "Kage-Kubi's checks");
            }
        }
        r3Was = out.r3;
        // The pose job: the decision.
        tsv::crouch::In din;
        din.dt = 0.014f;
        din.taps = taps;
        taps = 0;
        din.read = read;
        din.block = block;
        const tsv::crouch::Out dout = decision.Update(din);
        if (dout.note == tsv::crouch::Note::TapRefused) {
            tracker.End(in::Intent::Crouch, in::Result::Refused, tsv::crouch::BlockName(block), now, &line);
        }
        if (dout.act != tsv::crouch::Act::None) {
            tracker.Step(in::Intent::Crouch, "PRESS");
            if (presser.Ask(dout.act, 0.0f, true) == tsv::crouch::Press::Now) {
                ask.Ask(now);  // input::ToggleCrouch: crouch_direct
                ++asks;
                tracker.Step(in::Intent::Crouch, "crouch_direct asked");
            }
        }
        // The game's frame: the hero skill reads its crouch toggle (FIsBtnkPressed at +0x904AD6).
        if (ask.Take(tsv::padinject::kCrouchReadBtnk, true, now + 5)) {
            ++answered;
            read = read ? 0 : 1;  // the game toggles its own stance
            tracker.End(in::Intent::Crouch, in::Result::Took, "the toggle read answered yes", now, &line);
        }
    }
    void Hold(int updates, bool l3, bool r3, float lx = 0.0f, float ly = 0.0f) {
        for (int i = 0; i < updates; ++i) Update(l3, r3, lx, ly);
    }
};

void TestCrouchEndToEnd() {
    {
        CrouchChain c;
        c.Hold(5, false, false);
        c.Hold(8, false, true);   // the right stick click, 112 ms
        c.Hold(20, false, false);
        Check("e2e: one ask", c.asks == 1);
        Check("e2e: the game's toggle answered once", c.answered == 1 && c.read == 1);
        Check("e2e: the decision believes crouched", c.decision.belief() == 1 && c.decision.want());
        Check("e2e: one line, TOOK", Has(c.line, "intent #1 Crouch: from the right stick click") &&
                                         Has(c.line, "route the crouch's decision > PRESS > crouch_direct asked") &&
                                         Has(c.line, "result TOOK"));
        Check("e2e: no second answer", !c.ask.Take(tsv::padinject::kCrouchReadBtnk, true, c.now));
        // The second tap stands up.
        c.Hold(8, false, true);
        c.Hold(40, false, false);
        Check("e2e: the second tap stands", c.asks == 2 && c.answered == 2 && c.read == 0);
        Check("e2e: the reader at another place is never answered",
              !c.ask.Take(tsv::padinject::kCrouchReadBtnk, false, c.now));
    }
    {
        // Both clicks together: the debug panel's chord, never a crouch.
        CrouchChain c;
        c.Hold(3, false, false);
        c.Hold(10, true, true);
        c.Hold(20, false, false);
        Check("e2e: the chord is no crouch", c.asks == 0 && c.answered == 0 && !c.tracker.IsOpen(in::Intent::Crouch));
    }
    {
        // Held past 0.8 s: the recenter; held with the left stick: the D-pad. Neither a crouch.
        CrouchChain c;
        c.Hold(70, false, true);
        c.Hold(10, false, false);
        c.Hold(5, false, true);  // past the chord's 50 ms, centred: then the push is the D-pad's
        c.Hold(10, false, true, 0.0f, -0.9f);
        c.Hold(10, false, false);
        Check("e2e: hold and D-pad are no crouch", c.asks == 0);
    }
    {
        // The game still has its katana drawn, shown sheathed: the tap is held while it is put
        // away, then pressed (2026-12-15 08:59:44: refused before).
        CrouchChain c;
        c.block = tsv::crouch::Block::Sheathing;
        c.Hold(8, false, true);
        c.Hold(30, false, false);
        Check("e2e: held while the game puts its katana away", c.asks == 0 && c.decision.want() &&
                                                                    c.tracker.IsOpen(in::Intent::Crouch));
        c.block = tsv::crouch::Block::None;  // put away
        c.Hold(30, false, false);
        Check("e2e: then crouched", c.asks == 1 && c.answered == 1 && c.read == 1 && Has(c.line, "TOOK"));
    }
    {
        // The katana in the hand: refused, said in the intent's line.
        CrouchChain c;
        c.block = tsv::crouch::Block::Katana;
        c.Hold(8, false, true);
        c.Hold(30, false, false);
        Check("e2e: the katana in the hand refuses", c.asks == 0 && Has(c.line, "REFUSED") &&
                                                         Has(c.line, "the katana is drawn"));
    }
    {
        // Kage-Kubi on with the tanto at the hip: its checks first (the pose job decides).
        CrouchChain c;
        c.kageOn = true;
        c.tantoAtHip = true;
        c.Hold(8, false, true);
        c.Hold(10, false, false);
        Check("e2e: Kage-Kubi's checks first", c.asks == 0 && c.tracker.IsOpen(in::Intent::Crouch));
    }
}

}  // namespace

void TestNewWords() {
    const in::Settings none = in::Parse("");
    Check("words: xy_keep, crouch_fast, focus_on_input default on",
          none.xyKeep && none.crouchFast && none.focusOnInput);
    const in::Settings off = in::Parse("xy_keep off\ncrouch_fast 0\nFOCUS_ON_INPUT false\n");
    Check("words: each can be turned off", !off.xyKeep && !off.crouchFast && !off.focusOnInput &&
                                              off.intents && off.putAway);
    Check("words: they count in equality", none != off && off == in::Parse("xy_keep off crouch_fast off focus_on_input off"));
}

int main() {
    TestNewWords();
    TestParse();
    TestTracker();
    TestRawEdges();
    TestDpad();
    TestClickEnd();
    TestKatanaBlock();
    TestCrouchEndToEnd();
    std::printf("intents: self-test %s checks=%d failures=%d\n", g_failures ? "FAILED" : "PASSED",
                g_checks, g_failures);
    return g_failures ? 1 : 0;
}
