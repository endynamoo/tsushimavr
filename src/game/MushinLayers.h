#pragma once

// Mushin's layers (mushin_layers.txt, docs/MUSHIN.md "Layers"): which of the game's systems are
// slowed with the world in Mushin's focus and which keep real time. The owner (bout 206): "for
// mushin then we need layers of exclusion or inclusion and we need to separate the wind and Jin
// from everything." No game or Windows code here: the table, its words and the decisions are
// tested on their own (mushin_layers_selftest); MushinLayers.cpp puts them in the game.
//
// How the slowed time reaches a system [static, build v1053.9.1110.1020]. The game's clock
// (+0x149EDF0, stepped by +0x56EE80) keeps five channels of {int ticks, float dt, float frac,
// float scale}: the game's (dt +0x149EDF8), B (+0x149EE08), real (+0x149EE18, slot 0 only), D
// (+0x149EE28) and E (+0x149EE38). The focus slot (3, 1 or 5) is in every channel but the real
// one, so each system that steps by a channel's dt is slowed. A layer is given real time the
// way Jin is: its time step is multiplied by 1/scale (the inverse of what the focus slot holds),
// at the one place it reads its dt, only while Mushin's focus runs.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace tsv::mushinlayers {

enum Layer : int {
    kJin = 0,      // Jin's animation and moves (the game's time dilation on him)
    kWind,         // the world's wind and the vegetation: the wind's time, the gusts' travel
    kLeaves,       // the leaves and the wind's particles
    kParticles,    // every other particle and effect
    kCloth,        // cloth, hair and banners
    kWeather,      // the weather, the clouds and the time of day
    kAudio,        // the sounds' pitch
    kEnemies,      // the enemies (their animation, moves and minds)
    kProjectiles,  // arrows and thrown things in flight
    kCount
};

inline constexpr const char* kNames[kCount] = {"jin",     "wind",  "leaves",
                                               "particles", "cloth", "weather",
                                               "audio",   "enemies", "projectiles"};

enum class Mode : uint8_t { Slow, Real };

// The owner's defaults: Jin, the wind and the leaves keep real time; the rest is slowed.
inline constexpr Mode kDefaults[kCount] = {Mode::Real, Mode::Real, Mode::Real,
                                           Mode::Slow, Mode::Slow, Mode::Slow,
                                           Mode::Slow, Mode::Slow, Mode::Slow};

inline const char* ModeName(Mode m) { return m == Mode::Real ? "real" : "slow"; }

// Other words for a layer, as a player may write it.
inline int LayerOf(const std::string& w) {
    for (int i = 0; i < kCount; ++i) {
        if (w == kNames[i]) return i;
    }
    if (w == "vegetation" || w == "grass" || w == "trees") return kWind;
    if (w == "leaf" || w == "debris") return kLeaves;
    if (w == "vfx" || w == "effects") return kParticles;
    if (w == "hair" || w == "banners" || w == "flags") return kCloth;
    if (w == "clouds" || w == "sky") return kWeather;
    if (w == "sound" || w == "pitch") return kAudio;
    if (w == "enemy") return kEnemies;
    if (w == "arrows") return kProjectiles;
    return -1;
}

// Momentum (the owner, bout 209: "make it so the longer you keep advancing the faster you
// get"): in Mushin's focus, while Jin keeps advancing the same way his speed factor rises from
// his real speed to `cap` times it over `seconds`, and drops back fast when he stops or turns.
inline constexpr float kMomentumCapDefault = 1.8f;
inline constexpr float kMomentumCapMost = 3.0f;
inline constexpr float kMomentumSecondsDefault = 3.0f;
inline constexpr float kMomentumSecondsLeast = 0.2f;
inline constexpr float kMomentumSecondsMost = 30.0f;

struct Table {
    Mode mode[kCount] = {kDefaults[0], kDefaults[1], kDefaults[2], kDefaults[3], kDefaults[4],
                         kDefaults[5], kDefaults[6], kDefaults[7], kDefaults[8]};
    float momentumCap = kMomentumCapDefault;  // 1: no momentum ("momentum 0")
    float momentumSeconds = kMomentumSecondsDefault;
    float dashLift = 5.0f;  // cm over the ground in the strike's dash ("dash lift <cm>"; 0 off)
    bool set[kCount] = {};  // named in the file
    int bad = 0;            // lines not understood
    std::string firstBad;   // the first of them, for the log
    bool off = false;       // "off": every layer slowed with the world (Jin too)
};

inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

// One line per layer: "<layer> slow|real" ("wind real", "audio slow"); '#' starts a comment;
// blank lines are skipped; "off" alone: every layer slow (the focus slows everything, as before
// the layers). A line not understood is counted and left out. No file: the defaults.
inline Table Parse(bool exists, const std::string& text) {
    Table t;
    if (!exists) return t;
    size_t at = 0;
    int lines = 0;
    while (at <= text.size() && lines < 200) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        ++lines;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::string words[3];
        int count = 0;
        std::string word;
        for (size_t i = 0; i <= line.size(); ++i) {
            const char ch = i < line.size() ? line[i] : ' ';
            if (ch == ' ' || ch == '\t' || ch == '\r' || ch == ',' || ch == ':' || ch == '=') {
                if (!word.empty()) {
                    if (count < 3) words[count] = Lower(word);
                    ++count;
                    word.clear();
                }
            } else {
                word += ch;
            }
        }
        if (count == 0) continue;
        if (count == 1 && words[0] == "off") {
            t.off = true;
            continue;
        }
        if (words[0] == "dash") {
            // "dash lift <cm>" (0 to 30; 0 off), "dash lift off".
            char* end = nullptr;
            const double cm = count == 3 && words[1] == "lift" && words[2] != "off"
                                  ? std::strtod(words[2].c_str(), &end)
                                  : -1.0;
            if (count == 3 && words[1] == "lift" && words[2] == "off") {
                t.dashLift = 0.0f;
            } else if (end && !*end && cm >= 0.0 && cm <= 30.0) {
                t.dashLift = static_cast<float>(cm);
            } else if (t.bad++ == 0) {
                t.firstBad = line;
            }
            continue;
        }
        if (words[0] == "momentum") {
            // "momentum <cap> <seconds>", "momentum 0" or "momentum off": none.
            if (count == 2 && (words[1] == "0" || words[1] == "off")) {
                t.momentumCap = 1.0f;
                continue;
            }
            char* end1 = nullptr;
            char* end2 = nullptr;
            const double cap = count == 3 ? std::strtod(words[1].c_str(), &end1) : 0.0;
            const double sec = count == 3 ? std::strtod(words[2].c_str(), &end2) : 0.0;
            if (count == 3 && end1 && !*end1 && end2 && !*end2 && cap >= 1.0 &&
                cap <= kMomentumCapMost && sec >= kMomentumSecondsLeast &&
                sec <= kMomentumSecondsMost) {
                t.momentumCap = static_cast<float>(cap);
                t.momentumSeconds = static_cast<float>(sec);
            } else if (t.bad++ == 0) {
                t.firstBad = line;
            }
            continue;
        }
        const int layer = count == 2 ? LayerOf(words[0]) : -1;
        const bool real = count == 2 && words[1] == "real";
        const bool slow = count == 2 && words[1] == "slow";
        if (layer < 0 || (!real && !slow)) {
            if (t.bad++ == 0) t.firstBad = line;
            continue;
        }
        t.mode[layer] = real ? Mode::Real : Mode::Slow;
        t.set[layer] = true;
    }
    if (t.off) {
        for (Mode& m : t.mode) m = Mode::Slow;
    }
    return t;
}

// --- The decisions ------------------------------------------------------------------------------

inline constexpr float kMostFactor = 20.0f;  // the least `slow` (0.05) escaped in full

// A layer's time step is multiplied by this while the focus slot holds `scale` for Mushin: real
// time is 1/scale (as Jin's), never under 1 or over kMostFactor; slowed is 1. Not in a focus
// (scale 1, or the standoff's) it is always 1.
inline float Factor(Mode mode, float scale) {
    if (mode != Mode::Real || !std::isfinite(scale) || !(scale > 0.0f) || !(scale < 1.0f)) {
        return 1.0f;
    }
    const float f = 1.0f / scale;
    return f > kMostFactor ? kMostFactor : f;
}

// A time step `dt` (the game's, read by the layer's system) multiplied by `factor`, kept sane:
// a dt that is not a number or not positive is left as the game's.
inline float Scaled(float dt, float factor) {
    if (!std::isfinite(dt) || !(dt > 0.0f) || !std::isfinite(factor) || !(factor > 1.0f)) {
        return dt;
    }
    const float out = dt * factor;
    return std::isfinite(out) ? out : dt;
}

// A cloth's factor: the cloth layer's, or Jin's for his own cloth (his time object is the
// owner's), whichever is more; none for a cloth already on real time (its dt is the real one).
inline float ClothFactor(float cloth, float jin, bool isJin, float dt, float realDt) {
    if (dt == realDt) return 1.0f;
    const float f = isJin && jin > cloth ? jin : cloth;
    return f > 1.0f && std::isfinite(f) ? f : 1.0f;
}

// --- Jin's travel (bout 209: "Jin needs to be in the same layer as the wind, he's being slowed
// down") ----------------------------------------------------------------------------------------
//
// The game's dilation on Jin speeds his animation; his steps through the world (the entity move
// +0x93FA80, the step +0x220 - +0x120) are sometimes at real speed with it and sometimes slowed
// (PathJudge below). In the move's hook (RoomMove.cpp) the game's own step is made `travel` times
// longer: 1/scale for a slowed step, times the momentum. Only on foot and free of the game's
// pairs, finishers and the mod's pulls (those are the game's or real time already); never
// faster than kTravelMost.

inline constexpr float kTravelMost = 3000.0f;  // cm/s in real time, one step

// The game's step (cm, X and Y) made `travel` times longer, in place, held to kTravelMost over
// `dt` real seconds. Returns the multiplier used.
inline float Travel(float step[2], float travel, float dt) {
    if (!(travel > 1.0f) || !std::isfinite(travel) || !(dt > 0.0f) || dt > 0.25f) return 1.0f;
    const float len = std::sqrt(step[0] * step[0] + step[1] * step[1]);
    if (!std::isfinite(len) || !(len > 0.0f)) return 1.0f;
    float k = travel;
    const float most = kTravelMost * dt / len;
    if (k > most) k = most > 1.0f ? most : 1.0f;
    step[0] *= k;
    step[1] *= k;
    return k;
}

// --- Which path moved him: dilated or slowed (bouts 211 to 213) ---------------------------------
//
// The game moves Jin by two paths. In bout 211 his steps were already at real speed with the
// game's dilation on him (173 cm/s of real time at a walk: the stretch by 1/scale sent him at
// 17 to 22 m/s); in bout 213, with the same x10 dilation, they were slowed (26 to 43 cm/s of real
// time: "speed completely gone"). Most likely one is his animation's root motion (the dilation
// speeds it) and one the controller's velocity times the slowed dt (it does not); which one plays
// when (the combat stance, the sword drawn) is not known statically, so each step is judged.
//
// The judge: his speed in the game's own time (the step over the game's dt, that is his real-
// time speed times 1/scale). A slowed step is his natural speed there: never over kNativeMost
// (his run, about 750 cm/s in bout 212, a dodge a little more). A dilated one is 1/scale times
// that: at x10 a 100 cm/s walk is 1000. The game's velocity (+0x200, cm/s in its time) votes
// too: over kNativeMost is dilated. It errs to the safe side: Dilated (no stretch) within
// kPathQuick of any sign of it, and from standing; Slowed only after kPathSure of slowed walking
// steps (at least kPathWalk in the game's time). Standing for kPathForget forgets the verdict.
inline constexpr float kNativeMost = 900.0f;  // cm/s in the game's time
inline constexpr float kPathLower = 0.7f;     // slowed under kNativeMost x this (hysteresis)
inline constexpr float kPathWalk = 150.0f;    // cm/s in the game's time: walking, to be judged slowed
inline constexpr float kPathStand = 30.0f;    // cm/s in the game's time: standing, not judged
inline constexpr float kPathQuick = 0.05f;    // s of a dilated sign to stop stretching
inline constexpr float kPathSure = 0.3f;      // s of slowed walking to start stretching
inline constexpr float kPathForget = 0.5f;    // s standing to forget the verdict
inline constexpr float kPathWindow = 0.1f;    // s, the speed's window

enum class Path : uint8_t { Unknown, Dilated, Slowed };

inline const char* PathName(Path p) {
    return p == Path::Dilated ? "dilated" : p == Path::Slowed ? "slowed" : "not judged yet";
}

class PathJudge {
public:
    // `step`: the game's own step this update (cm, X and Y); `velocity`: the game's velocity
    // (+0x200, X and Y, cm/s in its time; zeros if unknown); `dt`: real seconds; `scale`: the
    // focus's (0 to 1). Returns the verdict for this step.
    Path Update(const float step[2], const float velocity[2], float dt, float scale) {
        if (!(dt > 0.0f) || dt > 0.25f || !(scale > 0.0f) || !(scale < 1.0f) ||
            !std::isfinite(step[0]) || !std::isfinite(step[1])) {
            return path_;
        }
        const float keep = std::exp(-dt / kPathWindow);
        moved_ = moved_ * keep + std::sqrt(step[0] * step[0] + step[1] * step[1]);
        time_ = time_ * keep + dt;
        gameSpeed_ = time_ > 1e-4f ? moved_ / time_ / scale : 0.0f;
        float v = 0.0f;
        if (std::isfinite(velocity[0]) && std::isfinite(velocity[1])) {
            v = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1]);
        }
        velocity_ = v;
        if (gameSpeed_ < kPathStand && !(v > kNativeMost)) {
            standing_ += dt;
            dilatedFor_ = slowedFor_ = 0.0f;
            if (standing_ >= kPathForget) path_ = Path::Unknown;
            return path_;
        }
        standing_ = 0.0f;
        const bool dilated = gameSpeed_ > kNativeMost || v > kNativeMost;
        const bool slowed = !dilated && gameSpeed_ >= kPathWalk &&
                            gameSpeed_ < kNativeMost * kPathLower && v < kNativeMost * kPathLower;
        dilatedFor_ = dilated ? dilatedFor_ + dt : 0.0f;
        slowedFor_ = slowed ? slowedFor_ + dt : 0.0f;
        if (dilatedFor_ >= kPathQuick) {
            path_ = Path::Dilated;
        } else if (slowedFor_ >= kPathSure) {
            path_ = Path::Slowed;
        }
        return path_;
    }

    void Reset() {
        path_ = Path::Unknown;
        moved_ = time_ = gameSpeed_ = velocity_ = 0.0f;
        dilatedFor_ = slowedFor_ = standing_ = 0.0f;
    }

    Path path() const { return path_; }
    float gameSpeed() const { return gameSpeed_; }  // cm/s in the game's time, over the window
    float velocity() const { return velocity_; }    // the game's, cm/s, last

private:
    Path path_ = Path::Unknown;
    float moved_ = 0.0f;
    float time_ = 0.0f;
    float gameSpeed_ = 0.0f;
    float velocity_ = 0.0f;
    float dilatedFor_ = 0.0f;
    float slowedFor_ = 0.0f;
    float standing_ = 0.0f;
};

// The stretch for a step on `path`: 1/scale (`real`) when it was slowed, else 1; the momentum on
// top either way.
inline float PathStretch(Path path, float real, float momentum) {
    const float m = momentum > 1.0f && std::isfinite(momentum) ? momentum : 1.0f;
    const float r = path == Path::Slowed && real > 1.0f && std::isfinite(real) ? real : 1.0f;
    return r * m;
}

// --- The strike dash's clearance (the owner, after bout 213) -------------------------------------
//
// "When travelling in Mushin with sword strikes, use a raycast to keep Jin a little bit above
// the ground so it looks more like he's running", and then: "he shouldn't look like he's
// leaping". So no arc: while the strike's dash pulls him (the finisher pull, the standoff's dash
// chain, the dive strike's), his height follows the ground under him (the mod's ground ray, cast
// by the camera update at him and a little ahead, the higher of the two) plus `dash lift` cm,
// eased in and out over kLiftEase. Out of the dash, and once the pull is done (the strike's move
// has him), the height is the game's.
inline constexpr float kDashLiftDefault = 5.0f;  // cm
inline constexpr float kDashLiftMost = 30.0f;
inline constexpr float kLiftEase = 0.1f;          // s, in and out
inline constexpr float kLiftSane = 100.0f;        // cm: a ground further from the game's is not his
inline constexpr float kLiftAhead = 25.0f;        // cm ahead along the dash, the second ray
inline constexpr uint64_t kGroundFreshMs = 100;   // the ray's answer, at most this old

// The ease: `weight` (0 to 1) toward 1 while dashing, toward 0 otherwise, over kLiftEase.
inline float LiftWeight(float weight, bool dashing, float dt) {
    if (!(dt > 0.0f) || dt > 0.25f || !std::isfinite(weight)) return dashing ? weight : 0.0f;
    const float step = dt / kLiftEase;
    weight += dashing ? step : -step;
    return weight < 0.0f ? 0.0f : weight > 1.0f ? 1.0f : weight;
}

// His height this frame: the game's `gameZ` blended by `weight` toward the ground `groundZ`
// plus `lift`. A ground far from the game's height (another floor, a ray through a bridge) or
// not a number leaves the game's.
inline float DashZ(float gameZ, float groundZ, float lift, float weight) {
    if (!std::isfinite(gameZ) || !std::isfinite(groundZ) || !std::isfinite(lift) ||
        !(weight > 0.0f) || std::fabs(groundZ - gameZ) > kLiftSane) {
        return gameZ;
    }
    const float w = weight > 1.0f ? 1.0f : weight;
    return gameZ + (groundZ + lift - gameZ) * w;
}

// The momentum's ramp: up from 1 to `cap` over `seconds` of steady advance (smooth at both
// ends), down to 1 within kMomentumDrop when he stops or turns hard; held while he slows a
// little or bends gently. Advance is judged on his travel in real time (the stick's or room
// scale's), over a short window, so a game that moves him only every other frame still counts.
inline constexpr float kAdvanceLeast = 100.0f;  // cm/s: advancing at or over this
inline constexpr float kStopUnder = 50.0f;      // cm/s: stopped under this
inline constexpr float kTurnHold = 0.707f;      // cos 45 deg: the same way
inline constexpr float kTurnHard = 0.5f;        // cos 60 deg: a hard turn
inline constexpr float kStraight = 0.966f;      // cos 15 deg: straight enough to build
inline constexpr float kTurnBleedFrom = 15.0f;  // deg/s: turning faster than this bleeds it
inline constexpr float kTurnBleedAll = 90.0f;   // deg/s: turning this fast loses it all in 1 s
inline constexpr float kMomentumDrop = 0.3f;    // s, from full back to 1
inline constexpr float kMoveWindow = 0.1f;      // s, the speed's and the way's window
inline constexpr float kHeadingWindow = 0.6f;   // s, the heading he keeps

enum class Ramp : uint8_t { Off, Building, Holding, Dropping };

class Momentum {
public:
    // `move`: his travel this update (cm, X and Y, real); `dt` real s; `on`: in Mushin's focus
    // with the jin layer real. Returns the factor (1 to cap).
    float Update(const float move[2], float dt, bool on, float cap, float seconds) {
        if (!on || !(cap > 1.0f) || !(seconds > 0.0f)) {
            Reset();
            return factor_;
        }
        if (!(dt > 0.0f) || dt > 0.25f || !std::isfinite(move[0]) || !std::isfinite(move[1])) {
            return factor_;  // a pause or a load: as it was
        }
        const float keep = std::exp(-dt / kMoveWindow);
        sum_[0] = sum_[0] * keep + move[0];
        sum_[1] = sum_[1] * keep + move[1];
        time_ = time_ * keep + dt;
        const float len = std::sqrt(sum_[0] * sum_[0] + sum_[1] * sum_[1]);
        speed_ = time_ > 1e-4f ? len / time_ : 0.0f;
        float way[2] = {0.0f, 0.0f};
        if (len > 1e-3f) {
            way[0] = sum_[0] / len;
            way[1] = sum_[1] / len;
        }
        const float hl = std::sqrt(heading_[0] * heading_[0] + heading_[1] * heading_[1]);
        const float along =
            hl > 1e-3f ? (way[0] * heading_[0] + way[1] * heading_[1]) / hl : 1.0f;
        // How fast his way turns (deg/s), from the last update's way (the owner, bout 212: any
        // turn loses momentum; only running straight raises it).
        float turnRate = 0.0f;
        if (len > 1e-3f && (prevWay_[0] != 0.0f || prevWay_[1] != 0.0f)) {
            float c = way[0] * prevWay_[0] + way[1] * prevWay_[1];
            c = c > 1.0f ? 1.0f : (c < -1.0f ? -1.0f : c);
            turnRate = std::acos(c) * 57.2957795f / dt;
        }
        if (len > 1e-3f) {
            prevWay_[0] = way[0];
            prevWay_[1] = way[1];
        }
        if (len > 1e-3f) {
            const float h = 1.0f - std::exp(-dt / kHeadingWindow);
            heading_[0] += (way[0] - heading_[0]) * h;
            heading_[1] += (way[1] - heading_[1]) * h;
        }
        if (speed_ < kStopUnder || along < kTurnHard) {
            ramp_ = Ramp::Dropping;
            t_ -= dt * seconds / kMomentumDrop;
            if (t_ <= 0.0f) {
                t_ = 0.0f;
                // A hard turn: his new way is the heading now.
                if (along < kTurnHard && len > 1e-3f) {
                    heading_[0] = way[0];
                    heading_[1] = way[1];
                }
            }
        } else if (turnRate > kTurnBleedFrom) {
            // Turning bleeds it: kTurnBleedAll deg/s loses all of it in one second.
            ramp_ = Ramp::Dropping;
            t_ -= dt * seconds * (turnRate / kTurnBleedAll);
            if (t_ < 0.0f) t_ = 0.0f;
        } else if (speed_ >= kAdvanceLeast && along >= kStraight) {
            ramp_ = Ramp::Building;
            t_ += dt;
            if (t_ > seconds) t_ = seconds;
        } else {
            ramp_ = Ramp::Holding;
        }
        const float x = t_ / seconds;
        const float s = x * x * (3.0f - 2.0f * x);
        factor_ = 1.0f + (cap - 1.0f) * s;
        return factor_;
    }

    void Reset() {
        factor_ = 1.0f;
        t_ = 0.0f;
        sum_[0] = sum_[1] = 0.0f;
        heading_[0] = heading_[1] = 0.0f;
        prevWay_[0] = prevWay_[1] = 0.0f;
        time_ = speed_ = 0.0f;
        ramp_ = Ramp::Off;
    }

    float factor() const { return factor_; }
    float speed() const { return speed_; }  // cm/s, real, over kMoveWindow
    float advanced() const { return t_; }   // s of steady advance it holds
    Ramp ramp() const { return ramp_; }

private:
    float factor_ = 1.0f;
    float t_ = 0.0f;
    float sum_[2] = {};
    float heading_[2] = {};
    float prevWay_[2] = {};
    float time_ = 0.0f;
    float speed_ = 0.0f;
    Ramp ramp_ = Ramp::Off;
};

// The momentum for Jin's dilation, in steps of 0.1 (each change re-adds it in the game).
inline float MomentumStep(float factor) {
    if (!(factor > 1.0f) || !std::isfinite(factor)) return 1.0f;
    return std::floor(factor * 10.0f + 0.5f) / 10.0f;
}

// What the mod can do for each layer in this build (found statically; docs/MUSHIN.md).
enum class Support : uint8_t {
    Separated,  // its own time step is found: real time is given there
    Partly,     // separated where noted, the rest follows the world
    NotYet,     // not separable yet (the reason is logged)
};

struct LayerInfo {
    Support support;
    const char* how;  // how real time is given, or why it cannot be yet
};

// What a layer does this time, for the log and the hooks.
enum class State : uint8_t {
    Slow,         // slowed with the world (the table says so)
    Real,         // real time, its hook(s) in
    NotSeparable, // the table asks real time, but it cannot be separated yet
    NoHook,       // the table asks real time, but its hook's bytes differ (another build)
};

inline State Decide(Mode mode, Support support, bool hooked) {
    if (mode != Mode::Real) return State::Slow;
    if (support == Support::NotYet) return State::NotSeparable;
    return hooked ? State::Real : State::NoHook;
}

// --- Where each layer's time is read [static, build v1053.9.1110.1020] --------------------------

inline constexpr uintptr_t kClock = 0x149EDF0;
inline constexpr uintptr_t kRealDt = 0x28;  // the real channel's dt, in the clock

// A site is a place where a layer's system has its time step (or its time scale) in an xmm
// register. The mid hook multiplies that register's low float by the layer's factor (1/scale in
// Mushin's focus, else 1): the system then runs at real time while the world is slowed. The 16
// bytes at `check` are compared first; on a mismatch the site is not hooked and the layer stays
// slowed (logged).
enum class SiteKind : uint8_t {
    Load,   // `check` loads a clock channel's dt (movss xmm, [rip+...]); `hook` is the next
            // instruction
    Scale,  // `check` is `mulss xmm0, xmm7` with the game channel's scale in xmm0; hooked there
    Join,   // `check` loads channel E's dt, then `jmp short` to `hook`, where the other path's
            // dt (the owner's own channel, +0x9B9BE0) joins it; a real dt is not scaled there
};

struct Site {
    int layer;
    SiteKind kind;
    uintptr_t check;    // the bytes compared, from here
    uint8_t bytes[16];
    uintptr_t hook;     // the mid hook's place
    int xmm;            // the register scaled
    const char* what;
};

inline constexpr Site kSites[] = {
    // The world's wind (+0x65C0E0, on the wind state +0x14AD970, each frame): `movss xmm11,
    // [E dt]` (the clock's channel E, +0x149EE38). That one dt steps the wind's time (+0x1E0, the
    // vegetation's sway: the constants +0x5678B0 hand it to the shaders at +8), the gusts' time
    // (+0x1E4, at +0xC), the gust map's offset (+0x1C0: speed x GUST_TRAVEL_SPEED x dt along
    // WIND_DIRECTION) and the high-frequency gust map's (+0x1D0).
    {kWind, SiteKind::Load, 0x65C2D9,
     {0xF3, 0x44, 0x0F, 0x10, 0x1D, 0x56, 0x2B, 0xE4, 0x00, 0x40, 0x32, 0xED, 0xF3, 0x0F, 0x10,
      0x0D},
     0x65C2E2, 11, "the wind's own clock (its time, the gusts' time, the gust maps' travel)"},
    // The same function's other branch, taken while one of the environment's values 128 to 131
    // (WIND_TIME_OVERRIDE, GUST_TIME_OVERRIDE, GUST_OFFSET_OVERRIDE, GUST_OFFSET_HIGH_FREQ_
    // OVERRIDE) is set: the high-frequency gusts' travel there.
    {kWind, SiteKind::Load, 0x65C3B5,
     {0xF3, 0x44, 0x0F, 0x10, 0x1D, 0x7A, 0x2A, 0xE4, 0x00, 0x48, 0x8B, 0xFB, 0x48, 0x8B, 0xEB,
      0x48},
     0x65C3BE, 11, "the wind's clock when the game overrides the wind's time"},
    // The time of day (+0x65A5C0, the same state: +0xE0 in hours, stepped by the game's dt x the
    // rate at +0xE8; the sky, the sun and the period of the day follow it).
    {kWeather, SiteKind::Load, 0x65A75A,
     {0xF3, 0x0F, 0x10, 0x15, 0x96, 0x46, 0xE4, 0x00, 0xF3, 0x0F, 0x59, 0x93, 0xE8, 0x00, 0x00,
      0x00},
     0x65A762, 2, "the time of day's step"},
    // The cloth (+0x57E080, each cloth of the list +0x1EF2360, from +0x579D97): its owner's time
    // object (rbx, [actor+0x2F8]) picks the channel (+0x9B9A80): 0 is channel E (this load),
    // else +0x9B9BE0 (B, real or the game's; no dilation, so Jin's does not reach his cloth).
    // Both join at +0x57E100 in xmm14, then clamped to 1/30 s. Hair is most likely cloth too.
    {kCloth, SiteKind::Join, 0x57E0E9,
     {0xF3, 0x44, 0x0F, 0x10, 0x35, 0x46, 0x0D, 0xF2, 0x00, 0xEB, 0x0C, 0x48, 0x8B, 0xCB, 0xE8,
      0xE4},
     0x57E100, 14, "the cloth's time step"},
    // The sound (+0x5BA890, each frame from the sound update +0x5B3FC0): the game channel's scale
    // (+0x56F140, clock +0x10) x 100 goes to Wwise as the global RTPCs "global_clock_speed"
    // (0xB8A9787F) and "cutscene_clock_speed" (0x3BFEA1C6) through the cache +0x5B7B90. What
    // they do is in the sound banks (most likely the slow motion's pitch and filter).
    {kAudio, SiteKind::Scale, 0x5BA8E5,
     {0xF3, 0x0F, 0x59, 0xC7, 0xBA, 0x7F, 0x78, 0xA9, 0xB8, 0x48, 0x8B, 0xCB, 0x0F, 0x28, 0xD0,
      0xE8},
     0x5BA8E5, 0, "the sound's global_clock_speed"},
    {kAudio, SiteKind::Scale, 0x5BA925,
     {0xF3, 0x0F, 0x59, 0xC7, 0xBA, 0xC6, 0xA1, 0xFE, 0x3B, 0x48, 0x8B, 0xCB, 0x0F, 0x28, 0xD0,
      0xE8},
     0x5BA925, 0, "the sound's cutscene_clock_speed"},
};
inline constexpr int kSiteCount = static_cast<int>(sizeof(kSites) / sizeof(kSites[0]));

// How each layer is given real time in this build, or why it cannot be yet (docs/MUSHIN.md).
inline LayerInfo Info(int layer) {
    switch (layer) {
        case kJin:
            return {Support::Separated,
                    "the game's own time dilation on Jin (+0x9A9080), 1/scale, renewed each "
                    "second; his travel (the move's step +0x93FBE5 x1/scale x the momentum) and "
                    "his cloth's step (+0x57E100) too"};
        case kWind:
            return {Support::Separated,
                    "the wind state's time step (+0x65C2E2, +0x65C3BE) x1/scale: the trees' and "
                    "grass's sway, the gusts and the gust maps' travel"};
        case kWeather:
            return {Support::Partly,
                    "the time of day's step (+0x65A762) x1/scale; not the clouds (+0x775470 steps "
                    "on the game's ticks against stamps: it needs a tick offset of its own) or "
                    "the scripted weather blends (their CLOCK_KIND +0x2D5C)"};
        case kAudio:
            return {Support::Separated,
                    "the sound's clock-speed RTPCs (+0x5BA8E5, +0x5BA925) x1/scale: 100, the "
                    "normal speed"};
        case kLeaves:
            return {Support::NotYet,
                    "leaves are particles, and an effect's clock is a byte of its definition "
                    "(+0xC1, channel E by default) read inline by every particle; leaves alone "
                    "need their effects' IDs"};
        case kParticles:
            return {Support::NotYet,
                    "the particles' clock (channel E, ticks read inline at 13 places, +0x7437FC "
                    "... +0x75271C) needs a clock of the mod's own kept ahead of E for good; a "
                    "plain switch to real time would age every live particle at once"};
        case kCloth:
            return {Support::Separated,
                    "the cloth's time step (+0x57E100) x1/scale: every character's cloth and "
                    "hair, and the world's if banners are cloth (not known); Jin's own cloth "
                    "follows the jin layer"};
        case kEnemies:
            return {Support::NotYet,
                    "the game's dilation on each enemy would speed their bodies, but their minds' "
                    "timers read the game's clock at about 2,000 places"};
        case kProjectiles:
            return {Support::NotYet,
                    "an arrow's own flight takes real dt with its byte +0x148 = 1, but a guided "
                    "arrow's path is timed in the game's ticks (+0xBAC9B0): not built"};
    }
    return {Support::NotYet, "?"};
}

inline const char* StateName(State s) {
    switch (s) {
        case State::Slow: return "slowed with the world";
        case State::Real: return "REAL time";
        case State::NotSeparable: return "real wanted, NOT SEPARABLE YET: slowed with the world";
        case State::NoHook: return "real wanted, its hook NOT in (other bytes): slowed";
    }
    return "?";
}

}  // namespace tsv::mushinlayers
