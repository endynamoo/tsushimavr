#pragma once

// Mesh slicing, stage 1 (docs/MESH-SLICING.md "Stage 1"), the pure part: no D3D12, no Windows,
// so tests/slice_selftest.cpp checks it offline. It holds
//   - slice.txt's words (Config, ParseConfig);
//   - the cut's plane: from the blade's swing at the kill (blade x motion, through the contact),
//     or `fixed`'s horizontal plane through his chest;
//   - the gate: a killing hit in Mushin, or a killing two-handed heavy swing over the power
//     threshold, on his torso, at an angle to his spine (Judge);
//   - the plane in a view's clip space (ClipPlane), which the geometry shader (GS) clips by,
//     and a CPU mirror of the GS's clip distance;
//   - the GS's HLSL, written from the game's vertex shader output signature (GsSource), so that
//     it links to the game's VS unchanged;
//   - whether one more root parameter (4 root constants for the GS) fits a root signature.
//
// Stage 1 draws the LOWER part only (what is above the plane is clipped away): no moving half,
// no caps, no shadow (stages 2 and 3).

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "render/Slice.h"

namespace tsv::slice {

// ------------------------------------------------------------------ slice.txt

enum class Tell : uint8_t { Address, Tag, Either };

inline const char* TellName(Tell t) {
    return t == Tell::Tag ? "tag" : t == Tell::Either ? "either" : "address";
}

struct Config {
    Mode mode = Mode::Probe;
    bool fixed = false;    // `fixed`: any kill, a horizontal plane through his chest
    bool visual = false;   // `visual on`: change the game's root signatures and draw the cut
    bool mushin = true;    // `mushin on|off`
    bool twoHand = true;   // `two_hand on|off`
    float speed = 2500.0f;       // cm/s, the tip's least peak for a two-handed slice
    float sweep = 120.0f;        // cm, the least stroke (HeavySwing kTwoHandSweep)
    float power = 1.0f;          // DamagePower, two hands
    float mushinPower = 0.8f;    // DamagePower, in Mushin
    float across = 30.0f;        // deg, the least angle between his spine and the plane
    float height = 120.0f;       // cm above his feet: `fixed`'s plane
    float torsoLow = 80.0f;      // cm above his feet: below is a leg (pelvis)
    float torsoHigh = 150.0f;    // cm above his feet: above is the neck or head (collar)
    float timeS = 20.0f;         // s a cut lasts (stage 1: then he is drawn whole again)
    uint32_t gapMs = 400;        // ms between two cuts
    bool skipBrutes = true;
    Tell tell = Tell::Address;   // how his D3D12 draws are told apart (stage 0's verdict)
    bool later = false;          // a word of a later stage was read (not used yet)
    bool unknown = false;        // a word not understood
    // `halves [n]` (2026-12-22): none of the above; the next enemy a blade kills is drawn as n pieces (2 to 8), split
    // at level planes, `apart` cm from each other (src/game/SliceDraw.h).
    bool halves = false;
    // `kill` (2026-12-22): none of the above; the rest of the file is game/SliceKill.h's (a killed man sliced).
    bool kill = false;
    int pieces = 2;
    float apart = 30.0f;
    bool caps = true;            // `cap off`: the cut faces stay open
    bool heightSet = false;      // `height` was given
};

inline bool Active(const Config& c) {
    return c.mode == Mode::On;
}

namespace detail {
inline std::vector<std::string> Words(const std::string& text) {
    std::vector<std::string> words;
    size_t i = 0;
    while (i < text.size()) {
        const char ch = text[i];
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            ++i;
            continue;
        }
        if (ch == '#') {
            while (i < text.size() && text[i] != '\n') ++i;
            continue;
        }
        size_t j = i;
        while (j < text.size() && text[j] != ' ' && text[j] != '\t' && text[j] != '\r' &&
               text[j] != '\n') {
            ++j;
        }
        words.push_back(text.substr(i, j - i));
        i = j;
    }
    return words;
}

inline bool Number(const std::string& word, float* out) {
    if (word.empty()) return false;
    char* end = nullptr;
    const float v = std::strtof(word.c_str(), &end);
    if (!end || *end || !std::isfinite(v)) return false;
    *out = v;
    return true;
}
}  // namespace detail

// The file's words. No word (or `probe`): stage 0's probe only. `on`: the probe, and every
// killing hit is judged by the gate (logged `slice: ... WOULD slice` while `visual` is off).
// `fixed`: `on`, and any kill cuts at a horizontal plane `height` cm above his feet (the first
// live proof). `visual on` turns the drawing on (the root signatures change at start).
inline Config ParseConfig(const std::string& text) {
    Config c;
    const std::vector<std::string> w = detail::Words(text);
    for (size_t i = 0; i < w.size(); ++i) {
        const std::string& word = w[i];
        const bool hasNext = i + 1 < w.size();
        const std::string next = hasNext ? w[i + 1] : std::string();
        const bool onOff = next == "on" || next == "off";
        float value = 0.0f;
        const bool number = hasNext && detail::Number(next, &value);
        if (word == "off") {
            c.mode = Mode::Off;
        } else if (word == "probe") {
            c.mode = Mode::Probe;
        } else if (word == "on") {
            c.mode = Mode::On;
        } else if (word == "kill" && !c.halves) {
            c.mode = Mode::Off;
            c.kill = true;
            break;
        } else if (word == "halves") {
            c.mode = Mode::Off;
            c.halves = true;
            if (number) {
                c.pieces = value < 2.0f ? 2 : value > 8.0f ? 8 : static_cast<int>(value);
                ++i;
            }
        } else if (c.halves && word == "apart" && number) {
            c.apart = value < 0.0f ? 0.0f : value > 200.0f ? 200.0f : value;
            ++i;
        } else if (c.halves && word == "cap" && onOff) {
            c.caps = next == "on";
            ++i;
        } else if (word == "fixed") {
            c.mode = Mode::On;
            c.fixed = true;
        } else if ((word == "visual" || word == "mushin" || word == "two_hand" ||
                    word == "skip_brutes") &&
                   onOff) {
            const bool on = next == "on";
            (word == "visual" ? c.visual : word == "mushin" ? c.mushin
                                       : word == "two_hand" ? c.twoHand
                                                            : c.skipBrutes) = on;
            ++i;
        } else if (word == "tell" && (next == "address" || next == "tag" || next == "either")) {
            c.tell = next == "tag" ? Tell::Tag : next == "either" ? Tell::Either : Tell::Address;
            ++i;
        } else if (number && (word == "speed" || word == "sweep" || word == "power" ||
                              word == "mushin_power" || word == "across" || word == "height" ||
                              word == "time" || word == "gap" || word == "torso_low" ||
                              word == "torso_high")) {
            if (word == "speed") c.speed = value;
            if (word == "sweep") c.sweep = value;
            if (word == "power") c.power = value;
            if (word == "mushin_power") c.mushinPower = value;
            if (word == "across") c.across = value;
            if (word == "height") {
                c.height = value;
                c.heightSet = true;
            }
            if (word == "time") c.timeS = value;
            if (word == "gap") c.gapMs = value > 0.0f ? static_cast<uint32_t>(value) : 0u;
            if (word == "torso_low") c.torsoLow = value;
            if (word == "torso_high") c.torsoHigh = value;
            ++i;
        } else if (word == "push" || word == "push_most" || word == "apart" || word == "lift" ||
                   word == "spin" || word == "fly_most" || word == "cap" || word == "shadow" ||
                   word == "max" || word == "vertical") {
            c.later = true;  // stages 2 to 5 (docs/MESH-SLICING.md section 4)
            if (hasNext && (onOff || number)) ++i;
        } else {
            c.unknown = true;
        }
    }
    return c;
}

// "on (visual off), two hands >= 2500 cm/s over 120 cm at power >= 1.00, Mushin at power >=
// 0.80, torso 80-150 cm, >= 30 deg to the spine, 20 s, gap 400 ms, brutes skipped, tell address".
inline std::string DescribeConfig(const Config& c) {
    char text[480];
    if (c.mode != Mode::On) {
        return c.mode == Mode::Off ? "off" : "probe only (stage 0)";
    }
    std::snprintf(text, sizeof(text),
                  "%s (visual %s): %s; two hands %s >= %.0f cm/s over %.0f cm at power >= %.2f; "
                  "Mushin %s at power >= %.2f; torso %.0f-%.0f cm above his feet, >= %.0f deg to "
                  "the spine; lasts %.0f s, gap %u ms; brutes %s; his draws told by %s",
                  c.fixed ? "fixed" : "on", c.visual ? "ON" : "off",
                  c.fixed ? "every kill, a level plane at `height`" : "the gate's kills only",
                  c.twoHand ? "on" : "off", c.speed, c.sweep, c.power, c.mushin ? "on" : "off",
                  c.mushinPower, c.torsoLow, c.torsoHigh, c.across, c.timeS, c.gapMs,
                  c.skipBrutes ? "skipped" : "cut", TellName(c.tell));
    return text;
}

// ------------------------------------------------------------------ the plane

// n . x + d = 0, n a unit vector, x in the world (cm, Z up). "Above" is n . x + d > 0: what
// stage 1 clips away. n.z >= 0, so above is the head's side for any cut across the spine.
struct Plane {
    float n[3] = {0.0f, 0.0f, 1.0f};
    float d = 0.0f;
    bool valid = false;
};

inline float Side(const Plane& p, const float x[3]) {
    return p.n[0] * x[0] + p.n[1] * x[1] + p.n[2] * x[2] + p.d;
}

// A horizontal plane `z` cm high (`fixed`).
inline Plane Level(float z) {
    Plane p;
    p.d = -z;
    p.valid = std::isfinite(z);
    return p;
}

// The blade's plane at the contact: it holds the blade (hilt to tip) and its motion, so
// n = blade x motion, through `at`. A thrust (motion along the blade) has none: the sine of the
// angle between the two must be kLeastSine or more.
constexpr float kLeastSine = 0.25f;  // about 15 deg

inline Plane FromBlade(const float at[3], const float blade[3], const float move[3]) {
    Plane p;
    const float c[3] = {blade[1] * move[2] - blade[2] * move[1],
                        blade[2] * move[0] - blade[0] * move[2],
                        blade[0] * move[1] - blade[1] * move[0]};
    const float lc = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
    const float lb = std::sqrt(blade[0] * blade[0] + blade[1] * blade[1] + blade[2] * blade[2]);
    const float lm = std::sqrt(move[0] * move[0] + move[1] * move[1] + move[2] * move[2]);
    if (!std::isfinite(lc) || !(lb > 1e-3f) || !(lm > 1e-3f) || lc < kLeastSine * lb * lm) {
        return p;
    }
    const float s = c[2] < 0.0f ? -1.0f / lc : 1.0f / lc;  // the head's side above
    for (int k = 0; k < 3; ++k) p.n[k] = c[k] * s;
    p.d = -(p.n[0] * at[0] + p.n[1] * at[1] + p.n[2] * at[2]);
    p.valid = std::isfinite(p.d);
    return p;
}

// The angle (deg) between a standing man's spine (world up) and the plane: 90 for a level cut,
// 0 for one along the spine. At the hit he is alive and up, so his spine is taken as up (stage
// 2 takes it from his pose).
inline float AngleToSpine(const Plane& p) {
    const float s = std::fabs(p.n[2]);
    return std::asin(s > 1.0f ? 1.0f : s) * 57.29578f;
}

// ------------------------------------------------------------------ the gate

struct HitFacts {
    bool killed = false, thrust = false, ally = false, animal = false, horse = false;
    bool kageKubi = false, boss = false, brute = false, mushin = false, twoHands = false;
    float peak = 0.0f;    // cm/s, the tip's fastest in the stroke
    float swept = 0.0f;   // cm, the stroke
    float power = 0.0f;   // DamagePower
    float height = NAN;   // the contact, cm above his feet
    float at[3] = {}, blade[3] = {}, move[3] = {};
};

enum class Why : uint8_t {
    Slice, NotKilled, Ally, Animal, Horse, KageKubi, Boss, Brute, Thrust, MushinOff, MushinWeak,
    OneHand, TwoHandOff, Slow, Short, Weak, NoPlane, Neck, Legs, Along, Off,
};

inline const char* WhyName(Why w) {
    switch (w) {
    case Why::Slice: return "sliced";
    case Why::NotKilled: return "not a kill";
    case Why::Ally: return "an ally";
    case Why::Animal: return "an animal (other rigs: later)";
    case Why::Horse: return "a horse";
    case Why::KageKubi: return "Kage-Kubi's target";
    case Why::Boss: return "a boss or duelist";
    case Why::Brute: return "a brute (skip_brutes)";
    case Why::Thrust: return "a thrust";
    case Why::MushinOff: return "Mushin (mushin off)";
    case Why::MushinWeak: return "Mushin, power under mushin_power";
    case Why::OneHand: return "one hand";
    case Why::TwoHandOff: return "two hands (two_hand off)";
    case Why::Slow: return "too slow";
    case Why::Short: return "too short a stroke";
    case Why::Weak: return "power under `power`";
    case Why::NoPlane: return "no plane (the blade moved along itself)";
    case Why::Neck: return "the neck or head (decapitation's)";
    case Why::Legs: return "below the torso";
    case Why::Along: return "along the spine (under `across`)";
    case Why::Off: return "slice.txt is not `on`";
    }
    return "?";
}

enum class Trigger : uint8_t { None, Mushin, TwoHands, Fixed };

inline const char* TriggerName(Trigger t) {
    switch (t) {
    case Trigger::Mushin: return "Mushin";
    case Trigger::TwoHands: return "two hands";
    case Trigger::Fixed: return "fixed";
    default: return "none";
    }
}

struct Decision {
    Why why = Why::Off;
    Trigger trigger = Trigger::None;
    Plane plane;
    float angle = 0.0f;  // deg to his spine
    bool slice() const { return why == Why::Slice; }
};

inline bool IsBrute(const char* archetype) {
    return archetype && std::strstr(archetype, "Brute") != nullptr;
}

// The owner's ask: "cut meshes and split them when in Mushin and when swinging hard enough
// two-handed". Who and what come first, then the trigger, then where on him and the angle.
inline Decision Judge(const HitFacts& f, const Config& c) {
    Decision d;
    if (c.mode != Mode::On) return d;
    if (!f.killed) {
        d.why = Why::NotKilled;
        return d;
    }
    d.why = f.ally ? Why::Ally : f.horse ? Why::Horse : f.animal ? Why::Animal
            : f.kageKubi ? Why::KageKubi : f.boss ? Why::Boss
            : (f.brute && c.skipBrutes) ? Why::Brute : Why::Slice;
    if (!d.slice()) return d;
    if (c.fixed) {
        d.trigger = Trigger::Fixed;
        const float feet = std::isfinite(f.height) ? f.at[2] - f.height : NAN;
        d.plane = Level(feet + c.height);
        d.why = d.plane.valid ? Why::Slice : Why::NoPlane;
        d.angle = 90.0f;
        return d;
    }
    if (f.thrust) {
        d.why = Why::Thrust;
        return d;
    }
    if (f.mushin) {
        d.trigger = Trigger::Mushin;
        if (!c.mushin) {
            d.why = Why::MushinOff;
        } else if (!(f.power >= c.mushinPower)) {
            d.why = Why::MushinWeak;
        }
    } else {
        d.trigger = Trigger::TwoHands;
        d.why = !f.twoHands              ? Why::OneHand
                : !c.twoHand             ? Why::TwoHandOff
                : !(f.peak >= c.speed)   ? Why::Slow
                : !(f.swept >= c.sweep)  ? Why::Short
                : !(f.power >= c.power)  ? Why::Weak
                                         : Why::Slice;
    }
    if (!d.slice()) return d;
    d.plane = FromBlade(f.at, f.blade, f.move);
    if (!d.plane.valid) {
        d.why = Why::NoPlane;
        return d;
    }
    if (std::isfinite(f.height)) {
        if (f.height > c.torsoHigh) {
            d.why = Why::Neck;
            return d;
        }
        if (f.height < c.torsoLow) {
            d.why = Why::Legs;
            return d;
        }
    }
    d.angle = AngleToSpine(d.plane);
    if (d.angle < c.across) d.why = Why::Along;
    return d;
}

// "Mushin, 1.12 power, 2840 cm/s, 131 cm, both hands, at 118 cm, 61 deg to the spine: sliced".
inline std::string DescribeDecision(const HitFacts& f, const Decision& d) {
    char text[320];
    std::snprintf(text, sizeof(text),
                  "%s, power %.2f, %.0f cm/s over %.0f cm, %s, at %.0f cm above his feet, plane "
                  "n (%.2f %.2f %.2f) d %.0f, %.0f deg to the spine: %s",
                  f.mushin ? "in Mushin" : "no Mushin", f.power, f.peak, f.swept,
                  f.twoHands ? "both hands" : "one hand", f.height, d.plane.n[0], d.plane.n[1],
                  d.plane.n[2], d.plane.d, d.angle, WhyName(d.why));
    return text;
}

// The rate: one cut at a time in stage 1 (only the marked enemy's draws are told apart), at
// least `gap` after the last.
inline bool Admit(uint64_t now, uint64_t lastCut, const Config& c) {
    return !lastCut || now - lastCut >= c.gapMs;
}

// ------------------------------------------------------------------ the view's clip space

// A general 4x4 inverse (row-major m[r*4+c]). False when singular.
inline bool Invert4(const float m[16], float out[16]) {
    double a[4][8];
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            a[r][c] = m[r * 4 + c];
            a[r][c + 4] = r == c ? 1.0 : 0.0;
        }
    }
    for (int col = 0; col < 4; ++col) {
        int pivot = col;
        for (int r = col + 1; r < 4; ++r) {
            if (std::fabs(a[r][col]) > std::fabs(a[pivot][col])) pivot = r;
        }
        if (!(std::fabs(a[pivot][col]) > 1e-20)) return false;
        if (pivot != col) {
            for (int k = 0; k < 8; ++k) {
                const double t = a[col][k];
                a[col][k] = a[pivot][k];
                a[pivot][k] = t;
            }
        }
        const double inv = 1.0 / a[col][col];
        for (int k = 0; k < 8; ++k) a[col][k] *= inv;
        for (int r = 0; r < 4; ++r) {
            if (r == col) continue;
            const double f = a[r][col];
            if (f == 0.0) continue;
            for (int k = 0; k < 8; ++k) a[r][k] -= f * a[col][k];
        }
    }
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) out[r * 4 + c] = static_cast<float>(a[r][c + 4]);
    }
    return true;
}

// The plane in a view's clip space, for the game's row-vector matrices (clip = [x 1] VP; the
// camera's absolute VP at +0x240, SyncStereo.h kViewProjAbs): [x 1] P = clip VP^-1 P, so the
// clip-space plane is VP^-1 P. The GS then needs no matrix: its distance is dot(clip, plane),
// which the rasteriser interpolates exactly (it is linear in clip space).
inline bool ClipPlane(const float viewProjRows[16], const Plane& p, float out[4]) {
    float inv[16];
    if (!p.valid || !Invert4(viewProjRows, inv)) return false;
    const float P[4] = {p.n[0], p.n[1], p.n[2], p.d};
    for (int i = 0; i < 4; ++i) {
        out[i] = inv[i * 4 + 0] * P[0] + inv[i * 4 + 1] * P[1] + inv[i * 4 + 2] * P[2] +
                 inv[i * 4 + 3] * P[3];
        if (!std::isfinite(out[i])) return false;
    }
    return true;
}

// The GS's clip distance for the lower part (the CPU mirror of GsSource's line): kept where
// >= 0, so what is above the plane goes.
inline float LowerClipDistance(const float clipPlane[4], const float clip[4]) {
    return -(clipPlane[0] * clip[0] + clipPlane[1] * clip[1] + clipPlane[2] * clip[2] +
             clipPlane[3] * clip[3]);
}

// clip = [x 1] VP (row vectors).
inline void Project(const float viewProjRows[16], const float x[3], float clip[4]) {
    for (int c = 0; c < 4; ++c) {
        clip[c] = x[0] * viewProjRows[c] + x[1] * viewProjRows[4 + c] +
                  x[2] * viewProjRows[8 + c] + viewProjRows[12 + c];
    }
}

// The GS's root constants: the clip-space plane (4 floats). Its root parameter is appended
// last to each root signature (PlanAppend), at register b0 of space kCutSpace.
constexpr uint32_t kCutConstants = 4;
constexpr uint32_t kCutSpace = 7401;  // a register space no game shader uses (checked)

// ------------------------------------------------------------------ root signatures

struct AppendPlan {
    bool ok = false;
    const char* why = "";
    uint32_t param = 0;        // the new parameter's index (the last)
    uint32_t dwordsAfter = 0;
    bool clearDenyGs = false;  // the GS must be allowed root access
};

// One root-constants parameter of kCutConstants at the end. The game's own indices do not
// move. `spaceTaken`: a range or descriptor of the game's already uses kCutSpace.
inline AppendPlan PlanAppend(const RootSigInfo& r, bool spaceTaken) {
    AppendPlan a;
    if (!r.parsed) {
        a.why = "not parsed";
    } else if (r.version > 2) {
        a.why = "version 1.2 (not handled)";
    } else if (r.flags & kFlagLocal) {
        a.why = "a local root signature";
    } else if (r.dwords + kCutConstants > kRootDwordLimit || r.params >= 64) {
        a.why = "full: no room for 4 more DWORDs";
    } else if (spaceTaken) {
        a.why = "its register space is taken";
    } else {
        a.ok = true;
        a.why = "appended";
        a.param = r.params;
        a.dwordsAfter = r.dwords + kCutConstants;
        a.clearDenyGs = (r.flags & kFlagDenyGs) != 0;
    }
    return a;
}

// ------------------------------------------------------------------ the GS

// Why a VS's outputs cannot take the GS, or nullptr when they can.
inline const char* GsRefusal(const ShaderInfo& vs) {
    if (vs.kind == Container::None) return "not a shader container";
    if (vs.programType != 1) return "not a vertex shader";
    if (!vs.outputPart[0] || !vs.outputs) return "no output signature";
    if (vs.truncated) return "more outputs than read";
    const int pos = PositionOutput(vs);
    if (pos < 0) return "no SV_Position";
    if (vs.out[pos].mask != 0xF || vs.out[pos].componentType != 3) return "SV_Position not float4";
    for (int i = 0; i < vs.outputs; ++i) {
        const SigElement& e = vs.out[i];
        if (e.stream) return "a second stream";
        if (e.systemValue == 2 || e.systemValue == 3) return "it writes clip or cull distances";
        if (e.systemValue != 0 && e.systemValue != 1) return "a system value other than SV_Position";
        if (e.componentType < 1 || e.componentType > 3) return "an output of an unknown type";
        const uint8_t m = e.mask & 0xF;
        if (!m) return "an output with no components";
        int first = 0;
        while (!(m & (1u << first))) ++first;
        const uint8_t run = static_cast<uint8_t>(m >> first);
        if (run & (run + 1)) return "an output with a gap in its components";
        if (!e.name[0]) return "an output with no name";
        for (const char* c = e.name; *c; ++c) {
            const bool ok = (*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') ||
                            (*c >= '0' && *c <= '9') || *c == '_';
            if (!ok) return "an output name HLSL cannot write";
        }
    }
    return nullptr;
}

inline int Components(uint8_t mask) {
    int n = 0;
    for (int i = 0; i < 4; ++i) n += (mask >> i) & 1;
    return n;
}

inline int FirstComponent(uint8_t mask) {
    for (int i = 0; i < 4; ++i) {
        if (mask & (1u << i)) return i;
    }
    return 4;
}

// The GS's HLSL for this VS (GsRefusal must be nullptr). Its input struct declares the VS's
// outputs in register order with the same names, indices, types and widths, so the compiler
// packs them into the same registers and masks (tests/slice_gs_selftest.cpp checks the GS's
// input signature against the VS's output signature, both compilers). Its output adds one
// SV_ClipDistance0 after them: the pixel shader reads the same registers as before.
//   `linkTest`: no constants, nothing clipped (a pipeline built only to check that it links,
//   with the game's own root signature).
inline std::string GsSource(const ShaderInfo& vs, bool linkTest) {
    int order[kMostElements];
    int n = 0;
    for (int i = 0; i < vs.outputs; ++i) order[n++] = i;
    for (int i = 1; i < n; ++i) {  // by register, then first component
        for (int j = i; j > 0; --j) {
            const SigElement& a = vs.out[order[j - 1]];
            const SigElement& b = vs.out[order[j]];
            const int ka = static_cast<int>(a.reg) * 4 + FirstComponent(a.mask);
            const int kb = static_cast<int>(b.reg) * 4 + FirstComponent(b.mask);
            if (ka <= kb) break;
            const int t = order[j];
            order[j] = order[j - 1];
            order[j - 1] = t;
        }
    }
    std::string fields;
    std::string copies;
    int pos = 0;
    for (int k = 0; k < n; ++k) {
        const SigElement& e = vs.out[order[k]];
        const char* type = e.componentType == 1 ? "uint" : e.componentType == 2 ? "int" : "float";
        const int width = Components(e.mask);
        char line[160];
        char widthText[4] = {};
        if (width > 1) std::snprintf(widthText, sizeof(widthText), "%d", width);
        std::snprintf(line, sizeof(line), "    %s%s e%d : %s%u;\n", type, widthText, k, e.name,
                      e.index);
        fields += line;
        std::snprintf(line, sizeof(line), "        o.e%d = v[i].e%d;\n", k, k);
        copies += line;
        if (e.systemValue == 1) pos = k;
    }
    std::string s;
    s += "// The mod's mesh-slicing GS (docs/MESH-SLICING.md stage 1), written for one VS output\n"
         "// signature. Each triangle as it is; SV_ClipDistance0 keeps what is below the plane.\n";
    if (!linkTest) {
        char cb[160];
        std::snprintf(cb, sizeof(cb),
                      "cbuffer SliceCut : register(b0, space%u) { float4 g_plane; };\n",
                      kCutSpace);
        s += cb;
    }
    s += "struct V {\n" + fields + "};\n";
    s += "struct O {\n" + fields + "    float sliceClip : SV_ClipDistance0;\n};\n";
    s += "[maxvertexcount(3)]\n"
         "void main(triangle V v[3], inout TriangleStream<O> s) {\n"
         "    [unroll] for (uint i = 0; i < 3; ++i) {\n"
         "        O o;\n";
    s += copies;
    char clip[96];
    if (linkTest) {
        std::snprintf(clip, sizeof(clip), "        o.sliceClip = 1.0;\n");
    } else {
        std::snprintf(clip, sizeof(clip), "        o.sliceClip = -dot(g_plane, v[i].e%d);\n", pos);
    }
    s += clip;
    s += "        s.Append(o);\n"
         "    }\n"
         "}\n";
    return s;
}

// ------------------------------------------------------------------ the stage-1 tallies

struct CutTally {
    uint32_t his = 0;         // his draws while a cut was on
    uint32_t cut = 0;         // drawn with the variant
    uint32_t notMain = 0;     // in a shadow or other pass (whole in stage 1)
    uint32_t noRoot = 0;      // the bound root signature has no cut parameter
    uint32_t noVariant = 0;   // the bound PSO has no variant (yet, or refused)
    uint32_t noPlane = 0;     // no view matrix (the main camera not read)
    uint32_t visualOff = 0;   // `visual` off: would have been cut
};

inline std::string DescribeCutTally(const CutTally& t) {
    char text[320];
    std::snprintf(text, sizeof(text),
                  "his draws %u: cut %u, would cut (visual off) %u; whole: other passes %u, root "
                  "signature without the cut's constants %u, no variant %u, no view matrix %u",
                  t.his, t.cut, t.visualOff, t.notMain, t.noRoot, t.noVariant, t.noPlane);
    return text;
}

}  // namespace tsv::slice
