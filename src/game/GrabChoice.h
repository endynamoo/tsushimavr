#pragma once

// Which of the things near a hand its grip takes: by how near each is AND by how the palm
// faces, not by nearness alone. No game code here, so it can be tested on its own
// (grab_choice_selftest).
//
// The owner, bout 155 (2026-12-04): grabs were nearness only, so the katana's hilt, the tanto
// and the gadgets at his right hip were a guess. Each thing now has the way the palm faces when
// it is taken: the katana's hilt is taken with the palm DOWN (over the handle), the tanto with
// the palm UP toward the waist (its reverse grip, Tanto.h). Crouching only breaks a tie toward
// the tanto now (it used to decide alone).
//
// Each candidate's score, lower is better:
//   distance / reach * `distance`                  how far into its reach the hand is
// + (1 - palm . preferred) / 2 * `palm`            0 facing as it wants, 1 the opposite way
//                                                  (0.5 for a thing with no preference)
// - `crouch` if the player crouches and it is the crouched one's (the tanto)
// - priority * `priority`                          the old order, for a tie (the katana first)
// Only a thing within its reach can be taken. One that is only `near` (the katana's hilt,
// 10 cm past its reach) still counts: if it scores best, the hand is going for it and the grip
// takes nothing (the old "neither": a hand on its way to the hilt never takes the tanto).
// Without the palm's direction (the hand not tracked), the palm term is 0.5 for all.

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>

namespace tsv::grab {

// --- grab_prefer.txt (a development knob): words on any line, each a number after it.
//   distance <x> palm <x> crouch <x> priority <x> margin <x>   (0 to 5 each)
//   off          nearness and the old order only (the palm's weight 0)
struct Weights {
    float distance = 1.0f;
    float palm = 1.0f;
    float crouch = 0.3f;
    float priority = 0.1f;
    float margin = 0.15f;  // scores closer than this are "ambiguous" (logged)
};

inline Weights ParseWeights(const std::string& text) {
    Weights w;
    std::string words[32];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < 32; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',') {
            if (!word.empty()) {
                words[count++] = word;
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    bool off = false;
    for (int i = 0; i < count; ++i) {
        float* to = words[i] == "distance" ? &w.distance
                    : words[i] == "palm"   ? &w.palm
                    : words[i] == "crouch" ? &w.crouch
                    : words[i] == "priority" ? &w.priority
                    : words[i] == "margin" ? &w.margin
                                           : nullptr;
        off = off || words[i] == "off";
        if (to && i + 1 < count) {
            char* end = nullptr;
            const float v = std::strtof(words[i + 1].c_str(), &end);
            if (end && *end == '\0' && std::isfinite(v) && v >= 0.0f && v <= 5.0f) {
                *to = v;
            }
        }
    }
    if (off) {
        w.palm = 0.0f;
    }
    return w;
}

// The palm's way for each thing (Jin's model space: +Z up).
inline constexpr float kPalmDown[3] = {0.0f, 0.0f, -1.0f};
inline constexpr float kPalmUp[3] = {0.0f, 0.0f, 1.0f};

struct Candidate {
    int id = -1;
    bool available = false;
    float distance = -1.0f;  // cm from the hand, -1 not known
    float reach = 0.0f;      // within this it can be taken
    float around = 0.0f;     // within this it counts (at least `reach`)
    bool hasPalm = false;
    float palm[3] = {};      // the way the palm faces to take it (unit)
    float priority = 0.0f;   // 0 to 1: the old order
    bool crouchBonus = false;
};

struct Hand {
    bool palmKnown = false;
    float palm[3] = {};  // out of the palm (unit), same space
    bool crouched = false;
};

struct Result {
    int id = -1;          // what the grip takes, -1 nothing
    int best = -1;        // the best scored (maybe only near, not in reach), -1 none
    float score = 0.0f;
    int second = -1;      // the runner-up, -1 none
    float secondScore = 0.0f;
    bool ambiguous = false;  // the two within `margin`
};

inline float PalmTerm(const Candidate& c, const Hand& h) {
    if (!c.hasPalm || !h.palmKnown) {
        return 0.5f;
    }
    const float dot = c.palm[0] * h.palm[0] + c.palm[1] * h.palm[1] + c.palm[2] * h.palm[2];
    return std::fmax(0.0f, std::fmin(1.0f, 0.5f * (1.0f - dot)));
}

inline bool Counts(const Candidate& c) {
    return c.available && c.distance >= 0.0f && std::isfinite(c.distance) &&
           c.distance <= std::fmax(c.reach, c.around) && c.reach > 0.0f;
}

inline float Score(const Candidate& c, const Hand& h, const Weights& w) {
    return c.distance / c.reach * w.distance + PalmTerm(c, h) * w.palm -
           (h.crouched && c.crouchBonus ? w.crouch : 0.0f) - c.priority * w.priority;
}

inline Result Choose(const Candidate* c, int n, const Hand& h, const Weights& w) {
    Result r;
    for (int i = 0; i < n; ++i) {
        if (!Counts(c[i])) {
            continue;
        }
        const float s = Score(c[i], h, w);
        if (r.best < 0 || s < r.score) {
            r.second = r.best;
            r.secondScore = r.score;
            r.best = i;
            r.score = s;
        } else if (r.second < 0 || s < r.secondScore) {
            r.second = i;
            r.secondScore = s;
        }
    }
    if (r.best >= 0) {
        r.id = c[r.best].distance <= c[r.best].reach ? c[r.best].id : -1;
        r.ambiguous = r.second >= 0 && r.secondScore - r.score < w.margin;
        // Indices to ids for the caller.
        r.best = c[r.best].id;
        r.second = r.second >= 0 ? c[r.second].id : -1;
    }
    return r;
}

// The palm's way out of a hand (OpenXR's grip: its +X is out of the left palm and into the
// right one; NativeArms.h TargetFromGrip). `gripX` in the same space as the result.
inline void PalmOf(int side, const float gripX[3], float out[3]) {
    for (int i = 0; i < 3; ++i) {
        out[i] = side == 0 ? gripX[i] : -gripX[i];
    }
}

}  // namespace tsv::grab
