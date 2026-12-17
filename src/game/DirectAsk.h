#pragma once

// Migration step 3 of docs/OPENXR-ONLY.md (the owner, 2026-12-08: "remove all gamepad actions ...
// just use OpenXR"): the single-shot moves whose ability keys are known are asked of the game
// directly, by key, through its own ask (+0x873320(gadget, {key}, 1, reason, spec, -1), as
// RealHit.cpp CallDiveAsk asks Mushin's dive, the Iai counter, the tanto impale and the
// backstab), instead of pressing a pad button. The old pad press stays as the fallback: when
// the game says no, the ask cannot be made (Jin, his gadget or the game's code not found), it
// threw, or no answer came in time, the button is pressed as before. Both paths are logged.
//
// vr_input.txt words (each ON with no file and with no word: the owner's ship-on rule):
//   horse_call_direct on|off   the whistle (HorseCall.h): the Whistle thing's call
//   heal_direct on|off         the gourd at the mouth (TorsoGadgets.h): the Heal thing's heal
//   assassinate_direct on|off  the mod's assassination (the tanto's neck touch, Kage-Kubi's
//                              `pair assassinate`): the hidden tanto's stealth kill (Backstab's)
//   mount_direct on|off        the interactions' horse mount (Interaction.h, `horse call`): the
//                              game's own mount ask, RT only if it says no (docs/INTERACTION.md)
//
// Keys, things and reasons [log, 2026-12-08/09, `ability: JIN asks <key> on gadget <g>, reason N`
// lines matched to the same session's `gadget probe: thing <g> type N` list]:
//   - horse call: ED5ABA468B4030E4 on the type-28 thing (Whistle), reason 117, no spec (5 of 5
//     D-pad left presses that the game took);
//   - heal: D0B59EE13A332E10 (OPENXR-ONLY.md table 1, P13; not in the logs on disk) on the type-23
//     thing (Heal: the D-pad down moves it to joint 639, the hand, 2 of 2), then
//     D26F140B1561D4EE (the move the D-pad down starts, kind 0x3E9, 2 of 2) on the same thing;
//   - assassination: 0F2E52D49C0F3A98 then 0F2E52D4830016D5 on the type-5 thing (StealthKill,
//     the hidden tanto), reason 123 (RealHit.cpp kBackstabKeys, bouts 213 to 219).
//   - the horse mount: 000000F72E79D0C9 on the type-25 thing, reason 117, no spec: the game's own
//     ask on the press that got him on, every time it was logged (2026-12-09 tsushimavr.4.log
//     19:11:09.289, 19:11:36.877, 19:11:52.424 and .2.log 20:21:59.056, each 10 to 30 ms before
//     `Jin rides`), and once with a prompt taken (.2.log 20:22:24.296: the CURRENT interact went to
//     approach the same ms): the game's interact ask. Asked with 117 first (the game's own press's
//     reason, its own conditions), then 123 (docs/INTERACTION.md section 2). Asked with "now" 0,
//     as the game's own press asks it (the `ability:` lines' arg5 is that byte, read as a qword:
//     the game's 0, the mod's old 1 with stack garbage above it, 2026-12-15 log 12:05:36-12:05:43;
//     +0xB12630 hands it on to the evaluator +0xB0EDD0, which keeps it in the plan, +0x40). The
//     asks with 1 were refused in docs/WALKUP-INTERACTIONS.md section 2's run while the game's own
//     with 0 mounted. (On 2026-12-15 the game's own were refused too: the Iki intro's locks,
//     FastTravelUnlock.h.)
// Each key is asked with reason 123 (by its key, from the thing's own moves whatever it does)
// and, if the game says no, 117 (the one the game's own press uses).
//
// A (002C301D55FDBF56) is NOT moved: it is the grapple (the type-25 thing, GrappleRope), asked
// only when A is pressed in the air at a grapple point (4 of 4, with `air:` lines); A's jump is
// not an ask at all, so A stays the player's button.
//
// No game or Windows code here (direct_ask_selftest).

#include <atomic>
#include <cstdint>
#include <string>

#include "game/GameMove.h"

namespace tsv::directask {

enum class Action : uint8_t { HorseCall, Heal, Assassinate, Mount };
inline constexpr int kActions = 4;

struct Spec {
    const char* word;       // vr_input.txt's switch
    const char* name;       // for the log
    int thing;              // Jin's carried thing (the weapon type enum) the ask is made of
    uint64_t keys[2];       // asked in this order; 0 none
    const char* button;     // the old pad press, the fallback
    bool gameFirst = false; // the game's own reason (117) first, then 123
    uint8_t now = 1;        // +0x873320's third argument ("now"): 1 as the mod's other asks
};

inline constexpr Spec kSpecs[kActions] = {
    {"horse_call_direct", "the horse call", 28, {0xED5ABA468B4030E4ull, 0}, "D-pad left"},
    {"heal_direct", "the heal", 23, {0xD0B59EE13A332E10ull, 0xD26F140B1561D4EEull}, "D-pad down"},
    {"assassinate_direct", "the assassination", 5, {0x0F2E52D49C0F3A98ull, 0x0F2E52D4830016D5ull},
     "tanto.txt button"},
    {"mount_direct", "the horse mount", 25, {0x000000F72E79D0C9ull, 0}, "RT", true, 0},
};
inline constexpr int kReasons[2] = {123, 117};  // by its key; the game's own press's
// The reasons an action is asked with, in order (Spec::gameFirst: the game's own first).
inline int ReasonAt(const Spec& s, int i) {
    return s.gameFirst ? kReasons[1 - i] : kReasons[i];
}

inline const Spec& SpecOf(Action a) { return kSpecs[static_cast<int>(a)]; }

// --- Step 4: the mod's own X and Y presses, asked with a target ------------------------------
//
// Migration step 4 (docs/OPENXR-ONLY.md table 1, M7 and M9): where the mod pressed X (or held Y)
// for the game's move at an enemy (RealHit.cpp StartMove: the finisher, the parry's counter, the
// dodge's dash strike, the execution, the end of suffering, Mushin's X and the X fallback after a
// refused dive or counter, Kage-Kubi's `pair finisher|stab|heavy`), the move is asked of Jin's
// thing by key at that enemy (+0x873320 with the dive's kind-0 person spec, RealHit.cpp AskDive),
// reason 123 then 117, before any button. A yes: no button. A no, an ask that cannot be made (no
// katana: feat/no-katana's katana-owned checks stay, no thing, the game's code not as expected) or
// one that threw: the old press, exactly as before (X, LB let go first then X, or Y held).
//
// The keys [log 2026-12-08/09 `ability: JIN asks <key> ... reason N -> enemy` lines, and the code
// that already asks them]:
//   - the parry's counter: C35806AF769BB7FF on the katana (Iai.h, the perfect-parry counter; it
//     starts 598BA50B2450B1AC);
//   - the dodge's dash strike: C35806AF2D079700 on the katana, the game's own ask after the X of
//     a perfect dodge (reason 117 at the enemy, 16 of 16 in the logs on disk; Mushin.h kDiveAsk);
//   - the end of suffering: 7C81438F87D68CB5 on the hidden tanto, type 5 (FakeAttack.cpp
//     kEndSufferingKey, the plan the held X makes; Tanto.h);
//   - Mushin's X (and the X after a refused dive): the light combo 74BF08798839B183, then 84, on
//     the katana (Mushin.h: "the strike was X, Jin's light combo"; FakeAttack.cpp's X plans);
//   - Kage-Kubi's `pair heavy` (Y held): the heavy 522BABA1B8C7943C/D/E on the katana (Mushin.h);
//   - the finisher and the execution: NOT in the logs. The X makes no ask: it goes through the
//     button dispatcher (+0xB22530) to the evaluator (+0xB0EDD0), not +0xB12630, so no `ability:`
//     line follows it, and the moves it started differ by enemy (816916C8CE2857B1,
//     27432D28FAF7FCE4, 7CDD8AADBBA3EBD2, kind 0x404). So they are LEARNED: while the mod's X for
//     them is down, the evaluate hook (FakeAttack.cpp) notes the ability of the plan the game
//     took for it on Jin's thing (Learnable: not 0, not the light combo); from then on that key
//     is asked first, the X only if the game says no. Until one is learned: the X, logged.
// The tanto impale's X fallback (RealHit.cpp g_diveFallback) is the counter or the dash strike
// above; Mushin's dive's is Mushin's X.
//
// NOT moved: Mushin's LB release (Mushin.cpp, the focus's start) lets go of the mod's own block
// hold; it starts no move and has no key. It belongs with the block and parry (step 5,
// DirectBlock.h: it ends the mod's hold of an asked guard too).

enum class XMove : uint8_t { Finisher, Counter, DodgeDash, Execution, EndSuffering, MushinX, Heavy };
inline constexpr int kXMoves = 7;

inline constexpr int kKatana = 7;      // the carried thing's type: the katana
inline constexpr int kHiddenTanto = 5;  // the game's hidden tanto (the stealth kills)

struct XSpec {
    const char* word;   // vr_input.txt's switch
    const char* name;   // for the log
    int thing;          // the type of Jin's carried thing asked
    uint64_t keys[3];   // asked in this order; 0 none (a learned key goes first)
    bool learns;        // its key is learned from the game's own plan for the mod's X
    const char* button; // the old press, the fallback
};

inline constexpr XSpec kXSpecs[kXMoves] = {
    // Its key as learned in bout 370; a newer one learned in the session goes first.
    {"finisher_direct", "the finisher", kKatana, {0x74BF0C27C640EF4Eull, 0, 0}, true, "X"},
    {"counter_direct", "the parry's counter", kKatana, {0xC35806AF769BB7FFull, 0, 0}, false, "X"},
    {"dodge_counter_direct", "the dodge's dash strike", kKatana, {0xC35806AF2D079700ull, 0, 0},
     false, "X"},
    {"execution_direct", "the execution", kKatana, {0, 0, 0}, true, "X"},
    {"end_suffering_direct", "the end of suffering", kHiddenTanto, {0x7C81438F87D68CB5ull, 0, 0},
     false, "X held"},
    {"mushin_x_direct", "Mushin's X", kKatana, {0x74BF08798839B183ull, 0x74BF08798839B184ull, 0},
     false, "X"},
    {"heavy_direct", "the heavy attack", kKatana,
     {0x522BABA1B8C7943Cull, 0x522BABA1B8C7943Dull, 0x522BABA1B8C7943Eull}, false, "Y held"},
};

inline const XSpec& SpecOf(XMove m) { return kXSpecs[static_cast<int>(m)]; }

// Which asked move the mod's press for a game move is (StartMove's `kind`; `heavy`: Kage-Kubi's
// `pair heavy`, Y). False: not asked this way (the assassination is step 3's; the asked-by-key
// kinds, the dive, the Iai counter, the tanto impale and the backstab, press nothing; the standoff
// is its own).
inline bool XMoveOf(gamemove::Kind kind, bool heavy, XMove* out) {
    switch (kind) {
        case gamemove::Kind::Finisher: *out = XMove::Finisher; return true;
        case gamemove::Kind::Counter: *out = XMove::Counter; return true;
        case gamemove::Kind::DodgeDash: *out = XMove::DodgeDash; return true;
        case gamemove::Kind::Execution: *out = XMove::Execution; return true;
        case gamemove::Kind::EndSuffering: *out = XMove::EndSuffering; return true;
        case gamemove::Kind::Mushin: *out = XMove::MushinX; return true;
        // Kage-Kubi's pair: the finisher's X on a lowered enemy, or the heavy's Y.
        case gamemove::Kind::KageKubi: *out = heavy ? XMove::Heavy : XMove::Finisher; return true;
        default: return false;
    }
}

// The plain light combo: what the X becomes when it is no finisher, never learned.
inline bool LightCombo(uint64_t ability) {
    return ability == 0x74BF08798839B183ull || ability == 0x74BF08798839B184ull;
}
// Whether the ability of the plan the game took for the mod's X is learned as `m`'s key.
inline bool Learnable(XMove m, uint64_t ability) {
    return SpecOf(m).learns && ability != 0 && !LightCombo(ability);
}

// The keys to ask for `m`, in order (a learned one first, then the table's, no repeats); their
// count (0: nothing to ask, the button at once). `learned`: 0 none.
inline int KeysToAsk(XMove m, uint64_t learned, uint64_t out[4]) {
    int n = 0;
    if (learned && Learnable(m, learned)) out[n++] = learned;
    for (const uint64_t key : SpecOf(m).keys) {
        if (key && !(n > 0 && out[0] == key)) out[n++] = key;
    }
    return n;
}

// The learned keys (any thread: FakeAttack.cpp's evaluate hook writes, StartMove reads), and the
// window in which the mod's X for a learning move is down (GetTickCount64 ms; 0 none).
struct Learned {
    std::atomic<uint64_t> key[kXMoves] = {};
    std::atomic<int> thing[kXMoves] = {};
    std::atomic<uint64_t> xUntil{0};
    std::atomic<int> xMove{-1};
};
inline Learned& Learn() {
    static Learned l;
    return l;
}
// StartMove, as it presses the X of a learning move.
inline void ExpectX(XMove m, uint64_t until) {
    if (!SpecOf(m).learns) return;
    Learn().xMove.store(static_cast<int>(m), std::memory_order_relaxed);
    Learn().xUntil.store(until, std::memory_order_relaxed);
}
// The evaluate hook, on a yes for Jin's plan in the window: true if `ability` is newly learned
// (for the log). `ours`: the mod's own ask is running (its plans are not the X's).
inline bool NoteXPlan(uint64_t now, uint64_t ability, int thingType, bool ours) {
    Learned& l = Learn();
    const int m = l.xMove.load(std::memory_order_relaxed);
    if (ours || m < 0 || m >= kXMoves || now > l.xUntil.load(std::memory_order_relaxed) ||
        !Learnable(static_cast<XMove>(m), ability)) {
        return false;
    }
    l.xUntil.store(0, std::memory_order_relaxed);
    l.thing[m].store(thingType, std::memory_order_relaxed);
    return l.key[m].exchange(ability, std::memory_order_relaxed) != ability;
}
inline uint64_t LearnedKey(XMove m, int* thingType = nullptr) {
    const int i = static_cast<int>(m);
    if (thingType) *thingType = Learn().thing[i].load(std::memory_order_relaxed);
    return Learn().key[i].load(std::memory_order_relaxed);
}
// Set around the mod's own asks (the camera update's thread), so the evaluate hook knows them.
inline std::atomic<bool> g_ownAsk{false};

// --- vr_input.txt --------------------------------------------------------------------------

// The switches: step 3's actions, then step 4's moves (each its own word), then step 5's guard
// (DirectBlock.h: the block and parry asked by key, LB only if the game says no).
inline constexpr int kBlockSwitch = kActions + kXMoves;
// Migration step 1 (docs/OPENXR-ONLY.md section 3): the crouch asked of the game's own crouch
// reader (xr/PadInject.h CrouchAsk), the old pad press only if the reader does not run.
inline constexpr int kCrouchSwitch = kBlockSwitch + 1;
inline constexpr int kSwitches = kCrouchSwitch + 1;
inline const char* SwitchWord(int i) {
    return i < kActions ? kSpecs[i].word
           : i < kBlockSwitch ? kXSpecs[i - kActions].word
           : i == kBlockSwitch ? "block_direct"
                               : "crouch_direct";
}
inline const char* SwitchName(int i) {
    return i < kActions ? kSpecs[i].name
           : i < kBlockSwitch ? kXSpecs[i - kActions].name
           : i == kBlockSwitch ? "the block and parry (the game's guard)"
                               : "the crouch (the game's own crouch toggle)";
}
inline int SwitchOf(Action a) { return static_cast<int>(a); }
inline int SwitchOf(XMove m) { return kActions + static_cast<int>(m); }

struct Config {
    bool on[kSwitches];
    Config() {
        for (bool& b : on) b = true;
    }
    bool operator==(const Config& o) const {
        for (int i = 0; i < kSwitches; ++i) {
            if (on[i] != o.on[i]) return false;
        }
        return true;
    }
    bool operator!=(const Config& o) const { return !(*this == o); }
};

// "<word> on|off" (also 1/0, true/false); a word with nothing after it, or anything else after
// it, leaves the default (on). Case does not matter. The other words of vr_input.txt are left
// to PadInject.h.
inline Config Parse(const std::string& text) {
    Config c;
    std::string words[2];
    int n = 0;
    std::string word;
    auto flush = [&] {
        if (word.empty()) return;
        if (n == 2) {
            words[0] = words[1];
            n = 1;
        }
        words[n++] = word;
        word.clear();
        if (n == 2) {
            for (int i = 0; i < kSwitches; ++i) {
                if (words[0] != SwitchWord(i)) continue;
                if (words[1] == "off" || words[1] == "0" || words[1] == "false") c.on[i] = false;
                if (words[1] == "on" || words[1] == "1" || words[1] == "true") c.on[i] = true;
            }
        }
    };
    for (char ch : text) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_') {
            word += ch;
        } else {
            flush();
        }
    }
    flush();
    return c;
}

// Any thread: the switches now (HeadTracking.cpp reads vr_input.txt every 2 s and sets them).
inline std::atomic<uint32_t> g_onBits{(1u << kSwitches) - 1};
inline void SetConfig(const Config& c) {
    uint32_t bits = 0;
    for (int i = 0; i < kSwitches; ++i) bits |= c.on[i] ? 1u << i : 0u;
    g_onBits.store(bits, std::memory_order_relaxed);
}
inline bool On(Action a) {
    return (g_onBits.load(std::memory_order_relaxed) >> SwitchOf(a)) & 1u;
}
inline bool On(XMove m) {
    return (g_onBits.load(std::memory_order_relaxed) >> SwitchOf(m)) & 1u;
}
inline bool OnBlock() {
    return (g_onBits.load(std::memory_order_relaxed) >> kBlockSwitch) & 1u;
}
inline bool OnCrouch() {
    return (g_onBits.load(std::memory_order_relaxed) >> kCrouchSwitch) & 1u;
}

// What StartMove does with the mod's press: ask first (true), or the old press at once. `keys`:
// how many it would ask (KeysToAsk), so a finisher with no key learned yet is the X at once.
inline bool AsksFirst(bool on, int keys) { return on && keys > 0; }

// --- The answer, and the decision ------------------------------------------------------------

enum class Answer : uint8_t {
    None,         // not answered yet
    Yes,          // the game took the ask: no button
    No,           // the game said no to every key and reason
    Unavailable,  // not asked: Jin, his thing or the game's code is not as expected
    Threw,        // the ask threw
};

inline const char* AnswerName(Answer a) {
    switch (a) {
        case Answer::None: return "no answer";
        case Answer::Yes: return "yes";
        case Answer::No: return "the game said no";
        case Answer::Unavailable: return "it could not be asked";
        case Answer::Threw: return "the ask threw";
    }
    return "?";
}

// The pad fallback after an answer: everything but a yes presses the old button.
inline bool FallsBack(Answer a) { return a != Answer::Yes && a != Answer::None; }

// The game thread answers within a frame or two; past this, the button is pressed anyway.
inline constexpr uint64_t kAnswerMs = 300;

enum class Event : uint8_t { Nothing, Asked, Pressed, Took, FellBack, TimedOut };

// One action's press, the direct way first: Start where the old path would press; Update every
// frame says whether the old button is down now, and what happened (for the log).
class Flow {
public:
    // `direct`: its vr_input.txt switch. True if the ask is to be posted now; false: the button
    // is pressed at once for `pressMs` (the old path).
    bool Start(bool direct, uint64_t now, uint64_t pressMs) {
        pressMs_ = pressMs;
        if (direct) {
            phase_ = Phase::Asking;
            since_ = now;
            event_ = Event::Asked;
            return true;
        }
        phase_ = Phase::Pressing;
        until_ = now + pressMs;
        event_ = Event::Pressed;
        return false;
    }
    // `answer`: the game's, once it came (Answer::None until then).
    bool Update(uint64_t now, Answer answer) {
        event_ = Event::Nothing;
        if (phase_ == Phase::Asking) {
            if (answer == Answer::Yes) {
                phase_ = Phase::Idle;
                event_ = Event::Took;
            } else if (FallsBack(answer) || now - since_ >= kAnswerMs) {
                event_ = FallsBack(answer) ? Event::FellBack : Event::TimedOut;
                answer_ = answer;
                phase_ = Phase::Pressing;
                until_ = now + pressMs_;
            }
        }
        if (phase_ == Phase::Pressing && now >= until_) {
            phase_ = Phase::Idle;
        }
        return phase_ == Phase::Pressing;
    }
    bool asking() const { return phase_ == Phase::Asking; }
    bool busy() const { return phase_ != Phase::Idle; }
    Event event() const { return event_; }
    Answer fallbackAnswer() const { return answer_; }

private:
    enum class Phase : uint8_t { Idle, Asking, Pressing };
    Phase phase_ = Phase::Idle;
    Event event_ = Event::Nothing;
    Answer answer_ = Answer::None;
    uint64_t since_ = 0, until_ = 0, pressMs_ = 0;
};

// --- Between the XR thread (asks) and the game's thread (answers) -----------------------------

class Mailbox {
public:
    // Any thread: posts an ask; its number, for Take.
    uint32_t Post(Action a) {
        Slot& s = slots_[static_cast<int>(a)];
        return s.asked.fetch_add(1, std::memory_order_acq_rel) + 1;
    }
    // The game's thread: the ask waiting, if any (true), to be answered with Reply.
    bool Waiting(Action a) const {
        const Slot& s = slots_[static_cast<int>(a)];
        return s.asked.load(std::memory_order_acquire) != s.served.load(std::memory_order_acquire);
    }
    void Reply(Action a, Answer answer) {
        Slot& s = slots_[static_cast<int>(a)];
        s.answer.store(static_cast<uint8_t>(answer), std::memory_order_relaxed);
        s.served.store(s.asked.load(std::memory_order_acquire), std::memory_order_release);
    }
    // Any thread: the answer to ask `number`, or None while it waits (a newer ask's answer
    // answers it too).
    Answer Take(Action a, uint32_t number) const {
        const Slot& s = slots_[static_cast<int>(a)];
        const uint32_t served = s.served.load(std::memory_order_acquire);
        if (static_cast<int32_t>(served - number) < 0) return Answer::None;
        return static_cast<Answer>(s.answer.load(std::memory_order_relaxed));
    }

private:
    struct Slot {
        std::atomic<uint32_t> asked{0};
        std::atomic<uint32_t> served{0};
        std::atomic<uint8_t> answer{0};
    };
    Slot slots_[kActions];
};

inline Mailbox& Box() {
    static Mailbox box;
    return box;
}

}  // namespace tsv::directask
