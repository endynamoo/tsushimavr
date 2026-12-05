#pragma once

// Skipping a cutscene by holding A (docs/CUTSCENE-SKIP.md). The owner (2026-12-04): "We need a
// way to skip cutscenes, even if the user's never seen them before ... so it goes straight to
// the action. Press A (hold it down) for 2 seconds, and you see a little circle that fills in
// and says 'Skipping cutscene'."
//
// Pure logic, tested offline by cutscene_skip_selftest: the settings (cutscene_skip.txt), the
// hold of A (Hold), the skip's run (Run) and where the ring goes (Place). The game side is
// game/CutsceneSkip.cpp; the ring is drawn by render/SkipRing.cpp.
//
// The skip itself is the game's own fast-forward: its clock has 28 time-scale slots (+0x56F440
// sets one), and every slot over 1 multiplies the clock's speed (docs/CUTSCENE-SKIP.md, "What
// the game has"). The mod puts an unused slot at `speed` until the scripted camera gives the
// view back, so every script, animation and mission step of the scene still runs, only faster.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace tsv::cutsceneskip {

// --- cutscene_skip.txt -------------------------------------------------------------------------

// No file: on, with these. The file may say "off", or hold "<name> <value>" lines (# comments).
struct Settings {
    bool on = true;
    float holdSeconds = 2.0f;   // hold A this long to skip (the owner: 2 s)
    float tapSeconds = 0.3f;    // a press shorter than this still reaches the game, as a tap
    float speed = 50.0f;        // the game's clock this many times faster while skipping (behind black)
    float maxSeconds = 180.0f;  // a skip never runs longer than this (real seconds)
    float chainSeconds = 3.0f;  // a cutscene again within this after a skip ended: skipped too
    float drainSeconds = 0.4f;  // a let-go ring empties in this long
    bool mute = true;           // the game's sound off while skipping
};

inline constexpr float kMinSpeed = 1.5f;
inline constexpr float kMaxSpeed = 64.0f;  // the owner: 16 still felt slow

namespace detail {

inline bool Space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

inline bool Same(const std::string& a, const char* b) {
    size_t i = 0;
    for (; i < a.size() && b[i]; ++i) {
        char c = a[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (c != b[i]) return false;
    }
    return i == a.size() && b[i] == 0;
}

inline bool Number(const std::string& word, float* out) {
    if (word.empty()) return false;
    char* end = nullptr;
    const float value = std::strtof(word.c_str(), &end);
    if (!end || *end != 0 || !std::isfinite(value)) return false;
    *out = value;
    return true;
}

}  // namespace detail

// One line of cutscene_skip.txt. False if it is not understood (it then changes nothing).
//   off | on
//   hold <s>   (0.5 to 10)      tap <s>   (0 to 1, under hold)
//   speed <x>  (1.5 to 64)      max <s>   (10 to 1200)
//   chain <s>  (0 to 30)        mute 0|1
inline bool ParseLine(const std::string& line, Settings* settings) {
    size_t at = 0;
    const auto word = [&]() {
        while (at < line.size() && detail::Space(line[at])) ++at;
        const size_t start = at;
        while (at < line.size() && !detail::Space(line[at])) ++at;
        return line.substr(start, at - start);
    };
    const std::string name = word();
    if (name.empty() || name[0] == '#') return true;
    if (detail::Same(name, "off")) {
        settings->on = false;
        return true;
    }
    if (detail::Same(name, "on")) {
        settings->on = true;
        return true;
    }
    float value = 0.0f;
    if (!detail::Number(word(), &value)) return false;
    if (!word().empty()) return false;  // one value a line
    if (detail::Same(name, "hold")) {
        if (value < 0.5f || value > 10.0f) return false;
        settings->holdSeconds = value;
    } else if (detail::Same(name, "tap")) {
        if (value < 0.0f || value > 1.0f) return false;
        settings->tapSeconds = value;
    } else if (detail::Same(name, "speed")) {
        if (value < kMinSpeed || value > kMaxSpeed) return false;
        settings->speed = value;
    } else if (detail::Same(name, "max")) {
        if (value < 10.0f || value > 1200.0f) return false;
        settings->maxSeconds = value;
    } else if (detail::Same(name, "chain")) {
        if (value < 0.0f || value > 30.0f) return false;
        settings->chainSeconds = value;
    } else if (detail::Same(name, "mute")) {
        if (value != 0.0f && value != 1.0f) return false;
        settings->mute = value != 0.0f;
    } else {
        return false;
    }
    return true;
}

// The whole file; `bad` counts the lines not understood. A tap never as long as the hold.
inline Settings Parse(const std::string& text, int* bad = nullptr) {
    Settings settings;
    int wrong = 0;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        if (!ParseLine(text.substr(at, end - at), &settings)) ++wrong;
        at = end + 1;
    }
    if (settings.tapSeconds >= settings.holdSeconds) {
        settings.tapSeconds = 0.5f * settings.holdSeconds;
    }
    if (bad) *bad = wrong;
    return settings;
}

// --- Holding A ---------------------------------------------------------------------------------

enum class Phase : uint8_t {
    Idle,     // A goes to the game as it is
    Passing,  // A was down before the cutscene: it goes on to the game until let go
    Holding,  // a press in a cutscene: kept from the game, the ring fills
    Fired,    // the skip was asked for: A kept from the game until let go
    Blocked,  // a hold that stopped (the cutscene ended): A kept from the game until let go
};

inline const char* PhaseName(Phase phase) {
    switch (phase) {
        case Phase::Idle: return "idle";
        case Phase::Passing: return "passing";
        case Phase::Holding: return "holding";
        case Phase::Fired: return "fired";
        case Phase::Blocked: return "blocked";
    }
    return "?";
}

struct HoldOutput {
    bool keepA = false;       // the player's A is kept from the game this time
    bool tapA = false;        // send the game one short A now (a quick press in a cutscene)
    bool fire = false;        // the hold is done: skip (once a hold)
    bool cancelled = false;   // a hold was let go (or the cutscene ended) before it was done
    float progress = 0.0f;    // the hold, 0 to 1
    float ring = 0.0f;        // the ring as shown: the hold, or draining after a let-go
};

// Called once an input frame (the XR thread) with A as the player holds it and whether a
// cutscene is on now. Times in seconds of real time.
class Hold {
public:
    HoldOutput Update(bool a, bool cutscene, float dt, const Settings& settings) {
        HoldOutput out;
        if (!(dt >= 0.0f) || dt > 0.5f) dt = 0.0f;  // a hitch is no time held
        switch (phase_) {
            case Phase::Idle:
                if (a && !wasA_) {
                    if (cutscene && settings.on) {
                        phase_ = Phase::Holding;
                        held_ = 0.0f;
                        out.keepA = true;
                    }
                } else if (a) {
                    // Down from before (a press outside a cutscene): the game has it already.
                    phase_ = Phase::Passing;
                }
                break;
            case Phase::Passing:
                if (!a) phase_ = Phase::Idle;
                break;
            case Phase::Holding:
                out.keepA = true;
                if (!a) {
                    if (held_ < settings.tapSeconds) {
                        out.tapA = true;  // a quick press: the game gets it, late but whole
                    } else {
                        out.cancelled = true;
                    }
                    phase_ = Phase::Idle;
                } else if (!cutscene || !settings.on) {
                    out.cancelled = true;
                    phase_ = Phase::Blocked;  // no held A reaching play by surprise
                } else {
                    held_ += dt;
                    if (held_ >= settings.holdSeconds) {
                        held_ = settings.holdSeconds;
                        out.fire = true;
                        phase_ = Phase::Fired;
                    }
                }
                break;
            case Phase::Fired:
            case Phase::Blocked:
                out.keepA = a;
                if (!a) phase_ = Phase::Idle;
                break;
        }
        wasA_ = a;
        const float hold = settings.holdSeconds > 0.0f ? settings.holdSeconds : 1.0f;
        out.progress = phase_ == Phase::Holding ? held_ / hold
                       : phase_ == Phase::Fired ? 1.0f
                                                : 0.0f;
        if (phase_ == Phase::Holding || phase_ == Phase::Fired) {
            ring_ = out.progress;
        } else {
            const float drain = settings.drainSeconds > 0.0f ? dt / settings.drainSeconds : 1.0f;
            ring_ = ring_ > drain ? ring_ - drain : 0.0f;
        }
        out.ring = ring_;
        return out;
    }

    Phase phase() const { return phase_; }
    float held() const { return held_; }

private:
    Phase phase_ = Phase::Idle;
    bool wasA_ = false;
    float held_ = 0.0f;
    float ring_ = 0.0f;
};

// --- The skip's run ----------------------------------------------------------------------------

// What the camera hook saw last (GetTickCount64 ms, 0 never): the main view's images.
struct Seen {
    uint64_t scripted = 0;  // a scripted camera other than the menu's (a cutscene image)
    uint64_t gameplay = 0;  // the gameplay camera
    uint64_t menu = 0;      // the menu camera (title screen, pause menu)
    uint64_t movie = 0;     // the game's movie player ran (a pre-rendered movie)
};

inline constexpr uint64_t kFreshMs = 300;  // an image this recent is "now"

// A cutscene now: a scripted image or a movie frame in the last kFreshMs, and no menu or
// gameplay image after the last scripted one.
inline bool CutsceneNow(const Seen& seen, uint64_t now) {
    const bool movie = seen.movie != 0 && now - seen.movie <= kFreshMs;
    const bool scripted = seen.scripted != 0 && now - seen.scripted <= kFreshMs &&
                          seen.scripted >= seen.gameplay && seen.scripted >= seen.menu;
    return movie || scripted;
}

enum class End : uint8_t { None, Gameplay, Menu, TooLong, Off, Cancelled };

inline const char* EndText(End end) {
    switch (end) {
        case End::None: return "-";
        case End::Gameplay: return "the gameplay camera is back";
        case End::Menu: return "the menu camera (a pause, or the title screen)";
        case End::Cancelled: return "cancelled (B, or the menu button)";
        case End::TooLong: return "it ran too long (max in cutscene_skip.txt)";
        case End::Off: return "cutscene_skip.txt says off";
    }
    return "?";
}

struct RunOutput {
    bool started = false;  // this tick
    bool resumed = false;  // this tick: a cutscene right after a skip (chain)
    End ended = End::None; // this tick
    float scale = 1.0f;    // the game's clock slot wanted now
};

// One skip: from the fire until the gameplay or menu camera comes back. Called once an input
// frame; `fire` from Hold.
class Run {
public:
    // `cancel`: B or the menu button this frame (the owner: a skip must stop on B and on a
    // pause, and its ring with it).
    RunOutput Update(bool fire, const Seen& seen, uint64_t now, const Settings& settings,
                     bool cancel = false) {
        RunOutput out;
        if (fire && !active_ && settings.on) {
            active_ = true;
            start_ = now;
            begun_ = now;
            out.started = true;
            ++skips_;
        } else if (!active_ && settings.on && endedAt_ != 0 && endedBy_ == End::Gameplay &&
                   now - endedAt_ <= static_cast<uint64_t>(settings.chainSeconds * 1000.0f) &&
                   seen.scripted > endedAt_ && CutsceneNow(seen, now)) {
            // The next scene of the same sequence (a gameplay image or two between them).
            active_ = true;
            begun_ = now;
            out.resumed = true;
            endedAt_ = 0;
        }
        if (active_) {
            End end = End::None;
            if (!settings.on) {
                end = End::Off;
            } else if (cancel) {
                end = End::Cancelled;
            } else if (seen.menu > begun_ && seen.menu >= seen.scripted) {
                end = End::Menu;
            } else if (seen.gameplay > begun_ && seen.gameplay >= seen.scripted &&
                       !(seen.movie != 0 && now - seen.movie <= kFreshMs)) {
                end = End::Gameplay;
            } else if (now - start_ > static_cast<uint64_t>(settings.maxSeconds * 1000.0f)) {
                end = End::TooLong;
            }
            if (end != End::None) {
                active_ = false;
                endedAt_ = now;
                endedBy_ = end;
                out.ended = end;
                lastSeconds_ = static_cast<float>(now - start_) * 0.001f;
            }
        }
        out.scale = active_ ? settings.speed : 1.0f;
        return out;
    }

    bool active() const { return active_; }
    int skips() const { return skips_; }
    float lastSeconds() const { return lastSeconds_; }
    float seconds(uint64_t now) const {
        return active_ ? static_cast<float>(now - start_) * 0.001f : 0.0f;
    }

private:
    bool active_ = false;
    uint64_t start_ = 0;   // the fire
    uint64_t begun_ = 0;   // the fire, or the resume of a chained scene
    uint64_t endedAt_ = 0;
    End endedBy_ = End::None;
    int skips_ = 0;
    float lastSeconds_ = 0.0f;
};

// --- The ring in the headset -------------------------------------------------------------------

// Head-locked (it moves with the head), lower centre: kDistance ahead and kBelow down in the
// head's own axes, kSize square (0.28 m at 1.5 m is about 11 degrees). The image is the ring on
// the left and "Skipping cutscene" on the right (render/SkipRingImage.h), 4:1.
inline constexpr float kDistance = 1.5f;
inline constexpr float kBelow = 0.38f;   // about 14 degrees under the eyes' line
inline constexpr float kWidth = 0.56f;
inline constexpr float kHeight = 0.14f;

// The quad's centre and its right and up half-extents (LOCAL space, metres), from the head's
// position and orientation (x, y, z, w).
struct Quad {
    float centre[3] = {};
    float right[3] = {};
    float up[3] = {};
};

inline void RotateBy(const float q[4], const float v[3], float out[3]) {
    const float tx = 2.0f * (q[1] * v[2] - q[2] * v[1]);
    const float ty = 2.0f * (q[2] * v[0] - q[0] * v[2]);
    const float tz = 2.0f * (q[0] * v[1] - q[1] * v[0]);
    out[0] = v[0] + q[3] * tx + (q[1] * tz - q[2] * ty);
    out[1] = v[1] + q[3] * ty + (q[2] * tx - q[0] * tz);
    out[2] = v[2] + q[3] * tz + (q[0] * ty - q[1] * tx);
}

inline Quad Place(const float head[3], const float headQ[4]) {
    const float ahead[3] = {0.0f, -kBelow, -kDistance};
    const float right[3] = {kWidth * 0.5f, 0.0f, 0.0f};
    const float up[3] = {0.0f, kHeight * 0.5f, 0.0f};
    Quad quad;
    float offset[3];
    RotateBy(headQ, ahead, offset);
    RotateBy(headQ, right, quad.right);
    RotateBy(headQ, up, quad.up);
    for (int i = 0; i < 3; ++i) quad.centre[i] = head[i] + offset[i];
    return quad;
}

// On the floating screen (the game's own camera): a fixed place in the image, lower centre, in
// clip space (x right, y up, -1 to 1): its centre and half-extents. The screen is 16:9, so a
// 4:1 image is 0.36 wide and 0.16 high in clip units.
inline constexpr float kScreenX = 0.0f;
inline constexpr float kScreenY = -0.62f;
inline constexpr float kScreenHalfW = 0.18f;
inline constexpr float kScreenHalfH = 0.08f;

}  // namespace tsv::cutsceneskip
