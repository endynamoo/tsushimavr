#pragma once

#include <cmath>
#include <cstdint>
#include <cstdlib>

// POV cutscenes (docs/CUTSCENE-POV.md): while the game's own scripted camera runs, the view
// can sit in Jin's eyes, the player's head turning it, instead of showing the game's shot on
// a screen. This header decides, image by image, which of the two a cutscene gets and why,
// and smooths the anchor. No game, D3D or OpenXR dependency: tests/cutscene_pov_selftest.cpp.
//
// Units: game centimetres, Z up, headings in radians about +Z (as CameraMath.h); dt seconds.
namespace tsv::cutscenepov {

// Why an image of a scripted camera is (or is not) shown from Jin's eyes. The first failing
// one is reported, in this order.
enum class Reason : uint8_t {
    Pov,           // in Jin's eyes
    Off,           // no_cutscene_pov.txt
    Hold,          // cutscene_hold.txt: always the game's own camera
    NotImmersive,  // no headset pose, or the headset is not in use
    Menu,          // the menu camera (title screen, pause menu)
    Excluded,      // a camera the player listed as never in his eyes (cutscene_pov.txt)
    Movie,         // a pre-rendered movie is playing
    NotCinematic,  // an unknown scripted camera without the game's cutscene FOV code
    NoJin,         // Jin's pawn or skeleton cannot be read
    JinStill,      // his skeleton is not being posed (a stand-in plays him, or he is hidden)
    JinFar,        // the shot is far from him (another place, or a stand-in)
    Wild,          // his head moves too hard to ride along (comfort)
};

inline const char* ReasonText(Reason reason) {
    switch (reason) {
        case Reason::Pov: return "in Jin's eyes";
        case Reason::Off: return "off (no_cutscene_pov.txt)";
        case Reason::Hold: return "cutscene_hold.txt";
        case Reason::NotImmersive: return "no headset view";
        case Reason::Menu: return "the menu camera";
        case Reason::Excluded: return "a camera listed as flat in cutscene_pov.txt";
        case Reason::Movie: return "a pre-rendered movie";
        case Reason::NotCinematic: return "an unknown camera without the cutscene FOV code";
        case Reason::NoJin: return "Jin cannot be read";
        case Reason::JinStill: return "Jin's skeleton is not posed";
        case Reason::JinFar: return "the shot is far from Jin";
        case Reason::Wild: return "his head moves too hard (comfort)";
    }
    return "?";
}

constexpr float kDegree = 0.0174532925f;
constexpr int kListedSites = 8;

// cutscene_pov.txt (all optional; see ParseLine): the comfort limits and the camera lists.
struct Settings {
    float maxDistance = 2500.0f;   // cm from the shot's camera to Jin's head
    float headMaxAge = 0.15f;      // s since his skeleton was last posed
    float graceSeconds = 0.2f;     // a lost Jin keeps the last eye this long before the screen
    float cutDistance = 60.0f;     // cm in one image: a cut (teleport), snapped, not smoothed
    float cutTurn = 60.0f * kDegree;  // in one image: a cut too
    float wildShake = 150.0f;      // cm/s of head motion off its smooth path: too hard
    float calmShake = 60.0f;       // cm/s: calm again
    float wildTurn = 240.0f * kDegree;  // rad/s of his body turning: too hard
    float calmTurn = 90.0f * kDegree;
    float calmSeconds = 1.5f;      // calm this long before the eyes again
    int cutStorm = 3;              // this many cuts within stormSeconds: too hard
    float stormSeconds = 2.0f;
    float yawRate = 45.0f * kDegree;  // the view's heading follows his body at most this fast
    float yawTau = 0.3f;           // s, its smoothing (0: never turns, the entry heading stays)
    float positionTau = 0.05f;     // s, the eye's smoothing across
    float heightTau = 0.12f;       // s, and up and down (the gait's bob)
    float leanLimit = 35.0f;       // cm the player's head may move from where it entered
    float eyeForward = 0.0f;       // cm from the head joint to the eyes (eye_offset.txt)
    float eyeUp = 8.0f;
    uint32_t povSites[kListedSites]{};   // in the eyes without the cutscene FOV code
    uint32_t flatSites[kListedSites]{};  // never in the eyes
};

inline bool Listed(const uint32_t (&sites)[kListedSites], uint32_t site) {
    for (uint32_t listed : sites) {
        if (site != 0 && listed == site) {
            return true;
        }
    }
    return false;
}

inline bool AddSite(uint32_t (&sites)[kListedSites], uint32_t site) {
    for (uint32_t& listed : sites) {
        if (listed == site) {
            return true;
        }
        if (listed == 0) {
            listed = site;
            return true;
        }
    }
    return false;
}

// One line of cutscene_pov.txt: "<name> <value>", '#' starts a comment. Names: pov <hex site>,
// flat <hex site>, distance <cm>, shake <cm/s>, turn <deg/s>, calm <s>, yaw <deg/s> (0: the
// view never turns with him), lean <cm>. Returns false for a line it does not understand.
inline bool ParseLine(const char* line, Settings* settings) {
    while (*line == ' ' || *line == '\t') {
        ++line;
    }
    if (*line == 0 || *line == '#' || *line == '\r' || *line == '\n') {
        return true;
    }
    char name[16]{};
    int used = 0;
    while (used < 15 && line[used] && line[used] != ' ' && line[used] != '\t') {
        name[used] = line[used];
        ++used;
    }
    const char* rest = line + used;
    auto is = [&](const char* word) {
        int i = 0;
        for (; word[i] && name[i] == word[i]; ++i) {
        }
        return word[i] == 0 && name[i] == 0;
    };
    if (is("pov") || is("flat")) {
        char* end = nullptr;
        const unsigned long long site = std::strtoull(rest, &end, 16);
        if (end == rest || site == 0 || site > 0xFFFFFFFFull) {
            return false;
        }
        return AddSite(is("pov") ? settings->povSites : settings->flatSites,
                       static_cast<uint32_t>(site));
    }
    char* end = nullptr;
    const float value = std::strtof(rest, &end);
    if (end == rest || !std::isfinite(value) || value < 0.0f) {
        return false;
    }
    if (is("distance") && value >= 100.0f) {
        settings->maxDistance = value;
    } else if (is("shake") && value >= 10.0f) {
        settings->wildShake = value;
        settings->calmShake = value * 0.4f;
    } else if (is("turn") && value >= 10.0f) {
        settings->wildTurn = value * kDegree;
        settings->calmTurn = value * 0.375f * kDegree;
    } else if (is("calm") && value <= 30.0f) {
        settings->calmSeconds = value;
    } else if (is("yaw") && value <= 720.0f) {
        settings->yawRate = value * kDegree;
    } else if (is("lean") && value <= 200.0f) {
        settings->leanLimit = value;
    } else {
        return false;
    }
    return true;
}

inline float Wrap(float angle) { return std::remainder(angle, 6.28318530717959f); }

// The share of the way to the target that an exponential smoothing covers in dt.
inline float Follow(float dt, float tau) {
    return tau <= 0.0f ? 1.0f : 1.0f - std::exp(-dt / tau);
}

// What one image of a scripted camera tells.
struct Sample {
    float dt = 0.0f;           // s since the last sample
    uint32_t site = 0;         // SetPose's return address (module offset)
    bool enabled = true;
    bool hold = false;
    bool immersive = true;
    bool menu = false;         // the menu camera
    bool cinematic = false;    // the game's cutscene FOV code ran in this cutscene
    bool movie = false;
    bool jinRead = false;
    float headAge = 1.0e9f;    // s since his skeleton was posed
    float head[3] = {};        // his head joint, world cm
    float heading = 0.0f;      // the way his body faces
    float camera[3] = {};      // the shot's camera, world cm
};

// The reasons that do not depend on how he moves, in their order.
inline Reason HardReason(const Sample& s, const Settings& settings) {
    if (!s.enabled) return Reason::Off;
    if (s.hold) return Reason::Hold;
    if (!s.immersive) return Reason::NotImmersive;
    if (s.menu) return Reason::Menu;
    if (Listed(settings.flatSites, s.site)) return Reason::Excluded;
    if (s.movie) return Reason::Movie;
    if (!s.cinematic && !Listed(settings.povSites, s.site)) return Reason::NotCinematic;
    if (!s.jinRead) return Reason::NoJin;
    if (!(s.headAge <= settings.headMaxAge)) return Reason::JinStill;
    float d2 = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float d = s.head[i] - s.camera[i];
        d2 += d * d;
    }
    if (!(d2 <= settings.maxDistance * settings.maxDistance)) return Reason::JinFar;
    return Reason::Pov;
}

// How hard his head moves: off its smooth path (shake), how fast his body turns, and cuts.
class Motion {
public:
    void Reset() {
        valid_ = false;
        shake_ = turn_ = 0.0f;
        for (float& v : smooth_) v = 0.0f;
    }

    // True for a cut: a jump too far for one image. The motion then starts over.
    bool Update(const float head[3], float heading, float dt, const Settings& settings) {
        if (!valid_ || !(dt > 0.0f) || dt > 0.25f) {
            Start(head, heading);
            return false;
        }
        float step[3], length2 = 0.0f;
        for (int i = 0; i < 3; ++i) {
            step[i] = head[i] - last_[i];
            length2 += step[i] * step[i];
        }
        const float turned = Wrap(heading - lastHeading_);
        if (length2 > settings.cutDistance * settings.cutDistance ||
            std::fabs(turned) > settings.cutTurn) {
            Start(head, heading);
            return true;
        }
        // A short smoothing: a steady speed-up (a horse setting off) stays under the limit,
        // a jolt does not. The first velocity starts it, so leaving at speed is no jolt.
        const float a = moving_ ? Follow(dt, 0.1f) : 1.0f;
        moving_ = true;
        float off2 = 0.0f;
        for (int i = 0; i < 3; ++i) {
            const float velocity = step[i] / dt;
            smooth_[i] += (velocity - smooth_[i]) * a;
            const float off = velocity - smooth_[i];
            off2 += off * off;
            last_[i] = head[i];
        }
        const float b = Follow(dt, 0.25f);
        shake_ += (std::sqrt(off2) - shake_) * b;
        turn_ += (std::fabs(turned) / dt - turn_) * b;
        lastHeading_ = heading;
        return false;
    }

    float shake() const { return shake_; }
    float turn() const { return turn_; }
    float speed() const {
        return std::sqrt(smooth_[0] * smooth_[0] + smooth_[1] * smooth_[1] +
                         smooth_[2] * smooth_[2]);
    }

private:
    void Start(const float head[3], float heading) {
        valid_ = true;
        moving_ = false;
        for (int i = 0; i < 3; ++i) {
            last_[i] = head[i];
            smooth_[i] = 0.0f;
        }
        lastHeading_ = heading;
        shake_ = turn_ = 0.0f;
    }

    bool valid_ = false;
    bool moving_ = false;
    float last_[3] = {};
    float smooth_[3] = {};
    float lastHeading_ = 0.0f;
    float shake_ = 0.0f;
    float turn_ = 0.0f;
};

struct Decision {
    bool pov = false;
    Reason reason = Reason::Off;
    bool changed = false;  // pov differs from the last image
    bool cut = false;      // the eye was snapped
    bool entered = false;  // the first image in his eyes in this cutscene
    float eye[3] = {};     // where the view goes (world cm), when pov
    float facing = 0.0f;   // its heading
};

// Per cutscene, for the log.
struct Summary {
    float seconds = 0.0f;
    float povSeconds = 0.0f;
    int switches = 0;        // between the eyes and the screen
    int cuts = 0;
    int wild = 0;            // times it left his eyes for comfort
    float mostShake = 0.0f;
    float mostTurn = 0.0f;   // rad/s
    Reason firstReason = Reason::Off;   // of the first image
    Reason flatReason = Reason::Pov;    // the last reason it was on the screen
};

// One cutscene's choice between Jin's eyes and the screen, image by image.
class Director {
public:
    void Begin() { *this = Director(); }

    Decision Update(const Sample& s, const Settings& settings) {
        Decision out;
        const float dt = s.dt > 0.0f && s.dt < 0.25f ? s.dt : 0.0f;
        summary_.seconds += dt;
        const bool wasPov = pov_;
        Reason hard = HardReason(s, settings);
        // A Jin lost for a moment (a hitch, a skipped pose) keeps the last eye a little.
        const bool losable = hard == Reason::NoJin || hard == Reason::JinStill;
        if (pov_ && losable && grace_ + dt <= settings.graceSeconds) {
            grace_ += dt;
            out.pov = true;
            out.reason = Reason::Pov;
            Copy(out);
            Finish(out, wasPov, dt);
            return out;
        }
        if (hard != Reason::Pov) {
            pov_ = false;
            wild_ = false;
            calm_ = 0.0f;
            motion_.Reset();
            out.reason = hard;
            Finish(out, wasPov, dt);
            return out;
        }
        grace_ = 0.0f;
        float target[3];
        Target(s, settings, target);
        const bool cut = motion_.Update(s.head, s.heading, s.dt, settings);
        if (cut) {
            ++summary_.cuts;
            cutTimes_[cutNext_++ % kStorm] = summary_.seconds;
        }
        if (motion_.shake() > summary_.mostShake) summary_.mostShake = motion_.shake();
        if (motion_.turn() > summary_.mostTurn) summary_.mostTurn = motion_.turn();
        const bool storm = Storm(settings);
        const bool tooHard = motion_.shake() > settings.wildShake ||
                             motion_.turn() > settings.wildTurn || storm;
        if (pov_ && tooHard) {
            pov_ = false;
            wild_ = true;
            calm_ = 0.0f;
            ++summary_.wild;
        } else if (!pov_ && wild_) {
            const bool calm = motion_.shake() < settings.calmShake &&
                              motion_.turn() < settings.calmTurn && !storm;
            calm_ = calm ? calm_ + dt : 0.0f;
            if (calm_ >= settings.calmSeconds) {
                wild_ = false;
            }
        }
        if (!pov_ && !wild_) {
            pov_ = true;
            out.entered = !everPov_;
            everPov_ = true;
            Snap(target, s.heading);
            out.cut = true;
        } else if (pov_) {
            if (cut) {
                Snap(target, s.heading);
                out.cut = true;
            } else {
                Smooth(target, s.heading, dt, settings);
            }
        }
        out.pov = pov_;
        out.reason = pov_ ? Reason::Pov : Reason::Wild;
        if (pov_) {
            Copy(out);
        }
        Finish(out, wasPov, dt);
        return out;
    }

    const Summary& summary() const { return summary_; }
    const Motion& motion() const { return motion_; }
    bool everPov() const { return everPov_; }

private:
    static constexpr int kStorm = 8;

    static void Target(const Sample& s, const Settings& settings, float out[3]) {
        out[0] = s.head[0] + std::cos(s.heading) * settings.eyeForward;
        out[1] = s.head[1] + std::sin(s.heading) * settings.eyeForward;
        out[2] = s.head[2] + settings.eyeUp;
    }

    bool Storm(const Settings& settings) const {
        int recent = 0;
        for (float t : cutTimes_) {
            recent += t > 0.0f && summary_.seconds - t <= settings.stormSeconds ? 1 : 0;
        }
        return recent >= settings.cutStorm;
    }

    void Snap(const float target[3], float heading) {
        for (int i = 0; i < 3; ++i) eye_[i] = target[i];
        facing_ = heading;
    }

    void Smooth(const float target[3], float heading, float dt, const Settings& settings) {
        const float across = Follow(dt, settings.positionTau);
        const float up = Follow(dt, settings.heightTau);
        eye_[0] += (target[0] - eye_[0]) * across;
        eye_[1] += (target[1] - eye_[1]) * across;
        eye_[2] += (target[2] - eye_[2]) * up;
        if (settings.yawRate > 0.0f) {
            float turn = Wrap(heading - facing_) * Follow(dt, settings.yawTau);
            const float most = settings.yawRate * dt;
            turn = turn > most ? most : (turn < -most ? -most : turn);
            facing_ = Wrap(facing_ + turn);
        }
    }

    void Copy(Decision& out) const {
        for (int i = 0; i < 3; ++i) out.eye[i] = eye_[i];
        out.facing = facing_;
    }

    void Finish(Decision& out, bool wasPov, float dt) {
        if (!started_) {
            started_ = true;
            summary_.firstReason = out.reason;
        }
        out.changed = out.pov != wasPov;
        if (out.changed) {
            ++summary_.switches;
        }
        if (out.pov) {
            summary_.povSeconds += dt;
        } else {
            summary_.flatReason = out.reason;
        }
    }

    bool started_ = false;
    bool pov_ = false;
    bool wild_ = false;
    bool everPov_ = false;
    float calm_ = 0.0f;
    float grace_ = 0.0f;
    float eye_[3] = {};
    float facing_ = 0.0f;
    float cutTimes_[kStorm] = {};
    int cutNext_ = 0;
    Motion motion_;
    Summary summary_;
};

// The player's head may lean and crouch, but not walk out of Jin: its offset from where it
// was when the cutscene put him in Jin's eyes is kept within `limit` cm (stage metres in,
// the same out). Returns true when it was clamped.
inline bool ClampLean(float position[3], const float origin[3], float limitCm) {
    const float limit = limitCm * 0.01f;
    float d[3], length2 = 0.0f;
    for (int i = 0; i < 3; ++i) {
        d[i] = position[i] - origin[i];
        length2 += d[i] * d[i];
    }
    if (length2 <= limit * limit) {
        return false;
    }
    const float scale = limit / std::sqrt(length2);
    for (int i = 0; i < 3; ++i) {
        position[i] = origin[i] + d[i] * scale;
    }
    return true;
}

// Degrees between the shot's forward and the way to Jin's head: whether the game's shot
// looks at him (an over-the-shoulder or a close-up) or away (he is behind the camera).
inline float AngleToHead(const float camera[16], const float head[3]) {
    float to[3], length2 = 0.0f;
    for (int i = 0; i < 3; ++i) {
        to[i] = head[i] - camera[12 + i];
        length2 += to[i] * to[i];
    }
    if (!(length2 > 1.0f)) {
        return 0.0f;
    }
    const float dot = (to[0] * camera[0] + to[1] * camera[1] + to[2] * camera[2]) /
                      std::sqrt(length2);
    return std::acos(dot > 1.0f ? 1.0f : (dot < -1.0f ? -1.0f : dot)) / kDegree;
}

}  // namespace tsv::cutscenepov
