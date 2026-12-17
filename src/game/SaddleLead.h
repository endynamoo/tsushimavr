#pragma once

// Room scale in the saddle (R0 of the reins work, 2026-12-07; build/housekeeping/captures/
// REINS-RESEARCH-2026-12-07.md section 6, H1 and H2). On foot the player's neck may lead Jin's
// by room_scale.txt's lead, and the rest is dropped from the room (RoomFollow.h LeadExcess).
// In the saddle every one of those fixes was off: Jin can never follow there (it would move
// him off the saddle), so the head's room offset went into the view 1:1, unbounded, and after
// the dismount all the head had moved in the saddle was caught up by moving Jin at 400 cm/s
// (his body slid).
//
//   H1, the saddle box (no_saddle_lead.txt turns it off): from kSettleMs after he is first
//       seen riding (not in the mount's own animation), the neck's lead is kept in an ellipse
//       `forward` cm ahead, `back` behind and `side` to each side, in his heading (the
//       horse's). What is past it is dropped from the room, as on foot, so the view never
//       leaves the saddle and leaning back returns at once.
//   H2, the zero (no_mount_lead_zero.txt turns it off): at each mount and dismount the whole
//       lead is dropped from the room (its yaw untouched), so nothing carries into the saddle
//       and nothing slides out of it.
//
// Both only with room scale on (room_scale.txt). room_scale.txt may set the box with a line
// "saddle <forward> <back> <side>" (cm, each 4 to 40; 15 10 12 by default).
//
// No game code here: tested in tests/saddle_lead_selftest.cpp. CameraProbe.cpp (SaddleLead)
// measures the lead and drops it.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/RoomFollow.h"

namespace tsv::saddlelead {

inline constexpr uint64_t kSettleMs = 1000;  // after the mount is first seen
inline constexpr float kLeast = 4.0f;        // cm, each axis
inline constexpr float kMost = 40.0f;
inline constexpr float kFarCm = 200.0f;      // a lead this far is a jump, not a lean: kept

struct Axes {
    float forward = 15.0f;
    float back = 10.0f;
    float side = 12.0f;
    // cm the eye sits back along his heading while he rides (2026-12-17, the owner: "The camera is a bit
    // too forward on the horse"): room_scale.txt `saddle_eye <back>`, 0 to 30.
    float eyeBack = 8.0f;
};

inline float Clamp(float v, float fallback) {
    return std::isfinite(v) ? std::fmax(kLeast, std::fmin(kMost, v)) : fallback;
}

// The "saddle F B S" line of room_scale.txt (one word or "name value" a line, # comments, as
// roomfollow::Parse; it ignores this line). Missing numbers keep their defaults.
inline Axes ParseAxes(const std::string& text) {
    Axes a;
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
        float v[3] = {NAN, NAN, NAN};
        const int got = std::sscanf(line.c_str(), "%31s %f %f %f", name, &v[0], &v[1], &v[2]);
        if (got >= 2 && std::strcmp(name, "saddle_eye") == 0) {
            if (std::isfinite(v[0])) a.eyeBack = std::fmax(0.0f, std::fmin(30.0f, v[0]));
            continue;
        }
        if (got < 2 || std::strcmp(name, "saddle") != 0) continue;
        a.forward = Clamp(v[0], a.forward);
        if (got >= 3) a.back = Clamp(v[1], a.back);
        if (got >= 4) a.side = Clamp(v[2], a.side);
    }
    return a;
}

enum class Edge { None, Mounted, Dismounted };

inline const char* EdgeName(Edge e) {
    return e == Edge::Mounted ? "he got on the horse" : e == Edge::Dismounted ? "he got off" : "";
}

// Riding, from HeroRiding (1 riding, 0 on foot, -1 unknown: kept as it was). The first state
// seen is not an edge.
class Ride {
public:
    Edge Update(int riding, uint64_t now) {
        if (riding < 0) {
            return Edge::None;
        }
        const int on = riding != 0 ? 1 : 0;
        if (state_ < 0) {
            state_ = on;
            since_ = now;
            return Edge::None;
        }
        if (on == state_) {
            return Edge::None;
        }
        state_ = on;
        since_ = now;
        return on ? Edge::Mounted : Edge::Dismounted;
    }
    bool riding() const { return state_ == 1; }
    // Riding for kSettleMs: the mount's animation is over, the box may hold the view.
    bool Settled(uint64_t now) const { return state_ == 1 && now - since_ >= kSettleMs; }

private:
    int state_ = -1;
    uint64_t since_ = 0;
};

inline bool Usable(const float lean[2]) {
    return std::isfinite(lean[0]) && std::isfinite(lean[1]) &&
           std::hypot(lean[0], lean[1]) <= kFarCm;
}

// H1: the part of the neck's lead (world X, Y, cm) past the saddle box in `heading`
// (radians); false (and zero) inside it.
inline bool Excess(const float lean[2], float heading, const Axes& axes, float out[2]) {
    out[0] = out[1] = 0.0f;
    if (!Usable(lean)) {
        return false;
    }
    roomfollow::LeadExcess(lean, heading, axes.forward, axes.back, axes.side, out);
    if (!(std::hypot(out[0], out[1]) > 1.0e-3f)) {
        out[0] = out[1] = 0.0f;
        return false;
    }
    return true;
}

// H2: all of the lead, to drop at a mount or dismount; false when there is none to drop.
inline bool Zero(const float lean[2], float out[2]) {
    out[0] = out[1] = 0.0f;
    if (!Usable(lean) || !(std::hypot(lean[0], lean[1]) > 1.0e-3f)) {
        return false;
    }
    out[0] = lean[0];
    out[1] = lean[1];
    return true;
}

}  // namespace tsv::saddlelead
