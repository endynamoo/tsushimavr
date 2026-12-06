#pragma once

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

// The spine lean's limits and the eye's guard against the inside of Jin's body
// (docs/LEAN-AND-BODY.md). Pure math, tested in tests/lean_body_selftest.cpp.
//
// Bout 181 (14 jank marks): the lean is the player's neck since the last recentre, and the
// room scale does not follow while the stick moves Jin (FollowSteps), so whatever the player
// drifted while running became a lean: median 14 cm and up to 45 cm at 350 cm/s or faster,
// over 12 cm in 60% of those seconds, the neck moved up to 29 cm. Now:
//   - the lean is limited to `max_lean` cm (sideways, in Jin's root frame),
//   - it fades out with his speed, all of it under `fade_start` and none over `fade_end`,
//   - and it is eased, so a fade or a recentre does not pop the chest.
// The rest of the player's offset is then not under Jin's neck any more, so the view could
// end up in his neck or collar. The guard keeps the player's own neck (the view less the neck
// model, NeckLean) from going more than `guard_back` cm behind Jin's drawn neck base along his
// facing, or more than `guard_low` cm under it: the view is moved forward or up by what is
// over, eased. Sideways it is a looser tether, `guard_side` cm: running drifted the player to
// Jin's side as often as behind him (26 and 27 of the seconds over 12 cm in bout 181), and with
// no lean there the view would float beside his head. Measured from the neck model rather than the eyes, so looking up or down (which
// moves the eyes around the neck) never sets it off.
//
// lean_body.txt (on with no file), one "name value" a line, # comments:
//   off 1            the lean as before (no limit, no fade, no ease) and no guard
//   max_lean 12      cm
//   fade_start 150   cm/s
//   fade_end 350     cm/s
//   ease 0.2         s
//   guard 1          0 turns the guard off
//   guard_back 8     cm
//   guard_low 10     cm
//   guard_side 20    cm
namespace tsv::leanbody {

struct Settings {
    bool on = true;
    float maxLean = 12.0f;
    float fadeStart = 150.0f;
    float fadeEnd = 350.0f;
    float ease = 0.2f;
    bool guard = true;
    float guardBack = 8.0f;
    float guardLow = 10.0f;
    float guardSide = 20.0f;
};

inline float Clamp(float v, float lo, float hi) {
    return std::isfinite(v) ? std::fmax(lo, std::fmin(hi, v)) : lo;
}

inline Settings Parse(const std::string& text) {
    Settings s;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        const size_t comment = line.find_first_of("#;");
        if (comment != std::string::npos) line.resize(comment);
        for (char& c : line) {
            if (c == '=' || c == ':' || c == '\t' || c == '\r') c = ' ';
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        char name[32] = {};
        float value = 0.0f;
        const int got = std::sscanf(line.c_str(), "%31s %f", name, &value);
        if (got < 1) continue;
        if (!std::strcmp(name, "off")) s.on = got == 2 ? value == 0.0f : false;
        if (got != 2) continue;
        if (!std::strcmp(name, "max_lean")) s.maxLean = value;
        else if (!std::strcmp(name, "fade_start")) s.fadeStart = value;
        else if (!std::strcmp(name, "fade_end")) s.fadeEnd = value;
        else if (!std::strcmp(name, "ease")) s.ease = value;
        else if (!std::strcmp(name, "guard")) s.guard = value != 0.0f;
        else if (!std::strcmp(name, "guard_back")) s.guardBack = value;
        else if (!std::strcmp(name, "guard_low")) s.guardLow = value;
        else if (!std::strcmp(name, "guard_side")) s.guardSide = value;
    }
    s.maxLean = Clamp(s.maxLean, 0.0f, 100.0f);
    s.fadeStart = Clamp(s.fadeStart, 0.0f, 2000.0f);
    s.fadeEnd = Clamp(s.fadeEnd, s.fadeStart + 1.0f, 3000.0f);
    s.ease = Clamp(s.ease, 0.0f, 2.0f);
    s.guardBack = Clamp(s.guardBack, 0.0f, 50.0f);
    s.guardLow = Clamp(s.guardLow, 0.0f, 50.0f);
    s.guardSide = Clamp(s.guardSide, 0.0f, 100.0f);
    return s;
}

// How much of the lean is kept at Jin's speed (cm/s): 1 at or under `fadeStart`, 0 at or over
// `fadeEnd`, smooth in between.
inline float SpeedShare(float speed, const Settings& s) {
    if (!std::isfinite(speed)) return 1.0f;
    const float a = std::fabs(speed);
    if (a <= s.fadeStart) return 1.0f;
    if (a >= s.fadeEnd) return 0.0f;
    const float t = (a - s.fadeStart) / (s.fadeEnd - s.fadeStart);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

// The lean to use: its sideways part (x, y of Jin's root frame) limited to `maxCm` and then
// scaled by `share`. The height (z) is left alone: the legs use it, not the spine.
inline void LimitLean(const float in[3], float maxCm, float share, float out[3]) {
    float x = std::isfinite(in[0]) ? in[0] : 0.0f;
    float y = std::isfinite(in[1]) ? in[1] : 0.0f;
    const float size = std::hypot(x, y);
    if (size > maxCm && size > 0.0f) {
        x *= maxCm / size;
        y *= maxCm / size;
    }
    const float k = Clamp(share, 0.0f, 1.0f);
    out[0] = x * k;
    out[1] = y * k;
    out[2] = in[2];
}

// Eases a vector toward its goal with time constant `tau` (s). A gap over 0.5 s, or the
// first update, jumps to the goal: there is nothing to ease from.
class Ease3 {
public:
    const float* Update(const float goal[3], float dt, float tau) {
        if (!known_ || dt > 0.5f || !(tau > 0.0f)) {
            for (int i = 0; i < 3; ++i) value_[i] = goal[i];
            known_ = true;
            return value_;
        }
        if (!(dt > 0.0f)) return value_;  // the same image again (the right eye)
        const float k = 1.0f - std::exp(-dt / tau);
        for (int i = 0; i < 3; ++i) value_[i] += (goal[i] - value_[i]) * k;
        return value_;
    }
    void Reset() { known_ = false; }
    const float* value() const { return value_; }

private:
    bool known_ = false;
    float value_[3] = {};
};

// The player's neck in the world: the view's position less the neck model (NeckLean's), in
// the view's own axes. `view` has rows forward, left, up, position (cm).
inline void PlayerNeck(const float view[16], float back, float down, float out[3]) {
    for (int i = 0; i < 3; ++i) {
        out[i] = view[12 + i] - view[i] * back - view[8 + i] * down;
    }
}

// How far the view must move (world, cm) so the player's neck is no more than `back` cm
// behind Jin's drawn neck base along his level facing `heading` (radians), no more than `side`
// cm to either side of it, and no more than `low` cm under it. World up is +Z. Returns the
// size of the push; 0 leaves `out` zero.
inline float GuardPush(const float playerNeck[3], const float jinNeck[3], float heading,
                       float back, float low, float out[3], float side = 1.0e9f) {
    out[0] = out[1] = out[2] = 0.0f;
    float rel[3];
    for (int i = 0; i < 3; ++i) {
        rel[i] = playerNeck[i] - jinNeck[i];
        if (!std::isfinite(rel[i]) || std::fabs(rel[i]) > 200.0f) return 0.0f;
    }
    if (!std::isfinite(heading)) return 0.0f;
    const float fx = std::cos(heading), fy = std::sin(heading);
    const float ahead = rel[0] * fx + rel[1] * fy;
    if (ahead < -back) {
        const float over = -back - ahead;
        out[0] = fx * over;
        out[1] = fy * over;
    }
    const float across = -rel[0] * fy + rel[1] * fx;  // to his left
    if (std::fabs(across) > side) {
        const float over = across > 0.0f ? side - across : -side - across;
        out[0] += -fy * over;
        out[1] += fx * over;
    }
    if (rel[2] < -low) {
        out[2] = -low - rel[2];
    }
    return std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
}

}  // namespace tsv::leanbody
