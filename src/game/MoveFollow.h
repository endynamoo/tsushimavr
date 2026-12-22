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
//   - the follow lasts kTailMs past the move's end, then the view is handed back as it is: no
//     snap back, the body then turns to the view as it always does (2026-12-16: the tail holds
//     his heading at the let-go, and a gaze backwards from him is aligned at the hand-back).
// Position is the bubble's already; the headset rate is never touched.
//
// Headset test 2026-12-15 13:21-13:24 (owner: backs "look better", fronts "look no different"):
// at the four STARTs the room's heading was 62-175 deg from his, but the player's GAZE was not:
// 'turn:' view-root right after was -6, 7, 5 and -21 deg (the body follows the gaze up to the
// move, and the player stands turned in the room). He then turned only 2 to 44 deg, so nothing
// snapped, and rightly: the heading was never the fronts' problem. What was: the eye stays on
// his neck base (the bubble: 30 cm over it, 14 in front) while the animation bends and lunges
// his head ("the eye up to 36.4 cm from his head joint"; 13:24:28 "the eye came within -11 cm"
// of the victim). So, added:
//   - START: if the player's GAZE (not the room's heading) is `turnDeg` or more from his heading,
//     one snap aligns it at once ("aligned at start by X deg");
//   - HeadLead: in the move the eye also takes his head's own motion from his neck base since
//     the start (in his level frame: a bend forward or down, a lunge of the head), eased in over
//     kLeadInS and back out over kLeadOutS, at most kLeadMostCm (head_view.txt move_follow_head).
//
// 2026-12-16 (owner, headset, ~10:45): "Assassinations typically point me backwards, back or
// front." The logs (tsushimavr.2.log 09:43:07, tsushimavr.9.log 14:46:03, both a genjutsu swap
// then the game's stealth kill from behind):
//   - the follow's own sums were right ("he turned 99.0 deg ... the view snapped 110.1"), and the
//     drawn root ('turn:' gaze less view-root) agreed with his heading the whole move. What it
//     never looked at is where the PLAYER looks: it is the room's heading plus the headset's own
//     turn in the room, and that turn is often large (09:43:07: the gaze 17 deg with the room's
//     heading 107.8: the player stood 91 deg turned in the room);
//   - genjutsu's swap set the ROOM's heading to his new facing ("the view turned 69.2 deg to face
//     107.8"), so the gaze was 91 deg off him; in the next 0.4 s the body turned to that gaze (his
//     heading 108 -> 24 at the backstab's START) and the game's kill then swung him back (+110,
//     two snaps). Now the swap turns the view so the GAZE faces him (RoomForGaze), and so does
//     a view reset by a jump (the eye moved 3 m in one image, a Kage-Kubi blink): the room took
//     his heading and the gaze was off by the headset's turn in the room;
//   - the hand-back checked nothing: 14:46:07 'turn:' view-root -151 deg at the move's end (no
//     snap; "at the end 4.6" by the follow's sums), and a second later the body spun round to
//     the gaze (body=-177 from root): the player faced away from the body. Now, in the move, a
//     gaze `backDeg` (90) or more from his heading is aligned at once (a snap, rebasing the
//     follow: no turn is counted twice), and the hand-back aligns it the same way;
//   - in the tail (the move let go, kTailMs) his heading is the mod's body turning to the view:
//     following it chased the view with the body. The tail now holds his heading at the let-go.
// The HEADINGS line (Headings) has each move's start, snaps and end in one line.
//
// 2026-12-22 (the README's known issue "some kill animations turn the samurai a long way, so the
// view can feel off as it comes back"): with the still view (Settings::Still, the default since bout
// 375) none of the snaps is left. The end's turned the view 102 to 173 deg in 11 of the 85 kills of
// bouts 375 to 409. The start's was wrong too: the still eye stands behind the two along the gaze
// from BEFORE it, so the view then looked away from them (bout 405 18:15:27: 165 deg). Now the
// view's heading is only ever the player's, and the BODY is turned to it in the hand-back's blink
// (KillReturn.h). `move_follow_mid on` or `move_back_cm 0` (no still eye) follow him as before.
//
// head_view.txt words (the follow is ON with no word):
//   move_follow on|off       the follow
//   move_follow_turn <deg>   the turn that is followed (20 to 180; default 45). This one and
//                            move_follow_back only count without the still view
//   move_follow_fade on|off  the quick fade at each snap (default on)
//   move_follow_mid on|off   the view snaps after him, in the middle of a move too (default off:
//                            the still view, which never turns)
//   move_follow_head on|off  the eye takes his head's motion from his neck base (default on; not
//                            with the still view, which stands)
//   move_follow_back <deg>   the gaze this far from his heading is aligned in the move and at its
//                            end (45 to 180; default 90)

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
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
inline constexpr float kDefaultBackDeg = 90.0f;
inline constexpr float kMinBackDeg = 45.0f;
inline constexpr float kMaxBackDeg = 180.0f;
inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kDeg = 57.2957795f;

struct Settings {
    bool on = true;
    float turnDeg = kDefaultTurnDeg;
    bool fade = true;
    bool head = true;
    float backDeg = kDefaultBackDeg;
    // The move's view (MoveView below): back from his neck base along his heading, up, and the
    // room pitched down, in the kill moves only.
    // 2026-12-17 (the owner: "Place the camera a bit more out and a bit more down when
    // finishers/assassinations happen"): 65 and 8, were 40 and 20.
    float viewBackCm = 65.0f;
    float viewUpCm = 8.0f;
    float viewTiltDeg = 12.0f;
    // `move_follow_mid on`: snaps in the middle of a move too. Not with the view backed up over him
    // (bout 374, the owner: "Animation needs to blink only twice, four blinks is too many"): it goes
    // out, stays where it looks while he turns, and comes back: two blinks.
    bool mid = false;
    bool Still() const { return !mid && viewBackCm > 0.0f; }
    bool operator==(const Settings& o) const {
        return on == o.on && turnDeg == o.turnDeg && fade == o.fade && head == o.head &&
               backDeg == o.backDeg && viewBackCm == o.viewBackCm && viewUpCm == o.viewUpCm &&
               viewTiltDeg == o.viewTiltDeg && mid == o.mid;
    }
    bool operator!=(const Settings& o) const { return !(*this == o); }
};

// Whether a head_view.txt word is one of these (with its value): ParseHeadView skips them.
inline bool IsWord(const std::string& w) {
    return w == "move_follow" || w == "move_follow_turn" || w == "move_follow_fade" ||
           w == "move_follow_mid" || w == "move_follow_head" || w == "move_follow_back" || w == "move_back_cm" ||
           w == "move_up_cm" || w == "move_tilt_deg";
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
        } else if (w == "move_follow_mid") {
            onOff(++i, &s.mid);
        } else if (w == "move_follow_head") {
            onOff(++i, &s.head);
        } else if (w == "move_follow_turn") {
            ++i;
            char* end = nullptr;
            const float v = i < words.size() ? std::strtof(words[i].c_str(), &end) : NAN;
            if (end && *end == '\0' && v >= kMinTurnDeg && v <= kMaxTurnDeg) {
                s.turnDeg = v;
            } else {
                ++wrong;
            }
        } else if (w == "move_back_cm" || w == "move_up_cm" || w == "move_tilt_deg") {
            ++i;
            char* end = nullptr;
            const float v = i < words.size() ? std::strtof(words[i].c_str(), &end) : NAN;
            const bool back = w == "move_back_cm", up = w == "move_up_cm";
            const float lo = back ? 0.0f : up ? -20.0f : 0.0f;
            const float hi = back ? 80.0f : up ? 50.0f : 30.0f;
            if (end && *end == '\0' && v >= lo && v <= hi) {
                (back ? s.viewBackCm : up ? s.viewUpCm : s.viewTiltDeg) = v;
            } else {
                ++wrong;
            }
        } else if (w == "move_follow_back") {
            ++i;
            char* end = nullptr;
            const float v = i < words.size() ? std::strtof(words[i].c_str(), &end) : NAN;
            if (end && *end == '\0' && v >= kMinBackDeg && v <= kMaxBackDeg) {
                s.backDeg = v;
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

// The turn of the view's heading that puts the player's GAZE on `target` (radians, the shortest
// way, -pi..pi; 0 if either is not known). The gaze is the room's heading plus the headset's own
// turn in the room, so turning the room's heading by this turns the gaze by as much.
inline float GazeTurn(float target, float gaze) {
    if (!std::isfinite(target) || !std::isfinite(gaze)) return 0.0f;
    return Wrap(target - gaze);
}

// The room's heading that puts the gaze on `target`, the gaze being `gaze` with the room's heading
// at `room` (the headset's turn in the room, gaze - room, is kept). Not the room's heading set to
// `target`: that leaves the gaze off by the headset's turn (genjutsu's swap, 2026-12-16 09:43:07:
// the gaze 91 deg off him). NaN gaze: `target` itself (nothing better is known).
inline float RoomForGaze(float target, float gaze, float room) {
    if (!std::isfinite(target)) return room;
    if (!std::isfinite(gaze) || !std::isfinite(room)) return Wrap(target);
    return Wrap(target - Wrap(gaze - room));
}

// What one image asks of the view.
struct Step {
    float snap = 0.0f;     // radians to add to the view's heading now (0: none)
    bool started = false;  // a follow began this image
    bool ended = false;    // and ended (the hand-back): stats() has its numbers
};

// One snap of a follow, for the HEADINGS line.
struct SnapNote {
    uint32_t ms = 0;  // from the start
    float deg = 0.0f;
    char why = 'T';   // S the start's alignment, T his turn, B the gaze backwards, E the end's
};
inline constexpr int kMostNotes = 8;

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
    float startApartDeg = 0.0f; // his heading less the player's gaze at the start (signed)
    float alignedDeg = 0.0f;    // the snap that aligned them at the start (0: none)
    float mostLeadCm = 0.0f;    // the most the head lead moved the eye (NoteLead)
    int images = 0;
    // The HEADINGS line (degrees; NaN: not known).
    float startHisDeg = NAN;    // his heading at the start
    float startGazeDeg = NAN;   // the player's gaze at the start (before any snap)
    float endHisDeg = NAN;      // his heading at the end (held from the let-go)
    float endGazeDeg = NAN;     // the gaze at the end, after the end's snap
    float endApartDeg = NAN;    // his heading less the gaze at the end, before the end's snap
    float endAlignedDeg = 0.0f; // the end's snap (0: none)
    int backSnaps = 0;          // snaps in the move for a gaze `backDeg` or more from him
    char lastWhy = 0;           // the last snap's kind (SnapNote::why; 0: none)
    int notes = 0;              // snaps noted (at most kMostNotes; `snaps` counts them all)
    SnapNote note[kMostNotes];
};

// The HEADINGS line's text: "start his 24 gaze 17 (apart 7); snaps T+61@224 ...; end his 123
// gaze 127 (apart -4 before, aligned 0)". Degrees, ms from the start.
inline void Headings(const Stats& st, char* out, size_t size) {
    if (!out || size == 0) return;
    int n = std::snprintf(out, size, "start his %.0f gaze %.0f (apart %.0f); snaps", st.startHisDeg,
                          st.startGazeDeg, st.startApartDeg);
    const auto room = [&]() -> size_t { return n > 0 && static_cast<size_t>(n) < size ? size - n : 0; };
    if (st.notes == 0 && room()) n += std::snprintf(out + n, room(), " none");
    for (int i = 0; i < st.notes && i < kMostNotes && room(); ++i) {
        n += std::snprintf(out + n, room(), " %c%+.0f@%u", st.note[i].why, st.note[i].deg,
                           static_cast<unsigned>(st.note[i].ms));
    }
    if (st.snaps > st.notes && room()) {
        n += std::snprintf(out + n, room(), " (+%d more)", st.snaps - st.notes);
    }
    if (room()) {
        std::snprintf(out + n, room(), "; end his %.0f gaze %.0f (apart %.0f before, aligned %.0f)",
                      st.endHisDeg, st.endGazeDeg, st.endApartDeg, st.endAlignedDeg);
    }
}

class Follower {
public:
    // Each image. `moving`: one of the kill moves has his body now (Follows). `jinHeading`: his
    // drawn heading (radians, the view's convention; NaN: not read this image). `dt` seconds since
    // the last image, `now` ms. `gaze`: the player's view heading now, before this image's snap
    // (NaN: not known). At the start a gaze `turnDeg` or more from his heading is aligned by one
    // snap; in the move and at the hand-back one `backDeg` or more from it (never backwards). None
    // of it with the still view (Settings::Still): it only measures there.
    Step Update(bool moving, float jinHeading, float dt, uint64_t now, const Settings& s,
                float gaze = NAN) {
        Step step;
        if (!s.on) {
            if (active_) End(now, &step, NAN, s);
            return step;
        }
        const float threshold = std::fmax(kMinTurnDeg, std::fmin(kMaxTurnDeg, s.turnDeg)) / kDeg;
        const float back = std::fmax(kMinBackDeg, std::fmin(kMaxBackDeg, s.backDeg)) / kDeg;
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
            stats_.startHisDeg = jinHeading * kDeg;
            if (std::isfinite(gaze)) {
                const float apart = Wrap(jinHeading - gaze);
                stats_.startApartDeg = apart * kDeg;
                stats_.startGazeDeg = gaze * kDeg;
                if (!s.Still() && std::fabs(apart) >= threshold - 1.0e-5f) {
                    step.snap = apart;  // the reference stays his heading: the turn since is followed
                    lastSnapMs_ = now ? now : 1;
                    stats_.alignedDeg = apart * kDeg;
                    Note(now, apart, 'S');
                }
            }
        }
        if (moving) {
            tailFrom_ = 0;
        } else if (tailFrom_ == 0) {
            tailFrom_ = now ? now : 1;
        }
        ++stats_.images;
        // In the tail his heading is the mod's body turning to the view (the game let go): it is
        // not followed, his heading at the let-go is held (2026-12-16).
        if (moving && std::isfinite(jinHeading)) {
            const float rate = dt > 0.0f ? std::fabs(Wrap(jinHeading - last_)) / dt : INFINITY;
            last_ = jinHeading;
            const float turned = Wrap(jinHeading - start_);
            const float left = Wrap(turned - applied_);
            stats_.turnedNowDeg = turned * kDeg;
            stats_.mostTurnDeg = std::fmax(stats_.mostTurnDeg, std::fabs(turned) * kDeg);
            stats_.mostLeftDeg = std::fmax(stats_.mostLeftDeg, std::fabs(left) * kDeg);
            const bool settled = rate * kDeg <= kSettledDegPerS;
            const bool gap = !s.Still() && (lastSnapMs_ == 0 || now - lastSnapMs_ >= kGapMs);
            // The gaze, as this image's snap leaves it, against his heading.
            const float away = std::isfinite(gaze) ? Wrap(jinHeading - (gaze + step.snap)) : 0.0f;
            if (gap && std::fabs(away) >= back - 1.0e-5f) {
                // The player looks backwards from him, whatever the sums say: aligned at once,
                // and his turn is measured from here (a rebase: nothing is counted twice).
                step.snap += away;
                start_ = jinHeading;
                applied_ = 0.0f;
                lastSnapMs_ = now ? now : 1;
                ++stats_.backSnaps;
                Note(now, away, 'B');
            } else if (std::fabs(left) >= threshold - 1.0e-5f && gap &&
                       (settled || std::fabs(left) >= 2.0f * threshold)) {
                step.snap += left;
                applied_ = Wrap(applied_ + left);
                lastSnapMs_ = now ? now : 1;
                Note(now, left, 'T');
            }
        }
        // Still: handed back with the move's end, in the same blink as the view's way back.
        if (tailFrom_ != 0 && now - tailFrom_ >= (s.Still() ? 0 : kTailMs)) End(now, &step, gaze, s);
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
    void NoteLead(float cm) {
        if (active_ && std::isfinite(cm)) stats_.mostLeadCm = std::fmax(stats_.mostLeadCm, cm);
    }

    bool active() const { return active_; }
    const Stats& stats() const { return stats_; }

private:
    // The hand-back. Without the still view: `gaze` this image's (before its snap; NaN: no alignment): `backDeg` or more
    // from his heading at the let-go is aligned by one more snap, so the body does not turn round
    // to a gaze behind him after the move (2026-12-16 14:46:07: view-root -151, then body -177).
    void End(uint64_t now, Step* step, float gaze, const Settings& s) {
        active_ = false;
        step->ended = true;
        stats_.ms = now >= startMs_ ? now - startMs_ : 0;
        const float turned = Wrap(last_ - start_);
        stats_.turnedDeg = turned * kDeg;
        stats_.leftDeg = Wrap(turned - applied_) * kDeg;
        stats_.endHisDeg = last_ * kDeg;
        if (s.on && std::isfinite(gaze)) {
            const float before = Wrap(gaze + step->snap);
            const float away = Wrap(last_ - before);
            stats_.endApartDeg = away * kDeg;
            const float back = std::fmax(kMinBackDeg, std::fmin(kMaxBackDeg, s.backDeg)) / kDeg;
            float after = before;
            // Still: the view is the player's, the body comes to it (KillReturn.h BodyReturn).
            if (!s.Still() && std::fabs(away) >= back - 1.0e-5f) {
                step->snap += away;
                after = Wrap(before + away);
                stats_.endAlignedDeg = away * kDeg;
                Note(now, away, 'E');
            }
            stats_.endGazeDeg = after * kDeg;
        }
    }

    void Note(uint64_t now, float radians, char why) {
        ++stats_.snaps;
        stats_.snappedDeg += radians * kDeg;
        stats_.lastWhy = why;
        if (stats_.notes < kMostNotes) {
            SnapNote& n = stats_.note[stats_.notes++];
            n.ms = static_cast<uint32_t>(now >= startMs_ ? now - startMs_ : 0);
            n.deg = radians * kDeg;
            n.why = why;
        }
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

// --- The move's view ---------------------------------------------------------------------------
//
// Owner 2026-12-16 ~12:20 (headset, after the gaze fix): "The assassination camera still needs
// work - perhaps back it up a bit so the tilt is slightly down, so you see the action." In the
// kill moves the eye goes `viewBackCm` back from where the bubble puts it, along HIS heading, and
// `viewUpCm` up, and the room is pitched `viewTiltDeg` down about the axis across his heading:
// looking straight ahead then sees the victim and the blade. The headset's own pitch is never
// touched (a turn of the room, the head tracked in it as always). It eases in and out within the
// snap's quick fade (Comfort.h: black from 40 to 120 ms), so it never pops, and at the end it is
// exactly gone (weight 0: nothing applied).
// head_view.txt: move_back_cm <0..80> (40), move_up_cm <-20..50> (20), move_tilt_deg <0..30> (12);
// all three 0 is the old view.

inline constexpr float kViewDelayS = 0.04f;  // the fade is black from here
inline constexpr float kViewRampS = 0.08f;   // and still black at the ramp's end (120 ms)

class MoveViewEase {
public:
    // Each image: `want` while the kill move holds. Returns the weight 0..1; `changed` is set in
    // the image the wish changes (for the fade).
    float Update(bool want, float dt, bool* changed = nullptr) {
        if (changed) *changed = false;
        if (!(dt >= 0.0f) || dt > 0.5f) dt = 0.0f;
        if (want != want_) {
            want_ = want;
            from_ = weight_;
            t_ = 0.0f;
            if (changed) *changed = true;
        } else {
            t_ += dt;
        }
        const float to = want_ ? 1.0f : 0.0f;
        float k = (t_ - kViewDelayS) / kViewRampS;
        k = k <= 0.0f ? 0.0f : k >= 1.0f ? 1.0f : k * k * (3.0f - 2.0f * k);
        weight_ = k >= 1.0f ? to : from_ + (to - from_) * k;
        return weight_;
    }
    float weight() const { return weight_; }
    void Reset() { want_ = false; weight_ = from_ = t_ = 0.0f; }

private:
    bool want_ = false;
    float weight_ = 0.0f;
    float from_ = 0.0f;
    float t_ = 0.0f;
};

// Whether his head (hair, mask, helmet, the creator's pieces) is drawn in the view: while the
// move's view is moved at all (owner ~13:00: "show the HEAD when the camera is controlled, and
// hide it when done"). The weight leaves 0 only in the fade's black (kViewDelayS) and is back to
// exactly 0 inside it, so the head never pops in sight.
inline bool MoveViewShowsHead(float weight) { return weight > 0.0f; }

// The still view of a kill move (Settings::Still; bout 375, the owner: "Tanto did a weird animation
// and enemy wasnt in it", his kill turned him 82 degrees out of a view that stood behind where he had
// looked): the eye stands `back` cm behind the MIDDLE of the two, along the player's own gaze as the
// move began, at the height it had then (and `up`), and stays there while they turn. Both are in front
// of it whatever the move does. A pair that moves off further than kLeash takes it along.
inline constexpr float kPairBackCm = 35.0f;  // from the middle of the two, over the view's own `back`
inline constexpr float kLeash = 80.0f;       // cm
class StillEye {
public:
    // The move begins: the two on the ground (`his` null: not known), the gaze, the eye's height.
    void Begin(const float jin[2], const float* his, float gaze, float eyeZ, const Settings& s) {
        Middle(jin, his, gaze, at_);
        gaze_ = gaze;
        back_ = s.viewBackCm + kPairBackCm;
        z_ = eyeZ + s.viewUpCm;
        known_ = std::isfinite(at_[0] + at_[1] + gaze_ + z_);
    }
    // Each image: where the eye stands. False: no move was begun.
    bool At(const float jin[2], const float* his, float out[3]) {
        if (!known_) return false;
        float now[2];
        Middle(jin, his, gaze_, now);
        const float d[2] = {now[0] - at_[0], now[1] - at_[1]};
        const float off = std::sqrt(d[0] * d[0] + d[1] * d[1]);
        if (std::isfinite(off) && off > kLeash) {
            for (int k = 0; k < 2; ++k) at_[k] += d[k] * (1.0f - kLeash / off);
        }
        out[0] = at_[0] - std::cos(gaze_) * back_;
        out[1] = at_[1] - std::sin(gaze_) * back_;
        out[2] = z_;
        return true;
    }
    float gaze() const { return gaze_; }
    bool known() const { return known_; }
    void End() { known_ = false; }

private:
    static void Middle(const float jin[2], const float* his, float gaze, float out[2]) {
        float apart = his ? std::sqrt((his[0] - jin[0]) * (his[0] - jin[0]) + (his[1] - jin[1]) * (his[1] - jin[1])) : NAN;
        const bool use = std::isfinite(apart) && apart < 400.0f;
        out[0] = use ? 0.5f * (jin[0] + his[0]) : jin[0] + 50.0f * std::cos(gaze);
        out[1] = use ? 0.5f * (jin[1] + his[1]) : jin[1] + 50.0f * std::sin(gaze);
    }
    float at_[2] = {}, gaze_ = NAN, back_ = 0.0f, z_ = 0.0f;
    bool known_ = false;
};

// A view (row-vector 4x4, rows forward, left, up, position; game cm, Z up) moved `back` cm back
// along `heading` (radians) and `up` cm up, and turned `tilt` radians down about the level axis
// across `heading` (the room pitched: forward goes down, the eye stays where it is).
inline void ApplyMoveView(float view[16], float heading, float back, float up, float tilt) {
    if (!std::isfinite(heading)) return;
    const float c = std::cos(heading), sn = std::sin(heading);
    view[12] -= c * back;
    view[13] -= sn * back;
    view[14] += up;
    if (tilt == 0.0f || !std::isfinite(tilt)) return;
    const float a[3] = {-sn, c, 0.0f};  // his left: a turn about it by +tilt takes forward down
    const float ct = std::cos(tilt), st = std::sin(tilt);
    for (int row = 0; row < 3; ++row) {
        float* v = view + row * 4;
        const float cross[3] = {a[1] * v[2] - a[2] * v[1], a[2] * v[0] - a[0] * v[2],
                                a[0] * v[1] - a[1] * v[0]};
        const float dot = a[0] * v[0] + a[1] * v[1] + a[2] * v[2];
        float out[3];
        for (int i = 0; i < 3; ++i) {
            out[i] = v[i] * ct + cross[i] * st + a[i] * dot * (1.0f - ct);
        }
        for (int i = 0; i < 3; ++i) v[i] = out[i];
    }
}

// --- The head lead ---------------------------------------------------------------------------

inline constexpr float kLeadInS = 0.15f;
inline constexpr float kLeadOutS = 0.35f;
inline constexpr float kLeadMostCm = 40.0f;

// His head's motion from his neck base since the move began, for the eye. `head` and `neck` are
// his head joint and neck base from his root (world axes, cm), `heading` his drawn heading. The
// offset at the start is the reference (in his level frame, so his turn does not count); `out`
// gets the change since, back in world axes, at most kLeadMostCm, by the ease. Out of the move the
// last change is held while it eases out, then all is forgotten. Returns the eased length.
class HeadLead {
public:
    float Update(bool following, const float head[3], const float neck[3], float heading,
                 float dt, float out[3]) {
        out[0] = out[1] = out[2] = 0.0f;
        if (!(dt >= 0.0f) || dt > 0.5f) dt = 0.0f;
        bool read = std::isfinite(heading);
        for (int i = 0; i < 3 && read; ++i) {
            read = std::isfinite(head[i]) && std::isfinite(neck[i]);
        }
        if (following && read) {
            float rel[3];
            const float c = std::cos(heading), sn = std::sin(heading);
            const float w[3] = {head[0] - neck[0], head[1] - neck[1], head[2] - neck[2]};
            rel[0] = w[0] * c + w[1] * sn;
            rel[1] = -w[0] * sn + w[1] * c;
            rel[2] = w[2];
            if (!have_) {
                for (int i = 0; i < 3; ++i) start_[i] = rel[i];
                have_ = true;
            }
            float d[3] = {rel[0] - start_[0], rel[1] - start_[1], rel[2] - start_[2]};
            const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (len > kLeadMostCm) {
                for (float& v : d) v *= kLeadMostCm / len;
            }
            delta_[0] = d[0] * c - d[1] * sn;
            delta_[1] = d[0] * sn + d[1] * c;
            delta_[2] = d[2];
        }
        if (following && have_) {
            t_ = std::fmin(1.0f, t_ + dt / kLeadInS);
        } else {
            t_ = std::fmax(0.0f, t_ - dt / kLeadOutS);
            if (t_ <= 0.0f) have_ = false;
        }
        if (!have_ && t_ <= 0.0f) return 0.0f;
        const float k = t_ * t_ * (3.0f - 2.0f * t_);
        for (int i = 0; i < 3; ++i) out[i] = delta_[i] * k;
        return std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
    }
    void Reset() {
        have_ = false;
        t_ = 0.0f;
    }
    bool busy() const { return have_ || t_ > 0.0f; }

private:
    bool have_ = false;
    float start_[3] = {};
    float delta_[3] = {};
    float t_ = 0.0f;
};

}  // namespace tsv::movefollow
