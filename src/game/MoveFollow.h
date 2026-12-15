#pragma once

// The view follows Jin's turn in the game's kill moves (2026-12-15). Pure logic, tested in
// tests/move_follow_selftest.cpp.
//
// The owner, 2026-12-15: "Can we improve assassination finishers so our camera correctly follows
// the animation? Right now it doesn't."
//
// What the logs showed (tsushimavr.7.log, 07:52:49 to 07:53:14, three tanto backstabs): the view's
// POSITION already follows his body (the anchor bubble is on his drawn neck base the whole move,
// "view: in the game's backstab the view was up to 4.3 cm from Jin's head"), and room scale waits
// while the game has him ("26 waited"). Its HEADING never did: the view's heading changes only by
// the player's own turns (CameraMath.h ViewHeading), so when the animation turned him the view
// stayed facing the old way. 'turn:' view-root went -7 -> -153 -> -179 deg in one backstab and
// 54 -> 89 -> -165 in the next: he turned round to the victim and the player looked away from the
// kill. The bubble puts the eye eye_forward cm in front of his neck along HIS heading, so with him
// turned 180 deg the eye looked back through his own shoulders ("inside Jin"); after the move the
// body turned back to the view (body=165 deg from root), a second jolt.
//
// So, in the game's kill moves (a finisher, an execution, an assassination, a backstab, the end of
// suffering, the tanto's impale, Kage-Kubi's cut), the view's heading follows his:
//   - his heading at the start is the reference; each image the part of his turn the view has
//     not taken yet is measured;
//   - under `turnDeg` (45 by default) nothing is done: the player turns their own head for that,
//     and no head-locked rotation is ever added;
//   - at `turnDeg` or more the view snaps by the whole remainder at once, as a snap turn does
//     (with snap_fade's quick fade to black, Comfort.h SnapFade), never a smooth turn. It waits
//     for his turn to settle (under kSettledDegPerS), unless the remainder is twice `turnDeg`,
//     and at least kGapMs passes between two snaps;
//   - the move's end is followed for kTailMs more (his last settle), then the view is handed back
//     as it is: no snap back, the body then turns to the view as it always does.
// Position is the bubble's already; the headset rate is never touched.
//
// head_view.txt words (the follow is ON with no word):
//   move_follow on|off       the follow
//   move_follow_turn <deg>   the turn that is followed (20 to 180; default 45)
//   move_follow_fade on|off  the quick fade at each snap (default on)

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/GameMove.h"

namespace tsv::movefollow {

inline constexpr float kDefaultTurnDeg = 45.0f;
inline constexpr float kMinTurnDeg = 20.0f;
inline constexpr float kMaxTurnDeg = 180.0f;
inline constexpr uint64_t kGapMs = 350;          // between two snaps
inline constexpr uint64_t kTailMs = 400;         // followed after the move lets go
inline constexpr float kSettledDegPerS = 90.0f;  // his turn counts as settled under this
inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kDeg = 57.2957795f;

struct Settings {
    bool on = true;
    float turnDeg = kDefaultTurnDeg;
    bool fade = true;
    bool operator==(const Settings& o) const {
        return on == o.on && turnDeg == o.turnDeg && fade == o.fade;
    }
    bool operator!=(const Settings& o) const { return !(*this == o); }
};

// Whether a head_view.txt word is one of these (with its value): ParseHeadView skips them.
inline bool IsWord(const std::string& w) {
    return w == "move_follow" || w == "move_follow_turn" || w == "move_follow_fade";
}

// head_view.txt's words for the follow. `bad` counts values not understood (the default kept).
inline Settings Parse(const std::string& text, int* bad = nullptr) {
    Settings s;
    int wrong = 0;
    std::vector<std::string> words;
    std::string word;
    bool comment = false;
    const auto flush = [&] {
        if (!word.empty()) words.push_back(word);
        word.clear();
    };
    for (char ch : text.substr(0, 4096)) {
        if (ch == '\n' || ch == '\r') {
            comment = false;
            flush();
        } else if (comment) {
        } else if (ch == '#') {
            comment = true;
            flush();
        } else if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '.' ||
                   ch == '-') {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        } else {
            flush();
        }
    }
    flush();
    const auto onOff = [&](size_t i, bool* out) {
        if (i < words.size() && (words[i] == "on" || words[i] == "off")) {
            *out = words[i] == "on";
        } else {
            ++wrong;
        }
    };
    for (size_t i = 0; i < words.size(); ++i) {
        const std::string& w = words[i];
        if (w == "move_follow") {
            onOff(++i, &s.on);
        } else if (w == "move_follow_fade") {
            onOff(++i, &s.fade);
        } else if (w == "move_follow_turn") {
            ++i;
            char* end = nullptr;
            const float v = i < words.size() ? std::strtof(words[i].c_str(), &end) : NAN;
            if (end && *end == '\0' && v >= kMinTurnDeg && v <= kMaxTurnDeg) {
                s.turnDeg = v;
            } else {
                ++wrong;
            }
        }
    }
    if (bad) *bad = wrong;
    return s;
}

// The game's moves the view follows: the kills, where the game turns him to his victim. Not the
// counters, the dodges, the standoff or Mushin (the mod's own strike).
inline bool Follows(gamemove::Kind kind) {
    switch (kind) {
        case gamemove::Kind::Finisher:
        case gamemove::Kind::Execution:
        case gamemove::Kind::EndSuffering:
        case gamemove::Kind::Assassination:
        case gamemove::Kind::KageKubi:
        case gamemove::Kind::TantoImpale:
        case gamemove::Kind::Backstab:
            return true;
        default:
            return false;
    }
}

inline float Wrap(float radians) {
    if (!std::isfinite(radians)) return 0.0f;
    float r = std::fmod(radians + kPi, 2.0f * kPi);
    if (r < 0.0f) r += 2.0f * kPi;
    return r - kPi;
}

// What one image asks of the view.
struct Step {
    float snap = 0.0f;     // radians to add to the view's heading now (0: none)
    bool started = false;  // a follow began this image
    bool ended = false;    // and ended (the hand-back): stats() has its numbers
};

// One follow, for its END line.
struct Stats {
    uint64_t ms = 0;            // from the start to the hand-back
    float turnedDeg = 0.0f;     // his turn at the end, from the start (signed)
    float turnedNowDeg = 0.0f;  // his turn in the last image, from the start (signed)
    float mostTurnDeg = 0.0f;   // the most he was turned from the start
    int snaps = 0;
    float snappedDeg = 0.0f;    // the view's turn in all (signed)
    float mostLeftDeg = 0.0f;   // the most of his turn the view had not taken (before a snap)
    float leftDeg = 0.0f;       // and at the hand-back
    float mostEyeCm = 0.0f;     // the most the eye was from his head joint (NoteEye)
    int images = 0;
};

class Follower {
public:
    // Each image. `moving`: one of the kill moves has his body now (Follows). `jinHeading`: his
    // drawn heading (radians, the view's convention; NaN: not read this image). `dt` seconds since
    // the last image, `now` ms.
    Step Update(bool moving, float jinHeading, float dt, uint64_t now, const Settings& s) {
        Step step;
        if (!s.on) {
            if (active_) End(now, &step);
            return step;
        }
        if (!active_) {
            if (!moving || !std::isfinite(jinHeading)) return step;
            active_ = true;
            step.started = true;
            start_ = last_ = jinHeading;
            applied_ = 0.0f;
            startMs_ = now;
            lastSnapMs_ = 0;
            tailFrom_ = 0;
            stats_ = Stats();
        }
        if (moving) {
            tailFrom_ = 0;
        } else if (tailFrom_ == 0) {
            tailFrom_ = now ? now : 1;
        }
        ++stats_.images;
        if (std::isfinite(jinHeading)) {
            const float rate = dt > 0.0f ? std::fabs(Wrap(jinHeading - last_)) / dt : INFINITY;
            last_ = jinHeading;
            const float turned = Wrap(jinHeading - start_);
            const float left = Wrap(turned - applied_);
            stats_.turnedNowDeg = turned * kDeg;
            stats_.mostTurnDeg = std::fmax(stats_.mostTurnDeg, std::fabs(turned) * kDeg);
            stats_.mostLeftDeg = std::fmax(stats_.mostLeftDeg, std::fabs(left) * kDeg);
            const float threshold = std::fmax(kMinTurnDeg, std::fmin(kMaxTurnDeg, s.turnDeg)) / kDeg;
            const bool settled = rate * kDeg <= kSettledDegPerS;
            const bool gap = lastSnapMs_ == 0 || now - lastSnapMs_ >= kGapMs;
            if (std::fabs(left) >= threshold - 1.0e-5f && gap &&
                (settled || std::fabs(left) >= 2.0f * threshold)) {
                step.snap = left;
                applied_ = Wrap(applied_ + left);
                lastSnapMs_ = now ? now : 1;
                ++stats_.snaps;
                stats_.snappedDeg += left * kDeg;
            }
        }
        if (tailFrom_ != 0 && now - tailFrom_ >= kTailMs) End(now, &step);
        return step;
    }

    // The view's heading was set to face him (a recentre, a teleport, a return from a menu): it
    // is followed from here.
    void Rebase(float jinHeading) {
        if (!active_ || !std::isfinite(jinHeading)) return;
        start_ = last_ = jinHeading;
        applied_ = 0.0f;
    }

    // The eye's distance from his head joint this image (cm), for the END line.
    void NoteEye(float cm) {
        if (active_ && std::isfinite(cm)) stats_.mostEyeCm = std::fmax(stats_.mostEyeCm, cm);
    }

    bool active() const { return active_; }
    const Stats& stats() const { return stats_; }

private:
    void End(uint64_t now, Step* step) {
        active_ = false;
        step->ended = true;
        stats_.ms = now >= startMs_ ? now - startMs_ : 0;
        const float turned = Wrap(last_ - start_);
        stats_.turnedDeg = turned * kDeg;
        stats_.leftDeg = Wrap(turned - applied_) * kDeg;
    }

    bool active_ = false;
    float start_ = 0.0f;    // his heading at the start (or the last rebase)
    float last_ = 0.0f;     // his heading in the last image
    float applied_ = 0.0f;  // the view's snaps since then
    uint64_t startMs_ = 0;
    uint64_t lastSnapMs_ = 0;
    uint64_t tailFrom_ = 0;  // the move let go at (0: it holds)
    Stats stats_;
};

}  // namespace tsv::movefollow
