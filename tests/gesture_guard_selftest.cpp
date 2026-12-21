// Offline checks for the gesture guard (GestureGuard.h) with the gestures it guards: the horse
// call's whistle (HorseCall.h) and the map scroll's take (MapScroll.h). The timelines are the
// owner's, from the logs (docs/GESTURES.md). Run: build\bin\gesture_guard_selftest.exe
#include <cstdio>

#include "game/GestureGuard.h"
#include "game/HorseCall.h"
#include "game/MapScroll.h"

namespace {
int g_failed = 0;
void Check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}

namespace gg = tsv::gestureguard;
namespace hc = tsv::horsecall;
namespace ms = tsv::mapscroll;

constexpr gg::Owner kNone = gg::Owner::Count;

// The rules on their own.
void TestRules() {
    gg::Guard g;
    Check("rules: nothing noted, nothing held off", g.HeldOff(gg::Gesture::HorseCall, -1, 1000) == kNone);
    g.Note(gg::Owner::Clap, gg::kBoth, 1000);
    Check("rules: the clap holds off the horse call", g.HeldOff(gg::Gesture::HorseCall, -1, 1100) == gg::Owner::Clap);
    Check("rules: ... the map scroll", g.HeldOff(gg::Gesture::MapScroll, 1, 1100) == gg::Owner::Clap);
    Check("rules: ... the focus grip", g.HeldOff(gg::Gesture::FocusGrip, 1, 1100) == gg::Owner::Clap);
    Check("rules: ... a belt gadget", g.HeldOff(gg::Gesture::Gadget, 0, 1100) == gg::Owner::Clap);
    Check("rules: ... never the clap and seals themselves", g.HeldOff(gg::Gesture::Signs, -1, 1100) == kNone);
    g.Note(gg::Owner::Clap, 0, 2000);  // let go
    Check("rules: 0.4 s after the clap: the horse call still held off",
          g.HeldOff(gg::Gesture::HorseCall, -1, 2400) == gg::Owner::Clap);
    Check("rules: 0.3 s after: a belt gadget is free again (0.25 s)", g.HeldOff(gg::Gesture::Gadget, 0, 2300) == kNone);
    Check("rules: 0.5 s after: free", g.HeldOff(gg::Gesture::HorseCall, -1, 2500) == kNone);

    // A seal holds its own hand; the horse call asks for either hand.
    gg::Guard s;
    s.Note(gg::Owner::Seal, gg::HandBit(0), 1000);
    Check("rules: a left seal holds off the horse call", s.HeldOff(gg::Gesture::HorseCall, -1, 1050) == gg::Owner::Seal);
    Check("rules: a left seal leaves the right hand's map take", s.HeldOff(gg::Gesture::MapScroll, 1, 1050) == kNone);
    Check("rules: a left seal leaves the right hand's gadgets", s.HeldOff(gg::Gesture::Gadget, 1, 1050) == kNone);
    Check("rules: a left seal holds the left hand's gadgets", s.HeldOff(gg::Gesture::Gadget, 0, 1050) == gg::Owner::Seal);
    s.Note(gg::Owner::Seal, 0, 1100);
    Check("rules: after it, still the left hand only", s.HeldOff(gg::Gesture::MapScroll, 1, 1200) == kNone &&
                                                       s.HeldOff(gg::Gesture::MapScroll, 0, 1200) == gg::Owner::Seal);

    // Both fists: no gadget hold after them (a hand opening from a punch grabs at once).
    gg::Guard f;
    f.Note(gg::Owner::Fists, gg::kBoth, 1000);
    Check("rules: both fists hold off the map", f.HeldOff(gg::Gesture::MapScroll, 1, 1010) == gg::Owner::Fists);
    Check("rules: ... and a gadget while they last", f.HeldOff(gg::Gesture::Gadget, 1, 1010) == gg::Owner::Fists);
    f.Note(gg::Owner::Fists, 0, 1100);
    Check("rules: a gadget free the moment they open", f.HeldOff(gg::Gesture::Gadget, 1, 1100) == kNone);
    Check("rules: the map 0.5 s after", f.HeldOff(gg::Gesture::MapScroll, 1, 1500) == gg::Owner::Fists &&
                                        f.HeldOff(gg::Gesture::MapScroll, 1, 1600) == kNone);
    Check("rules: both fists never hold off the seals (the fist seal is made of them)",
          f.HeldOff(gg::Gesture::Signs, -1, 1010) == kNone);

    // The whistle holds off the clap and the seals, only while it lasts.
    gg::Guard w;
    w.Note(gg::Owner::Whistle, gg::HandBit(1), 1000);
    Check("rules: the whistle holds off the clap and seals", w.HeldOff(gg::Gesture::Signs, -1, 1010) == gg::Owner::Whistle);
    Check("rules: ... nothing else", w.HeldOff(gg::Gesture::MapScroll, 1, 1010) == kNone &&
                                     w.HeldOff(gg::Gesture::HorseCall, -1, 1010) == kNone);
    w.Note(gg::Owner::Whistle, 0, 1050);
    Check("rules: ... free once it ends", w.HeldOff(gg::Gesture::Signs, -1, 1050) == kNone);

    // The first to begin is named.
    gg::Guard o;
    o.Note(gg::Owner::Clap, gg::kBoth, 1000);
    o.Note(gg::Owner::Fists, gg::kBoth, 1050);
    Check("rules: of two, the one that began first", o.HeldOff(gg::Gesture::HorseCall, -1, 1100) == gg::Owner::Clap);

    // Off: nothing held off; the owners still known.
    gg::Guard off;
    off.Set(gg::Parse("vigem off\nGesture_Guard OFF\n"));
    off.Note(gg::Owner::Clap, gg::kBoth, 1000);
    Check("rules: gesture_guard off holds nothing off",
          off.HeldOff(gg::Gesture::HorseCall, -1, 1100) == kNone && off.Hands(gg::Owner::Clap) == gg::kBoth);
}

// Mushin's stance (MushinStance.h, 2026-12-18): Owner::Blade holds off what a closed fist at
// the ribs could set off; the clap, a seal and the whistle hold the stance off.
void TestBlade() {
    gg::Guard b;
    b.Note(gg::Owner::Blade, gg::kBoth, 1000);
    Check("blade: holds off the horse call", b.HeldOff(gg::Gesture::HorseCall, -1, 1010) == gg::Owner::Blade);
    Check("blade: ... the map scroll", b.HeldOff(gg::Gesture::MapScroll, 0, 1010) == gg::Owner::Blade);
    Check("blade: ... the focus grip", b.HeldOff(gg::Gesture::FocusGrip, 1, 1010) == gg::Owner::Blade);
    Check("blade: ... a gadget while held", b.HeldOff(gg::Gesture::Gadget, 0, 1010) == gg::Owner::Blade);
    Check("blade: never the seals", b.HeldOff(gg::Gesture::Signs, -1, 1010) == kNone);
    Check("blade: never itself", b.HeldOff(gg::Gesture::MushinStance, -1, 1010) == kNone);
    b.Note(gg::Owner::Blade, 0, 2000);
    Check("blade: a gadget free the moment it ends", b.HeldOff(gg::Gesture::Gadget, 0, 2000) == kNone);
    Check("blade: the map 0.5 s after", b.HeldOff(gg::Gesture::MapScroll, 0, 2400) == gg::Owner::Blade &&
                                        b.HeldOff(gg::Gesture::MapScroll, 0, 2500) == kNone);
    gg::Guard c;
    c.Note(gg::Owner::Clap, gg::kBoth, 1000);
    Check("blade: the clap holds the stance off", c.HeldOff(gg::Gesture::MushinStance, -1, 1010) == gg::Owner::Clap);
    c.Note(gg::Owner::Clap, 0, 1100);
    Check("blade: ... and 0.5 s after", c.HeldOff(gg::Gesture::MushinStance, -1, 1500) == gg::Owner::Clap &&
                                        c.HeldOff(gg::Gesture::MushinStance, -1, 1600) == kNone);
    gg::Guard w;
    w.Note(gg::Owner::Whistle, gg::HandBit(1), 1000);
    Check("blade: the whistle holds it off while it lasts", w.HeldOff(gg::Gesture::MushinStance, -1, 1010) == gg::Owner::Whistle);
    w.Note(gg::Owner::Whistle, 0, 1100);
    Check("blade: ... not after", w.HeldOff(gg::Gesture::MushinStance, -1, 1100) == kNone);
    gg::Guard f;
    f.Note(gg::Owner::Fists, gg::kBoth, 1000);
    Check("blade: free fists never hold it (they hold no weapon)", f.HeldOff(gg::Gesture::MushinStance, -1, 1010) == kNone);
    Check("blade: names", std::string(gg::OwnerName(gg::Owner::Blade)).find("Mushin") != std::string::npos &&
                              std::string(gg::GestureName(gg::Gesture::MushinStance)) == "Mushin's stance");
}

void TestParseAndReport() {
    Check("parse: no word is on", gg::Parse("").on && gg::Parse("horse_call_direct off\n").on);
    Check("parse: gesture_guard off", !gg::Parse("gesture_guard off").on);
    Check("parse: gesture_guard 0", !gg::Parse("x on\ngesture_guard 0\n").on);
    Check("parse: gesture_guard on", gg::Parse("gesture_guard on\n").on);
    Check("parse: another word's off is not ours", gg::Parse("heal_direct off\ngesture_guard\n").on);

    gg::Guard g;
    Check("report: the first is logged", g.Report(gg::Gesture::HorseCall, gg::Owner::Clap, 1000));
    Check("report: again within 2 s by the same: not logged", !g.Report(gg::Gesture::HorseCall, gg::Owner::Clap, 2000));
    Check("report: by another owner: logged", g.Report(gg::Gesture::HorseCall, gg::Owner::Seal, 2100));
    Check("report: another gesture: logged", g.Report(gg::Gesture::MapScroll, gg::Owner::Fists, 2100));
    Check("report: after 2 s: logged", g.Report(gg::Gesture::HorseCall, gg::Owner::Seal, 4200));
    int counts[gg::kGestures] = {};
    Check("summary: not before 10 s", !g.Summary(1000, counts) && !g.Summary(9000, counts));
    Check("summary: every 10 s, with the counts", g.Summary(11000, counts) && counts[0] == 4 && counts[1] == 1);
    Check("summary: cleared after", g.Summary(21000, counts) && counts[0] == 0);

    const float grip[2] = {1.0f, 0.9f}, trigger[2] = {0.8f, 1.0f}, half[2] = {1.0f, 0.3f};
    const bool free[2] = {true, true}, armed[2] = {true, false};
    Check("fists: both free fists", gg::BothFreeFists(grip, trigger, free));
    Check("fists: a trigger not closed", !gg::BothFreeFists(grip, half, free));
    Check("fists: a hand holding something", !gg::BothFreeFists(grip, trigger, armed));
}

// Bout 380, 07:59:22.75 to 07:59:24.6 (and bout 382, 08:19:38.0 to 08:19:39.1): the jutsu clap at
// the chest with both thumbs on the rests, tipped for Urami's L-90R-90: the hands came within
// 10 cm of the mouth and the horse was called at the cast (the pad's grips are the clap's).
void TestClapAndHorse() {
    gg::Guard g;
    hc::Caller c;
    hc::Config config;
    hc::Hand hands[2];
    bool called = false;
    // The clap forms at 22787 and holds; the thumbs are on the rests from 22753.
    for (uint64_t t = 22753; t <= 24000; t += 11) {
        g.Note(gg::Owner::Clap, t >= 22787 ? gg::kBoth : 0, t);
        for (int side = 0; side < 2; ++side) {
            hands[side].rest = true;
            hands[side].grip = false;  // the pad's: the clap keeps them from it
            hands[side].fist = true;   // the player's own: grip and trigger closed
            hands[side].mouth = t >= 23900 ? 10.0f : 25.0f;  // tipped up to the mouth at the end
        }
        const bool off = g.HeldOff(gg::Gesture::HorseCall, -1, t) != kNone;
        called = c.Update(config, hands, t, off) || called;
    }
    Check("clap+horse: no call while the clap is tipped at the mouth", !called);
    // The same with the fists not seen (a controller that reads the trigger low): the guard alone.
    hc::Caller c2;
    called = false;
    for (uint64_t t = 22753; t <= 24000; t += 11) {
        g.Note(gg::Owner::Clap, gg::kBoth, t);
        for (int side = 0; side < 2; ++side) {
            hands[side].fist = false;
            hands[side].mouth = t >= 23900 ? 9.0f : 25.0f;
        }
        called = c2.Update(config, hands, t, g.HeldOff(gg::Gesture::HorseCall, -1, t) != kNone) || called;
    }
    Check("clap+horse: the guard alone holds the call off", !called);
    // The cast ends the stance at 24000 and the hands open; the thumbs stay at the mouth: the pose
    // was refused, so no late call when the 0.5 s are over.
    g.Note(gg::Owner::Clap, 0, 24011);
    for (uint64_t t = 24011; t <= 25500; t += 11) {
        called = c2.Update(config, hands, t, g.HeldOff(gg::Gesture::HorseCall, -1, t) != kNone) || called;
    }
    Check("clap+horse: no late call when the stance ends with the pose still held", !called);
    // The pose left, then a real whistle: a call after the dwell.
    for (int side = 0; side < 2; ++side) hands[side].rest = false;
    c2.Update(config, hands, 25600, false);
    hands[1].rest = true;
    Check("clap+horse: a real whistle afterwards: not on its first image", !c2.Update(config, hands, 26000, false));
    Check("clap+horse: ... still counting at 90 ms", !c2.Update(config, hands, 26090, false));
    Check("clap+horse: ... called after 100 ms", c2.Update(config, hands, 26100, false) && c2.side() == 1);
    Check("clap+horse: the whistle is noted as holding the right hand", c2.whistling() == gg::HandBit(1));
}

// Bout 380, 08:03:04.364 to 08:03:04.598: the left hand a free fist, then the right grip closed
// into a fist at the right ribs, within reach of the scroll (Ibuki's chamber): the map opened on
// that one image, before the fist gate kept the grip from everything (04.398).
void TestIbukiAndMap() {
    // The way it went, with the take's wait: the pad's grip let go 12 ms later (the fist gate).
    {
        gg::Guard g;
        ms::Grab grab;
        ms::GrabInput in;
        in.distance = 8.0f;
        in.dwellMs = ms::kTakeDwellMs;
        bool took = false;
        for (uint64_t t = 4364; t <= 4600; t += 11) {
            const float rightTrigger = t >= 4397 ? 1.0f : 0.2f;
            const float gripNow[2] = {1.0f, t >= 4386 ? 1.0f : 0.0f};
            const float triggerNow[2] = {1.0f, rightTrigger};
            const bool free[2] = {true, true};
            g.Note(gg::Owner::Fists, gg::BothFreeFists(gripNow, triggerNow, free) ? gg::kBoth : 0, t);
            in.now = t;
            in.grip = t >= 4386 && t < 4397;  // the pad's: the fist gate keeps a free fist's from 4397
            in.heldOff = g.HeldOff(gg::Gesture::MapScroll, 1, t) != kNone;
            const ms::GrabOutput out = grab.Update(in);
            took = took || out.took;
        }
        Check("ibuki+map: the fist's grip let go within the wait: no map", !took);
    }
    // The same with the pad's grip kept (a hand that is not a free fist by the gate's test): the
    // guard refuses the take once both fists are closed.
    {
        gg::Guard g;
        ms::Grab grab;
        ms::GrabInput in;
        in.distance = 8.0f;
        in.dwellMs = ms::kTakeDwellMs;
        bool took = false, refused = false, kept = true;
        for (uint64_t t = 4364; t <= 4800; t += 11) {
            const float gripNow[2] = {1.0f, t >= 4386 ? 1.0f : 0.0f};
            const float triggerNow[2] = {1.0f, t >= 4397 ? 1.0f : 0.2f};
            const bool free[2] = {true, true};
            g.Note(gg::Owner::Fists, gg::BothFreeFists(gripNow, triggerNow, free) ? gg::kBoth : 0, t);
            in.now = t;
            in.grip = t >= 4386;
            in.heldOff = g.HeldOff(gg::Gesture::MapScroll, 1, t) != kNone;
            const ms::GrabOutput out = grab.Update(in);
            took = took || out.took;
            refused = refused || out.refused;
            if (t >= 4386) kept = kept && out.kept;
        }
        Check("ibuki+map: both fists closed within the wait: the take refused", !took && refused);
        Check("ibuki+map: ... and that grip stays the scroll's (no RB) until it opens", kept);
        in.grip = false;
        in.heldOff = false;
        in.now = 4811;
        Check("ibuki+map: opened: nothing kept", !grab.Update(in).kept);
    }
}

// Normal use is unchanged, but for the 0.1 s waits.
void TestNormalUse() {
    {
        gg::Guard g;
        ms::Grab grab;
        ms::GrabInput in;
        in.distance = 6.0f;
        in.dwellMs = ms::kTakeDwellMs;
        in.now = 1000;
        Check("normal: an open hand in reach is told (the light tick)", grab.Update(in).nearby);
        in.grip = true;
        in.now = 1011;
        ms::GrabOutput out = grab.Update(in);
        Check("normal: the grip closes on the scroll: it waits", out.pending && out.kept && !out.took);
        in.now = 1100;
        out = grab.Update(in);
        Check("normal: ... still waiting at 89 ms", out.pending && !out.took);
        in.now = 1111;
        out = grab.Update(in);
        Check("normal: ... taken at 100 ms: the map", out.took && out.held);
        in.now = 1500;
        out = grab.Update(in);
        Check("normal: held", out.held && !out.took);
        in.grip = false;
        in.now = 1600;
        out = grab.Update(in);
        Check("normal: let go: put back", out.letGo && !out.held);
    }
    {
        // A held scroll is never taken away by a stance that begins after it.
        ms::Grab grab;
        ms::GrabInput in;
        in.distance = 6.0f;
        in.dwellMs = 0;
        in.grip = true;
        in.now = 1000;
        Check("normal: with no wait the take is at once (as before)", grab.Update(in).took);
        in.heldOff = true;
        in.now = 1100;
        Check("normal: a stance after the take leaves the scroll held", grab.Update(in).held);
    }
    {
        // A whistle with nothing in the way.
        gg::Guard g;
        hc::Caller c;
        hc::Config config;
        hc::Hand hands[2];
        hands[0].rest = true;
        hands[0].mouth = 8.0f;
        Check("normal: the whistle at the mouth: counting", !c.Update(config, hands, 1000, g.HeldOff(gg::Gesture::HorseCall, -1, 1000) != kNone) &&
                                                            c.whistling() == gg::HandBit(0));
        g.Note(gg::Owner::Whistle, c.whistling(), 1000);
        Check("normal: the whistle holds off a clap forming", g.HeldOff(gg::Gesture::Signs, -1, 1050) == gg::Owner::Whistle);
        Check("normal: the call after 100 ms", c.Update(config, hands, 1100, g.HeldOff(gg::Gesture::HorseCall, -1, 1100) != kNone) &&
                                               c.side() == 0 && c.Pressed(1150));
        hands[0].mouth = 30.0f;
        c.Update(config, hands, 1300, false);
        g.Note(gg::Owner::Whistle, c.whistling(), 1300);
        Check("normal: the hand down: the clap is free again", c.whistling() == 0 &&
                                                              g.HeldOff(gg::Gesture::Signs, -1, 1300) == kNone);
        // A hand that only passes the mouth.
        hc::Caller p;
        hands[0].mouth = 8.0f;
        bool called = p.Update(config, hands, 5000, false);
        called = p.Update(config, hands, 5050, false) || called;
        hands[0].mouth = 30.0f;
        called = p.Update(config, hands, 5100, false) || called;
        Check("normal: a hand passing the mouth for 50 ms: no call", !called);
    }
}

}  // namespace

// The war horn (ChallengeOverhaul.h, 2026-12-21): a free hand at the lips. The horse call's whistle,
// the clap and the seals reach the mouth too.
void TestHorn() {
    gg::Guard w;
    w.Note(gg::Owner::Whistle, gg::HandBit(0), 1000);
    Check("horn: the whistle (either hand) holds the horn off", w.HeldOff(gg::Gesture::Horn, -1, 1010) == gg::Owner::Whistle);
    w.Note(gg::Owner::Whistle, 0, 1100);
    Check("horn: ... and 0.5 s after", w.HeldOff(gg::Gesture::Horn, -1, 1500) == gg::Owner::Whistle &&
                                       w.HeldOff(gg::Gesture::Horn, -1, 1700) == kNone);
    gg::Guard c;
    c.Note(gg::Owner::Clap, gg::kBoth, 1000);
    Check("horn: the clap holds the horn off", c.HeldOff(gg::Gesture::Horn, -1, 1010) == gg::Owner::Clap);
    gg::Guard s;
    s.Note(gg::Owner::Seal, gg::HandBit(1), 1000);
    Check("horn: a seal holds the horn off", s.HeldOff(gg::Gesture::Horn, -1, 1010) == gg::Owner::Seal);
    gg::Guard h;
    h.Note(gg::Owner::Horn, gg::HandBit(0), 1000);
    Check("horn: held, it holds off the horse call", h.HeldOff(gg::Gesture::HorseCall, -1, 1010) == gg::Owner::Horn);
    Check("horn: ... and the clap and seals", h.HeldOff(gg::Gesture::Signs, -1, 1010) == gg::Owner::Horn);
    Check("horn: ... not the map, a gadget or the focus grip",
          h.HeldOff(gg::Gesture::MapScroll, 0, 1010) == kNone && h.HeldOff(gg::Gesture::Gadget, 0, 1010) == kNone &&
              h.HeldOff(gg::Gesture::FocusGrip, 0, 1010) == kNone);
    h.Note(gg::Owner::Horn, 0, 1100);
    Check("horn: lowered, the horse call is free at once", h.HeldOff(gg::Gesture::HorseCall, -1, 1100) == kNone);
    Check("horn: free fists and Mushin's stance never hold it", [] {
        gg::Guard f;
        f.Note(gg::Owner::Fists, gg::kBoth, 1000);
        f.Note(gg::Owner::Blade, gg::kBoth, 1000);
        return f.HeldOff(gg::Gesture::Horn, -1, 1010) == kNone;
    }());
    Check("horn: names", std::string(gg::OwnerName(gg::Owner::Horn)).find("horn") != std::string::npos &&
                             std::string(gg::GestureName(gg::Gesture::Horn)) == "the war horn");
    gg::Guard off;
    off.Set(gg::Parse("gesture_guard off"));
    off.Note(gg::Owner::Whistle, gg::kBoth, 1000);
    Check("horn: the guard off holds nothing", off.HeldOff(gg::Gesture::Horn, -1, 1010) == kNone);
}

int main() {
    TestRules();
    TestBlade();
    TestParseAndReport();
    TestClapAndHorse();
    TestIbukiAndMap();
    TestNormalUse();
    TestHorn();
    std::printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed ? 1 : 0;
}
