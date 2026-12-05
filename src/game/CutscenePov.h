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
    JinFar,        // the shot is far from him: the game's camera is left to show it, so that
                   // the engine does not draw (and stream) two places at once
    Wild,          // his head moves too hard to ride along (comfort)
    Dwell,         // his eyes would do, but the view stays on the screen a little (no
                   // ping-pong: the dwell after a switch, or the wait for the game's next shot)
    Skipping,      // the player skips the cutscene (held A; CutsceneSkip.h): the game's shot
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
        case Reason::JinFar: return "the shot is far from Jin (the game's camera shows it)";
        case Reason::Wild: return "his head moves too hard (comfort)";
        case Reason::Dwell: return "staying on the screen a little (no ping-pong)";
        case Reason::Skipping: return "skipping the cutscene (held A)";
    }
    return "?";
}

constexpr float kDegree = 0.0174532925f;
constexpr int kListedSites = 8;

// cutscene_pov.txt (all optional; see ParseLine): the comfort limits and the camera lists.
struct Settings {
    // cm from the shot's camera to Jin's head. Past it, the game's own camera (bout 131: the
    // intro's frame rate fell by a third when a shot cut 15.6 m away while the view stayed
    // in his eyes; docs/CUTSCENE-POV.md, "Far shots"). Back in his eyes only once the shot
    // is within returnDistance for returnSeconds: no flicker at the edge, and no 1 s near
    // shot between two far ones (bout 133's 94 s and 165 s).
    float maxDistance = 1200.0f;
    float returnDistance = 900.0f;
    float returnSeconds = 1.5f;
    // No ping-pong (the owner, bout 133): after any switch between his eyes and the screen,
    // the view stays at least dwellSeconds in its new place. Only these switch at once: a
    // shot past farNow (two far places loading is the worst), his head too hard to ride
    // (shake or turn), and the hard reasons (off, hold, menu, movie, headset, camera lists).
    // A Jin who cannot be read keeps the last eye through the dwell.
    float dwellSeconds = 3.0f;
    float farNow = 4000.0f;        // cm
    // Once the view left his eyes in the middle of a shot, it waits for the game's next shot
    // (a camera jump of shotCut cm in one image) before his eyes again, at most stayShot s.
    float shotCut = 200.0f;
    float stayShot = 20.0f;        // s (0: no wait for a new shot)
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
// flat <hex site>, distance <cm> (the return distance goes to 75% of it), return <cm> (at
// most the distance), wait <s> (near this long before his eyes again), dwell <s> (the least
// time between two switches), veryfar <cm> (a shot this far switches at once, dwell or not),
// shot <s> (after leaving mid-shot, wait at most this long for the next shot), shake <cm/s>, turn
// <deg/s>, calm <s>, yaw <deg/s> (0: the view never turns with him), lean <cm>. Returns false
// for a line it does not understand.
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
        settings->returnDistance = value * 0.75f;
    } else if (is("return") && value >= 50.0f) {
        settings->returnDistance = value < settings->maxDistance ? value : settings->maxDistance;
    } else if (is("wait") && value <= 10.0f) {
        settings->returnSeconds = value;
    } else if (is("dwell") && value <= 30.0f) {
        settings->dwellSeconds = value;
    } else if (is("veryfar") && value >= 100.0f) {
        settings->farNow = value;
    } else if (is("shot") && value <= 120.0f) {
        settings->stayShot = value;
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
    bool skipping = false;    // a skip runs (CutsceneSkip.h): the screen, sped up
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

// cm from the shot's camera to his head; NaN for a torn read.
inline float ShotDistance(const Sample& s) {
    float d2 = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float d = s.head[i] - s.camera[i];
        d2 += d * d;
    }
    return std::sqrt(d2);
}

// The reasons that do not depend on how he moves, in their order. The Director adds the far
// shot's hysteresis on top (a shot back within maxDistance may still be too far).
inline Reason HardReason(const Sample& s, const Settings& settings) {
    if (!s.enabled) return Reason::Off;
    if (s.hold) return Reason::Hold;
    if (s.skipping) return Reason::Skipping;
    if (!s.immersive) return Reason::NotImmersive;
    if (s.menu) return Reason::Menu;
    if (Listed(settings.flatSites, s.site)) return Reason::Excluded;
    if (s.movie) return Reason::Movie;
    if (!s.cinematic && !Listed(settings.povSites, s.site)) return Reason::NotCinematic;
    if (!s.jinRead) return Reason::NoJin;
    if (!(s.headAge <= settings.headMaxAge)) return Reason::JinStill;
    if (!(ShotDistance(s) <= settings.maxDistance)) return Reason::JinFar;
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
    int farShots = 0;        // times it left his eyes for a far shot (the game's camera)
    int avoided = 0;         // switches the dwell (or the wait for a new shot) never made
    int delayed = 0;         // switches it made, but only once the dwell was over
    int shots = 0;           // the game's camera jumps (new shots) seen
    float closest = 1.0e9f;  // s, the shortest time between two switches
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
        const float now = summary_.seconds;
        blocked_ = false;
        // A new shot of the game's: its camera jumps.
        bool newShot = false;
        const bool cameraRead = std::isfinite(s.camera[0]) && std::isfinite(s.camera[1]) &&
                                std::isfinite(s.camera[2]);
        if (cameraRead) {
            if (haveCamera_ && dt > 0.0f) {
                float jump2 = 0.0f;
                for (int i = 0; i < 3; ++i) {
                    const float d = s.camera[i] - lastCamera_[i];
                    jump2 += d * d;
                }
                if (jump2 > settings.shotCut * settings.shotCut) {
                    newShot = true;
                    shotSince_ = true;
                    ++summary_.shots;
                }
            }
            for (int i = 0; i < 3; ++i) lastCamera_[i] = s.camera[i];
            haveCamera_ = true;
        }
        const bool dwelling = now - lastSwitch_ < settings.dwellSeconds;
        // A far shot: the game's camera past maxDistance; his eyes again only after
        // returnSeconds within returnDistance. Only a readable Jin moves it.
        const float distance = ShotDistance(s);
        if (s.jinRead && std::isfinite(distance)) {
            if (!away_ && distance > settings.maxDistance) {
                away_ = true;
                near_ = 0.0f;
            } else if (away_ && pov_ && distance <= settings.maxDistance) {
                away_ = false;  // a far shot ridden out in his eyes (the dwell) is over
            } else if (away_) {
                near_ = distance <= settings.returnDistance ? near_ + dt : 0.0f;
                if (near_ >= settings.returnSeconds) {
                    away_ = false;
                }
            }
        }
        const bool veryFar = s.jinRead && std::isfinite(distance) && distance > settings.farNow;
        Reason hard = HardReason(s, settings);
        if (hard == Reason::Pov && away_) {
            hard = Reason::JinFar;
        }
        // A Jin lost for a moment (a hitch, a skipped pose) keeps the last eye a little, and
        // through the dwell after a switch.
        const bool losable = hard == Reason::NoJin || hard == Reason::JinStill;
        if (pov_ && losable && (grace_ + dt <= settings.graceSeconds || dwelling)) {
            blocked_ = grace_ + dt > settings.graceSeconds;
            grace_ += dt;
            out.pov = true;
            out.reason = Reason::Pov;
            Copy(out);
            Finish(out, wasPov, dt);
            return out;
        }
        // A far shot waits out the dwell in his eyes (a short cost in frames), unless it is
        // very far. Jin is readable then, so the eye goes on as usual.
        const bool waitFar = pov_ && hard == Reason::JinFar && dwelling && !veryFar;
        if (waitFar) {
            blocked_ = true;
        } else if (hard != Reason::Pov) {
            if (pov_) {
                Leave(newShot, now);
                if (hard == Reason::JinFar) ++summary_.farShots;
            }
            pov_ = false;
            wild_ = false;
            calm_ = 0.0f;
            motion_.Reset();
            out.reason = hard;
            Finish(out, wasPov, dt);
            return out;
        }
        if (!waitFar) grace_ = 0.0f;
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
        // Shake and turn leave at once (comfort); a storm of cuts waits out the dwell.
        const bool shaken = motion_.shake() > settings.wildShake ||
                            motion_.turn() > settings.wildTurn;
        if (pov_ && (shaken || (storm && !dwelling))) {
            Leave(newShot, now);
            pov_ = false;
            wild_ = true;
            calm_ = 0.0f;
            ++summary_.wild;
        } else if (pov_ && storm) {
            blocked_ = true;
        } else if (!pov_ && wild_) {
            const bool calm = motion_.shake() < settings.calmShake &&
                              motion_.turn() < settings.calmTurn && !storm;
            calm_ = calm ? calm_ + dt : 0.0f;
            if (calm_ >= settings.calmSeconds) {
                wild_ = false;
            }
        }
        bool held = false;
        if (!pov_ && !wild_) {
            // Not back within the dwell, nor in the shot it left in the middle of.
            const bool sameShot = settings.stayShot > 0.0f && leftMidShot_ && !shotSince_ &&
                                  now - leftAt_ < settings.stayShot;
            held = dwelling || sameShot;
            blocked_ = held;
        }
        if (!pov_ && !wild_ && !held) {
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
        out.reason = pov_ ? Reason::Pov : (held ? Reason::Dwell : Reason::Wild);
        if (pov_) {
            Copy(out);
        }
        Finish(out, wasPov, dt);
        return out;
    }

    const Summary& summary() const { return summary_; }
    const Motion& motion() const { return motion_; }
    bool everPov() const { return everPov_; }
    bool away() const { return away_; }  // a far shot: the game's camera until it is near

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
        const float now = summary_.seconds;
        if (out.changed) {
            ++summary_.switches;
            if (lastSwitch_ > -1.0e8f && now - lastSwitch_ < summary_.closest) {
                summary_.closest = now - lastSwitch_;
            }
            lastSwitch_ = now;
            if (pending_) ++summary_.delayed;
        } else if (pending_ && !blocked_) {
            ++summary_.avoided;  // it wanted to switch, and no longer does
        }
        pending_ = blocked_ && !out.changed;
        if (out.pov) {
            summary_.povSeconds += dt;
        } else {
            summary_.flatReason = out.reason;
        }
    }

    // Out of his eyes: whether in the middle of a shot (no camera jump on this image).
    void Leave(bool newShot, float now) {
        leftMidShot_ = !newShot;
        shotSince_ = false;
        leftAt_ = now;
    }

    float lastSwitch_ = -1.0e9f;  // s into the cutscene
    float leftAt_ = 0.0f;
    bool leftMidShot_ = false;
    bool shotSince_ = false;      // a new shot since the view left his eyes
    bool haveCamera_ = false;
    float lastCamera_[3] = {};
    bool blocked_ = false;        // a switch was wanted on this image and held back
    bool pending_ = false;        // ... on the last image
    bool started_ = false;
    bool pov_ = false;
    bool wild_ = false;
    bool everPov_ = false;
    bool away_ = false;
    float near_ = 0.0f;   // s the far shot has been back within returnDistance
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

// The fade into his eyes (the comfort vignette's whole-view darkening): dark at once, held
// for the first images (the far place may still be streaming in), then up. 0 is clear.
constexpr float kFadeHoldMs = 80.0f;
constexpr float kFadeEndMs = 330.0f;

inline float EntryFade(float ms) {
    if (!(ms >= 0.0f) || ms >= kFadeEndMs) return 0.0f;
    if (ms < kFadeHoldMs) return 1.0f;
    return 1.0f - (ms - kFadeHoldMs) / (kFadeEndMs - kFadeHoldMs);
}

// ------------------------------------------------------------------ arms in his eyes
//
// In a cutscene from his eyes the player's tracked arms get a share of Jin's arms over the
// scene's animation (the owner, bout 131: "you should be able to wave a hand"), only while the
// scene leaves his arms calm (he stands, sits or rides): the game's wrist about his shoulder
// barely moves. A gesture, a grab or a fight moves it fast, and the arm goes back to the
// scene at once, staying with it a little after. Never the body or the legs.
struct ArmSettings {
    float share = 0.5f;         // the player's most of an arm (0 off, 1 all of it)
    float calmSpeed = 25.0f;    // cm/s of the game's wrist about the shoulder: calm, all of it
    float busySpeed = 90.0f;    // cm/s: the scene uses the arm, none of it
    float holdSeconds = 0.6f;   // a busy arm stays the scene's this long after it calms
    float riseTau = 0.5f;       // s: the share comes in slowly
    float fallTau = 0.08f;      // and goes at once
    float speedTau = 0.1f;      // s: the wrist's speed is smoothed this much
};

// cutscene_arms.txt: "<share> [<calm cm/s> <busy cm/s>]", the share 0 to 1 (0 is off). No
// file, or no number: the defaults. False for numbers out of range (nothing is changed).
inline bool ParseArms(const char* text, ArmSettings* settings) {
    float value[3] = {};
    int count = 0;
    const char* at = text;
    while (count < 3) {
        char* end = nullptr;
        const float v = std::strtof(at, &end);
        if (end == at) break;
        value[count++] = v;
        at = end;
    }
    if (count == 0) {
        return true;
    }
    ArmSettings out = *settings;
    if (!(value[0] >= 0.0f && value[0] <= 1.0f)) return false;
    out.share = value[0];
    if (count >= 3) {
        if (!(value[1] >= 0.0f && value[2] > value[1] && value[2] <= 1000.0f)) return false;
        out.calmSpeed = value[1];
        out.busySpeed = value[2];
    } else if (count == 2) {
        return false;
    }
    *settings = out;
    return true;
}

// The player's share of one arm for its calm: all of `share` at calmSpeed and below, none at
// busySpeed and above, eased between.
inline float CalmShare(float speed, const ArmSettings& settings) {
    if (!(speed >= 0.0f)) return 0.0f;
    const float span = settings.busySpeed - settings.calmSpeed;
    float t = span > 0.0f ? (settings.busySpeed - speed) / span
                          : (speed <= settings.calmSpeed ? 1.0f : 0.0f);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return settings.share * t * t * (3.0f - 2.0f * t);
}

// One arm's share, image by image.
class ArmBlend {
public:
    void Reset() { *this = ArmBlend(); }

    // `wrist`: the game's wrist from his shoulder (model space, cm), before any edit of ours.
    // `tracked`: the player's controller for this hand is tracked. `pov`: the view is in his
    // eyes. Returns the player's share of the arm now.
    float Update(const float wrist[3], bool tracked, bool pov, float dt,
                 const ArmSettings& settings) {
        const bool finite =
            std::isfinite(wrist[0]) && std::isfinite(wrist[1]) && std::isfinite(wrist[2]);
        if (!finite || !(dt > 0.0f) || dt > 0.25f || !valid_) {
            // A start (or a gap): the arm's speed is not known, so it starts from the scene.
            valid_ = finite;
            for (int i = 0; i < 3; ++i) last_[i] = finite ? wrist[i] : 0.0f;
            speed_ = 0.0f;
            share_ = 0.0f;
            busy_ = 0.0f;
            return 0.0f;
        }
        float d2 = 0.0f;
        for (int i = 0; i < 3; ++i) {
            const float d = wrist[i] - last_[i];
            d2 += d * d;
            last_[i] = wrist[i];
        }
        speed_ += (std::sqrt(d2) / dt - speed_) * Follow(dt, settings.speedTau);
        if (speed_ >= settings.busySpeed) {
            busy_ = settings.holdSeconds;
        } else if (busy_ > 0.0f) {
            busy_ = busy_ > dt ? busy_ - dt : 0.0f;
        }
        const float target =
            tracked && pov && busy_ <= 0.0f ? CalmShare(speed_, settings) : 0.0f;
        share_ += (target - share_) *
                  Follow(dt, target > share_ ? settings.riseTau : settings.fallTau);
        if (share_ < 0.001f) share_ = 0.0f;
        return share_;
    }

    float speed() const { return speed_; }
    float share() const { return share_; }
    bool busy() const { return busy_ > 0.0f; }

private:
    bool valid_ = false;
    float last_[3] = {};
    float speed_ = 0.0f;
    float share_ = 0.0f;
    float busy_ = 0.0f;  // s the arm stays the scene's
};

}  // namespace tsv::cutscenepov
