#pragma once

// Thumb sense (2026-12-12, build/housekeeping/captures/THUMBREST-ALTERNATIVES.md): one place that
// says whether a hand's thumb is "down" (resting) or "off", for every gesture that asks: the
// horse call, the one-hand seal, Raiken, Ibuki, the challenge start and the map at the quiver.
//
// Yes (the thumb rest; Quest 2/3/Pro, Rift CV1, Vive Focus 3 have one) keeps it exactly as
// before: down is the thumb rest touched, off is it not touched. No (for controllers without one:
// PSVR2 Sense, Valve Index, WMR, Vive wands, Quest 1 / Rift S...) reads the stick instead (the
// owner, 2026-12-12: the stick only, never the face buttons): down is the stick touched, not
// clicked and inside its dead zone, for kSettleMs; off is the stick not touched for kSettleMs. A
// sensor that does not answer is not known (-1), as the gestures always took "no sensor".
//
// Which of the two each hand is: the PLAYER's word only, in thumb_rest.txt: `no` is the thumb on
// the stick; `yes`, any other word (an old `auto`) or no file is the thumb rest. The mod never
// switches by itself (the owner, 2026-12-14: "If we don't research the controllers we shouldn't
// offer Auto, just Yes or No, with a warning if there's a mismatch"). 2026-12-14 the old Auto's
// usage check ("the thumb rest read nothing for 3 minutes while the stick's touch changed 20
// times") moved the owner's Quest 3 right hand to the stick mid-play and broke the horse call.
//
// What the controller reports (the bound thumb-rest sources, the PSVR2 detection, the names) only
// feeds a check: ControllerOf says whether it has a thumb rest, CheckPick compares that with the pick,
// and the mod writes both into tsushimavr_state.txt (kControllerKey, kCheckKey). The launcher
// shows "Check Thumb Rest Settings" under Play when they disagree.
//
// Pure: no XR or Windows code (tests/thumb_sense_selftest.cpp). HeadTracking.cpp feeds it.

#include <cctype>
#include <cstdint>
#include <initializer_list>
#include <string>

namespace tsv::thumbsense {

inline constexpr float kDeadZone = 0.25f;          // the stick pushed this far is walking
inline constexpr uint64_t kSettleMs = 80;          // a thumb sliding across is not a rest

// What a hand's thumb is read from.
enum class Mode : uint8_t {
    Rest,   // its thumb rest
    Stick,  // its stick's touch (the controller has no thumb rest)
    None,   // neither sensor: not known
};

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::Rest: return "the thumb rest";
        case Mode::Stick: return "the thumb on the stick (no thumb rest)";
        case Mode::None: return "no thumb sensor";
    }
    return "?";
}

// thumb_rest.txt: the player's word on it. Yes (the default) is the thumb rest.
enum class Pick : uint8_t { Yes, No };

inline const char* PickName(Pick p) {
    return p == Pick::No ? "No (the thumb on the stick)" : "Yes (the thumb rest)";
}

// The file's first word: `no` is No; anything else (`yes`, an old `auto`), or no file, is Yes.
inline Pick ParsePick(bool exists, const std::string& text) {
    if (!exists) return Pick::Yes;
    std::string word;
    for (const char c : text) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!word.empty()) break;
            continue;
        }
        word += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return word == "no" ? Pick::No : Pick::Yes;
}

// What the controller's names say about a thumb rest (for the check, ControllerOf).
enum class Hardware : uint8_t {
    Unknown,  // the names say nothing (the bound sources still count)
    NoRest,   // a controller known to have no thumb rest
};

namespace detail {
inline std::string Lower(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}
inline bool Has(const std::string& lower, const char* word) { return lower.find(word) != std::string::npos; }
}  // namespace detail

// From the names: `isSense` (controller.txt `sense`, or SenseControls.h DetectSense), the OpenXR
// system name and the bound sources' localized names. `why` (optional) gets which said so.
// Vive Focus 3 and XR Elite controllers have a thumb rest: "focus" and "elite" are not wands.
inline Hardware HardwareOf(bool isSense, const std::string& system, const std::string& sources,
                           const char** why = nullptr) {
    const char* said = nullptr;
    if (isSense) {
        said = "PSVR2 Sense controllers (controller.txt or the PSVR2 detection)";
    } else {
        for (const std::string* name : {&system, &sources}) {
            const std::string n = detail::Lower(*name);
            if (detail::Has(n, "index") || detail::Has(n, "knuckles")) said = "Valve Index controllers";
            else if (detail::Has(n, "mixed reality") || detail::Has(n, "wmr") || detail::Has(n, "reverb"))
                said = "Windows Mixed Reality controllers";
            else if (detail::Has(n, "vive") && !detail::Has(n, "focus") && !detail::Has(n, "elite"))
                said = "Vive wands";
            if (said) break;
        }
    }
    if (why) *why = said ? said : "the names say nothing";
    return said ? Hardware::NoRest : Hardware::Unknown;
}

// The mode for one hand: the pick alone. `stickBound`: how many sources the runtime bound to
// that hand's stick touch (-1 not known yet); No with none bound is no sensor at all.
inline Mode Decide(Pick pick, int stickBound) {
    if (pick == Pick::Yes) return Mode::Rest;
    return stickBound == 0 ? Mode::None : Mode::Stick;
}

// What the controller reports, for the check (never for the mode).
enum class Controller : uint8_t {
    Unknown,  // not known yet (no controller, or the runtime would not say)
    Rest,     // a thumb rest is bound on every hand that has a controller
    NoRest,   // Sense, a name known to lack one, or a hand with no thumb-rest source bound
};

inline const char* ControllerName(Controller c) {
    switch (c) {
        case Controller::Unknown: return "not known";
        case Controller::Rest: return "has a thumb rest";
        case Controller::NoRest: return "has no thumb rest";
    }
    return "?";
}

// `restBound`: each hand's bound thumb-rest sources (-1 no controller yet).
inline Controller ControllerOf(Hardware hw, const int restBound[2]) {
    if (hw == Hardware::NoRest) return Controller::NoRest;
    if (restBound[0] == 0 || restBound[1] == 0) return Controller::NoRest;
    if (restBound[0] > 0 || restBound[1] > 0) return Controller::Rest;
    return Controller::Unknown;
}

// The pick against the controller.
enum class Mismatch : uint8_t {
    None,         // they agree, or the controller is not known
    YesNoRest,    // thumb_rest yes, but this controller has no thumb rest
    NoButRest,    // thumb_rest no, but this controller has a thumb rest
};

inline Mismatch CheckPick(Pick pick, Controller c) {
    if (pick == Pick::Yes && c == Controller::NoRest) return Mismatch::YesNoRest;
    if (pick == Pick::No && c == Controller::Rest) return Mismatch::NoButRest;
    return Mismatch::None;
}

inline const char* MismatchText(Mismatch m) {
    switch (m) {
        case Mismatch::None: return "ok";
        case Mismatch::YesNoRest: return "mismatch: thumb_rest yes but this controller has no thumb rest";
        case Mismatch::NoButRest: return "mismatch: thumb_rest no but this controller has a thumb rest";
    }
    return "?";
}

// The check as kept in the state file (short: the file is small).
inline const char* MismatchValue(Mismatch m) {
    switch (m) {
        case Mismatch::None: return "ok";
        case Mismatch::YesNoRest: return "mismatch_yes_but_no_rest";
        case Mismatch::NoButRest: return "mismatch_no_but_rest";
    }
    return "?";
}

// tsushimavr_state.txt: what the last run's controller reported (`rest`, `no_rest`) and the check.
inline constexpr const char* kControllerKey = "thumb_rest_controller";
inline constexpr const char* kCheckKey = "thumb_rest_check";

inline const char* ControllerValue(Controller c) {
    return c == Controller::Rest ? "rest" : c == Controller::NoRest ? "no_rest" : "unknown";
}

// thumb_rest_controller= of a state file's text (the launcher: the warning follows the pick it
// shows now, so changing the pick clears it at once).
inline Controller ControllerFromState(const std::string& text) {
    const std::string prefix = std::string(kControllerKey) + "=";
    Controller out = Controller::Unknown;
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.compare(0, prefix.size(), prefix) != 0) continue;
        const std::string v = line.substr(prefix.size());
        out = v == "rest" ? Controller::Rest : v == "no_rest" ? Controller::NoRest : Controller::Unknown;
    }
    return out;
}

// The thumb now.
enum class State : uint8_t {
    Unknown,  // no sensor answers
    Off,      // off every thumb sensor that counts
    Between,  // touching, but not resting (the stick pushed or clicked, or not settled yet)
    Down,     // resting
};

inline const char* StateName(State s) {
    switch (s) {
        case State::Unknown: return "not known";
        case State::Off: return "off";
        case State::Between: return "between";
        case State::Down: return "down";
    }
    return "?";
}

// For the gestures that ask "is the thumb down?" (the old `rest`: -1 no sensor, 0, 1).
inline int DownOf(State s) { return s == State::Unknown ? -1 : s == State::Down ? 1 : 0; }
// For Ibuki, which asks "is the thumb on anything?" (-1 not known, 0 off, 1 on).
inline int OnOf(State s) { return s == State::Unknown ? -1 : s == State::Off ? 0 : 1; }

// One reading of a hand's sensors: -1 a sensor that does not answer, 0, 1.
struct Sample {
    uint64_t now = 0;          // ms
    int rest = -1;             // the thumb rest's touch
    int stickTouch = -1;       // the stick's touch
    float stick = 0.0f;        // how far the stick is pushed, 0 to 1
    bool stickClick = false;   // the stick pressed in
};

// The stick's own rule, without the settling: touched, not clicked, inside the dead zone.
inline State StickNow(int stickTouch, float stick, bool click) {
    if (stickTouch < 0) return State::Unknown;
    if (stickTouch == 0) return State::Off;
    return click || !(stick < kDeadZone) ? State::Between : State::Down;
}

struct Reading {
    State state = State::Unknown;
    Mode mode = Mode::None;  // what it was read from this time
};

// One hand's thumb, each sample.
class Sense {
public:
    Reading Update(Mode mode, const Sample& s) {
        Reading r;
        // The mode is the pick's, never switched here: a sensor that does not answer is not known.
        if (mode == Mode::Rest && s.rest < 0) mode = Mode::None;
        if (mode == Mode::Stick && s.stickTouch < 0) mode = Mode::None;
        r.mode = mode;
        if (mode != mode_) {
            mode_ = mode;
            raw_ = State::Unknown;
            since_ = s.now;
        }
        if (mode == Mode::None) return r;
        if (mode == Mode::Rest) {
            r.state = s.rest == 1 ? State::Down : State::Off;  // as before: no settling
            return r;
        }
        const State raw = StickNow(s.stickTouch, s.stick, s.stickClick);
        if (raw != raw_) {
            raw_ = raw;
            since_ = s.now;
        }
        const bool settled = s.now >= since_ && s.now - since_ >= kSettleMs;
        r.state = (raw == State::Down || raw == State::Off) && !settled ? State::Between : raw;
        return r;
    }

private:
    Mode mode_ = Mode::None;
    State raw_ = State::Unknown;
    uint64_t since_ = 0;
};

// A hand: the decided mode and the reading together. The mode is only ever Decide's: no
// usage-time check moves a thumb rest to the stick (see the top).
class Hand {
public:
    Reading Update(Mode decided, const Sample& s) { return sense_.Update(decided, s); }

private:
    Sense sense_;
};

}  // namespace tsv::thumbsense
