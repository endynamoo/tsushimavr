#pragma once

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/LeanBody.h"

// The anchor bubble (docs/CAMERA-ANCHOR.md). Pure math, tested in tests/anchor_bubble_selftest.cpp.
//
// The owner, bout 189: "I still see through my body ... The camera must be a fixed anchor with
// a bubble it can bounce around in. Right now it feels like a ball on a chain."
//
// The view is placed from Jin's body, rigidly, and the player's head moves freely in a small
// bubble around it:
//
//   - The ANCHOR is a joint of his drawn trunk (joint 12, the neck base, by default), read from
//     every pose, with no easing. His bobbing, rolling head is not used.
//   - The player's NECK (the view less the neck model, neck_offset.txt) is what the bubble holds,
//     not the eye. Turning or nodding the head is a rotation about the neck, so it is never
//     clamped; the eye swings around the neck as a real one does (looking down, it goes forward
//     and down, out in front of the chest). Only moving the neck (leaning, stepping, crouching)
//     meets the bubble.
//   - The player's neck at the recentre is put on Jin's neck pivot: the anchor plus
//     (eye_forward - neck back, eye_up - neck down) in his level frame. So when the player looks
//     level, the eye is `eye_forward` cm in front of the anchor and `eye_up` cm over it, where a
//     real head's eyes are (the Cyberpunk port puts its camera 12 cm in front of the neutral
//     neck, rust/crates/cvr-camera/src/anchor.rs NECK_CAMERA_AHEAD_MALE).
//   - The bubble is measured against the body AS DRAWN (his spine lean and his legs' drop
//     included), so the eye is held out of the torso the player actually sees. What the spine
//     and the legs have already followed of the player's neck is not in the bubble: inside it the
//     view is the player's head 1:1 on his body's own neck.
//   - Its shape: an ellipsoid in Jin's level frame (his drawn heading, world up) with its own
//     half axis each way: `forward`, `back`, `side`, `up`, `down`. The back and the bottom are
//     short, so the neck cannot sink into his collar or behind it. Past `edge - soft` the neck is
//     cushioned onto the edge (the "bounce"), never past it. Past the edge the room scale moves
//     Jin under the player, as before (RoomFollow.h), and the view travels with him.
//
// anchor_bubble.txt (on with no file), one "name value" a line, # comments:
//   off 1            today's camera (the eye anchor, the guard and the floor)
//   joint 12         the anchor: 12 (neck base) or 10 (chest)
//   eye_forward 14   cm in front of the anchor, the eye looking level (the owner's live tune,
//                    bout 192; was 10)
//   eye_up 30        cm over it (bout 192; was 22). His own eyes would be about 18 over and
//                    9 in front (his head joint 18 is about 10 over joint 12); the Cyberpunk
//                    port also puts its camera 10 cm over the eyes and 12 in front of the neck,
//                    which keeps his chest and collar outside the 16.5 cm near plane
//   eye_floor 12     cm: the final eye at least this far over his drawn neck base (world up),
//                    soft (LeanBody.h SoftFloorPush): a safety net when looking far down, in a
//                    crouch or a hunched animation; 0 off
//   eye_ramp 6       cm: the floor starts this far over it and eases in
//   forward 15       the bubble's half axes, cm, for the player's neck (with strict room
//                    scale, forward, back and side are no more than room_scale.txt's lead,
//                    10: his body is under the player's neck, so only a wall leaves a lead)
//   back 5
//   side 15
//   up 10
//   down 5
//   soft 3           cm: the cushion inside the edge
//   handover 0.2     s: the blend in and out of the bubble (riding, a stale pose), never in play
//   near_hide 0      cm: his trunk's parts (not the arms or hands) this near the eye are hidden
//                    on foot, as in the saddle (NearCull.h); 0 off (the owner, bout 192; was 14)
//   down_cull 0      1: keep view_near.txt's growing near plane looking down (it cuts the chest
//                    open once the eye is in front of it)
namespace tsv::anchorbubble {

struct Settings {
    bool on = true;
    int joint = 12;
    float eyeForward = 14.0f;
    float eyeUp = 30.0f;
    float eyeFloor = 18.0f;  // the owner, bout 194: 12 still showed the collar ring looking down
    float eyeRamp = 6.0f;
    float forward = 15.0f;
    float back = 5.0f;
    float side = 15.0f;
    float up = 10.0f;
    float down = 8.0f;  // bout 194: the player's neck sat ~3 cm under his, the cushion acted all the time
    float soft = 3.0f;
    float handover = 0.2f;
    float nearHide = 0.0f;
    bool downCull = false;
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
        if (!std::strcmp(name, "on")) s.on = got == 2 ? value != 0.0f : true;
        if (got != 2) continue;
        if (!std::strcmp(name, "joint")) s.joint = value == 10.0f ? 10 : 12;
        else if (!std::strcmp(name, "eye_forward")) s.eyeForward = value;
        else if (!std::strcmp(name, "eye_up")) s.eyeUp = value;
        else if (!std::strcmp(name, "eye_floor")) s.eyeFloor = value;
        else if (!std::strcmp(name, "eye_ramp")) s.eyeRamp = value;
        else if (!std::strcmp(name, "forward")) s.forward = value;
        else if (!std::strcmp(name, "back")) s.back = value;
        else if (!std::strcmp(name, "side")) s.side = value;
        else if (!std::strcmp(name, "up")) s.up = value;
        else if (!std::strcmp(name, "down")) s.down = value;
        else if (!std::strcmp(name, "soft")) s.soft = value;
        else if (!std::strcmp(name, "handover")) s.handover = value;
        else if (!std::strcmp(name, "near_hide")) s.nearHide = value;
        else if (!std::strcmp(name, "down_cull")) s.downCull = value != 0.0f;
    }
    s.eyeForward = Clamp(s.eyeForward, -20.0f, 40.0f);
    s.eyeUp = Clamp(s.eyeUp, 0.0f, 60.0f);
    s.eyeFloor = Clamp(s.eyeFloor, 0.0f, 40.0f);
    s.eyeRamp = Clamp(s.eyeRamp, 0.0f, 30.0f);
    s.forward = Clamp(s.forward, 1.0f, 100.0f);
    s.back = Clamp(s.back, 1.0f, 100.0f);
    s.side = Clamp(s.side, 1.0f, 100.0f);
    s.up = Clamp(s.up, 1.0f, 100.0f);
    s.down = Clamp(s.down, 1.0f, 100.0f);
    // The cushion fits inside the shortest half axis.
    const float shortest = std::fmin(std::fmin(std::fmin(s.forward, s.back), s.side),
                                     std::fmin(s.up, s.down));
    s.soft = Clamp(s.soft, 0.0f, 0.9f * shortest);
    s.handover = Clamp(s.handover, 0.0f, 2.0f);
    s.nearHide = Clamp(s.nearHide, 0.0f, 40.0f);
    return s;
}

// The bubble's half axis along a unit direction `dir` of Jin's level frame (x forward, y left,
// z up): an ellipsoid with its own half axis each way, one per octant. Smooth across the axes'
// planes (each term's slope is zero there).
inline float Reach(const float dir[3], const Settings& s) {
    const float ax = dir[0] >= 0.0f ? s.forward : s.back;
    const float ay = s.side;
    const float az = dir[2] >= 0.0f ? s.up : s.down;
    const float k = (dir[0] / ax) * (dir[0] / ax) + (dir[1] / ay) * (dir[1] / ay) +
                    (dir[2] / az) * (dir[2] / az);
    return k > 0.0f ? 1.0f / std::sqrt(k) : ax;
}

// The cushion: `d` (cm, from the centre) unchanged up to `edge - soft`, then eased onto `edge`
// (an exponential approach: the same slope at the knee, so no step in the view's speed, and
// never past the edge). soft 0 is the hard clamp.
inline float SoftReach(float d, float edge, float soft) {
    if (!std::isfinite(d) || !(edge > 0.0f)) return 0.0f;
    if (d <= 0.0f) return d;
    if (!(soft > 0.0f)) return std::fmin(d, edge);
    const float knee = edge - soft;
    if (d <= knee) return d;
    return edge - soft * std::exp(-(d - knee) / soft);
}

// World <-> Jin's level frame (heading in radians about world +Z: x forward, y left, z up).
inline void ToBody(const float world[3], float heading, float out[3]) {
    const float c = std::cos(heading), s = std::sin(heading);
    out[0] = world[0] * c + world[1] * s;
    out[1] = -world[0] * s + world[1] * c;
    out[2] = world[2];
}
inline void ToWorld(const float body[3], float heading, float out[3]) {
    const float c = std::cos(heading), s = std::sin(heading);
    out[0] = body[0] * c - body[1] * s;
    out[1] = body[0] * s + body[1] * c;
    out[2] = body[2];
}

enum class Zone { Free, Cushion, Edge };

// The neck's offset `in` (Jin's level frame, cm) kept in the bubble. Returns where it was:
// free, in the cushion, or held at the edge (pressed past it).
inline Zone Hold(const float in[3], const Settings& s, float out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = std::isfinite(in[i]) ? in[i] : 0.0f;
    const float d = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
    if (!(d > 1.0e-4f)) return Zone::Free;
    const float dir[3] = {out[0] / d, out[1] / d, out[2] / d};
    const float edge = Reach(dir, s);
    const float soft = std::fmin(s.soft, 0.9f * edge);
    const float kept = SoftReach(d, edge, soft);
    for (int i = 0; i < 3; ++i) out[i] = dir[i] * kept;
    if (d <= edge - soft) return Zone::Free;
    return d < edge ? Zone::Cushion : Zone::Edge;
}

// The player's neck pivot on Jin, from the anchor, in his level frame: the eye's offset less
// the neck model (`neckBack`, `neckDown`: the eye from the player's neck, looking level).
inline void Pivot(const Settings& s, float neckBack, float neckDown, float out[3]) {
    out[0] = s.eyeForward - neckBack;
    out[1] = 0.0f;
    out[2] = s.eyeUp - neckDown;
}

struct Placed {
    float neck[3] = {};      // the player's neck as shown (world, cm)
    float eye[3] = {};       // the eye: that neck plus the neck model, in the view's axes
    float offset[3] = {};    // the neck from the drawn pivot, before the bubble (his frame)
    float held[3] = {};      // and after it
    float height = 0.0f;     // the eye over the drawn neck (world up), before the floor
    float lift = 0.0f;       // what the eye's floor added to the eye's height
    Zone zone = Zone::Free;
    bool valid = false;
};

// Where the view goes. All world (cm, Z up):
//   bodyNeck   the anchor joint of his pose BEFORE the player's lean and drop (where the
//              player's neck sits at the recentre),
//   drawnNeck  the same joint AS DRAWN (after the spine lean and the legs),
//   heading    his drawn level heading (radians),
//   lean       the player's neck since the recentre (NeckLean's; the room scale's moves of Jin
//              are taken out of it),
//   viewForward, viewUp  the view's axes (unit), for the neck model,
//   neckBack, neckDown   the neck model (cm).
inline Placed Place(const float bodyNeck[3], const float drawnNeck[3], float heading,
                    const float lean[3], const float viewForward[3], const float viewUp[3],
                    float neckBack, float neckDown, const Settings& s) {
    Placed p;
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(bodyNeck[i]) || !std::isfinite(drawnNeck[i]) ||
            !std::isfinite(lean[i]) || !std::isfinite(viewForward[i]) ||
            !std::isfinite(viewUp[i]) || std::fabs(drawnNeck[i] - bodyNeck[i]) > 200.0f) {
            return p;
        }
    }
    if (!std::isfinite(heading) || !std::isfinite(neckBack) || !std::isfinite(neckDown)) return p;
    // The player's neck on his body's own neck, and its offset from the drawn one. The pivot's
    // own offset is the same for both, so it cancels here.
    float offsetWorld[3];
    for (int i = 0; i < 3; ++i) offsetWorld[i] = bodyNeck[i] + lean[i] - drawnNeck[i];
    ToBody(offsetWorld, heading, p.offset);
    p.zone = Hold(p.offset, s, p.held);
    float pivot[3], pivotWorld[3], heldWorld[3];
    Pivot(s, neckBack, neckDown, pivot);
    ToWorld(pivot, heading, pivotWorld);
    ToWorld(p.held, heading, heldWorld);
    for (int i = 0; i < 3; ++i) {
        p.neck[i] = drawnNeck[i] + pivotWorld[i] + heldWorld[i];
        p.eye[i] = p.neck[i] + viewForward[i] * neckBack + viewUp[i] * neckDown;
    }
    // The eye's floor: a safety net under the eye itself (looking far down, a crouch, a
    // hunched animation), soft, so the view never steps.
    p.height = p.eye[2] - drawnNeck[2];
    p.lift = s.eyeFloor > 0.0f ? leanbody::SoftFloorPush(p.height, s.eyeFloor, s.eyeRamp) : 0.0f;
    p.eye[2] += p.lift;
    p.valid = true;
    return p;
}

// The bubble with strict room scale (RoomFollow.h): his body is kept under the player's neck,
// so only a wall (or a moment he cannot follow) leaves the neck ahead of his; the half axes
// across the floor are no more than the wall lead.
inline Settings WithLead(Settings s, float lead) {
    if (!(lead > 0.0f)) return s;
    s.forward = std::fmin(s.forward, lead);
    s.back = std::fmin(s.back, lead);
    s.side = std::fmin(s.side, lead);
    const float shortest = std::fmin(std::fmin(std::fmin(s.forward, s.back), s.side),
                                     std::fmin(s.up, s.down));
    s.soft = std::fmin(s.soft, 0.9f * shortest);
    return s;
}

// The blend in and out of the bubble: 0 is today's camera, 1 the bubble. It moves only while
// the bubble comes or goes (mounting, a stale pose), over `time` seconds, smoothstep; in play it
// stays at 1 and nothing eases the anchor.
class Handover {
public:
    float Update(bool wanted, float dt, float time) {
        if (!(dt > 0.0f) || dt > 0.5f || !(time > 0.0f)) {
            if (dt > 0.5f || !(time > 0.0f)) t_ = wanted ? 1.0f : 0.0f;
        } else {
            t_ += (wanted ? dt : -dt) / time;
            t_ = std::fmax(0.0f, std::fmin(1.0f, t_));
        }
        return t_ * t_ * (3.0f - 2.0f * t_);
    }
    float raw() const { return t_; }

private:
    float t_ = 0.0f;
};

}  // namespace tsv::anchorbubble
