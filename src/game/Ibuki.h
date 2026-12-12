#pragma once

// Ibuki (息吹, "breath of life"): the karate breath, a skill that fills Ki (docs/IBUKI.md). The
// owner's design, 2026-12-11:
//
// > "For that hand-to-hand skill that we made where you have your hands by your ribs. Let's make
// > it so if you have your hands by your ribs and you just do grip and trigger, you can charge
// > your Ki fast. Like just make it like a pulse and make a circular wind pulse start from the
// > center of you and make it instant. ... And you can only do that when you're missing Ki."
// > "Make it so if you're holding a weapon, it doesn't do that, so that we don't cross our wires."
//
// Breathe in the storm; let it fill you.
//
// The pose: Raiken's rib chamber (Raiken.h: both fists closed, grip and trigger, each at its side
// of the ribs) with the thumbs OFF the thumb rests. Raiken is the same chamber with the thumbs ON
// them: the thumbs tell the two apart. Both hands free fists (the fist gate's "FREE FIST" and
// camera::HandFree: no katana, tanto, taken weapon, pole, gadget or rein in either hand); with
// anything in a hand it never fires. Held still `hold` seconds (0.2: a punch passing the ribs, or
// fists swinging back between punches, never holds still that long), it fires ONCE: Ki to full,
// a strong pulse in both hands, "Ibuki: Ki full", and a circular wind pulse from Jin outward.
// Not again until the pose is let go. Only when Ki is below its most: full, a light buzz and
// "Ibuki: Ki is full". No cooldown (the owner removed them all; balance is the owner's call).
//
// A controller without a thumb rest reads the sticks instead (ThumbSense.h, 2026-12-12): the
// thumbs off the sticks are Ibuki, resting on them Raiken. A controller with no thumb sensor at
// all (rest -1) cannot tell Ibuki from Raiken: there Ibuki is
// not offered by default (Raiken keeps the chamber, as before); ibuki.txt `nosensor` lets it fire
// there too (it then fires first, at 0.2 s, and Raiken's stance still begins at its own hold).
//
// Pure logic, no game or Windows code: tested in tests/ibuki_selftest.cpp. The game's side is
// IbukiGame.{h,cpp}: the pose on the XR thread (HeadTracking.cpp, beside Raiken's stance), the
// wind pulse on the game's thread (the blend).

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>

#include "game/Raiken.h"

namespace tsv::ibuki {

inline constexpr const char* kName = "Ibuki";
inline constexpr const char* kLore = "Breathe in the storm; let it fill you.";

// --- Settings (ibuki.txt) -------------------------------------------------------------------
//
// ibuki.txt: on while it is there (the mod ships it empty: ShippedDefaults.h), as raiken.txt;
// `off` in it turns it off too. Its words, one a line (any order):
//   hold <s>            the pose held still this long (0.2)
//   drift <cm>          ... each fist within this of where the hold began (6)
//   nosensor            fire on a controller with no thumb-rest sensor too (see above)
//   ring <0|1>          the grass pushed outward in a ring from Jin (1)
//   radius <m>          the ring grows to this (5)
//   time <s>            ... in this long (0.7)
//   points <n>          the ring's emitters (24)
//   wind <0|1>          the world's wind gusts and turns once round Jin (1)
//   wind_time <s>       the gust's length, rise and ease (1.5)
//   effect <name|hex>   the displacement psys to try first (up to 4; grass touch's after)
//   probe               the search logged in full

inline constexpr float kHoldDefault = 0.2f;
inline constexpr float kHoldLeast = 0.1f, kHoldMost = 2.0f;
inline constexpr float kDriftDefault = 6.0f;  // cm
inline constexpr float kDriftLeast = 1.0f, kDriftMost = 30.0f;
inline constexpr float kRadiusDefault = 500.0f;  // cm
inline constexpr float kRadiusLeast = 100.0f, kRadiusMost = 1500.0f;
inline constexpr float kRingStart = 40.0f;  // cm from Jin as it begins
inline constexpr float kRingHeight = 15.0f;  // cm above his feet
inline constexpr uint64_t kTimeDefaultMs = 700;
inline constexpr uint64_t kWindTimeDefaultMs = 1500;
inline constexpr int kPointsDefault = 24;
inline constexpr int kMostPoints = 48;
inline constexpr int kMostEffects = 4;
// The wind's peak (MushinWind.h Push's words): the game's speed times this, at least `least`,
// its gusts times `gust`.
inline constexpr float kWindSpeed = 5.0f, kWindLeast = 8.0f, kWindGust = 2.0f;

struct Settings {
    bool on = true;
    uint64_t holdMs = static_cast<uint64_t>(kHoldDefault * 1000.0f + 0.5f);
    float drift = kDriftDefault;
    bool noSensor = false;
    bool ring = true;
    float radius = kRadiusDefault;
    uint64_t timeMs = kTimeDefaultMs;
    int points = kPointsDefault;
    bool wind = true;
    uint64_t windMs = kWindTimeDefaultMs;
    uint64_t effect[kMostEffects] = {};
    int effects = 0;
    bool probe = false;
    int badLines = 0;
    std::string firstBad;
};

// ibuki.txt's text (`exists` false: no file: off).
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    if (!exists) {
        s.on = false;
        return s;
    }
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream in(line);
        std::string w[3];
        int n = 0;
        while (n < 3 && in >> w[n]) ++n;
        if (n == 0) continue;
        for (char& c : w[0]) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        bool ok = false;
        double a = 0.0;
        if (n == 1) {
            if (w[0] == "off") s.on = false, ok = true;
            else if (w[0] == "on") s.on = true, ok = true;
            else if (w[0] == "nosensor") s.noSensor = true, ok = true;
            else if (w[0] == "probe") s.probe = true, ok = true;
        } else if (n == 2) {
            if (w[0] == "effect") {
                uint64_t h = 0;
                if (s.effects < kMostEffects && raiken::detail::NameOrHex(w[1], &h)) {
                    s.effect[s.effects++] = h;
                    ok = true;
                }
            } else if (w[0] == "ring") {
                ok = raiken::detail::Flag(w[1], &s.ring);
            } else if (w[0] == "wind") {
                ok = raiken::detail::Flag(w[1], &s.wind);
            } else if (w[0] == "nosensor") {
                ok = raiken::detail::Flag(w[1], &s.noSensor);
            } else if (raiken::detail::Number(w[1], &a)) {
                if (w[0] == "hold" && a >= kHoldLeast && a <= kHoldMost) {
                    s.holdMs = static_cast<uint64_t>(a * 1000.0 + 0.5), ok = true;
                } else if (w[0] == "drift" && a >= kDriftLeast && a <= kDriftMost) {
                    s.drift = static_cast<float>(a), ok = true;
                } else if (w[0] == "radius" && a * 100.0 >= kRadiusLeast && a * 100.0 <= kRadiusMost) {
                    s.radius = static_cast<float>(a * 100.0), ok = true;
                } else if (w[0] == "time" && a >= 0.2 && a <= 5.0) {
                    s.timeMs = static_cast<uint64_t>(a * 1000.0 + 0.5), ok = true;
                } else if (w[0] == "wind_time" && a >= 0.3 && a <= 10.0) {
                    s.windMs = static_cast<uint64_t>(a * 1000.0 + 0.5), ok = true;
                } else if (w[0] == "points" && a >= 4.0 && a <= kMostPoints && a == std::floor(a)) {
                    s.points = static_cast<int>(a), ok = true;
                }
            }
        }
        if (!ok) {
            if (s.badLines == 0) s.firstBad = line;
            ++s.badLines;
        }
    }
    return s;
}

// --- The pose --------------------------------------------------------------------------------

// Why the pose is not made (the first that fails).
enum class Miss : uint8_t { None, NotTracked, NotFists, NotFree, NoSensor, ThumbOnRest, Forward, Side, Below };

inline const char* MissName(Miss m) {
    switch (m) {
        case Miss::None: return "made";
        case Miss::NotTracked: return "the head or a hand not tracked";
        case Miss::NotFists: return "not both fists (grip and trigger)";
        case Miss::NotFree: return "a hand holds something";
        case Miss::NoSensor: return "no thumb-rest sensor (ibuki.txt nosensor)";
        case Miss::ThumbOnRest: return "a thumb on its thumb rest or stick (that is Raiken's stance)";
        case Miss::Forward: return "a fist too far ahead or behind";
        case Miss::Side: return "a fist not at its side of the ribs";
        case Miss::Below: return "a fist too high or too low";
    }
    return "?";
}

// The pose in one image: Raiken's input (Raiken.h PoseInput: the head, the hands, grips,
// triggers, `free` and the thumb rests) and Raiken's rib ranges (`chamber`: raiken.txt's, scaled
// by in.scale for the player's height). `place` gets each fist's place (cm) once tracked.
inline Miss Check(const Settings& s, const raiken::Settings& chamber, const raiken::PoseInput& in,
                  raiken::Place place[2]) {
    if (!in.headValid || !in.handValid[0] || !in.handValid[1]) return Miss::NotTracked;
    for (int side = 0; side < 2; ++side) {
        if (!(in.grip[side] >= raiken::kFist && in.trigger[side] >= raiken::kFist)) return Miss::NotFists;
    }
    if (!in.free[0] || !in.free[1]) return Miss::NotFree;
    for (int side = 0; side < 2; ++side) {
        // Off the thumb rest, or, on a controller without one, off the stick (ThumbSense.h).
        const int on = in.thumbOn[side] >= -1 ? in.thumbOn[side] : in.rest[side];
        if (on < 0 && !s.noSensor) return Miss::NoSensor;
        if (on > 0) return Miss::ThumbOnRest;
    }
    const float k = std::isfinite(in.scale) && in.scale > 0.0f ? in.scale : 1.0f;
    for (int side = 0; side < 2; ++side) {
        place[side] = raiken::PlaceOf(in, side);
        if (!chamber.forward.In(place[side].forward, k)) return Miss::Forward;
        if (!chamber.side.In(place[side].side, k)) return Miss::Side;
        if (!chamber.below.In(place[side].below, k)) return Miss::Below;
    }
    return Miss::None;
}

struct PoseOut {
    bool fire = false;     // held still its time: the breath now (once a hold)
    bool holding = false;  // in the pose now
    bool began = false;    // the pose was taken this image
    bool moved = false;    // a fist drifted: the hold began again where it is
    Miss miss = Miss::None;
    uint64_t heldMs = 0;
    raiken::Place place[2];
};

// The pose's beat: fires once when held still `hold`; then not again until it is let go.
class Pose {
public:
    PoseOut Update(const Settings& s, const raiken::Settings& chamber, const raiken::PoseInput& in) {
        PoseOut out;
        out.miss = s.on ? Check(s, chamber, in, out.place) : Miss::NotTracked;
        if (out.miss != Miss::None) {
            held_ = fired_ = false;
            return out;
        }
        if (!held_) {
            held_ = true;
            fired_ = false;
            Mark(in);
            out.began = true;
        } else if (!fired_) {
            // Still: each fist within `drift` of where the hold began, else it begins again there.
            for (int side = 0; side < 2 && !out.moved; ++side) {
                float d2 = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const float d = (in.hand[side][k] - at_[side][k]) * 100.0f;
                    d2 += d * d;
                }
                out.moved = !(d2 <= s.drift * s.drift);
            }
            if (out.moved) Mark(in);
        }
        out.holding = true;
        out.heldMs = in.now - since_;
        if (!fired_ && out.heldMs >= s.holdMs) {
            fired_ = true;
            out.fire = true;
        }
        return out;
    }
    bool held() const { return held_; }

private:
    void Mark(const raiken::PoseInput& in) {
        since_ = in.now;
        for (int side = 0; side < 2; ++side) {
            for (int k = 0; k < 3; ++k) at_[side][k] = in.hand[side][k];
        }
    }
    bool held_ = false;
    bool fired_ = false;
    uint64_t since_ = 0;
    float at_[2][3] = {};
};

// --- The breath's rule ----------------------------------------------------------------------

enum class Breath : uint8_t { Fill, Full, KiOff };

// Ki below its most: Fill. At its most (within Ki.h's slack): Full (refused, a light buzz).
// ki.txt `off` (the game's Resolve): nothing to fill.
inline Breath Decide(bool kiOn, float have, float most) {
    if (!kiOn) return Breath::KiOff;
    if (!std::isfinite(have) || !std::isfinite(most)) return Breath::Full;
    return have + 1e-3f < most ? Breath::Fill : Breath::Full;
}

// --- The wind pulse -------------------------------------------------------------------------

// The ring's radius (cm) `ms` after the breath: fast out, slowing (an ease-out), kRingStart to
// `radius`; past `timeMs` the ring is over (-1).
inline float RingRadius(uint64_t ms, const Settings& s) {
    if (ms >= s.timeMs || s.timeMs == 0) return -1.0f;
    const float t = static_cast<float>(ms) / static_cast<float>(s.timeMs);
    const float e = 1.0f - (1.0f - t) * (1.0f - t);
    return kRingStart + (s.radius - kRingStart) * e;
}

// The `k`-th of `n` emitters on a ring of `r` cm, in Jin's own frame (cm, Z up), w 1.
inline void RingPlace(int k, int n, float r, float out[4]) {
    const float a = 2.0f * 3.14159265f * static_cast<float>(k) / static_cast<float>(n > 0 ? n : 1);
    out[0] = std::cos(a) * r;
    out[1] = std::sin(a) * r;
    out[2] = kRingHeight;
    out[3] = 1.0f;
}

// The wind's weight 0..1 `ms` after the breath: up in the first fifth, then easing to 0 at
// `windMs`; and its way, one whole turn round Jin over the gust (radians from `from`).
inline float WindWeight(uint64_t ms, const Settings& s) {
    if (ms >= s.windMs || s.windMs == 0) return 0.0f;
    const float t = static_cast<float>(ms) / static_cast<float>(s.windMs);
    if (t < 0.2f) return t / 0.2f;
    const float e = (1.0f - t) / 0.8f;
    return e * e;
}
inline float WindWay(uint64_t ms, const Settings& s, float from) {
    const float t = s.windMs ? static_cast<float>(ms) / static_cast<float>(s.windMs) : 1.0f;
    return from + 2.0f * 3.14159265f * (t > 1.0f ? 1.0f : t);
}

}  // namespace tsv::ibuki
