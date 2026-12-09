#pragma once

// Migration step 5 of docs/OPENXR-ONLY.md: the block and the parry. Where the mod held or tapped
// LB on the virtual pad so that the game's own guard ran (BlockHit.cpp Press and PressArm, the
// physical block, parry and deflect, ArrowDeflect.cpp's arrow deflect), the game's guard is asked
// of Jin's katana by its ability key instead, and held by the mod (vr_input.txt `block_direct`,
// on with no word, DirectAsk.h). LB stays the fallback whenever the key is not known yet, the ask
// cannot be made, or the game says no. The mod's own detection and timing (BlockHit, BladeBlock,
// DefenseEvents) are unchanged: only the way the game is told changes. Logged `direct: the guard`.
//
// How LB becomes the game's guard [static, build v1053.9.1110.1020, 2026-12-09]:
//   - The button dispatcher +0xB22530(comp) runs each frame over Jin's carried things (comp +0x40,
//     the active ones in the bits of comp +0x1F2C) and, for each, over the reasons that the
//     thing's current move ([thing+0x5E8]) leads on by (the int list at +0x40, count +0x48).
//     A reason below 116 is a button state: +0x870320(reason) = the table at +0x1208F40, which
//     gives the btnk, in four bands of 29: 0-28 pressed (an unused press at most 0.25 s old,
//     +0x536970 with the float at +0x110A540; the press bit +0x79E0, its time +0x7A18 in 1/1440
//     s), 29-57 up (+0x536580 false; the down bit +0x79C0), 58-86 pressed and still down
//     (+0x5367B0: both bits), 87-115 down (+0x536580). LB is btnk 0x12: reasons 2 (pressed), 31
//     (up), 60 (pressed, held), 89 (down). (116 and up: the stick, +0x53D7C0, and the asks: 117,
//     122, 123.)
//   - For each reason whose button state holds it calls the evaluator +0xB0EDD0(comp, thing,
//     reason, {0, 0}, 1, spec 0, -1, plan) at +0xB2287E: with no keys, the move is the one the
//     current move leads to by that reason. A no: +0xB15480 ("request failed"), the plan freed,
//     the next reason. A yes: the press is used (+0x5356B0, for the pressed bands only) and the
//     plan is committed on Jin's comp, +0xB212F0(comp, plan) at +0xB228EF: SetMoveState, the
//     guard starts. So the LB guard never passes the ability ask +0xB12630, which is why no
//     `ability:` line ever followed an LB (OPENXR-ONLY.md M4); the evaluate hook (FakeAttack.cpp)
//     sees it, with reason 2/60/89 and the guard's key in the plan's own row.
//   - The guard is a move like any other: while it runs, its own lead-on reasons decide its end
//     (LB up, reason 31, is the likely one: learned live, the probe logs the guard's reasons).
//   - Block or parry is decided by the ATTACKER's move when it describes its outcome on Jin
//     (+0x86F0F0, the candidates): Jin's animation must carry the guard tag 0x25BD552CE3D14B
//     (+0x5892D0 type 0x10), no status 5 (+0x690C40), not the tag 0x10BD9D02689EB0A8, and the
//     attack blockable (+0x87AA70 not -1). Then, if Jin may parry (+0x8E87A0(person, 0x29)), the
//     time his animation keeps under 0x1B556B413945E72F (+0x8626E0 on person +0x1670: the
//     guard's start) is held against the attack's parry window (+0xB119E0 on the attacker's
//     weapon: from, to, and a middle, -14400 none): outside it, Blocked (9, then 1 Break); inside
//     it, Reversed (10, a parry); inside it and at or after the middle (or before it with the
//     tag 0xCE3075532C30CC0D on Jin), PerfectReversed first (11, the perfect parry, its slow
//     motion and counter). So the perfect-parry window is the guard's START against the attack's
//     timing: an ask by key that starts the same guard on the same frame as the LB press would
//     give the same grade. The mod's press timing (BlockHit's leads) is kept as it is.
//
// The keys are NOT known statically (they are in the game's data): they are LEARNED. While the
// mod's own LB for the game is down (ExpectGuard, a short window after each press), the evaluate
// hook notes the ability of the plan the game took on Jin's katana for an LB reason: the press
// (2 or 60) and the down (89) each have their own slot. From then on the press's key (then the
// down's) is asked by key (+0x873320, reason 123 then 117, no spec, as the game's own pad asks),
// and the guard is HELD by the mod: while the hold lasts, the evaluate hook refuses Jin's plans
// for LB up (reason 31) on the katana, as if LB were still down (the plan is made and freed by
// the dispatcher as for any no). When the hold ends the game sees LB up, as after the pad's LB.
// A block that becomes a parry (LB let go and pressed again) asks the key again: a new start.
//
// No game or Windows code here (direct_block_selftest).

#include <atomic>
#include <cstdint>

namespace tsv::directblock {

// LB's reasons (btnk 0x12 in the four bands).
inline constexpr int kPressed = 2;      // an unused press, at most 0.25 s old
inline constexpr int kUp = 31;          // LB is up
inline constexpr int kPressedHeld = 60;  // an unused press, still down
inline constexpr int kDown = 89;        // LB is down
inline constexpr int kKatana = 7;       // the carried thing's type: the katana
inline constexpr int kReasons[2] = {123, 117};  // the ask's: by key, then the game's own

// The band of a button reason (below 116), or -1: 0 pressed, 1 up, 2 pressed and held, 3 down.
inline int BandOf(int reason) {
    return reason >= 0 && reason < 116 ? reason / 29 : -1;
}
inline bool IsLbReason(int reason) {
    return reason == kPressed || reason == kUp || reason == kPressedHeld || reason == kDown;
}
inline const char* ReasonName(int reason) {
    switch (reason) {
        case kPressed: return "LB pressed";
        case kUp: return "LB up";
        case kPressedHeld: return "LB pressed and held";
        case kDown: return "LB down";
        default: return "not LB";
    }
}

// The learned keys' slots: the press's (reasons 2 and 60), the down's (89).
enum class Slot : uint8_t { Press, Down };
inline constexpr int kSlots = 2;
// The slot an LB reason's plan is learned into, or false (LB up starts no guard).
inline bool SlotOf(int reason, Slot* out) {
    if (reason == kPressed || reason == kPressedHeld) {
        *out = Slot::Press;
        return true;
    }
    if (reason == kDown) {
        *out = Slot::Down;
        return true;
    }
    return false;
}

// The katana's plain light combo (X): never a guard.
inline bool LightCombo(uint64_t ability) {
    return ability == 0x74BF08798839B183ull || ability == 0x74BF08798839B184ull;
}
// Whether a yes plan for `reason` on a thing of `thingType` with `ability` is the guard to learn.
inline bool Learnable(int reason, int thingType, uint64_t ability) {
    Slot slot;
    return SlotOf(reason, &slot) && thingType == kKatana && ability != 0 && !LightCombo(ability);
}

// The keys to ask, in order (the press's, then the down's if it differs); their count.
inline int KeysToAsk(uint64_t press, uint64_t down, uint64_t out[2]) {
    int n = 0;
    if (press) out[n++] = press;
    if (down && down != press) out[n++] = down;
    return n;
}

// How the game is told to guard now.
enum class Route : uint8_t {
    Ask,         // by key (no LB)
    PadOff,      // LB: block_direct is off
    PadNoKey,    // LB: no key learned yet (the LB is what teaches it)
    PadHolding,  // LB: the pad already holds LB for an earlier guard (the again stays LB)
    None,        // nothing: no_katana.txt, the game's guard draws a katana Jin does not own
};
inline const char* RouteName(Route r) {
    switch (r) {
        case Route::Ask: return "asked by key";
        case Route::PadOff: return "LB (block_direct off)";
        case Route::PadNoKey: return "LB (no key learned yet: this LB teaches it)";
        case Route::PadHolding: return "LB (the pad holds LB for the guard already)";
        case Route::None: return "nothing (no_katana.txt)";
    }
    return "?";
}
// `on`: vr_input.txt block_direct; `noGameBlock`: no_katana.txt (input::NoGameBlock); `keys`:
// KeysToAsk's count; `padHolding`: the mod's own LB hold has time left (input's pad hold).
inline Route Choose(bool on, bool noGameBlock, int keys, bool padHolding) {
    if (noGameBlock) return Route::None;
    if (!on) return Route::PadOff;
    if (padHolding) return Route::PadHolding;
    if (keys <= 0) return Route::PadNoKey;
    return Route::Ask;
}

// --- The learned keys (any thread: the evaluate hook writes, the camera update reads) -------

struct Learned {
    std::atomic<uint64_t> key[kSlots] = {};
    std::atomic<uint64_t> lbUntil{0};  // the mod's LB for the game is down until (ms), 0 none
    std::atomic<uint32_t> learnt{0};    // times a key was (re)learned
};
inline Learned& Learn() {
    static Learned l;
    return l;
}
// The mod's LB press for the game (BlockHit, ArrowDeflect): plans in the window are its.
inline constexpr uint64_t kExpectMs = 400;
inline void ExpectGuard(uint64_t now) {
    Learn().lbUntil.store(now + kExpectMs, std::memory_order_relaxed);
}
inline bool Expecting(uint64_t now) {
    const uint64_t until = Learn().lbUntil.load(std::memory_order_relaxed);
    return until != 0 && now <= until;
}
// The evaluate hook, on a yes for Jin's plan: true if `ability` is newly learned (for the log).
// `ours`: one of the mod's own asks is running (its plans are not the LB's).
inline bool NoteGuardPlan(uint64_t now, int reason, int thingType, uint64_t ability, bool ours) {
    Slot slot;
    if (ours || !Expecting(now) || !Learnable(reason, thingType, ability) || !SlotOf(reason, &slot)) {
        return false;
    }
    Learned& l = Learn();
    const bool fresh = l.key[static_cast<int>(slot)].exchange(ability, std::memory_order_relaxed) != ability;
    if (fresh) l.learnt.fetch_add(1, std::memory_order_relaxed);
    return fresh;
}
inline uint64_t LearnedKey(Slot s) {
    return Learn().key[static_cast<int>(s)].load(std::memory_order_relaxed);
}
// A key the game says no to is kept: the LB that falls back is in the learning window, so a
// guard the game plans differently (another stance) overwrites it then.

// --- The mod's hold of an asked guard --------------------------------------------------------

// While it lasts, the game is told LB is still down: its plans for LB up on the guard's thing
// are refused (RefuseUp). Times in GetTickCount64 ms.
class Hold {
public:
    // A guard asked now, held for `ms`; with `keepLonger`, a hold already longer stays (a block
    // that became a soft parry goes on being a block, as the pad's ReleaseThenHold).
    void Begin(uint64_t now, uint64_t ms, uintptr_t thing, bool keepLonger = false) {
        const uint64_t was = until_.load(std::memory_order_relaxed);
        uint64_t until = now + ms;
        if (keepLonger && was > until) until = was;
        thing_.store(thing, std::memory_order_relaxed);
        until_.store(until, std::memory_order_relaxed);
    }
    void End() { until_.store(0, std::memory_order_relaxed); }
    bool Holding(uint64_t now) const { return now < until_.load(std::memory_order_relaxed); }
    uint64_t Left(uint64_t now) const {
        const uint64_t until = until_.load(std::memory_order_relaxed);
        return now < until ? until - now : 0;
    }
    uintptr_t Thing() const { return thing_.load(std::memory_order_relaxed); }
    // The evaluate hook: refuse this yes plan (Jin's, on `thing`, for `reason`)? Only LB up, on
    // the held guard's thing, while the hold lasts; never the mod's own asks.
    bool RefuseUp(uint64_t now, int reason, uintptr_t thing, bool ours) const {
        return !ours && reason == kUp && Holding(now) && thing != 0 && thing == Thing();
    }

private:
    std::atomic<uint64_t> until_{0};
    std::atomic<uintptr_t> thing_{0};
};
inline Hold& Held() {
    static Hold h;
    return h;
}

// --- The probe's log pace ---------------------------------------------------------------------

// The LB plans of Jin are logged: the first `kFirst`, then at most one a second.
inline constexpr int kFirst = 40;
class Pace {
public:
    bool Take(uint64_t now) {
        if (count_ < kFirst) {
            ++count_;
            last_ = now;
            return true;
        }
        if (now - last_ >= 1000) {
            last_ = now;
            return true;
        }
        return false;
    }

private:
    int count_ = 0;
    uint64_t last_ = 0;
};

// The plan of the last LB yes (the dispatcher passes the same plan to the commit): the commit
// hook (HitLog.cpp) logs that the game committed it.
inline std::atomic<uintptr_t> g_lbPlan{0};
inline std::atomic<uint64_t> g_lbAbility{0};
inline std::atomic<int> g_lbReason{0};

}  // namespace tsv::directblock
