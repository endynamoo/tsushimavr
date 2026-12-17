#pragma once

// What the right grip takes at his waist (2026-12-17). Pure logic, tested in
// tests/belt_choice_selftest.cpp.
//
// The owner, bout 369: "Right now I can't grab my tanto on the horse." The same log has 246 "grab:
// right hand AMBIGUOUS" lines, 60 of them ending in "nothing": the hand stood among the hilt, the
// tanto, the bombs and the gourd, and took none of them. Where the nothing came from [code]:
//   - the grab core (Grab.h) hovers nothing for a hand faster than `fast` cm/s, and a press then
//     took nothing, though Hover::AtPress already knew the best thing in reach;
//   - it hovered the katana's scabbard for the RIGHT hand, which can never take it (3 presses);
//   - in the saddle the core did not run at all: the old chooser (GrabChoice.h) decided, by the
//     palm's way up or down and distances from the wrist, and gave the press to a gadget or to
//     nobody.
// The rule now, on foot and in the saddle:
//   1. nothing only when the hand is out of everyone's reach;
//   2. the nearest to the palm's centre wins (cm to the handle's surface). The sheath counts
//      kSheathExtra further (it is taken on purpose only), the katana's hilt `hilt` cm nearer (the
//      owner's draw is easy, and stays so);
//   3. things within `tie` cm of the nearest are a near tie: first a blade whose handle the fingers
//      close round (the fist along it within `round`, the palm not turned away), the crouched
//      tanto before the other blade; then the thing last chosen; then the nearest;
//   4. a FAST hand (over `fast` cm/s: a draw) never takes a bomb while a blade is within its reach
//      and `guard` cm more: the blade.
// grab_system.txt words (read live): `belt_nearest` this rule (the default) or `belt_score` the
// core's own scores and the old chooser in the saddle, `belt_tie <cm>` (0 to 15), `belt_round
// <cos>` (0 to 1), `belt_hilt <cm>` (0 to 10), `belt_fast <cm/s>` (20 to 1000), `belt_guard <cm>`
// (0 to 30).

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/Grab.h"

namespace tsv::beltchoice {

// The map scroll at the right hip (MapScroll.h): no item of the grab core's, its own id here.
inline constexpr int kScroll = 100;

inline constexpr float kSheathExtra = 5.0f;  // cm: the tanto's sheath counts this much further
inline constexpr float kOnPalm = 2.0f;       // cm: this near, the palm's way does not matter
inline constexpr int kMost = 16;

enum class Kind : uint8_t { Blade, Sheath, Bomb, Other };

struct Settings {
    bool on = true;
    float tie = 4.0f;     // cm
    float round = 0.5f;   // |fist's axis . handle|: 60 degrees off it at most
    float hilt = 3.0f;    // cm: the katana counts this much nearer than it is
    float fast = 100.0f;  // cm/s: a draw (Grab.h Weights::fastCmS)
    float guard = 10.0f;  // cm past a blade's reach a fast hand still goes for it
    bool operator==(const Settings& o) const {
        return on == o.on && tie == o.tie && round == o.round && hilt == o.hilt && fast == o.fast &&
               guard == o.guard;
    }
    bool operator!=(const Settings& o) const { return !(*this == o); }
};

struct Thing {
    int id = -1;
    Kind kind = Kind::Other;
    float cm = -1.0f;      // from the palm's centre to its surface
    float reach = 0.0f;
    float along = 0.0f;    // the fist's axis along the handle, -1 to 1 (0: a point)
    float facing = 1.0f;   // 1 the palm faces it, -1 turned away
    bool first = false;    // before the other blade in a tie (the tanto while crouched)
};

enum class Why : uint8_t { Nothing, Only, Nearest, Fingers, Crouched, Last, Draw };
inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Nothing: return "out of everyone's reach";
        case Why::Only: return "alone in reach";
        case Why::Nearest: return "the nearest to the palm";
        case Why::Fingers: return "a near tie: the fingers close round its handle";
        case Why::Crouched: return "a near tie: crouched, the tanto first";
        case Why::Last: return "a near tie: the last one under the hand";
        case Why::Draw: return "a fast hand draws: no bomb";
    }
    return "?";
}

struct Choice {
    int id = -1;
    int over = -1;       // the nearest other thing in reach, -1 none
    float cm = -1.0f;
    float overCm = -1.0f;
    Why why = Why::Nothing;
};

// How far a thing counts: its distance, the sheath further, the katana's hilt nearer.
inline float Cost(const Settings& s, const Thing& t) {
    return t.cm + (t.kind == Kind::Sheath ? kSheathExtra : t.id == grabsys::kKatana ? -s.hilt : 0.0f);
}

inline bool Known(const Thing& t) {
    return t.id >= 0 && std::isfinite(t.cm) && t.cm >= 0.0f && t.reach > 0.0f;
}
inline bool InReach(const Thing& t) { return Known(t) && t.cm <= t.reach; }

// The fingers close round a blade's handle: the fist along it, the palm not turned away.
inline bool Closes(const Settings& s, const Thing& t) {
    return t.kind == Kind::Blade && std::isfinite(t.along) && std::fabs(t.along) >= s.round &&
           (t.cm <= kOnPalm || t.facing >= 0.0f);
}

// `last`: what this gave the image before (-1 nothing). `speed`: the hand's, cm/s.
inline Choice Choose(const Settings& s, const Thing* things, int n, int last, float speed) {
    Choice c;
    int closest = -1;
    for (int i = 0; i < n; ++i) {
        if (InReach(things[i]) && (closest < 0 || Cost(s, things[i]) < Cost(s, things[closest]))) closest = i;
    }
    if (closest < 0) return c;
    int pick = closest;
    c.why = Why::Nearest;
    const float limit = Cost(s, things[closest]) + (s.tie > 0.0f ? s.tie : 0.0f);
    const auto tied = [&](int i) { return InReach(things[i]) && Cost(s, things[i]) <= limit; };
    int ties = 0, closing = -1, lastAt = -1;
    for (int i = 0; i < n; ++i) {
        if (!tied(i)) continue;
        ++ties;
        if (things[i].id == last) lastAt = i;
        if (!Closes(s, things[i])) continue;
        const bool better = closing < 0 || (things[i].first && !things[closing].first) ||
                            (things[i].first == things[closing].first && things[i].cm < things[closing].cm);
        if (better) closing = i;
    }
    if (ties > 1) {
        if (closing >= 0) {
            pick = closing;
            c.why = things[closing].first ? Why::Crouched : Why::Fingers;
        } else if (lastAt >= 0) {
            pick = lastAt;
            c.why = Why::Last;
        }
    }
    if (things[pick].kind == Kind::Bomb && std::isfinite(speed) && speed > s.fast) {
        int blade = -1;
        for (int i = 0; i < n; ++i) {
            if (things[i].kind == Kind::Blade && Known(things[i]) &&
                things[i].cm <= things[i].reach + s.guard &&
                (blade < 0 || things[i].cm < things[blade].cm)) {
                blade = i;
            }
        }
        if (blade >= 0) {
            pick = blade;
            c.why = Why::Draw;
        }
    }
    int over = -1;
    for (int i = 0; i < n; ++i) {
        if (i != pick && InReach(things[i]) && (over < 0 || Cost(s, things[i]) < Cost(s, things[over]))) {
            over = i;
        }
    }
    if (over < 0 && c.why != Why::Draw) c.why = Why::Only;
    c.id = things[pick].id;
    c.cm = things[pick].cm;
    c.over = over >= 0 ? things[over].id : -1;
    c.overCm = over >= 0 ? things[over].cm : -1.0f;
    return c;
}

// The right hand's things from the grab core's items: each item's nearest handle the hand may take
// (Grab.h MayHover). Not the katana's scabbard: no right grip takes it. `saddle`: not the tanto's
// sheath either (riding, it stays on the belt) nor the arrows (the bow's own rule there). Their count.
inline int Collect(const grabsys::Hand& hand, const grabsys::Item* items, int n, bool saddle,
                   Thing out[kMost]) {
    int count = 0;
    for (int i = 0; i < n && count < kMost; ++i) {
        const grabsys::Item& it = items[i];
        if (it.id == grabsys::kScabbard || it.id == grabsys::kBow ||
            (saddle && (it.id == grabsys::kSheath || it.id == grabsys::kQuiver))) {
            continue;
        }
        Thing best;
        for (int j = 0; j < it.handleCount && j < grabsys::kMaxHandles; ++j) {
            const grabsys::Handle& hd = it.handles[j];
            if (!grabsys::MayHover(hand, it, hd)) continue;
            const grabsys::Measure m = grabsys::MeasureHandle(hand, it, hd);
            if (!m.ok || (best.id >= 0 && m.distance >= best.cm)) continue;
            best.id = it.id;
            best.cm = m.distance;
            best.reach = hd.reach;
            best.along = m.hasAxis ? m.along : 0.0f;
            best.facing = hd.anyFacing ? std::fabs(m.facing) : m.facing;
            best.first = it.id == grabsys::kTanto && hd.biasOn;
            best.kind = it.id == grabsys::kKatana || it.id == grabsys::kTanto ? Kind::Blade
                        : it.id == grabsys::kSheath                           ? Kind::Sheath
                        : it.id == grabsys::kSticky || it.id == grabsys::kSmoke ? Kind::Bomb
                                                                                : Kind::Other;
        }
        if (best.id >= 0) out[count++] = best;
    }
    return count;
}

inline const char* Name(int id) { return id == kScroll ? "map scroll" : grabsys::ItemName(id); }

// One line for a press: "the tanto (4 cm) over the sticky (6 cm): the nearest to the palm".
inline void Describe(const Choice& c, char* out, size_t size) {
    if (c.id < 0) {
        std::snprintf(out, size, "nothing: %s", WhyText(c.why));
    } else if (c.over < 0) {
        std::snprintf(out, size, "the %s (%.0f cm): %s", Name(c.id), c.cm, WhyText(c.why));
    } else {
        std::snprintf(out, size, "the %s (%.0f cm) over the %s (%.0f cm): %s", Name(c.id), c.cm,
                      Name(c.over), c.overCm, WhyText(c.why));
    }
}

// grab_system.txt's words for it; the others are Grab.h Parse's.
inline Settings Parse(const std::string& text) {
    Settings s;
    std::vector<std::string> words;
    std::string word;
    for (size_t i = 0; i <= text.size(); ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',') {
            if (!word.empty()) words.push_back(word);
            word.clear();
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    for (size_t i = 0; i < words.size(); ++i) {
        const std::string& w = words[i];
        if (w == "belt_nearest" || w == "belt_score") {
            s.on = w == "belt_nearest";
            continue;
        }
        if (i + 1 >= words.size()) break;
        const std::string& v = words[i + 1];
        float* to = w == "belt_tie" ? &s.tie : w == "belt_round" ? &s.round
                  : w == "belt_hilt" ? &s.hilt : w == "belt_fast" ? &s.fast : w == "belt_guard" ? &s.guard : nullptr;
        if (!to) continue;
        const float low = to == &s.fast ? 20.0f : 0.0f;
        const float high = to == &s.tie ? 15.0f : to == &s.round ? 1.0f : to == &s.hilt ? 10.0f
                           : to == &s.fast ? 1000.0f : 30.0f;
        char* end = nullptr;
        const float x = std::strtof(v.c_str(), &end);
        if (end && *end == '\0' && x >= low && x <= high) *to = x;
    }
    return s;
}

}  // namespace tsv::beltchoice
