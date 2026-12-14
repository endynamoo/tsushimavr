#pragma once

// The big jump, the double jump and no fall damage (jump.txt; docs/JUMP.md). The owner,
// 2026-12-10: "Let's also make Jin jump about 2.5 times higher, and then let him double jump 1
// time higher after that, which will mean for right now, we're going to disable fall damage."
// No game or Windows code here: the words, the arithmetic, the double jump's gate and the fall
// level's clamp are tested on their own (big_jump_selftest); BigJumpGame.cpp puts them in the
// game.
//
// What the game does [static, build v1053.9.1110.1020; docs/JUMP.md]. Jin's jump is CJumpSkill
// (class 0x220, vtable +0x129ADD0). Its state +0x108 goes 0 (start) -> 2 (in the air) -> ...;
// entering 2 (+0xC1DFD0) works out the launch velocity in [rbp-0x50]: for a plain jump (no target,
// skill +0x3C4 and +0x60 both 0) its vertical is sqrt(-2 x g x h) + skill +0x388, with g the
// skill's gravity (+0x88) and h the height its data asks (+0x6C) above the ground; then
// Jin->vtable+0x178 (+0xC1E332) makes it his velocity. In state 2 the skill's move (+0xC213AD)
// reads his velocity into [rbp-0x60] and +0xC1B450 integrates it ballistically (p += (v + g dt/2)
// dt, v += g dt), then SetNextPosVel. So the height goes with the launch speed squared: x2.5
// higher is the launch's vertical x sqrt(2.5); a double jump is a new vertical speed in the air.
//
// Fall damage: +0x693290(person, drop cm) is the fall's level from a table per kind of person
// (+0x68DE80; level >= 3 kills: the jump's state 3 at +0xC26C08 makes a kill request then), and
// +0x692700(person, drop, request out, flag) makes the fall's damage (the table's curve at the
// drop; false: none). Its callers: the hero skill's landing (+0x900979), the stun's (+0xB8192B),
// and +0x695271.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <string>

namespace tsv::bigjump {

// --- The places [static, build v1053.9.1110.1020] ------------------------------------------------

inline constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin

enum class Site : uint8_t {
    PlainLaunch,  // +0xC1E2A5: the plain jump's vertical is worked out from here (rdi the skill)
    Launch,       // +0xC1E328: [rbp-0x50] the launch velocity, r14 Jin, before vtable +0x178
    AirMove,      // +0xC214C6: the call to +0xC1B450; r9 his velocity, r8 his place, r14 Jin
    FallLevel,    // +0x693290(person, drop): the fall's level (inline hook)
    FallDamage,   // +0x692700(person, drop, out, flag): the fall's damage (inline hook)
};

struct Place {
    Site site;
    uintptr_t at;
    uint8_t bytes[16];  // compared before the hook goes in; other bytes: not hooked (logged)
    const char* what;
};

inline constexpr Place kPlaces[] = {
    // movups xmm3, [rdi+0x80]; movaps xmm0, xmm6; movups xmm2, [rdi+0x380]
    {Site::PlainLaunch, 0xC1E2A5,
     {0x0F, 0x10, 0x9F, 0x80, 0x00, 0x00, 0x00, 0x0F, 0x28, 0xC6, 0x0F, 0x10, 0x97, 0x80, 0x03,
      0x00},
     "the plain jump's launch (+0xC1E2A5)"},
    // mov rax, [r14]; lea rdx, [rbp-0x50]; mov rcx, r14; call [rax+0x178]
    {Site::Launch, 0xC1E328,
     {0x49, 0x8B, 0x06, 0x48, 0x8D, 0x55, 0xB0, 0x49, 0x8B, 0xCE, 0xFF, 0x90, 0x78, 0x01, 0x00,
      0x00},
     "the jump's launch velocity (+0xC1E328)"},
    // call +0xC1B450; mov r8d, [rdi+0x600]; movaps xmm0, [rsp+...]
    {Site::AirMove, 0xC214C6,
     {0xE8, 0x85, 0x9F, 0xFF, 0xFF, 0x44, 0x8B, 0x87, 0x00, 0x06, 0x00, 0x00, 0x0F, 0x28, 0x44,
      0x24},
     "the jump's flight (+0xC214C6)"},
    // sub rsp, 0x38; movaps [rsp+0x20], xmm6; movaps xmm6, xmm1; call +0x68DE80
    {Site::FallLevel, 0x693290,
     {0x48, 0x83, 0xEC, 0x38, 0x0F, 0x29, 0x74, 0x24, 0x20, 0x0F, 0x28, 0xF1, 0xE8, 0xDF, 0xAB,
      0xFF},
     "the fall's level (+0x693290)"},
    // mov rax, rsp; push rbp, rsi, rdi, r14; lea rbp, [rax-0x68]; sub rsp, 0x148
    {Site::FallDamage, 0x692700,
     {0x48, 0x8B, 0xC4, 0x55, 0x56, 0x57, 0x41, 0x56, 0x48, 0x8D, 0x68, 0x98, 0x48, 0x81, 0xEC,
      0x48},
     "the fall's damage (+0x692700)"},
};
inline constexpr int kPlaceCount = static_cast<int>(sizeof(kPlaces) / sizeof(kPlaces[0]));

// A fall's level from here up kills (the jump's state 3, +0xC26C08: `cmp eax, 3; jl`).
inline constexpr int kDeadlyLevel = 3;

// --- The words (jump.txt) ------------------------------------------------------------------------
//
// `on` (or an empty file): the shipped jump. `off`: the game's own jump, double jump and fall
// damage. Words: `height <x>` (how many times the game's height, 2.5), `double on|off`,
// `double_height <x>` (the double jump's height, times a plain game jump's, 1), `fall_damage
// on|off` (off: no damage or death from a fall), `carry <x>` (how much of his ground speed the
// flight keeps, 1: all of it, 0: the game's own), `boost <x>` (a running jump's forward speed
// times this, 1.25; the double jump adds it again). No file: off.

inline constexpr float kHeight = 2.5f;
inline constexpr float kDoubleHeight = 1.0f;
inline constexpr float kMostHeight = 10.0f;
inline constexpr float kLeastHeight = 0.1f;
inline constexpr float kCarry = 1.0f;
inline constexpr float kBoost = 1.25f;
inline constexpr float kMostBoost = 3.0f;

struct Settings {
    bool on = false;
    float height = kHeight;
    bool dbl = true;
    float doubleHeight = kDoubleHeight;
    bool fallDamage = false;
    float carry = kCarry;
    float boost = kBoost;
    float doubleAfter = 0.2f;    // BigJump.h kDoubleAfter
    float doubleRise = 250.0f;   // kDoubleRise
    bool aimGaze = true;         // `double_aim gaze|flight`: the double jump turns to the gaze
    bool Changes() const {
        return on && (height != 1.0f || dbl || !fallDamage || carry > 0.0f || boost != 1.0f);
    }
};

inline float ClampHeight(float x) {
    if (!std::isfinite(x)) return 1.0f;
    return x < kLeastHeight ? kLeastHeight : x > kMostHeight ? kMostHeight : x;
}

inline bool ParseSwitchWord(const std::string& w, bool* out) {
    if (w == "on" || w == "1" || w == "true" || w == "yes") {
        *out = true;
        return true;
    }
    if (w == "off" || w == "0" || w == "false" || w == "no") {
        *out = false;
        return true;
    }
    return false;
}

// `present`: the file is there. `bad`: words not understood.
inline Settings Parse(const std::string& text, bool present, int* bad) {
    Settings s;
    if (bad) *bad = 0;
    if (!present) return s;
    s.on = true;
    std::istringstream in(text);
    std::string w;
    const auto fail = [&] {
        if (bad) ++*bad;
    };
    while (in >> w) {
        if (w == "on") {
            s.on = true;
        } else if (w == "off") {
            s.on = false;
        } else if (w == "height" || w == "double_height") {
            float x = 0.0f;
            if (in >> x && std::isfinite(x) && x > 0.0f) {
                (w == "height" ? s.height : s.doubleHeight) = ClampHeight(x);
            } else {
                in.clear();
                fail();
            }
        } else if (w == "double_after" || w == "double_rise") {
            float x = 0.0f;
            if (in >> x && std::isfinite(x) && x >= 0.0f) {
                if (w == "double_after") {
                    s.doubleAfter = x > 2.0f ? 2.0f : x;
                } else {
                    s.doubleRise = x > 5000.0f ? 5000.0f : x;
                }
            } else {
                in.clear();
                fail();
            }
        } else if (w == "double_aim") {
            std::string v;
            if (in >> v && (v == "gaze" || v == "flight")) {
                s.aimGaze = v == "gaze";
            } else {
                fail();
            }
        } else if (w == "carry" || w == "boost") {
            float x = 0.0f;
            if (in >> x && std::isfinite(x) && x >= 0.0f) {
                if (w == "carry") {
                    s.carry = x > 1.0f ? 1.0f : x;
                } else {
                    s.boost = x < 1.0f ? 1.0f : x > kMostBoost ? kMostBoost : x;
                }
            } else {
                in.clear();
                fail();
            }
        } else if (w == "double" || w == "fall_damage") {
            std::string v;
            bool b = false;
            if (in >> v && ParseSwitchWord(v, &b)) {
                (w == "double" ? s.dbl : s.fallDamage) = b;
            } else {
                fail();
            }
        } else if (!w.empty() && w[0] == '#') {
            std::string rest;
            std::getline(in, rest);
        } else {
            fail();
        }
    }
    return s;
}

inline std::string Describe(const Settings& s) {
    if (!s.on) return "off (the game's jump and fall damage)";
    char line[200];
    std::snprintf(line, sizeof(line),
                  "on: x%.2f height, double jump %s (x%.2f a game jump), fall damage %s, carry %.2f, "
                  "boost x%.2f",
                  static_cast<double>(s.height), s.dbl ? "on" : "off",
                  static_cast<double>(s.doubleHeight), s.fallDamage ? "on" : "OFF",
                  static_cast<double>(s.carry), static_cast<double>(s.boost));
    return line;
}

// --- The arithmetic ------------------------------------------------------------------------------

// Height goes with the launch's vertical speed squared (a ballistic flight under the skill's
// gravity): x`height` higher is the vertical x sqrt(height).
inline float SpeedFor(float height) { return std::sqrt(ClampHeight(height)); }

// The plain launch's vertical `vz` (cm/s) for x`height`: only an upward one is changed.
inline float ScaleLaunch(float vz, float height) {
    if (!std::isfinite(vz) || !(vz > 0.0f)) return vz;
    const float out = vz * SpeedFor(height);
    return std::isfinite(out) ? out : vz;
}

// The double jump's vertical speed: `gameVz` (the game's own launch of this jump, before x
// height) x sqrt(doubleHeight); a jump whose launch was not seen uses `fallback`.
inline float DoubleSpeed(float gameVz, float doubleHeight, float fallback) {
    const float base = std::isfinite(gameVz) && gameVz > 0.0f ? gameVz : fallback;
    return base * SpeedFor(doubleHeight);
}

// The height a vertical speed reaches under gravity `g` (cm/s^2, its size).
inline float Apex(float vz, float g) {
    if (!(vz > 0.0f) || !(g > 0.0f)) return 0.0f;
    return vz * vz / (2.0f * g);
}

// --- The speed (the owner, 2026-12-10: "It feels like you lose speed when you jump, when you
// should gain speed since you're jumping so high ... physics-wise correct.") ---------------------
//
// Jin's ground speed is measured from his place (so the arm sprint's stretch, which moves him
// after the game's own step, counts). At the launch the flight's forward speed is held at least at
// that speed x carry, x boost on a running jump; each update of the flight puts it back if the
// game's air step bled it off. Against a wall (the game's contacts cut it to under kWallShare of
// the hold) the hold drops to what is left. The double jump adds the boost again.

inline constexpr float kRunning = 150.0f;    // cm/s on the ground: a running jump
inline constexpr float kWallShare = 0.3f;    // under this share of the hold: a wall stopped him
inline constexpr float kMostSpeed = 3000.0f; // cm/s, the most the hold ever asks

inline float Horizontal(const float v[2]) { return std::hypot(v[0], v[1]); }

// The forward speed to hold from the launch: `ground` the measured ground speed, `launch` the
// launch's own horizontal speed. 0: nothing held (the game's own).
inline float LaunchHold(float ground, float launch, float carry, float boost) {
    if (!std::isfinite(ground) || ground < 0.0f) ground = 0.0f;
    if (!std::isfinite(launch) || launch < 0.0f) launch = 0.0f;
    if (!(carry > 0.0f)) return 0.0f;
    float base = ground * carry;
    if (launch > base) base = launch;
    if (ground < kRunning) return 0.0f;  // a standing jump: the game's
    const float out = base * (boost >= 1.0f ? boost : 1.0f);
    return out > kMostSpeed ? kMostSpeed : out;
}

// The double jump's hold: the speed now (or the hold, if higher) x boost.
inline float DoubleHold(float now, float hold, float boost) {
    float base = now > hold ? now : hold;
    if (!std::isfinite(base) || base < kRunning) return hold;
    const float out = base * (boost >= 1.0f ? boost : 1.0f);
    return out > kMostSpeed ? kMostSpeed : out;
}

// One update of the flight: `v` his horizontal velocity (changed in place), `hold` the speed
// held (lowered at a wall). True if `v` was changed.
inline bool HoldSpeed(float v[2], float* hold) {
    if (!(*hold > 0.0f)) return false;
    const float now = Horizontal(v);
    if (!std::isfinite(now)) return false;
    if (now < *hold * kWallShare) {
        *hold = now;  // a wall: he keeps what the game left him
        return false;
    }
    if (now >= *hold) return false;
    const float k = *hold / now;
    v[0] *= k;
    v[1] *= k;
    return true;
}

// The double jump's turn toward the gaze (the owner, 2026-12-10: it goes where the player looks):
// over kAimTime s from the way he flew at the double jump to the gaze's heading, the shortest way
// round. `heading` the game's world heading of the view (NativeSpine.h GazeHeading: the view's
// rows are forward, left, up; atan2(-left.x, left.y) is atan2(forward.y, forward.x), the same
// frame as CameraProbe's root heading atan2(world[1], world[0]) and as his velocity). Live
// 2026-12-10 18:38: forward taken as (-sin h, cos h) turned a straight-ahead double jump 73-74
// deg sideways (90 deg off, less his gaze's own few degrees). `from` his horizontal velocity then;
// `f` 0..1 of the turn; `out` a unit direction.
inline constexpr float kAimTime = 0.1f;
inline constexpr float kAimLeast = 15.0f * 3.14159265f / 180.0f;  // a smaller turn is not made

inline void GazeForward(float heading, float out[2]) {
    out[0] = std::cos(heading);
    out[1] = std::sin(heading);
}

// The heading of a horizontal velocity, in the same frame.
inline float VelocityHeading(const float v[2]) { return std::atan2(v[1], v[0]); }

// How far (radians, 0..pi) the double jump would turn from `from` to the gaze `heading`; 0 when he
// has no horizontal speed to turn.
inline float AimTurn(const float from[2], float heading) {
    if (!(Horizontal(from) > 1.0f) || !std::isfinite(heading)) return 0.0f;
    return std::fabs(std::remainder(heading - VelocityHeading(from), 6.2831853f));
}

inline bool AimDirection(const float from[2], float heading, float f, float out[2]) {
    if (!std::isfinite(heading) || !std::isfinite(f)) return false;
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    float to[2];
    GazeForward(heading, to);
    const float n = Horizontal(from);
    if (!(n > 1.0f) || !std::isfinite(n)) {
        out[0] = to[0];
        out[1] = to[1];
        return true;
    }
    const float a0 = std::atan2(from[1], from[0]);
    const float a1 = std::atan2(to[1], to[0]);
    float d = a1 - a0;
    const float pi = 3.14159265f;
    while (d > pi) d -= 2.0f * pi;
    while (d < -pi) d += 2.0f * pi;
    const float a = a0 + d * f;
    out[0] = std::cos(a);
    out[1] = std::sin(a);
    return true;
}

// The ground speed, smoothed over about a tenth of a second, from his place each image.
class SpeedMeter {
public:
    // `x`, `y` his place (cm), `t` seconds; `ground` he is on the ground (not in a flight).
    void Note(float x, float y, double t, bool ground) {
        if (!have_ || !ground || t <= t_ || t - t_ > 0.5) {
            if (!ground) speed_ = held_;  // the speed of his last ground step stays
            x_ = x;
            y_ = y;
            t_ = t;
            have_ = true;
            return;
        }
        const float dt = static_cast<float>(t - t_);
        const float v = std::hypot(x - x_, y - y_) / dt;
        if (std::isfinite(v) && v < 5000.0f) {
            const float a = dt / (dt + 0.1f);
            speed_ += (v - speed_) * a;
            held_ = speed_;
        }
        x_ = x;
        y_ = y;
        t_ = t;
    }
    float speed() const { return speed_; }

private:
    bool have_ = false;
    float x_ = 0.0f, y_ = 0.0f;
    double t_ = 0.0;
    float speed_ = 0.0f;
    float held_ = 0.0f;
};

// --- The double jump's gate (the XR thread) -----------------------------------------------------
//
// A press of A while Jin is in the air in a jump (the jump skill's flight ran within kAirFreshMs)
// asks for one double jump in that jump (its id, a new one at each launch), and that press is
// kept from the game until A is let go (so the game's own move for it, the ledge grab of bout
// 14:31:06, does not start). A press anywhere else goes to the game as it is.

inline constexpr uint64_t kAirFreshMs = 150;  // the flight's last update, for "in the air"
inline constexpr uint64_t kAskFreshMs = 250;  // an ask not taken by the flight in this long lapses

// When a press counts (the owner, 2026-12-10 17:53: "I feel like I should have got an extra jump
// there and I didn't get it": the double jump went 61 and 111 ms after take-off, on the jump's own
// press or a bounce, and every later press got nothing). A press counts only (1) kDoubleAfter s or
// more after the take-off, (2) after A was let go since the take-off, and (3) near the top or
// falling (his vertical speed under kDoubleRise). A press that does not count goes to the game (a
// ledge grab near a ledge) and leaves the double jump there for a later one.
inline constexpr float kDoubleAfter = 0.2f;   // s after the take-off (`double_after <s>`)
inline constexpr float kDoubleRise = 250.0f;  // cm/s up, at most (`double_rise <cm/s>`)

enum class NotYet : uint8_t { None, TooSoon, NotLetGo, Rising };

inline const char* NotYetName(NotYet n) {
    switch (n) {
        case NotYet::None: return "";
        case NotYet::TooSoon: return "too soon after the take-off";
        case NotYet::NotLetGo: return "A not let go since the take-off";
        case NotYet::Rising: return "still rising fast";
    }
    return "?";
}

struct GateIn {
    bool a = false;          // A as the player holds it (already off in a menu)
    bool allowed = false;    // jump.txt on with `double`, not in a game move (nor Mushin unless his jump is on his clock)
    bool inAir = false;      // the jump's flight updated within kAirFreshMs
    uint32_t jumpId = 0;     // the launch this flight belongs to (0: none seen)
    float sinceLaunch = 0.0f;  // s since that launch
    float vz = 0.0f;           // his vertical speed in the flight, cm/s (up +)
    float after = kDoubleAfter;
    float rise = kDoubleRise;
};

struct GateOut {
    bool aToGame = false;  // A for the game this frame
    bool ask = false;      // a double jump asked now (once, on the press)
    NotYet notYet = NotYet::None;  // a press in the air that did not count, and why
};

class DoubleGate {
public:
    GateOut Update(const GateIn& in) {
        GateOut out;
        if (in.jumpId != seenId_) {
            // A new take-off: A must be let go after it before a press counts.
            seenId_ = in.jumpId;
            letGo_ = !in.a;
        }
        const bool pressed = in.a && !wasA_;
        const bool wasLetGo = letGo_;  // let go in a frame before this one, since the take-off
        wasA_ = in.a;
        if (pressed && in.allowed && in.inAir && in.jumpId != 0 && in.jumpId != usedId_) {
            out.notYet = in.sinceLaunch < in.after ? NotYet::TooSoon
                         : !wasLetGo               ? NotYet::NotLetGo
                         : in.vz > in.rise         ? NotYet::Rising
                                                   : NotYet::None;
            // Only the press that is the double jump is kept from the game; one that does not
            // count goes to it (the owner, 2026-12-10: ledge grabs should work).
            if (out.notYet == NotYet::None) {
                usedId_ = in.jumpId;
                taking_ = true;
                out.ask = true;
            }
        }
        if (!in.a) {
            taking_ = false;
            letGo_ = true;
        }
        out.aToGame = in.a && !taking_;
        return out;
    }
    bool taking() const { return taking_; }

private:
    bool wasA_ = false;
    bool taking_ = false;
    bool letGo_ = false;
    uint32_t seenId_ = 0;
    uint32_t usedId_ = 0;
};

// --- The fall's level, held under a deadly one --------------------------------------------------
//
// `levelOf(drop)` is the game's own table (+0x693290). With fall damage off a drop whose level
// kills is given the level of the highest drop that does not (found by halving, so it is always
// one of the table's own levels).
template <class LevelOf>
int SafeFallLevel(LevelOf levelOf, float drop, int deadly = kDeadlyLevel) {
    const int level = levelOf(drop);
    if (level < deadly || !std::isfinite(drop) || !(drop > 0.0f)) return level;
    float lo = 0.0f, hi = drop;
    int best = levelOf(0.0f);
    if (best >= deadly) return best;  // every drop kills by this table: not changed
    for (int i = 0; i < 24; ++i) {
        const float mid = 0.5f * (lo + hi);
        const int l = levelOf(mid);
        if (l < deadly) {
            lo = mid;
            best = l;
        } else {
            hi = mid;
        }
    }
    return best;
}

}  // namespace tsv::bigjump
