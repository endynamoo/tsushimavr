#pragma once

// The view against other people's bodies (2026-12-10). Pure math, tested in
// tests/body_view_selftest.cpp; BodyViewGame.cpp reads the game and moves the view.
//
// The owner, 2026-12-10, after tanto assassinations and close fights: "Our camera actually
// shouldn't go inside of their body. Our camera should get pushed out a little bit. So their
// bodies should collide with our camera on our head" and "we need that same camera hiding
// trick that we did for our head ... for enemies so that when they come into our view, they
// get culled out".
//
// Two parts:
//   (a) The PUSH, in free play: each living person near Jin (foes and allies) is a capsule from
//       his hips to his neck (the torso) and one from his neck to over his head joint (the
//       head), from his own joints in the world. When the eye is within `body_margin` cm of a
//       body's surface (or inside it), the VIEW (never Jin's game position: the game's own
//       collision is never fought) is moved out along the shortest way, eased in quickly and out
//       slowly, at most `body_push_most` cm. The goal is taken from the eye before the push, so
//       the push never feeds on itself.
//   (b) The HIDE, the head view's trick (Headwear.h): during a pair move (an assassination, a
//       finisher: the game owns Jin's body and pulls him into contact; since 2026-12-11 the
//       view is pushed there too, but gently: `body_pair_push`, see the finisher pass below), a
//       person whose body comes within `body_hide` cm of the eye is left out of the main view
//       only (his shadow keeps him). In free play the same is the fail-safe, when even the push
//       left the eye inside a body. It is the whole person: the game's draw records do not say
//       which of his joints a part hangs on. Shown again at once when it ends; a draw skip cannot
//       fade.
//
// The finisher pass (2026-12-11; the owner: "We need to fix the camera when finishers are
// playing ... the bodies collide with the head camera"). Of 15 finishers and counters in the
// 12:19 session not one person was hidden, and the two backstabs of the 13:33 session hid their
// man for only 219 and 281 ms each, then showed him again in the middle of the kill. The frames
// (bout293 at 338.6 s, the 12:25:22 finisher) show the foe's face and hair lunging into the
// eye, cut open by the near plane, with nothing hidden and nothing pushed. So:
//   - in a pair move the view is pushed too, gently: at most `body_pair_push` cm, eased in over
//     kPairEaseInS (slower than free play's, for comfort). Only the view, never Jin: the game's
//     move keeps his body;
//   - the hide's reach is 22 cm (was 15): the capsules are a man's core, and his face, hair,
//     helmet and shoulders stand past them;
//   - once hidden in a pair move he stays hidden until the move lets go (or the eye is
//     kPairHoldCm past the reach), so he never pops back in the middle of the kill;
//   - each pair move ends with a log line: the nearest the eye came, who was hidden, the push.
//
// head_view.txt words (on with the file absent; the head view's words are its own):
//   bodies both|push|hide|off   (default both) what is done
//   body_margin <cm>            (default 12; 0 to 40) the push starts this far from a body
//   body_hide <cm>              (default 22; 0 to 60) the hide's reach in a pair move
//   body_push_most <cm>         (default 25; 1 to 60) the most the view is pushed in free play
//   body_pair_push <cm>         (default 10; 0 to 40) the most it is pushed in a pair move
//                               (0: none in a pair move, as before 2026-12-11)

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace tsv::bodyview {

enum class Mode : uint8_t { Off, Push, Hide, Both };

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::Off: return "off";
        case Mode::Push: return "push";
        case Mode::Hide: return "hide";
        default: return "both";
    }
}

inline constexpr float kDefaultMarginCm = 12.0f;
inline constexpr float kDefaultHideCm = 22.0f;     // was 15 (2026-12-11, the finisher pass)
inline constexpr float kDefaultMostPushCm = 25.0f;
inline constexpr float kDefaultPairPushCm = 10.0f;  // the push in a pair move (2026-12-11)
inline constexpr float kTorsoRadiusCm = 15.0f;  // a man in armour, hips to collar
inline constexpr float kHeadRadiusCm = 11.0f;   // a head with a helmet
inline constexpr float kHeadReach = 1.0f;       // the head capsule's top: head joint + this x (head - neck)
inline constexpr float kShowMoreCm = 3.0f;      // a hidden body shows again this much further out
inline constexpr float kEaseInS = 0.05f;        // the push grows this fast
inline constexpr float kEaseOutS = 0.20f;       // and lets go this slowly
inline constexpr float kPairEaseInS = 0.12f;    // the push grows this fast in a pair move
inline constexpr float kPairHoldCm = 40.0f;     // a man hidden in a pair move shows again
                                                // only this far past the hide's reach

struct Settings {
    Mode mode = Mode::Both;
    float marginCm = kDefaultMarginCm;
    float hideCm = kDefaultHideCm;
    float mostPushCm = kDefaultMostPushCm;
    float pairPushCm = kDefaultPairPushCm;
    bool operator==(const Settings& o) const {
        return mode == o.mode && marginCm == o.marginCm && hideCm == o.hideCm &&
               mostPushCm == o.mostPushCm && pairPushCm == o.pairPushCm;
    }
    bool operator!=(const Settings& o) const { return !(*this == o); }
    bool pushes() const { return mode == Mode::Push || mode == Mode::Both; }
    bool hides() const { return mode == Mode::Hide || mode == Mode::Both; }
};

// head_view.txt's words (the same tokens as Headwear.h ParseHeadView, which skips these).
// `bad` counts values not understood (the default kept).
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
    const auto number = [&](size_t i, float lo, float hi, float* out) {
        if (i >= words.size()) {
            ++wrong;
            return;
        }
        char* end = nullptr;
        const float v = std::strtof(words[i].c_str(), &end);
        if (end && *end == '\0' && v >= lo && v <= hi) {
            *out = v;
        } else {
            ++wrong;
        }
    };
    for (size_t i = 0; i < words.size(); ++i) {
        const std::string& w = words[i];
        if (w == "bodies") {
            const std::string v = i + 1 < words.size() ? words[i + 1] : std::string();
            if (v == "both" || v == "on") {
                s.mode = Mode::Both;
            } else if (v == "push") {
                s.mode = Mode::Push;
            } else if (v == "hide") {
                s.mode = Mode::Hide;
            } else if (v == "off") {
                s.mode = Mode::Off;
            } else {
                ++wrong;
            }
            ++i;
        } else if (w == "body_margin") {
            number(++i, 0.0f, 40.0f, &s.marginCm);
        } else if (w == "body_hide") {
            number(++i, 0.0f, 60.0f, &s.hideCm);
        } else if (w == "body_push_most") {
            number(++i, 1.0f, 60.0f, &s.mostPushCm);
        } else if (w == "body_pair_push") {
            number(++i, 0.0f, 40.0f, &s.pairPushCm);
        }
    }
    if (bad) *bad = wrong;
    return s;
}

// Whether a head_view.txt word is one of these (with its value): ParseHeadView skips both.
inline bool IsWord(const std::string& w) {
    return w == "bodies" || w == "body_margin" || w == "body_hide" || w == "body_push_most" ||
           w == "body_pair_push";
}

// --- The bodies -------------------------------------------------------------------------------

enum class Piece : uint8_t { None, Hips, Chest, Head };

inline const char* PieceName(Piece p) {
    switch (p) {
        case Piece::Hips: return "his hips";
        case Piece::Chest: return "his chest";
        case Piece::Head: return "his head";
        default: return "his body";
    }
}

// A person's joints in the world (cm): his hips, neck base and head joint (the names of Jin's
// joints 3, 12 and 18; BONE-MAP.md).
struct Joints {
    float hips[3] = {};
    float neck[3] = {};
    float head[3] = {};
    bool headKnown = false;
};

inline bool Finite3(const float v[3]) {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

// The closest point of the segment a..b to p: its share along (0..1) in *t.
inline void ClosestOnSegment(const float p[3], const float a[3], const float b[3], float out[3],
                             float* t) {
    float ab[3], ap[3];
    float abab = 0.0f, apab = 0.0f;
    for (int i = 0; i < 3; ++i) {
        ab[i] = b[i] - a[i];
        ap[i] = p[i] - a[i];
        abab += ab[i] * ab[i];
        apab += ap[i] * ab[i];
    }
    float s = abab > 1.0e-6f ? apab / abab : 0.0f;
    s = s < 0.0f ? 0.0f : s > 1.0f ? 1.0f : s;
    for (int i = 0; i < 3; ++i) out[i] = a[i] + ab[i] * s;
    *t = s;
}

// The eye against one capsule: the distance to its surface (negative inside) and the way out.
// `fallbackOut` is the way out when the eye is on the capsule's axis itself.
inline float CapsuleSurface(const float eye[3], const float a[3], const float b[3], float radius,
                            const float fallbackOut[3], float outward[3], float* t) {
    float c[3];
    ClosestOnSegment(eye, a, b, c, t);
    float d[3] = {eye[0] - c[0], eye[1] - c[1], eye[2] - c[2]};
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (len > 1.0e-3f) {
        for (int i = 0; i < 3; ++i) outward[i] = d[i] / len;
    } else {
        for (int i = 0; i < 3; ++i) outward[i] = fallbackOut[i];
    }
    return len - radius;
}

struct Near {
    bool valid = false;
    float surface = 1.0e9f;  // cm from the eye to his nearest surface (negative: inside)
    float outward[3] = {};   // the shortest way out of it (unit)
    Piece piece = Piece::None;  // the nearest piece
    // The pieces within `within` cm of the eye (Measure's), for the log.
    bool hips = false, chest = false, head = false;
};

// The eye against one person. `fallbackOut`: the way out when the eye is on his axis (the view's
// back, say). `within`: which pieces are flagged as near (the hide's reach).
inline Near Measure(const float eye[3], const Joints& j, const float fallbackOut[3],
                    float within) {
    Near n;
    if (!Finite3(eye) || !Finite3(j.hips) || !Finite3(j.neck)) return n;
    float out[3], t = 0.0f;
    const float torso = CapsuleSurface(eye, j.hips, j.neck, kTorsoRadiusCm, fallbackOut, out, &t);
    n.valid = true;
    n.surface = torso;
    for (int i = 0; i < 3; ++i) n.outward[i] = out[i];
    n.piece = t < 0.45f ? Piece::Hips : Piece::Chest;
    if (torso <= within) {
        // Which of the torso: the near half of its axis, judged on the whole capsule.
        float a[3], tt = 0.0f, o2[3];
        for (int i = 0; i < 3; ++i) a[i] = (j.hips[i] + j.neck[i]) * 0.5f;
        if (CapsuleSurface(eye, j.hips, a, kTorsoRadiusCm, fallbackOut, o2, &tt) <= within) {
            n.hips = true;
        }
        if (CapsuleSurface(eye, a, j.neck, kTorsoRadiusCm, fallbackOut, o2, &tt) <= within) {
            n.chest = true;
        }
    }
    if (j.headKnown && Finite3(j.head)) {
        float top[3];
        for (int i = 0; i < 3; ++i) top[i] = j.head[i] + (j.head[i] - j.neck[i]) * kHeadReach;
        float hout[3], ht = 0.0f;
        const float head = CapsuleSurface(eye, j.neck, top, kHeadRadiusCm, fallbackOut, hout, &ht);
        if (head <= within) n.head = true;
        if (head < n.surface) {
            n.surface = head;
            for (int i = 0; i < 3; ++i) n.outward[i] = hout[i];
            n.piece = Piece::Head;
        }
    }
    return n;
}

// The push the eye needs out of every near body (the sum of each one's `margin - surface` along
// its way out), limited to `most` cm. Returns the size wanted before the limit; *capped is set
// when the limit cut it (the push cannot take the eye out: the hide's fail-safe).
inline float PushGoal(const Near* bodies, int count, float margin, float most, float goal[3],
                      bool* capped) {
    goal[0] = goal[1] = goal[2] = 0.0f;
    *capped = false;
    if (!(margin > 0.0f)) return 0.0f;
    for (int b = 0; b < count; ++b) {
        const Near& n = bodies[b];
        if (!n.valid || !(n.surface < margin)) continue;
        const float need = margin - n.surface;
        for (int i = 0; i < 3; ++i) goal[i] += n.outward[i] * need;
    }
    const float size = std::sqrt(goal[0] * goal[0] + goal[1] * goal[1] + goal[2] * goal[2]);
    if (size > most && size > 0.0f) {
        const float k = most / size;
        for (int i = 0; i < 3; ++i) goal[i] *= k;
        *capped = true;
    }
    return size;
}

// The push, eased: quickly toward a bigger push, slowly back (no snapping either way). A long
// gap (a pause, a load) takes the goal at once.
class PushEase {
public:
    // `easeIn`: how fast a bigger push comes (kEaseInS in free play, kPairEaseInS in a pair).
    const float* Update(const float goal[3], float dt, float easeIn = kEaseInS) {
        if (!known_ || dt > 0.5f) {
            for (int i = 0; i < 3; ++i) value_[i] = goal[i];
            known_ = true;
            return value_;
        }
        if (!(dt > 0.0f)) return value_;  // the same image again (the other eye)
        const float g = goal[0] * goal[0] + goal[1] * goal[1] + goal[2] * goal[2];
        const float v = value_[0] * value_[0] + value_[1] * value_[1] + value_[2] * value_[2];
        const float tau = g > v ? easeIn : kEaseOutS;
        const float k = 1.0f - std::exp(-dt / tau);
        for (int i = 0; i < 3; ++i) value_[i] += (goal[i] - value_[i]) * k;
        return value_;
    }
    void Reset() {
        known_ = false;
        value_[0] = value_[1] = value_[2] = 0.0f;
    }
    const float* value() const { return value_; }

private:
    bool known_ = false;
    float value_[3] = {};
};

enum class HideWhy : uint8_t { None, PairMove, PushShort, HideOnly };

inline const char* HideWhyName(HideWhy w) {
    switch (w) {
        case HideWhy::PairMove: return "pair move";
        case HideWhy::PushShort: return "the push could not take the eye out";
        case HideWhy::HideOnly: return "bodies hide";
        default: return "none";
    }
}

// Whether one person is left out of the main view. `raw`: the eye's distance to his surface
// before the push; `pushed`: after it (the same when no push applies). `wasHidden` gives the
// edge its `kShowMoreCm` so it does not flicker; in a pair move it holds him hidden until the
// move lets go, or the eye is kPairHoldCm past the reach (no pop in the middle of the kill).
inline HideWhy Hide(const Settings& s, bool pairMove, float raw, float pushed, bool wasHidden) {
    const float more = wasHidden ? kShowMoreCm : 0.0f;
    switch (s.mode) {
        case Mode::Off:
        case Mode::Push:
            return HideWhy::None;
        case Mode::Hide:
            if (pairMove && wasHidden && raw < s.hideCm + kPairHoldCm) return HideWhy::HideOnly;
            return raw < s.hideCm + more ? HideWhy::HideOnly : HideWhy::None;
        case Mode::Both:
            if (pairMove) {
                if (wasHidden && raw < s.hideCm + kPairHoldCm) return HideWhy::PairMove;
                return raw < s.hideCm ? HideWhy::PairMove : HideWhy::None;
            }
            // Free play: only when the push left the eye inside him (or at his skin).
            return pushed < 0.0f + more ? HideWhy::PushShort : HideWhy::None;
    }
    return HideWhy::None;
}

}  // namespace tsv::bodyview
