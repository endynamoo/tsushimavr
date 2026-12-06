#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

// The view volume cull of Jin's own body (docs/BODY-CULL-PLAN.md, stage b1). Pure math, tested
// in tests/body_cull_selftest.cpp.
//
// The owner, 2026-12-05: bring his head, helmet and mask back, and cull what of his own body
// comes into a volume in front of the eyes (the shoulder pads, the bow on his back), with his
// shadows keeping everything. Instead of collapsing the whole head (CollapseHead: joints 17 to
// 493, gone from his shadow too), only the joints of the chosen sets whose parts may reach into
// a cone in front of the view, beyond the view's near plane, are shrunk:
//
//   - what lies nearer than the near plane (view_near.txt, 16.5 cm) is never drawn in the view
//     anyway: a joint whose part cannot reach past it is left, so the face and the inside of
//     the head stay whole in his shadow;
//   - a joint in the cone (`angle` degrees round the view's forward, out to `length` cm), its
//     part (`part` cm round it) included, is shrunk to a point where it is;
//   - it shows again only `show_more` cm outside that, so the edge does not flicker.
//
// The pose buffer feeds every pass (HEAD-SHADOW-PLAN.md 2), so a shrunk joint is missing from
// his shadow while it is in the cone: only what is in front of the eyes, for as long as it is
// there. Stage b2 (the plan) gives the main view its own copy of the palette, and then nothing
// is missing from the shadow.
//
// body_cull.txt (OFF without it: the whole head is hidden as before; there, even empty, it is
// on), one "name value" a line, # comments:
//   off 1            as without the file
//   angle 40         degrees, the cone's half angle round the view's forward
//   length 70        cm, how far it reaches
//   near 16.5        cm, the view's near plane: what cannot reach past it is left alone
//   part 6           cm a joint's part may reach from it
//   show_more 3      cm further out before a joint shows again
//   joints 17-493 494-497 538-544 586-590   the sets: head (face, hair, helmet, mask), collar,
//                                           shoulder pads. Ranges or single joints; the hands
//                                           and the arm bones that carry them never go.
namespace tsv::bodycull {

inline constexpr uint32_t kMostJoint = 1023;
inline constexpr float kShrink = 1.0e-4f;

struct Settings {
    bool on = false;
    float angle = 40.0f;
    float length = 70.0f;
    float nearCm = 16.5f;
    float part = 6.0f;
    float showMore = 3.0f;
    uint32_t wanted[(kMostJoint + 1) / 32] = {};  // the joints that may go
    int sets = 0;                                  // ranges read from `joints`
};

inline bool Wanted(const Settings& s, uint32_t joint) {
    return joint <= kMostJoint && (s.wanted[joint / 32] >> (joint % 32)) & 1u;
}

// The hands and the arm bones that carry them (NearCull.h Kept): never shrunk.
inline bool Protected(uint32_t joint) {
    return (joint >= 513 && joint <= 537) || (joint >= 561 && joint <= 585) || joint == 498 ||
           joint == 499 || joint == 505 || joint == 545 || joint == 546 || joint == 553 ||
           joint < 10;
}

inline void AddRange(Settings* s, uint32_t first, uint32_t last) {
    if (first > last || last > kMostJoint) {
        return;
    }
    for (uint32_t j = first; j <= last; ++j) {
        if (!Protected(j)) {
            s->wanted[j / 32] |= 1u << (j % 32);
        }
    }
    ++s->sets;
}

inline void DefaultSets(Settings* s) {
    std::memset(s->wanted, 0, sizeof(s->wanted));
    s->sets = 0;
    AddRange(s, 17, 493);   // the head: face, hair, helmet, mask
    AddRange(s, 494, 497);  // the collar (the saddle's NearCull hides them most)
    AddRange(s, 538, 544);  // the left shoulder pad and cloth
    AddRange(s, 586, 590);  // the right
}

inline float Clamp(float v, float lo, float hi) {
    return std::isfinite(v) ? std::fmax(lo, std::fmin(hi, v)) : lo;
}

// The file's text: being there turns it on (`off 1` or `on 0` in it turns it off again).
inline Settings Parse(const std::string& text) {
    Settings s;
    s.on = true;
    DefaultSets(&s);
    bool ownSets = false;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        const size_t comment = line.find_first_of("#;");
        if (comment != std::string::npos) line.resize(comment);
        for (char& c : line) {
            if (c == '=' || c == ':' || c == '\t' || c == '\r' || c == ',') c = ' ';
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        char name[32] = {};
        int used = 0;
        if (std::sscanf(line.c_str(), "%31s%n", name, &used) < 1) continue;
        const char* rest = line.c_str() + used;
        if (!std::strcmp(name, "joints")) {
            if (!ownSets) {
                std::memset(s.wanted, 0, sizeof(s.wanted));
                s.sets = 0;
                ownSets = true;
            }
            unsigned a = 0, b = 0;
            int n = 0;
            while (*rest) {
                if (std::sscanf(rest, " %u-%u%n", &a, &b, &n) == 2) {
                    AddRange(&s, a, b);
                } else if (std::sscanf(rest, " %u%n", &a, &n) == 1) {
                    AddRange(&s, a, a);
                } else {
                    break;
                }
                rest += n;
            }
            continue;
        }
        float value = 0.0f;
        const bool number = std::sscanf(rest, "%f", &value) == 1;
        if (!std::strcmp(name, "on")) s.on = !number || value != 0.0f;
        else if (!std::strcmp(name, "off")) s.on = number && value == 0.0f;
        if (!number) continue;
        if (!std::strcmp(name, "angle")) s.angle = value;
        else if (!std::strcmp(name, "length")) s.length = value;
        else if (!std::strcmp(name, "near")) s.nearCm = value;
        else if (!std::strcmp(name, "part")) s.part = value;
        else if (!std::strcmp(name, "show_more")) s.showMore = value;
    }
    s.angle = Clamp(s.angle, 1.0f, 80.0f);
    s.length = Clamp(s.length, 5.0f, 200.0f);
    s.nearCm = Clamp(s.nearCm, 0.0f, 120.0f);
    s.part = Clamp(s.part, 0.0f, 30.0f);
    s.showMore = Clamp(s.showMore, 0.0f, 20.0f);
    return s;
}

// Whether a part `extra` cm round a joint at `v` (from the eye) may be in the cone round the
// unit `forward`, beyond `nearCm` along it. A widened cone: the part counts sideways as well.
inline bool InCone(const float v[3], const float forward[3], const Settings& s, float extra) {
    const float along = v[0] * forward[0] + v[1] * forward[1] + v[2] * forward[2];
    if (!std::isfinite(along) || along + extra <= s.nearCm || along - extra > s.length) {
        return false;  // all of it nearer than the near plane (never drawn), or past the end
    }
    const float side[3] = {v[0] - forward[0] * along, v[1] - forward[1] * along,
                           v[2] - forward[2] * along};
    const float off = std::sqrt(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
    const float widest = std::tan(s.angle * 0.0174532925f) * std::fmax(along, 0.0f);
    return off <= widest + extra;
}

class Cull {
public:
    void Clear() {
        std::memset(hidden_, 0, sizeof(hidden_));
        count_ = 0;
    }
    uint32_t count() const { return count_; }
    bool hidden(uint32_t joint) const {
        return joint <= kMostJoint && (hidden_[joint / 32] >> (joint % 32)) & 1u;
    }

    // `joints`: `count` model-space matrices (16 floats, position in 12-14); `eye` and the unit
    // `forward` in the same space. Shrinks each joint in the cone where it is.
    bool Apply(float* joints, uint32_t count, const float eye[3], const float forward[3],
               const Settings& s) {
        count_ = 0;
        const float size = std::sqrt(forward[0] * forward[0] + forward[1] * forward[1] +
                                     forward[2] * forward[2]);
        if (!std::isfinite(eye[0]) || !std::isfinite(eye[1]) || !std::isfinite(eye[2]) ||
            !(std::fabs(size - 1.0f) < 0.05f)) {
            Clear();
            return false;
        }
        const uint32_t last = count == 0 ? 0 : (count - 1 < kMostJoint ? count - 1 : kMostJoint);
        for (uint32_t joint = 0; count > 0 && joint <= last; ++joint) {
            const uint32_t bit = 1u << (joint % 32);
            uint32_t& word = hidden_[joint / 32];
            if (!Wanted(s, joint)) {
                word &= ~bit;
                continue;
            }
            float* m = joints + joint * 16;
            const float v[3] = {m[12] - eye[0], m[13] - eye[1], m[14] - eye[2]};
            if (InCone(v, forward, s, s.part)) {
                word |= bit;
            } else if (!InCone(v, forward, s, s.part + s.showMore)) {
                word &= ~bit;
            }
            if (word & bit) {
                for (int row = 0; row < 3; ++row) {
                    for (int i = 0; i < 3; ++i) {
                        m[row * 4 + i] *= kShrink;
                    }
                }
                ++count_;
            }
        }
        return true;
    }

private:
    uint32_t hidden_[(kMostJoint + 1) / 32] = {};
    uint32_t count_ = 0;
};

}  // namespace tsv::bodycull
