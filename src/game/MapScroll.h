#pragma once

// The map scroll (map_scroll.txt; the owner, 2026-12-09: "When we grab that scroll, the map
// opens up"). A rolled scroll lies on Jin's RIGHT forearm, mirrored from the kunai on his left
// one (TorsoGadgets.h kPlaces, bouts 107 to 120): the LEFT grip closes on it and the game's map
// opens (the pad's BACK, input::PressBack, as the VR menu's Map row); letting go of the grip puts
// it back and closes the map (B, the game's own back), unless the player closed it already.
//
// Or, with the word `quiver`, no scroll: the RIGHT hand at the quiver behind his lower back with
// ONLY its thumb on the thumb rest for kRestMs opens the map (again: closes it). Any trigger,
// grip or button cancels it, and it waits for the thumb to be lifted, so a grab of an arrow is
// never held up (the owner: "if you're holding the trigger or anything else, it's cancelled").
//
// The scroll is the mod's own shape (render/GadgetMeshData.h kScroll) until the game's own model
// is found: none was among the unpacked meshes on 2026-12-09 (no scroll, letter or makimono prop
// outside the levels' sets); a gadget_models.bin with shape 5 replaces it, as the kunai's.
//
// No game or OpenXR code here, so it is tested on its own (tests/map_scroll_selftest.cpp).

#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>

#include "game/TorsoGadgets.h"

namespace tsv::mapscroll {

enum class Mode : uint8_t { Off, Forearm, Quiver };

inline const char* ModeName(Mode mode) {
    switch (mode) {
        case Mode::Off: return "off";
        case Mode::Forearm: return "forearm";
        case Mode::Quiver: return "quiver";
    }
    return "?";
}

struct Settings {
    Mode mode = Mode::Off;
};

// map_scroll.txt: no file is off; a file with no word, or `forearm`, the scroll on the right
// forearm; `quiver` the thumb rest at the quiver; `off` off. Anything else: the scroll.
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    if (!exists) {
        return s;
    }
    std::string word;
    for (char c : text) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!word.empty()) break;
            continue;
        }
        if (c == '#') break;
        word.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    s.mode = word == "off" ? Mode::Off : word == "quiver" ? Mode::Quiver : Mode::Forearm;
    return s;
}

// ---------------------------------------------------------------------------------------
// The scroll on the right forearm.

// Its middle in the right wrist's frame (torsogadgets::Anchor::Wrist, made from the right arm):
// the kunai's place {-3, 3.25, 5.63} mirrored (its "left" turned to his right, the outside of
// the right forearm), and 5 cm further up the arm so the 14 cm scroll lies along it, its near
// end at the wrist: 6.5 cm from the forearm's line, on the bracer as the kunai is.
inline constexpr float kPlace[3] = {-8.0f, -3.25f, 5.63f};
inline constexpr float kHalfLength = 7.0f;  // cm, the middle to each end (the rods 1 more)
inline constexpr float kReachCm = 10.0f;    // the left grip to the scroll's line

// The right forearm as an anchor: its wrist and elbow as posed, and the back of the right hand
// (its fingers x its thumb: palm down, fingers forward and thumb to his left, that is up).
// `forearmTop`, when given: the forearm's own top as posed (ForearmTwist.h WornBack), its up
// instead of the back of the hand, so the scroll stays on the sleeve as the wrist turns
// (fix/forearm-kunai-twist, as the kunai on the left).
inline torsogadgets::Body RightForearm(const float wrist[3], const float elbow[3], bool elbowKnown,
                                       const float fingers[3], const float thumb[3],
                                       const float* forearmTop = nullptr) {
    torsogadgets::Body body;
    for (int i = 0; i < 3; ++i) {
        body.wrist[i] = wrist[i];
        body.elbow[i] = elbow[i];
        body.wristForward[i] = fingers[i];
    }
    body.wristKnown = std::isfinite(wrist[0]) && std::isfinite(wrist[1]) && std::isfinite(wrist[2]);
    body.elbowKnown = elbowKnown;
    float back[3];
    torsogadgets::Cross(fingers, thumb, back);
    if (torsogadgets::Unit(back)) {
        body.wristUpKnown = true;
        for (int i = 0; i < 3; ++i) body.wristUp[i] = back[i];
    }
    if (forearmTop && elbowKnown && std::isfinite(forearmTop[0]) && std::isfinite(forearmTop[1]) &&
        std::isfinite(forearmTop[2])) {
        body.forearmTopKnown = true;
        for (int i = 0; i < 3; ++i) body.forearmTop[i] = forearmTop[i];
    }
    return body;
}

// The scroll as worn (his model space): its +Z along the forearm toward the elbow, its X turned
// as the kunai pair's, mirrored. False when the arm is not known.
inline bool WornPose(const torsogadgets::Body& rightArm, torsogadgets::Pose* out) {
    namespace tg = torsogadgets;
    tg::Frame f;
    if (!tg::AnchorFrame(rightArm, tg::Anchor::Wrist, &f)) {
        return false;
    }
    float z[3], x[3], y[3];
    for (int i = 0; i < 3; ++i) {
        out->at[i] = f.at[i] + kPlace[0] * f.forward[i] + kPlace[1] * f.left[i] +
                     kPlace[2] * f.up[i];
        z[i] = -f.forward[i];
        x[i] = -tg::kKunaiRoundSin * f.up[i] - tg::kKunaiRoundCos * f.left[i];
    }
    if (!tg::Unit(z)) {
        return false;
    }
    const float along = x[0] * z[0] + x[1] * z[1] + x[2] * z[2];
    for (int i = 0; i < 3; ++i) x[i] -= z[i] * along;
    if (!tg::Unit(x)) {
        return false;
    }
    tg::Cross(z, x, y);
    for (int i = 0; i < 3; ++i) {
        out->x[i] = x[i];
        out->y[i] = y[i];
        out->z[i] = z[i];
    }
    return std::isfinite(out->at[0]) && std::isfinite(out->at[1]) && std::isfinite(out->at[2]);
}

// How far a grip is from the scroll, anywhere along it (cm).
inline float GripDistance(const torsogadgets::Pose& pose, const float grip[3]) {
    float a[3], b[3];
    for (int i = 0; i < 3; ++i) {
        a[i] = pose.at[i] - kHalfLength * pose.z[i];
        b[i] = pose.at[i] + kHalfLength * pose.z[i];
    }
    return torsogadgets::DistanceToSegment(grip, a, b);
}

// ---------------------------------------------------------------------------------------
// The left grip on the scroll (the input thread).

struct GrabInput {
    bool grip = false;         // the player's left grip
    float distance = -1.0f;    // cm from the left grip to the scroll, -1 not known (stale)
    float gadgetCm = -1.0f;    // cm to the nearest torso gadget for that hand, -1 none
    bool busy = false;         // the left hand is the sword's, the bow's or holds a gadget
    float reach = kReachCm;
};

struct GrabOutput {
    bool took = false;     // the grip closed on the scroll now: open the map
    bool letGo = false;    // the grip opened now: the scroll goes back, close the map
    bool held = false;     // the scroll is in the left hand after this update
    bool nearby = false;    // a free left hand in reach (a light tick when it comes)
};

class Grab {
public:
    GrabOutput Update(const GrabInput& in) {
        GrabOutput out;
        if (held_) {
            if (!in.grip) {
                held_ = false;
                out.letGo = true;
            } else {
                out.held = true;
            }
            wasGrip_ = in.grip;
            return out;
        }
        // Nearest wins against the torso gadgets (the sticky bomb on his right chest).
        const bool inReach = in.distance >= 0.0f && in.distance <= in.reach &&
                             (in.gadgetCm < 0.0f || in.distance <= in.gadgetCm);
        out.nearby = inReach && !in.busy && !in.grip;
        // Only a grip that closes there: one already closed elsewhere (LB) takes nothing.
        if (in.grip && !wasGrip_ && inReach && !in.busy) {
            held_ = true;
            out.took = true;
            out.held = true;
        }
        wasGrip_ = in.grip;
        return out;
    }
    bool held() const { return held_; }
    void Reset() { held_ = wasGrip_ = false; }

private:
    bool held_ = false;
    bool wasGrip_ = false;
};

// What to press for the map. `screensUp`: the game's menu screens up now (GameMenuGame.h
// MenuScreens), -1 when they cannot be read.
enum class MapPress : uint8_t { None, Back, B };

inline const char* MapPressName(MapPress press) {
    switch (press) {
        case MapPress::None: return "nothing";
        case MapPress::Back: return "BACK (the map)";
        case MapPress::B: return "B (back to play)";
    }
    return "?";
}

// The scroll taken: the map, unless a screen is up already (the map or a menu).
inline MapPress OnTake(int screensUp) {
    return screensUp > 0 ? MapPress::None : MapPress::Back;
}

// The scroll let go: B while a screen is up; when they cannot be read, B only if the take
// pressed BACK (B in play is the crouch).
inline MapPress OnLetGo(int screensUp, bool opened) {
    if (screensUp > 0) return MapPress::B;
    if (screensUp < 0 && opened) return MapPress::B;
    return MapPress::None;
}

// ---------------------------------------------------------------------------------------
// The thumb rest at the quiver (map_scroll.txt `quiver`; the input thread).

inline constexpr uint64_t kRestMs = 300;

struct RestInput {
    uint64_t now = 0;
    bool inZone = false;    // the right hand at the quiver (BowGrips.h's reach), fresh
    int rest = -1;          // the right thumb down (ThumbSense.h DownOf: the rest, or the stick
                            // where there is none): -1 no sensor, 0 or 1
    bool trigger = false;   // the right trigger pressed at all
    bool grip = false;      // the right grip pressed at all
    bool buttons = false;   // A, B or the right stick's click
};

struct RestOutput {
    bool fire = false;       // the beat is complete: the map now (or closed)
    bool resting = false;    // counting
    bool cancelled = false;  // a press ended a count now
};

class RestBeat {
public:
    RestOutput Update(const RestInput& in) {
        RestOutput out;
        if (in.trigger || in.grip || in.buttons) {
            out.cancelled = since_ != 0;
            since_ = 0;
            blocked_ = true;  // until the thumb is lifted
            return out;
        }
        if (in.rest != 1) {
            since_ = 0;
            blocked_ = spent_ = false;
            return out;
        }
        if (!in.inZone || blocked_ || spent_) {
            since_ = 0;
            return out;
        }
        if (since_ == 0) {
            since_ = in.now == 0 ? 1 : in.now;
        }
        out.resting = true;
        if (in.now >= since_ && in.now - since_ >= kRestMs) {
            out.fire = true;
            spent_ = true;  // once per rest: lift the thumb for the next
            since_ = 0;
        }
        return out;
    }
    void Reset() {
        since_ = 0;
        blocked_ = spent_ = false;
    }

private:
    uint64_t since_ = 0;
    bool blocked_ = false;
    bool spent_ = false;
};

// The thumb's beat fired: the map when nothing is up, B when a screen is.
inline MapPress OnRest(int screensUp) {
    return screensUp > 0 ? MapPress::B : MapPress::Back;
}

}  // namespace tsv::mapscroll
