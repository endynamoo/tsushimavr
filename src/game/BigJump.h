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
// on|off` (off: no damage or death from a fall). No file: off.

inline constexpr float kHeight = 2.5f;
inline constexpr float kDoubleHeight = 1.0f;
inline constexpr float kMostHeight = 10.0f;
inline constexpr float kLeastHeight = 0.1f;

struct Settings {
    bool on = false;
    float height = kHeight;
    bool dbl = true;
    float doubleHeight = kDoubleHeight;
    bool fallDamage = false;
    bool Changes() const { return on && (height != 1.0f || dbl || !fallDamage); }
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
    std::snprintf(line, sizeof(line), "on: x%.2f height, double jump %s (x%.2f a game jump), fall damage %s",
                  static_cast<double>(s.height), s.dbl ? "on" : "off",
                  static_cast<double>(s.doubleHeight), s.fallDamage ? "on" : "OFF");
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

// --- The double jump's gate (the XR thread) -----------------------------------------------------
//
// A press of A while Jin is in the air in a jump (the jump skill's flight ran within kAirFreshMs)
// asks for one double jump in that jump (its id, a new one at each launch), and that press is
// kept from the game until A is let go (so the game's own move for it, the ledge grab of bout
// 14:31:06, does not start). A press anywhere else goes to the game as it is.

inline constexpr uint64_t kAirFreshMs = 150;  // the flight's last update, for "in the air"
inline constexpr uint64_t kAskFreshMs = 250;  // an ask not taken by the flight in this long lapses

struct GateIn {
    bool a = false;         // A as the player holds it (already off in a menu)
    bool allowed = false;   // jump.txt on with `double`, not in Mushin or a game move
    bool inAir = false;     // the jump's flight updated within kAirFreshMs
    uint32_t jumpId = 0;    // the launch this flight belongs to (0: none seen)
};

struct GateOut {
    bool aToGame = false;  // A for the game this frame
    bool ask = false;      // a double jump asked now (once, on the press)
};

class DoubleGate {
public:
    GateOut Update(const GateIn& in) {
        GateOut out;
        const bool pressed = in.a && !wasA_;
        wasA_ = in.a;
        if (pressed && in.allowed && in.inAir && in.jumpId != 0 && in.jumpId != usedId_) {
            usedId_ = in.jumpId;
            taking_ = true;
            out.ask = true;
        }
        if (!in.a) taking_ = false;
        out.aToGame = in.a && !taking_;
        return out;
    }
    bool taking() const { return taking_; }

private:
    bool wasA_ = false;
    bool taking_ = false;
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
