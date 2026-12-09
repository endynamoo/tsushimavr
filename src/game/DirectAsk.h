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

namespace tsv::directask {

enum class Action : uint8_t { HorseCall, Heal, Assassinate };
inline constexpr int kActions = 3;

struct Spec {
    const char* word;       // vr_input.txt's switch
    const char* name;       // for the log
    int thing;              // Jin's carried thing (the weapon type enum) the ask is made of
    uint64_t keys[2];       // asked in this order; 0 none
    const char* button;     // the old pad press, the fallback
};

inline constexpr Spec kSpecs[kActions] = {
    {"horse_call_direct", "the horse call", 28, {0xED5ABA468B4030E4ull, 0}, "D-pad left"},
    {"heal_direct", "the heal", 23, {0xD0B59EE13A332E10ull, 0xD26F140B1561D4EEull}, "D-pad down"},
    {"assassinate_direct", "the assassination", 5, {0x0F2E52D49C0F3A98ull, 0x0F2E52D4830016D5ull},
     "tanto.txt button"},
};
inline constexpr int kReasons[2] = {123, 117};  // by its key; the game's own press's

inline const Spec& SpecOf(Action a) { return kSpecs[static_cast<int>(a)]; }

// --- vr_input.txt --------------------------------------------------------------------------

struct Config {
    bool on[kActions] = {true, true, true};
    bool operator==(const Config& o) const {
        for (int i = 0; i < kActions; ++i) {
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
            for (int i = 0; i < kActions; ++i) {
                if (words[0] != kSpecs[i].word) continue;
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
inline std::atomic<uint32_t> g_onBits{(1u << kActions) - 1};
inline void SetConfig(const Config& c) {
    uint32_t bits = 0;
    for (int i = 0; i < kActions; ++i) bits |= c.on[i] ? 1u << i : 0u;
    g_onBits.store(bits, std::memory_order_relaxed);
}
inline bool On(Action a) {
    return (g_onBits.load(std::memory_order_relaxed) >> static_cast<int>(a)) & 1u;
}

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
