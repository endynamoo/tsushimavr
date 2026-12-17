#include "game/CombatArbiter.h"

#include <windows.h>

#include <atomic>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/FakeAttack.h"
#include "game/MushinGame.h"
#include "game/RealHit.h"
#include "game/RoomMove.h"
#include "game/SeamlessBootGame.h"
#include "game/TorsoGadgets.h"
#include "xr/HeadTracking.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::arbiter {
namespace {

// The game thread's state (camera updates: Update, the swing path, the pair's start). The
// lock is never held while calling into FakeAttack or RealHit.
std::mutex g_mutex;
Body g_body;
HandSwing g_hand;
SwingRecord g_record;
AnnounceGate g_announce;
LARGE_INTEGER g_handQpc{};
uint64_t g_followedHold = 0;  // the hold whose start was logged
bool g_followedOurs = false;   // that hold is a pair of ours (else the game's own on Jin)

// For any thread.
std::atomic<int> g_owner{static_cast<int>(Owner::Player)};
std::atomic<float> g_handSpeed{0.0f};
std::atomic<uint32_t> g_handStrokes{0};
std::atomic<uint64_t> g_brokeOutMs{0};  // the last break-out, 0 none since the last hold began
std::atomic<bool> g_pairOurs{false};  // the hold followed now is a pair of ours
std::atomic<bool> g_bowOnHand{false};
std::atomic<uint64_t> g_bowTick{0};
constexpr uint64_t kBowFreshMs = 200;  // the pose job's word on the bow, at most this old

// The 'body:' trace (the pose job).
std::atomic<bool> g_traceOn{false};
std::mutex g_traceMutex;
TraceClock g_trace;
bool g_budgetLogged = false;

Hands ReadHands() {
    Hands hands;
    hands.sword = realhit::BladeInHand();
    const uint64_t tick = g_bowTick.load(std::memory_order_relaxed);
    hands.bow = (tick != 0 && GetTickCount64() - tick <= kBowFreshMs &&
                 g_bowOnHand.load(std::memory_order_relaxed)) ||
                xr::LeftTriggerHeld();
    hands.gadget = xr::GadgetHeld(1) != torsogadgets::Item::None;
    hands.dead = realhit::JinIsDead() || realhit::JinIsDowned();
    return hands;
}

// Under g_mutex: the open swing sees who has the body.
void Follow(const Body::Step& step, uint64_t now) {
    if (!g_record.open) {
        return;
    }
    g_record.body = Most(g_record.body, step.owner);
    if (step.ended != PairEnd::None && step.gave) {
        g_record.held = true;
        g_record.heldMs = step.heldMs;
        g_record.holdStartMs = now - step.heldMs;
        g_record.ended = step.ended;
    }
    if (g_body.holdGivesBody()) {
        g_record.held = true;
        g_record.holdStartMs = g_body.holdStart();
        g_record.heldMs = now >= g_body.holdStart() ? now - g_body.holdStart() : 0;
        g_record.ended = PairEnd::None;
    }
}

// Under g_mutex: the open swing's line, if it is due (or `force`). The caller logs it.
bool TakeLine(uint64_t now, bool force, char* out, size_t size) {
    if (!g_record.open || !(force || LineDue(g_record, g_body.holdGivesBody(), now))) {
        return false;
    }
    if (g_record.held && g_record.ended == PairEnd::None && now >= g_record.holdStartMs) {
        g_record.heldMs = now - g_record.holdStartMs;
    }
    Describe(g_record, out, size);
    g_record.open = false;
    return true;
}

}  // namespace

bool MayFightWithSword() { return HandsGate(ReadHands()) == Gate::Sword; }

bool GameHasBody() {
    // The seamless arrival's get-up (SeamlessBoot.h) is one of the game's moves too.
    return realhit::Finishing() || seamless::ArrivalPlaying() ||
           static_cast<Owner>(g_owner.load(std::memory_order_relaxed)) == Owner::Pair;
}

Owner CurrentOwner() {
    if (realhit::Finishing()) {
        return Owner::GameMove;
    }
    return static_cast<Owner>(g_owner.load(std::memory_order_relaxed)) == Owner::Pair
               ? Owner::Pair
               : Owner::Player;
}

bool PairIsOurs() { return g_pairOurs.load(std::memory_order_relaxed); }

bool BrokeOutLately() {
    const uint64_t at = g_brokeOutMs.load(std::memory_order_relaxed);
    return at != 0 && GetTickCount64() - at < kQuickBackMs;
}

void NoteBowOnHand(bool out) {
    g_bowOnHand.store(out, std::memory_order_relaxed);
    g_bowTick.store(GetTickCount64(), std::memory_order_relaxed);
}

void Update() {
    const uint64_t now = GetTickCount64();
    LARGE_INTEGER qpc{}, frequency{};
    QueryPerformanceCounter(&qpc);
    QueryPerformanceFrequency(&frequency);
    float position[3] = {}, orientation[4] = {};
    const uint64_t handTick = xr::HandPoseTickMs(1);
    const bool valid =
        handTick != 0 && now - handTick <= 100 && xr::HandPose(1, position, orientation);
    HeldPair pair;
    fakeattack::PairView view;
    bool ours = false;
    if (fakeattack::HeldPair(&view)) {
        ours = true;
        pair.holds = true;
        pair.outcome = view.outcome;
        pair.startMs = view.startMs;
    } else if (fakeattack::GamePairOnJin(&view)) {
        // The game's own block or parry of an enemy's attack (bout 95): the same rules, but
        // never ended by us (the game ends it); a break-out or the limit gives the body back.
        pair.holds = true;
        pair.outcome = view.outcome;
        pair.startMs = view.startMs;
    }
    // While a pair holds him, the hook that moves him leaves the game's steps alone: no pace
    // and no room scale (CombatPace.h PairPause, "surrender it to the animation more").
    roommove::SetHeld(pair.holds);
    const bool gameMove = realhit::Finishing();
    Body::Step step;
    char line[256];
    bool write = false;
    bool holdBegan = false;
    int holdOutcome = -1;
    uintptr_t holdFoe = 0;
    float speed = 0.0f;
    {
        std::lock_guard lock(g_mutex);
        const float dt =
            g_handQpc.QuadPart != 0 && frequency.QuadPart != 0
                ? static_cast<float>(static_cast<double>(qpc.QuadPart - g_handQpc.QuadPart) /
                                     static_cast<double>(frequency.QuadPart))
                : 0.0f;
        g_handQpc = qpc;
        g_hand.Update(position, valid, dt);
        step = g_body.Update(now, gameMove, pair, g_hand.starts());
        g_handStrokes.store(g_hand.starts(), std::memory_order_relaxed);
        if (g_body.holding() && g_body.holdStart() != g_followedHold) {
            g_followedHold = g_body.holdStart();
            holdBegan = true;
            holdOutcome = pair.outcome;
            holdFoe = view.foe;
            g_followedOurs = ours;
        }
        Follow(step, now);
        write = TakeLine(now, false, line, sizeof(line));
        speed = g_hand.speed();
    }
    g_owner.store(static_cast<int>(step.owner), std::memory_order_relaxed);
    g_handSpeed.store(speed, std::memory_order_relaxed);
    if (holdBegan) {
        g_brokeOutMs.store(0, std::memory_order_relaxed);
    }
    if (step.ended == PairEnd::BreakOut) {
        g_brokeOutMs.store(now, std::memory_order_relaxed);
    }
    if (holdBegan) {
        g_pairOurs.store(ours, std::memory_order_relaxed);
        char cause[320] = "";
        if (!ours) {
            // The game's own: what made it (CauseOfGamePair, bout 220).
            const bool lbDown = input::LeftShoulderDown();
            const unsigned long long held = input::LeftShoulderHoldLeft();
            const unsigned long long pressed = input::LastGuardPress();
            std::snprintf(cause, sizeof(cause),
                          "; cause: %llX's attack met Jin's guard, %s (%llu ms of the mod's hold "
                          "left; LB or B last pressed %lld ms ago)%s",
                          static_cast<unsigned long long>(holdFoe),
                          GamePairCauseName(CauseOfGamePair(lbDown, held)), held,
                          pressed ? static_cast<long long>(now - pressed) : -1LL,
                          mushin::Active() ? "; IN MUSHIN'S FOCUS, where no game animation "
                                             "should take his body"
                                           : "");
        }
        Log("combat: body: %s (%d %s) holds Jin: %s for at most %llu ms%s",
            g_followedOurs ? "a pair of ours" : "the game's own pair (an enemy's attack at him)",
            holdOutcome, OutcomeName(holdOutcome),
            GivesBody(holdOutcome) ? "the game has his body" : "his body stays the player's",
            static_cast<unsigned long long>(kPairHoldMs), cause);
    }
    int endedPairs = 0;
    if (step.endPair && g_followedOurs) {
        endedPairs = fakeattack::EndHeldPairs();
    }
    if (step.ended != PairEnd::None) {
        Log("combat: body: the pair of %d %s let go of Jin after %llu ms (%s%s); %s; no pair "
            "starts for %llu ms",
            step.outcome, OutcomeName(step.outcome), static_cast<unsigned long long>(step.heldMs),
            PairEndName(step.ended),
            !step.endPair       ? ""
            : !g_followedOurs   ? ", the game's own: left to end itself"
            : endedPairs > 0    ? ", ended by us"
                                : ", ending it FAILED",
            step.gave ? "the player has his body again" : "the player had his body",
            static_cast<unsigned long long>(kPairCooldownMs));
    }
    if (write) {
        Log("combat: %s", line);
    }
}

bool OnSwingStart(uint32_t number) {
    const uint64_t now = GetTickCount64();
    const Hands hands = ReadHands();
    char line[256];
    bool write = false;
    Gate gate = Gate::NoSword;
    {
        std::lock_guard lock(g_mutex);
        write = TakeLine(now, true, line, sizeof(line));  // the last swing's, if still open
        gate = SwingGate(hands, g_body.owner());
        g_record = SwingRecord{};
        g_record.open = true;
        g_record.number = number;
        g_record.gate = gate;
        g_record.startMs = now;
        g_record.body = g_body.owner();
        g_record.pair = gate == Gate::Sword      ? PairNote::None
                        : gate == Gate::BodyHeld ? PairNote::BodyBusy
                                                 : PairNote::NotAllowed;
        if (g_body.holdGivesBody()) {
            g_record.held = true;
            g_record.holdStartMs = g_body.holdStart();
            g_record.heldMs = now >= g_body.holdStart() ? now - g_body.holdStart() : 0;
        }
    }
    if (write) {
        Log("combat: %s", line);
    }
    return gate == Gate::Sword;
}

bool MayAnnounce() {
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_mutex);
    const bool may = g_announce.May(now);
    if (!may && g_record.open) {
        g_record.debounced = true;
    }
    return may;
}

void NoteAnnounced(int foes) {
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_mutex);
    g_announce.Announced(now, g_record.number);
    if (g_record.open) {
        g_record.told = true;
        g_record.toldMs = now >= g_record.startMs ? now - g_record.startMs : 0;
        g_record.foes = foes;
    }
}

void OnSwingEnd() {
    const uint64_t now = GetTickCount64();
    char line[256];
    bool write = false;
    {
        std::lock_guard lock(g_mutex);
        if (!g_record.open || g_record.over) {
            return;
        }
        g_record.over = true;
        g_record.overMs = now;
        write = TakeLine(now, false, line, sizeof(line));
    }
    if (write) {
        Log("combat: %s", line);
    }
}

void NoteContact(int outcome) {
    std::lock_guard lock(g_mutex);
    if (g_record.open) {
        g_announce.Contact(g_record.number);
        if (g_record.contact < 0) {
            g_record.contact = outcome;
        }
    }
}

void NoteHit() {
    std::lock_guard lock(g_mutex);
    if (g_record.open) {
        g_announce.Contact(g_record.number);
        ++g_record.hits;
        if (g_record.contact < 0) {
            g_record.contact = 0;
        }
    }
}

void NoteHeavy(float peak, float swept, bool twoHands) {
    std::lock_guard lock(g_mutex);
    if (g_record.open && !g_record.heavy) {
        g_record.heavy = true;
        g_record.heavyPeak = peak;
        g_record.heavySwept = swept;
        g_record.heavyTwoHands = twoHands;
    }
}

PairVerdict AskPairStart() {
    const uint64_t now = GetTickCount64();
    const bool gate = MayFightWithSword();
    std::lock_guard lock(g_mutex);
    const PairVerdict verdict = g_body.MayStartPair(now, gate);
    if (g_record.open && verdict != PairVerdict::Allowed) {
        g_record.pair = NoteOf(verdict);
    }
    return verdict;
}

void NotePairStarted(int outcome) {
    std::lock_guard lock(g_mutex);
    if (g_record.open) {
        g_record.pair = PairNote::Started;
        g_record.pairOutcome = outcome;
    }
}

void SetTrace(bool on) {
    if (g_traceOn.exchange(on) != on) {
        Log("combat: combat_trace.txt: the 'body:' trace %s",
            on ? "ON with no limit" : "off (at most 150 lines a run)");
    }
}

bool BodyTraceDue(Owner* owner) {
    const Owner now = CurrentOwner();
    if (owner) {
        *owner = now;
    }
    const bool unlimited = g_traceOn.load(std::memory_order_relaxed);
    std::lock_guard lock(g_traceMutex);
    const bool due = g_trace.Due(GetTickCount64(), now, unlimited ? -1 : kTraceBudget);
    if (!due && !unlimited && !g_budgetLogged && g_trace.lines() >= kTraceBudget) {
        g_budgetLogged = true;
        Log("body: the trace's %d lines are used up (combat_trace.txt in the game's folder lifts "
            "the limit)",
            kTraceBudget);
    }
    return due;
}

float HandSpeed() { return g_handSpeed.load(std::memory_order_relaxed); }
uint32_t HandStrokes() { return g_handStrokes.load(std::memory_order_relaxed); }

// The feature table's row (docs/FEATURE-BASE.md P5): the hub's call, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "arbiter"; }
    // Who has Jin's body now (it may end a pair of ours at its limit, or at the player's new
    // swing), before the swing path (realhit's row) asks it.
    void OnBody(const feature::BodyCtx&) override {
        arbiter::Update();
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // combat_trace.txt: the combat arbiter's 'body:' trace with no limit (CombatArbiter.h).
        arbiter::SetTrace(switches::SwitchOn(v.Dir(), L"combat_trace.txt"));
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::arbiter
