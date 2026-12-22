// Offline checks for the combat arbiter (src/game/CombatArbiter.h): what is in the hands, who
// has Jin's body (a pair's limit, the break-out, the cooldown), each swing's line and the
// 'body:' trace.
//
//   build\bin\combat_arbiter_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>

#include "game/CombatArbiter.h"

using namespace tsv::arbiter;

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

void CheckText(const char* name, const char* got, const char* wanted) {
    ++g_checks;
    if (std::strcmp(got, wanted) != 0) {
        ++g_failures;
        std::printf("FAIL %s\n  got:    %s\n  wanted: %s\n", name, got, wanted);
    }
}

Hands Sword() {
    Hands h;
    h.sword = true;
    return h;
}

// 1. What is in the hands.
void TestGate() {
    Check("gate: the katana in the right hand fights", HandsGate(Sword()) == Gate::Sword);
    Check("gate: no katana, no fight", HandsGate(Hands{}) == Gate::NoSword);
    Hands bow = Sword();
    bow.bow = true;
    Check("gate: the bow out shuts it, even with the katana", HandsGate(bow) == Gate::Bow);
    Hands gadget = Sword();
    gadget.gadget = true;
    Check("gate: a gadget in the right hand shuts it", HandsGate(gadget) == Gate::Gadget);
    Hands dead = bow;
    dead.dead = true;
    Check("gate: a dead Jin before anything", HandsGate(dead) == Gate::Dead);
    Check("gate: a swing in a pair's hold makes no enemy react",
          SwingGate(Sword(), Owner::Pair) == Gate::BodyHeld);
    Check("gate: nor in the game's move", SwingGate(Sword(), Owner::GameMove) == Gate::BodyHeld);
    Check("gate: with the body the player's, it fights",
          SwingGate(Sword(), Owner::Player) == Gate::Sword);
    Check("gate: the hands' reason comes first", SwingGate(bow, Owner::Pair) == Gate::Bow);
    Check("gate: names", std::strcmp(GateName(Gate::Sword), "sword") == 0 &&
                             std::strcmp(GateName(Gate::Bow), "shut (the bow is out)") == 0);
}

// The player's right hand in the room: moves `x` metres a step along X, `steps` times, `dt`
// seconds apart.
void Move(HandSwing& hand, float* x, float step, int steps, float dt) {
    for (int i = 0; i < steps; ++i) {
        *x += step;
        const float at[3] = {*x, 1.2f, 0.3f};
        hand.Update(at, true, dt);
    }
}

void TestHand() {
    const float dt = 1.0f / 90.0f;
    {
        HandSwing hand;
        float x = 0.0f;
        Move(hand, &x, 0.0f, 30, dt);
        Check("hand: still, no stroke", !hand.active() && hand.starts() == 0);
        Move(hand, &x, 3.0f / 90.0f, 10, dt);  // 300 cm/s
        Check("hand: 300 cm/s starts a stroke", hand.active() && hand.starts() == 1);
        Check("hand: its speed", std::fabs(hand.speed() - 300.0f) < 5.0f);
        Move(hand, &x, 3.0f / 90.0f, 10, dt);
        Check("hand: one stroke while it goes on", hand.starts() == 1);
        Move(hand, &x, 0.5f / 90.0f, 3, dt);  // 50 cm/s
        Check("hand: slow, it ends", !hand.active() && hand.starts() == 1);
        Move(hand, &x, 2.5f / 90.0f, 3, dt);
        Check("hand: fast again, a new stroke", hand.active() && hand.starts() == 2);
        Move(hand, &x, -2.5f / 90.0f, 2, dt);
        Check("hand: turned back at speed, a new stroke too", hand.active() && hand.starts() == 3);
    }
    {
        HandSwing hand;
        float x = 0.0f;
        Move(hand, &x, 1.5f / 90.0f, 20, dt);  // 150 cm/s: walking, reaching
        Check("hand: 150 cm/s is no stroke", !hand.active() && hand.starts() == 0);
    }
    {
        // The camera at 144 Hz, the poses at 72: every other update has the same sample.
        HandSwing hand;
        float x = 0.0f;
        const float cam = 1.0f / 144.0f;
        for (int i = 0; i < 40; ++i) {
            if (i % 2 == 0) {
                x += 3.0f / 72.0f;
            }
            const float at[3] = {x, 1.0f, 0.0f};
            hand.Update(at, true, cam);
        }
        Check("hand: repeated samples, the right speed", std::fabs(hand.speed() - 300.0f) < 10.0f &&
                                                           hand.starts() == 1);
    }
    {
        HandSwing hand;
        float x = 0.0f;
        Move(hand, &x, 0.0f, 5, dt);
        Move(hand, &x, 0.5f, 1, dt);  // 45 m/s: the tracking jumped
        Check("hand: a jump is no stroke", !hand.active() && hand.starts() == 0);
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float bad[3] = {nan, 0.0f, 0.0f};
        hand.Update(bad, true, dt);
        hand.Update(nullptr, false, dt);
        Check("hand: not a number, or not tracked, changes nothing", hand.starts() == 0);
        Move(hand, &x, 0.0f, 2, 1.0f);  // a 1 s gap: placed again, no stroke from it
        Check("hand: a gap is no stroke", !hand.active() && hand.starts() == 0);
        Move(hand, &x, 3.0f / 90.0f, 2, dt);
        Check("hand: after a gap, from where the hand is", hand.starts() == 1 &&
                                                              std::fabs(hand.speed() - 300.0f) < 5.0f);
    }
}

// 2. When enemies are told of a swing (bout 93).
void TestTelling() {
    const float chest[3] = {200.0f, 0.0f, kChestHeight};  // a foe 2 m ahead (X forward)
    {
        // The wind-up: the tip goes up and back, fast, away from him.
        const float tip[3] = {60.0f, 20.0f, 150.0f};
        const float up[3] = {-300.0f, 0.0f, 900.0f};
        Check("tell: a wind-up does not come toward him", ApproachSpeed(tip, up, chest) < 0.0f);
        // The cut: down and forward, toward him.
        const float cut[3] = {700.0f, -200.0f, -600.0f};
        const float approach = ApproachSpeed(tip, cut, chest);
        Check("tell: the cut does", approach >= kApproachSpeed && approach <= 1000.0f);
        // Sideways past him, only a little toward.
        const float side[3] = {50.0f, 900.0f, 0.0f};
        Check("tell: a sweep to the side is not toward him",
              ApproachSpeed(tip, side, chest) < kApproachSpeed);
    }
    {
        const float at[3] = {200.0f, 0.0f, kChestHeight};
        const float v[3] = {1000.0f, 0.0f, 0.0f};
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float bad[3] = {nan, 0.0f, 0.0f};
        Check("tell: at him, or not known, is no approach",
              ApproachSpeed(at, v, chest) == 0.0f && ApproachSpeed(bad, v, chest) == 0.0f);
        const float tip[3] = {0.0f, 0.0f, kChestHeight};
        const float vbad[3] = {nan, 0.0f, 0.0f};
        Check("tell: a velocity not known is none", ApproachSpeed(tip, vbad, chest) == 0.0f);
        Check("tell: straight at him, all of it", std::fabs(ApproachSpeed(tip, v, chest) - 1000.0f) < 0.1f);
    }
    Check("impact: when it gets there", std::fabs(ImpactSeconds(140.0f, 400.0f) - 0.25f) < 0.001f);
    Check("impact: never sooner than 0.15 s", ImpactSeconds(50.0f, 2000.0f) == kImpactSoonest &&
                                                   ImpactSeconds(10.0f, 500.0f) == kImpactSoonest);
    Check("impact: never later than 0.4 s (the old fixed time)",
          ImpactSeconds(300.0f, 200.0f) == kImpactLatest && ImpactSeconds(100.0f, 0.0f) == kImpactLatest &&
              ImpactSeconds(std::numeric_limits<float>::quiet_NaN(), 300.0f) == kImpactLatest);
    {
        AnnounceGate gate;
        Check("debounce: the first swing is told", gate.May(1000));
        gate.Announced(1000, 5);
        Check("debounce: not again within 0.4 s (a wind-up and its cut)",
              !gate.May(1050) && !gate.May(1000 + kAnnounceGapMs - 1));
        Check("debounce: after it", gate.May(1000 + kAnnounceGapMs));
        gate.Contact(4);
        Check("debounce: another swing's contact changes nothing", !gate.May(1100));
        gate.Contact(5);
        Check("debounce: but a swing that met somebody frees the next at once", gate.May(1100));
        gate.Announced(1100, 6);
        Check("debounce: and the gap starts again", !gate.May(1200));
    }
}

// 3. Who has Jin's body.
HeldPair Holding(int outcome, uint64_t start) {
    HeldPair pair;
    pair.holds = true;
    pair.outcome = outcome;
    pair.startMs = start;
    return pair;
}

void TestBody() {
    const HeldPair none;
    {
        Body body;
        Check("body: nothing, the player's", body.Update(1000, false, none, 0).owner == Owner::Player);
        Check("body: the game's move (finisher, execution, X)",
              body.Update(1010, true, none, 0).owner == Owner::GameMove);
        Check("body: no pair during the game's move",
              body.MayStartPair(1010, true) == PairVerdict::BodyBusy);
        Check("body: and back", body.Update(1020, false, none, 0).owner == Owner::Player &&
                                    body.MayStartPair(1020, true) == PairVerdict::Allowed);
        Check("body: no pair with the gate shut",
              body.MayStartPair(1020, false) == PairVerdict::GateShut);
    }
    {
        // A block of ours: the game's for kPairHoldMs, then ended by us.
        Body body;
        const uint64_t t0 = 5000;
        const HeldPair block = Holding(kBlocked, t0);
        Body::Step s = body.Update(t0, false, block, 0);
        Check("limit: a block gives the game his body", s.owner == Owner::Pair && !s.endPair);
        Check("limit: no second pair while it holds", body.MayStartPair(t0 + 10, true) == PairVerdict::BodyBusy);
        s = body.Update(t0 + kPairHoldMs - 1, false, block, 0);
        Check("limit: still the game's just before", s.owner == Owner::Pair && !s.endPair);
        s = body.Update(t0 + kPairHoldMs, false, block, 0);
        Check("limit: ended at kPairHoldMs", s.endPair && s.ended == PairEnd::Limit &&
                                                 s.gave && s.heldMs == kPairHoldMs &&
                                                 s.outcome == kBlocked && s.owner == Owner::Player);
        s = body.Update(t0 + kPairHoldMs + 10, false, block, 0);
        Check("limit: the game's pair goes on a moment, the body stays the player's",
              s.owner == Owner::Player && !s.endPair && s.ended == PairEnd::None);
        Check("limit: the cooldown", body.MayStartPair(t0 + kPairHoldMs + 10, true) == PairVerdict::Cooldown &&
                                         body.MayStartPair(t0 + kPairHoldMs + kPairCooldownMs - 1, true) ==
                                             PairVerdict::Cooldown);
        body.Update(t0 + kPairHoldMs + 20, false, none, 0);
        Check("limit: a pair again after it",
              body.MayStartPair(t0 + kPairHoldMs + kPairCooldownMs, true) == PairVerdict::Allowed);
    }
    {
        // A parry (10 Reversed) too.
        Body body;
        Check("parry: gives the body", body.Update(100, false, Holding(kReversed, 100), 0).owner == Owner::Pair);
    }
    {
        // The break-out: the swing that met the guard goes on, a new one ends the hold.
        Body body;
        const uint64_t t0 = 2000;
        const HeldPair block = Holding(kBlocked, t0);
        body.Update(t0, false, block, 7);  // the hand's 7th stroke met his guard
        Body::Step s = body.Update(t0 + 100, false, block, 8);
        Check("break-out: a stroke in the first 250 ms is still that swing",
              s.owner == Owner::Pair && !s.endPair);
        s = body.Update(t0 + 300, false, block, 8);
        Check("break-out: and does not count later", s.owner == Owner::Pair && !s.endPair);
        s = body.Update(t0 + 400, false, block, 9);
        Check("break-out: a new stroke ends it at once", s.endPair && s.ended == PairEnd::BreakOut &&
                                                             s.heldMs == 400 &&
                                                             s.owner == Owner::Player);
        Check("break-out: and its pair is blocked by the cooldown",
              body.MayStartPair(t0 + 400, true) == PairVerdict::Cooldown);
    }
    {
        // The game ends it first.
        Body body;
        body.Update(0 + 10, false, Holding(kBlocked, 10), 0);
        const Body::Step s = body.Update(600, false, none, 0);
        Check("game: its end is seen", s.ended == PairEnd::GameEnded && !s.endPair &&
                                           s.heldMs == 590 && s.owner == Owner::Player);
        Check("game: the cooldown after it too", body.MayStartPair(1000, true) == PairVerdict::Cooldown &&
                                                     body.MayStartPair(1600, true) == PairVerdict::Allowed);
    }
    {
        // Another outcome: the body stays the player's, the same limit ends the pair.
        Body body;
        const HeldPair hit = Holding(0, 50);
        Body::Step s = body.Update(50, false, hit, 0);
        Check("other: no body for a pair of 0 Damage", s.owner == Owner::Player && body.holding());
        Check("other: no second pair while it holds", body.MayStartPair(60, true) == PairVerdict::BodyBusy);
        s = body.Update(50 + kPairHoldMs, false, hit, 0);
        Check("other: ended at the limit, the body was never the game's",
              s.endPair && s.ended == PairEnd::Limit && !s.gave);
    }
    {
        // The game's move outranks a pair.
        Body body;
        Check("move: before a pair", body.Update(10, true, Holding(kBlocked, 10), 0).owner == Owner::GameMove);
    }
    {
        // Bout 92: swings into a guard every 300 to 400 ms kept him held 2.3 s. Now: the first
        // pair, the second swing breaks out, and no pair starts until the cooldown is over.
        Body body;
        uint32_t strokes = 1;
        const uint64_t t0 = 10000;
        Check("bout 92: the first pair may start", body.MayStartPair(t0, true) == PairVerdict::Allowed);
        HeldPair pair = Holding(kBlocked, t0);
        body.Update(t0, false, pair, strokes);
        uint64_t heldTotal = 0;
        int started = 1;
        for (uint64_t t = t0 + 10; t < t0 + 2500; t += 10) {
            const bool swing = (t - t0) % 400 == 0;
            if (swing) {
                ++strokes;
            }
            const Body::Step s = body.Update(t, false, pair, strokes);
            if (s.endPair) {
                pair = HeldPair{};  // ended by us
            }
            if (s.ended != PairEnd::None) {
                heldTotal += s.heldMs;
            }
            if (swing && body.MayStartPair(t, true) == PairVerdict::Allowed) {
                pair = Holding(kBlocked, t);
                ++started;
                body.Update(t, false, pair, strokes);
            }
        }
        Check("bout 92: held 0.4 s at a time, never chained", heldTotal <= 2 * 400 && started == 2);
    }
    {
        // Ending it failed: the same pair is never followed again.
        Body body;
        const HeldPair block = Holding(kBlocked, 100);
        body.Update(100, false, block, 0);
        body.Update(100 + kPairHoldMs, false, block, 0);
        const Body::Step s = body.Update(100 + kPairHoldMs + 500, false, block, 0);
        Check("failed: not taken again", s.owner == Owner::Player && !s.endPair && !body.holding());
    }
}

// 3. One line for each swing.
void TestLine() {
    char text[256];
    SwingRecord r;
    r.open = true;
    r.number = 12;
    r.gate = Gate::Sword;
    r.foes = 1;
    r.pair = PairNote::Started;
    r.pairOutcome = kBlocked;
    r.contact = 0;
    r.body = Owner::Pair;
    r.held = true;
    r.heldMs = 800;
    r.ended = PairEnd::Limit;
    r.told = true;
    r.toldMs = 120;
    Describe(r, text, sizeof(text));
    CheckText("line: a deflect to its limit", text,
              "swing 12: sword, told +120 ms, foes 1, outcome 9 Blocked, pair started, body pair 800 ms "
              "(limit), hits 0");
    r.ended = PairEnd::BreakOut;
    r.heldMs = 420;
    r.hits = 1;
    Describe(r, text, sizeof(text));
    CheckText("line: broken out", text,
              "swing 12: sword, told +120 ms, foes 1, outcome 9 Blocked, pair started, body pair 420 ms "
              "(broken out), hits 1");
    SwingRecord c;
    c.open = true;
    c.number = 13;
    c.gate = Gate::Sword;
    c.told = true;
    c.toldMs = 60;
    c.foes = 2;
    c.pair = PairNote::Cooldown;
    c.contact = 0;
    c.hits = 1;
    Describe(c, text, sizeof(text));
    CheckText("line: a hit in the cooldown", text,
              "swing 13: sword, told +60 ms, foes 2, outcome 0 Damage, pair blocked by cooldown, body "
              "player, hits 1");
    SwingRecord w;
    w.open = true;
    w.number = 16;
    w.gate = Gate::Sword;
    Describe(w, text, sizeof(text));
    CheckText("line: a wind-up, told nothing", text,
              "swing 16: sword, told no (no approach), foes 0, outcome none, pair none, body player, "
              "hits 0");
    w.debounced = true;
    Describe(w, text, sizeof(text));
    CheckText("line: too soon after the last", text,
              "swing 16: sword, told no (debounced), foes 0, outcome none, pair none, body player, "
              "hits 0");
    SwingRecord b;
    b.open = true;
    b.number = 14;
    b.gate = Gate::Bow;
    b.pair = PairNote::NotAllowed;
    Describe(b, text, sizeof(text));
    CheckText("line: the bow out", text,
              "swing 14: shut (the bow is out), told no, foes 0, outcome none, pair not allowed, body "
              "player, hits 0");
    SwingRecord m;
    m.open = true;
    m.number = 15;
    m.gate = Gate::BodyHeld;
    m.pair = PairNote::BodyBusy;
    m.body = Owner::GameMove;
    Describe(m, text, sizeof(text));
    CheckText("line: in the game's move", text,
              "swing 15: shut (the game has his body), told no, foes 0, outcome none, pair not allowed "
              "(the game has his body), body game move, hits 0");
    Check("line: the outcome is the pair's when one started", OutcomeOf(r) == kBlocked);
    Check("line: else what the blade met", OutcomeOf(c) == 0);
    Check("line: most of the body", Most(Owner::Player, Owner::Pair) == Owner::Pair &&
                                        Most(Owner::GameMove, Owner::Pair) == Owner::GameMove &&
                                        Most(Owner::Player, Owner::Player) == Owner::Player);
    SwingRecord due;
    due.open = true;
    Check("line: not while the swing goes on", !LineDue(due, false, 100));
    due.over = true;
    due.overMs = 100;
    Check("line: at its end", LineDue(due, false, 100));
    Check("line: it waits for a hold", !LineDue(due, true, 600));
    Check("line: but not for ever", LineDue(due, true, 100 + kSummaryWaitMs));
    due.open = false;
    Check("line: once", !LineDue(due, false, 200));
    Check("line: verdicts", NoteOf(PairVerdict::Cooldown) == PairNote::Cooldown &&
                                NoteOf(PairVerdict::GateShut) == PairNote::NotAllowed &&
                                NoteOf(PairVerdict::BodyBusy) == PairNote::BodyBusy);
    Check("line: outcome names", std::strcmp(OutcomeName(9), "Blocked") == 0 &&
                                     std::strcmp(OutcomeName(10), "Reversed") == 0 &&
                                     std::strcmp(OutcomeName(-1), "none") == 0);
}

// 4. The 'body:' trace.
void TestTrace() {
    {
        TraceClock clock;
        int lines = 0;
        for (uint64_t t = 0; t < 1000; t += 10) {
            lines += clock.Due(t, Owner::Player, -1) ? 1 : 0;
        }
        Check("trace: nothing while the body is the player's", lines == 0);
    }
    {
        TraceClock clock;
        int during = 0, after = 0, later = 0;
        for (uint64_t t = 1000; t < 3000; t += 10) {
            const Owner owner = t < 1800 ? Owner::Pair : Owner::Player;
            const bool due = clock.Due(t, owner, -1);
            (t < 1800 ? during : t <= 1800 + kTraceAfterMs ? after : later) += due ? 1 : 0;
        }
        Check("trace: 10 a second in the hold", during == 8);
        Check("trace: and 0.5 s after", after == 5 && later == 0);
    }
    {
        TraceClock clock;
        int lines = 0;
        for (uint64_t t = 0; t < 2000; t += 10) {
            lines += clock.Due(t, Owner::GameMove, 3) ? 1 : 0;
        }
        Check("trace: never past its budget", lines == 3 && clock.lines() == 3);
    }
}

}  // namespace

// The game's own pair on Jin, by its cause (bout 220, 2026-12-06, 20:57:32 to :34: four block
// pairs in 2 s while the mod held LB for game_parry.txt's block; the owner: "it kept trying to
// lock me in this blocking animation").
void TestGamePairCause() {
    Check("cause: the mod's hold is the mod's LB, whatever the pad says",
          CauseOfGamePair(true, 900) == GamePairCause::ModLb &&
              CauseOfGamePair(false, 40) == GamePairCause::ModLb);
    Check("cause: LB down with no hold of the mod's is the player's",
          CauseOfGamePair(true, 0) == GamePairCause::PlayerLb);
    Check("cause: LB up: the game's own guard", CauseOfGamePair(false, 0) == GamePairCause::NoLb);
    Check("cause: the words name game_parry.txt for the mod's LB",
          std::strstr(GamePairCauseName(GamePairCause::ModLb), "game_parry.txt") != nullptr &&
              std::strstr(GamePairCauseName(GamePairCause::NoLb), "LB up") != nullptr);
}

// Bout 405, 18:15:11.933 to 18:15:13.347: one flurry, `active` in every image, its swings 142 to 147.
// 142 was told; 145 and 147 met him and had never been opened here.
void TestSwingEdge() {
    SwingEdge edge;
    auto s = edge.Update(false, 141);
    Check("edge: at rest, nothing", !s.started && !s.ended);
    s = edge.Update(true, 142);
    Check("edge: a swing starts", s.started && !s.ended);
    s = edge.Update(true, 142);
    Check("edge: the same swing goes on", !s.started && !s.ended);
    int starts = 0, ends = 0;
    for (uint32_t n = 143; n <= 147; ++n) {
        s = edge.Update(true, n);
        starts += s.started ? 1 : 0;
        ends += s.ended ? 1 : 0;
        s = edge.Update(true, n);
        starts += s.started ? 1 : 0;
    }
    Check("edge: each turn ends one swing and starts the next, once", starts == 5 && ends == 5);
    s = edge.Update(false, 147);
    Check("edge: the last one ends", s.ended && !s.started);
    s = edge.Update(false, 147);
    Check("edge: once", !s.ended && !s.started);
    edge.Update(true, 148);
    Check("edge: the blade out of the hand closes it", edge.Close());
    Check("edge: nothing left to close", !edge.Close());
    s = edge.Update(true, 148);
    Check("edge: opened again after it", s.started && !s.ended);

    // With the announce gate: the cut after a told wind-up is a swing of its own, told after the gap.
    AnnounceGate gate;
    SwingEdge flurry;
    int told = 0;
    uint32_t toldLast = 0;
    for (uint64_t t = 1000; t < 2400; t += 11) {
        const uint32_t n = 142 + static_cast<uint32_t>((t - 1000) / 240);
        const bool starts2 = flurry.Update(true, n).started;
        static bool open = false;
        open = starts2 || open;
        if (open && gate.May(t)) {
            gate.Announced(t, n);
            ++told;
            toldLast = n;
            open = false;
        }
    }
    Check("edge: a 1.4 s flurry is told more than once, never twice in 0.4 s",
          told >= 3 && told <= 4 && toldLast > 144);
}

int main() {
    TestSwingEdge();
    TestGate();
    TestHand();
    TestTelling();
    TestBody();
    TestLine();
    TestTrace();
    TestGamePairCause();
    std::printf("combat arbiter: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
