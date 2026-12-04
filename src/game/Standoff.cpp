#include "game/Standoff.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>

#include "common/Log.h"
#include "game/GameMove.h"
#include "game/RealHit.h"
#include "game/StandoffInput.h"
#include "game/StandoffWatch.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::standoff {
namespace {

// Y is held this long from each image that asks for it. The pose job renews it at 72 images
// a second or more; if it stops (a menu, a load), Y goes up on its own a moment later rather
// than staying down for good.
constexpr unsigned kLeaseMs = 250;
// Flags older than this are not believed: the pose job stopped calling Drive.
constexpr uint64_t kStaleMs = 200;
// If the helper's phase can be read but has never been -1 after this long, the reading of
// it is in doubt (a TODO for the bout: docs/STANDOFF-STATUS.md).
constexpr uint64_t kNeverIdleMs = 30000;

std::atomic<bool> g_on{false};
std::atomic<uint32_t> g_phases{kAllPhases};
std::atomic<bool> g_freeze{false};
std::atomic<bool> g_body{false};
std::atomic<uint64_t> g_tick{0};

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int Clock(uintptr_t base) {
    int now = 0;
    ReadValue(base + kGameClock, &now);
    return now;
}

long long JinAction(uintptr_t base) {
    uintptr_t jin = 0;
    uint32_t action = 0;
    return ReadValue(base + kLocalHero, &jin) && jin &&
                   ReadValue(jin + gamemove::kJinAction, &action)
               ? static_cast<long long>(action)
               : -1LL;
}

bool Fresh() {
    const uint64_t at = g_tick.load(std::memory_order_relaxed);
    return at != 0 && GetTickCount64() - at <= kStaleMs;
}

}  // namespace

void SetVr(bool exists, const std::string& text) {
    const Config c = ParseConfig(exists, text);
    const bool was = g_on.exchange(c.on, std::memory_order_relaxed);
    const uint32_t phasesWas = g_phases.exchange(c.phases, std::memory_order_relaxed);
    if (was != c.on || (c.on && phasesWas != c.phases)) {
        char list[32];
        PhaseList(c.phases, list, sizeof(list));
        Log("standoff: standoffs.txt: hold the hilt, release with a draw-cut: %s (the wait is "
            "phase %s of CStandoffHelper +0x%llX)",
            c.on ? "ON" : "off", list, static_cast<unsigned long long>(kHelper));
    }
}

bool VrOn() { return g_on.load(std::memory_order_relaxed); }

bool FreezeDraw() { return g_freeze.load(std::memory_order_relaxed) && Fresh(); }

bool StrikeHasBody() { return g_body.load(std::memory_order_relaxed) && Fresh(); }

void Drive(uintptr_t base, const Hands& hands) {
    static Watch watch;
    static Hold hold;
    static uint64_t firstRead = 0;
    static bool everIdle = false;
    static bool toldNeverIdle = false;
    const uint64_t now = GetTickCount64();
    g_tick.store(now, std::memory_order_relaxed);
    if (!g_on.load(std::memory_order_relaxed) || !base) {
        // Off: nothing of ours may be left held.
        if (hold.step() == Step::Hold) {
            input::ReleaseY(0);
            Log("standoff: standoffs.txt removed while Y was held: Y let go");
        }
        hold = Hold();
        g_freeze.store(false, std::memory_order_relaxed);
        g_body.store(false, std::memory_order_relaxed);
        return;
    }
    int32_t phase = kUnread;
    if (!ReadValue(base + kHelper + kPhase, &phase)) {
        phase = kUnread;
    }
    const uint32_t mask = g_phases.load(std::memory_order_relaxed);
    const Watch::State w = watch.Update(phase, now, mask);

    // TODO (bout): the static reading says the phase is -1 between standoffs. If it is never
    // -1, nothing here ever runs, and the log says so once.
    if (phase != kUnread && firstRead == 0) {
        firstRead = now;
    }
    everIdle = everIdle || phase == kNoStandoff;
    if (!everIdle && !toldNeverIdle && firstRead != 0 && now - firstRead >= kNeverIdleMs) {
        toldNeverIdle = true;
        Log("standoff: TODO the helper's phase has not been -1 in %llu s (now %d): standoffs "
            "cannot start until it is. Check +0x%llX+0x%llX with standoff_probe.txt",
            static_cast<unsigned long long>(kNeverIdleMs / 1000), phase,
            static_cast<unsigned long long>(kHelper), static_cast<unsigned long long>(kPhase));
    }

    const int clock = Clock(base);
    if (w.started) {
        Log("standoff: START, phase %d, clock %d, Jin's action %lld, sword %s%s", phase, clock,
            JinAction(base),
            !hands.known ? "not known" : hands.held ? "in his hand" : hands.stored ? "in the scabbard" : "elsewhere",
            hands.handle ? ", the right hand on the hilt" : "");
    } else if (w.phaseChanged && w.running) {
        Log("standoff: phase %d (%s), clock %d, Jin's action %lld, %s", phase,
            w.waiting ? "the wait" : "not the wait", clock, JinAction(base), StepName(hold.step()));
    }
    if (w.stuck) {
        Log("standoff: TODO the phase stayed %d for %llu s: taken as stuck, not a standoff, until "
            "it is -1 again",
            phase, static_cast<unsigned long long>(kLongestMs / 1000));
    }
    if (w.ended) {
        Log("standoff: END (phase %d), clock %d, Jin's action %lld", phase, clock, JinAction(base));
    }

    Input in;
    in.now = now;
    in.running = w.running;
    in.waiting = w.waiting;
    in.stored = hands.known && hands.stored;
    in.handle = hands.known && hands.stored && hands.handle;
    in.held = hands.known && hands.held;
    in.pull = hands.pull;
    in.handSpeed = hands.handSpeed;
    in.tipSpeed = in.held ? realhit::TipSpeed() : -1.0f;
    const Output out = hold.Update(in);
    if (out.holdY) {
        input::HoldY(kLeaseMs);
    }
    if (out.letGoY) {
        input::ReleaseY(static_cast<unsigned>(kReleaseUpMs));
    }
    g_freeze.store(out.freezeDraw, std::memory_order_relaxed);
    g_body.store(out.gameBody, std::memory_order_relaxed);

    switch (out.event) {
    case Event::Holding:
        Log("standoff: Y HELD for the player (%s held still), phase %d for %llu ms, clock %d",
            in.held ? "the drawn blade" : "the hilt", phase,
            static_cast<unsigned long long>(w.sincePhase), clock);
        break;
    case Event::Release:
        // The numbers for the window: how long Y was held, and how long the phase had run.
    {
        char pulled[32] = "";
        if (out.way == Way::DrawCut) {
            std::snprintf(pulled, sizeof(pulled), ", pulled %.0f cm", out.travel);
        }
        Log("standoff: RELEASE, Y up: %s at %.0f cm/s (%s)%s, Y held %llu ms, phase %d for %llu "
            "ms, clock %d, Jin's action %lld",
            WayName(out.way), out.speed, Grade(out.way, out.speed), pulled,
            static_cast<unsigned long long>(out.heldMs), phase,
            static_cast<unsigned long long>(w.sincePhase), clock, JinAction(base));
        break;
    }
    case Event::TooEarly:
        Log("standoff: a %s at %.0f cm/s only %llu ms after Y went down (under %llu): ignored, "
            "Y stays held",
            WayName(out.way), out.speed, static_cast<unsigned long long>(out.heldMs),
            static_cast<unsigned long long>(kMinHoldMs));
        break;
    case Event::Left:
        Log("standoff: the wait ended with Y held %llu ms (phase %d): Y let go, no strike",
            static_cast<unsigned long long>(out.heldMs), phase);
        break;
    case Event::StrikeEnd:
        Log("standoff: the strike gives his body back (phase %d), clock %d, Jin's action %lld",
            phase, clock, JinAction(base));
        break;
    case Event::None:
        break;
    }
}

}  // namespace tsv::standoff
