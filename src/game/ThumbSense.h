#pragma once

// Thumb sense (2026-12-12, build/housekeeping/captures/THUMBREST-ALTERNATIVES.md): one place that
// says whether a hand's thumb is "down" (resting) or "off", for every gesture that asks: the
// horse call, the one-hand seal, Raiken, Ibuki, the challenge start and the map at the quiver.
//
// A controller with a thumb rest (Quest 2/3/Pro, Rift CV1, Vive Focus 3) keeps it exactly as
// before: down is the thumb rest touched, off is it not touched. A controller without one (PSVR2
// Sense, Valve Index, Pico 4, Quest 1 / Rift S and the rest) reads the stick instead (the owner,
// 2026-12-12: the stick only, never the face buttons): down is the stick touched, not clicked and
// inside its dead zone, for kSettleMs; off is the stick not touched for kSettleMs. A controller
// with neither sensor is not known (-1), as the gestures always took "no sensor".
//
// Which of the two each hand is: decided once per controller from the sources the runtime bound
// (xrEnumerateBoundSourcesForAction: no thumb-rest source is no thumb rest), or by the player in
// thumb_rest.txt (`yes` or `no`; anything else, or no file, is Auto). Auto has one more check:
// a runtime that binds the thumb rest to a source that never changes (a translated binding)
// reads 0 forever. A hand whose thumb rest never read 1 in kDeadRestMs while its stick's touch
// changed kDeadRestChanges times or more moves to the stick.
//
// Pure: no XR or Windows code (tests/thumb_sense_selftest.cpp). HeadTracking.cpp feeds it.

#include <cctype>
#include <cstdint>
#include <string>

namespace tsv::thumbsense {

inline constexpr float kDeadZone = 0.25f;          // the stick pushed this far is walking
inline constexpr uint64_t kSettleMs = 80;          // a thumb sliding across is not a rest
inline constexpr uint64_t kDeadRestMs = 180000;    // Auto's check: 3 minutes
inline constexpr int kDeadRestChanges = 20;        // ... with this many stick-touch changes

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

// thumb_rest.txt: the player's word on it.
enum class Pick : uint8_t { Auto, Yes, No };

inline const char* PickName(Pick p) {
    switch (p) {
        case Pick::Auto: return "Auto";
        case Pick::Yes: return "Yes (the controllers have a thumb rest)";
        case Pick::No: return "No (the controllers have no thumb rest)";
    }
    return "?";
}

// The file's first word: `yes` or `no`; anything else, or no file, is Auto.
inline Pick ParsePick(bool exists, const std::string& text) {
    if (!exists) return Pick::Auto;
    std::string word;
    for (const char c : text) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!word.empty()) break;
            continue;
        }
        word += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (word == "yes") return Pick::Yes;
    if (word == "no") return Pick::No;
    return Pick::Auto;
}

// The mode for one hand, once per controller. `restBound` and `stickBound`: how many sources the
// runtime bound to that hand's thumb-rest touch and stick touch; -1 not known yet (no controller,
// or the runtime would not say). Not known keeps the thumb rest, as before this existed.
inline Mode Decide(Pick pick, int restBound, int stickBound) {
    if (pick == Pick::Yes) return Mode::Rest;
    const Mode noRest = stickBound == 0 ? Mode::None : Mode::Stick;
    if (pick == Pick::No) return noRest;
    return restBound == 0 ? noRest : Mode::Rest;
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
        // A thumb rest that does not answer now (-1) is no thumb rest: the stick.
        if (mode == Mode::Rest && s.rest < 0) mode = Mode::Stick;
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

// Auto's check against a thumb rest bound to a dead source (see the top).
class DeadRest {
public:
    // Each sample of a hand read from its thumb rest. True once: the rest is dead from now.
    bool Update(uint64_t now, int rest, int stickTouch) {
        if (dead_ || alive_) return false;
        if (rest == 1) {
            alive_ = true;
            return false;
        }
        if (rest < 0) return false;
        if (!started_) {
            started_ = true;
            start_ = now;
        }
        if (stickTouch >= 0) {
            if (last_ >= 0 && stickTouch != last_) ++changes_;
            last_ = stickTouch;
        }
        if (now >= start_ && now - start_ >= kDeadRestMs && changes_ >= kDeadRestChanges) {
            dead_ = true;
            return true;
        }
        return false;
    }
    bool dead() const { return dead_; }
    bool alive() const { return alive_; }
    int changes() const { return changes_; }
    // A new controller: look again.
    void Reset() { *this = DeadRest(); }

private:
    bool started_ = false;
    bool alive_ = false;
    bool dead_ = false;
    uint64_t start_ = 0;
    int last_ = -1;
    int changes_ = 0;
};

// A hand: the decided mode, Auto's check and the reading together.
class Hand {
public:
    // `decided`: Decide's answer for this controller. `demoted` (optional): true on the sample
    // Auto's check moved this hand to the stick.
    Reading Update(Pick pick, Mode decided, const Sample& s, bool* demoted = nullptr) {
        Mode mode = decided;
        bool now = false;
        if (pick == Pick::Auto && decided == Mode::Rest) {
            now = dead_.Update(s.now, s.rest, s.stickTouch);
            if (dead_.dead() && s.stickTouch >= 0) mode = Mode::Stick;
        }
        if (demoted) *demoted = now;
        return sense_.Update(mode, s);
    }
    const DeadRest& deadRest() const { return dead_; }
    void NewController() { dead_.Reset(); }

private:
    DeadRest dead_;
    Sense sense_;
};

}  // namespace tsv::thumbsense
