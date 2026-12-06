#pragma once

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

// The cap over Jin's neck opening (docs/LEAN-AND-BODY.md, "The collar hole"). Pure math, tested
// in tests/collar_cap_selftest.cpp.
//
// Bout 183 (marks 1 to 3): looking down while walking, the player saw into his chest armour from
// above: the head and neck are collapsed onto the neck base (joint 12, CollapseHead), so the
// armour's neck opening is open, and the hollow inside of the torso, the shoulder-guard rings and
// the belt show through it as a dark cavity. The eye sits over that opening: the anchor is his
// head joint plus 8 cm up and 0 forward, about 23 cm over joint 12, and the player's own head
// pitching down brings it forward and down by their real neck (about 7 cm forward and 16 cm
// down at 60 degrees: NativeSpine.h's neck model, 10.5 back and 14.7 down).
//
// The cap is a flat dark dome on joint 12, as wide as the opening, drawn with the gadget meshes
// (render/GadgetMesh.h, after his body's occluders, so his hands and arms in front hide it). It
// only changes the player's view: the game's shadows never see it. Its faces turned away are
// not drawn, so from inside or under it nothing shows.
//
// collar.txt (on with no file), one "name value" a line, # comments:
//   off 1          no cap (as before)
//   radius 7.5     cm, across (forward and to the sides)
//   height 3       cm, its half height (up the chest)
//   up 1           cm from joint 12 up his chest
//   forward 0      cm from joint 12 along his chest's forward
namespace tsv::collarcap {

struct Settings {
    bool on = false;  // the owner, bout 186: the cap must not be visible; down_cull does this job
    float radius = 7.5f;
    float height = 3.0f;
    float up = 1.0f;
    float forward = 0.0f;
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
        if (!std::strcmp(name, "radius")) s.radius = value;
        else if (!std::strcmp(name, "height")) s.height = value;
        else if (!std::strcmp(name, "up")) s.up = value;
        else if (!std::strcmp(name, "forward")) s.forward = value;
    }
    s.radius = Clamp(s.radius, 1.0f, 20.0f);
    s.height = Clamp(s.height, 0.5f, 15.0f);
    s.up = Clamp(s.up, -15.0f, 15.0f);
    s.forward = Clamp(s.forward, -15.0f, 15.0f);
    return s;
}

// The cap's place (a unit ball scaled by the axes): on `neck` (joint 12) in his chest's frame
// (`forward`, `left`, `up`, unit, any one space). False when they are not usable.
inline bool Place(const Settings& s, const float neck[3], const float forward[3],
                  const float left[3], const float up[3], float origin[3], float x[3], float y[3],
                  float z[3]) {
    for (int k = 0; k < 3; ++k) {
        if (!std::isfinite(neck[k]) || !std::isfinite(forward[k]) || !std::isfinite(left[k]) ||
            !std::isfinite(up[k])) {
            return false;
        }
    }
    const auto length = [](const float v[3]) {
        return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    };
    if (std::fabs(length(forward) - 1.0f) > 0.1f || std::fabs(length(left) - 1.0f) > 0.1f ||
        std::fabs(length(up) - 1.0f) > 0.1f) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        origin[k] = neck[k] + up[k] * s.up + forward[k] * s.forward;
        x[k] = forward[k] * s.radius;
        y[k] = left[k] * s.radius;
        z[k] = up[k] * s.height;
    }
    return true;
}

}  // namespace tsv::collarcap
