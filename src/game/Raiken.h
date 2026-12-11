#pragma once

// Raiken (雷拳, "thunder fist"): Mushin for the hands (docs/RAIKEN.md). The owner's design,
// 2026-12-11:
//
// > "Let's do a skill for the hands. Where if you do the trigger and the grips, and then you put
// > the thumb rest, and you put your hands at your ribs ... like a karate stance. It puts you in
// > Mushin but for your hands and the effects are identical to Mushin but you don't one hit
// > kill, you can just punch as fast as you want and Jin responds with a flurry of punches and
// > dashes into enemies at the same time when attacking."
// > "Let's give your whole body an electricity FX to show the mode is different."
//
// Mushin quiets the blade. Raiken lets the storm into the hands.
//
// The stance: both hands closed fists (grip and trigger), holding nothing, the thumbs on the
// thumb rests where the controller reports them, each fist chambered at its side of the ribs
// (the owner's capture, build/housekeeping/captures/RAIKEN-POSE-2026-12-11.md: 20-24 cm to the
// side, 41-44 cm below the head, 2-6 cm forward), held `hold` seconds. It begins Mushin's own
// focus (Mushin.h Focus: the world slowed, Jin at real speed, the storm, the wind, the layers)
// for 1 Ki once (Ki.h Ability::Raiken, no drain); the stance again, held `hold_off`, ends it, as
// does a weapon in a hand. In it no draw-cut and no one-hit kill: each punch is the fists' own
// hit (its damage by its peak speed and the hand's closure), and a punch aimed at an enemy out of
// reach dashes Jin into him (Mushin's own dash, OwnDash.h) and lands as he arrives; the next
// punch chains to another. Jin's whole body crackles: the game's own particle systems started
// on his joints (the fists brightest).
//
// Pure logic, no game or Windows code: tested in tests/raiken_selftest.cpp. The game's side is
// RaikenGame.{h,cpp} (the stance on the XR thread, the effects on the game's thread) and the
// flurry's dash in RealHit.cpp (RaikenDash).

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>

namespace tsv::raiken {

inline constexpr const char* kName = "Raiken";
inline constexpr const char* kLore = "Mushin quiets the blade. Raiken lets the storm into the hands.";

// --- Settings (raiken.txt) ------------------------------------------------------------------
//
// raiken.txt: on while it is there (the mod ships it empty: ShippedDefaults.h), as mushin.txt;
// `off` in it turns it off too. Its words, one a line (any order):
//   hold <s>              the stance held this long to begin (0.3)
//   hold_off <s>          ... and this long to end, while on (1.0: a fist chambered between
//                         punches is no exit)
//   forward <min> <max>   each fist ahead of the head, cm (-10 20)
//   side <min> <max>      each fist out to its own side of the head, cm (10 36)
//   below <min> <max>     each fist under the head, cm (28 60)
//   height <cm>           the player's height for the ranges above (0: calibration.ini's)
//   thumbs <0|1>          the thumbs must rest on the thumb rests where the controller has them (1)
//   reach <m>             the flurry's dash reaches this far (8)
//   cone <deg>            ... to an enemy within this of the gaze or the fist's way (40)
//   chain <s>             a landed dash punch keeps the chain open this long (1.5)
//   nodash                no dash: the fists' own hits only
//   fx <0|1>              the electricity on Jin's body (1)
//   fx_name <name|hex>    a game particle system to try first (up to 6; the defaults after)
//   fx_every <s>          a one-shot effect that ended starts again after this (0.25)
//   probe                 the effects' search logged in full

inline constexpr float kHoldDefault = 0.3f;
inline constexpr float kHoldOffDefault = 1.0f;
inline constexpr float kHoldLeast = 0.1f;
inline constexpr float kHoldMost = 3.0f;
// The ranges, cm, for a player of kReferenceHeightCm (the owner's capture, with room either side).
inline constexpr float kForwardMin = -10.0f, kForwardMax = 20.0f;
inline constexpr float kSideMin = 10.0f, kSideMax = 36.0f;
inline constexpr float kBelowMin = 28.0f, kBelowMax = 60.0f;
inline constexpr float kRangeMost = 120.0f;
// The owner's calibration at the capture (calibration.ini 2026-12-11 13:33: eye height 146.6 cm,
// height from the span 146 cm): the ranges scale with the player's own.
inline constexpr float kReferenceHeightCm = 146.0f;
inline constexpr float kScaleLeast = 0.75f, kScaleMost = 1.35f;
inline constexpr float kHeightLeast = 100.0f, kHeightMost = 230.0f;
// A fist: grip and trigger both past this (the hand-to-hand stance logs 1.00/1.00).
inline constexpr float kFist = 0.6f;
inline constexpr float kReachDefault = 800.0f;  // cm: Mushin's own dash reach
inline constexpr float kReachLeast = 150.0f, kReachMost = 2000.0f;
inline constexpr float kNear = 120.0f;  // cm: nearer, the fist reaches him itself
inline constexpr float kConeDefault = 40.0f;
inline constexpr float kChainDefault = 1.5f;
inline constexpr uint64_t kFxEveryDefaultMs = 250;
inline constexpr int kMostFxNames = 6;

struct Range {
    float min = 0.0f, max = 0.0f;
    bool In(float v, float scale) const { return std::isfinite(v) && v >= min * scale && v <= max * scale; }
};

struct Settings {
    bool on = true;
    uint64_t holdMs = static_cast<uint64_t>(kHoldDefault * 1000.0f + 0.5f);
    uint64_t holdOffMs = static_cast<uint64_t>(kHoldOffDefault * 1000.0f + 0.5f);
    Range forward{kForwardMin, kForwardMax};
    Range side{kSideMin, kSideMax};
    Range below{kBelowMin, kBelowMax};
    float heightCm = 0.0f;  // 0: calibration.ini's
    bool thumbs = true;
    bool dash = true;
    float reach = kReachDefault;
    float cone = kConeDefault;
    float chain = kChainDefault;
    bool fx = true;
    uint64_t fxName[kMostFxNames] = {};
    int fxNames = 0;
    uint64_t fxEveryMs = kFxEveryDefaultMs;
    bool probe = false;
    int badLines = 0;
    std::string firstBad;
};

// The game's string hash (EffectCatalogue.h NameHash): h = h * 101 + lower(c).
inline constexpr uint64_t NameHash(const char* s) {
    uint64_t h = 0;
    for (; s && *s; ++s) {
        const char c = (*s >= 'A' && *s <= 'Z') ? static_cast<char>(*s - 'A' + 'a') : *s;
        h = h * 101u + static_cast<uint8_t>(c);
    }
    return h;
}

namespace detail {
inline bool Number(const std::string& w, double* v) {
    if (w.empty()) return false;
    char* end = nullptr;
    *v = std::strtod(w.c_str(), &end);
    return end && *end == '\0' && std::isfinite(*v);
}
inline bool Flag(const std::string& w, bool* out) {
    if (w == "1" || w == "on" || w == "yes") return *out = true, true;
    if (w == "0" || w == "off" || w == "no") return *out = false, true;
    return false;
}
// A name (hashed) or a hex hash (with 0x, or 16 hex digits).
inline bool NameOrHex(const std::string& w, uint64_t* out) {
    if (w.empty()) return false;
    const bool prefixed = w.size() > 2 && w[0] == '0' && (w[1] == 'x' || w[1] == 'X');
    const std::string digits = prefixed ? w.substr(2) : w;
    bool hex = (prefixed || digits.size() == 16) && !digits.empty() && digits.size() <= 16;
    for (char c : digits) hex = hex && std::isxdigit(static_cast<unsigned char>(c));
    if (hex) {
        *out = std::strtoull(digits.c_str(), nullptr, 16);
        return *out != 0;
    }
    *out = NameHash(w.c_str());
    return *out != 0;
}
}  // namespace detail

// raiken.txt's text (`exists` false: no file: off).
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
        std::string w[4];
        int n = 0;
        while (n < 4 && in >> w[n]) ++n;
        if (n == 0) continue;
        for (char& c : w[0]) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        bool ok = false;
        double a = 0.0, b = 0.0;
        if (n == 1) {
            if (w[0] == "off") s.on = false, ok = true;
            else if (w[0] == "on") s.on = true, ok = true;
            else if (w[0] == "nodash") s.dash = false, ok = true;
            else if (w[0] == "probe") s.probe = true, ok = true;
        } else if (n == 2) {
            if (w[0] == "fx_name") {
                uint64_t h = 0;
                if (s.fxNames < kMostFxNames && detail::NameOrHex(w[1], &h)) {
                    s.fxName[s.fxNames++] = h;
                    ok = true;
                }
            } else if (w[0] == "thumbs") {
                ok = detail::Flag(w[1], &s.thumbs);
            } else if (w[0] == "fx") {
                ok = detail::Flag(w[1], &s.fx);
            } else if (w[0] == "dash") {
                ok = detail::Flag(w[1], &s.dash);
            } else if (detail::Number(w[1], &a)) {
                if (w[0] == "hold" && a >= kHoldLeast && a <= kHoldMost) {
                    s.holdMs = static_cast<uint64_t>(a * 1000.0 + 0.5), ok = true;
                } else if (w[0] == "hold_off" && a >= kHoldLeast && a <= kHoldMost) {
                    s.holdOffMs = static_cast<uint64_t>(a * 1000.0 + 0.5), ok = true;
                } else if (w[0] == "height" && (a == 0.0 || (a >= kHeightLeast && a <= kHeightMost))) {
                    s.heightCm = static_cast<float>(a), ok = true;
                } else if (w[0] == "reach" && a * 100.0 >= kReachLeast && a * 100.0 <= kReachMost) {
                    s.reach = static_cast<float>(a * 100.0), ok = true;
                } else if (w[0] == "cone" && a >= 5.0 && a <= 90.0) {
                    s.cone = static_cast<float>(a), ok = true;
                } else if (w[0] == "chain" && a >= 0.0 && a <= 10.0) {
                    s.chain = static_cast<float>(a), ok = true;
                } else if (w[0] == "fx_every" && a >= 0.05 && a <= 10.0) {
                    s.fxEveryMs = static_cast<uint64_t>(a * 1000.0 + 0.5), ok = true;
                }
            }
        } else if (n == 3 && detail::Number(w[1], &a) && detail::Number(w[2], &b) && a <= b &&
                   std::fabs(a) <= kRangeMost && std::fabs(b) <= kRangeMost) {
            const Range r{static_cast<float>(a), static_cast<float>(b)};
            if (w[0] == "forward") s.forward = r, ok = true;
            else if (w[0] == "side" && a >= 0.0) s.side = r, ok = true;
            else if (w[0] == "below" && a >= 0.0) s.below = r, ok = true;
        }
        if (!ok) {
            if (s.badLines == 0) s.firstBad = line;
            ++s.badLines;
        }
    }
    return s;
}

// The ranges' scale for a player `heightCm` tall (0 or not finite: 1).
inline float ScaleFor(float heightCm) {
    if (!std::isfinite(heightCm) || !(heightCm > 0.0f)) return 1.0f;
    const float k = heightCm / kReferenceHeightCm;
    return k < kScaleLeast ? kScaleLeast : (k > kScaleMost ? kScaleMost : k);
}

// calibration.ini's height (AutoCalibrate.h RecordText): eye_height_cm, else height_from_span_cm
// (the owner's were 146.6 and 146: kReferenceHeightCm stands for both). 0 when neither.
inline float CalibratedHeight(const std::string& ini) {
    const auto value = [&](const char* key, float* out) {
        const std::string k = std::string(key) + "=";
        size_t at = 0;
        while ((at = ini.find(k, at)) != std::string::npos) {
            if (at == 0 || ini[at - 1] == '\n' || ini[at - 1] == '\r') {
                double v = 0.0;
                const std::string rest = ini.substr(at + k.size(), 16);
                char* end = nullptr;
                v = std::strtod(rest.c_str(), &end);
                if (end != rest.c_str() && std::isfinite(v) && v >= kHeightLeast && v <= kHeightMost) {
                    *out = static_cast<float>(v);
                    return true;
                }
                return false;
            }
            at += k.size();
        }
        return false;
    };
    float h = 0.0f;
    if (value("eye_height_cm", &h)) return h;
    if (value("height_from_span_cm", &h)) return h;
    return 0.0f;
}

// --- The stance ------------------------------------------------------------------------------

// One image of the player's hands, in the headset's tracking space (OpenXR: metres, Y up, the
// head looks along -Z), 0 the left.
struct PoseInput {
    uint64_t now = 0;
    bool headValid = false;
    float head[3] = {};
    float headQ[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    bool handValid[2] = {};
    float hand[2][3] = {};
    float grip[2] = {};
    float trigger[2] = {};
    bool free[2] = {};    // the hand holds nothing (the fist gate's: no weapon, gadget or rein)
    int rest[2] = {-1, -1};  // the thumb rest: -1 no such sensor, 0 or 1
    float scale = 1.0f;   // ScaleFor the player's height
    bool active = false;  // Raiken is on now (the exit's hold applies)
};

// Why the stance is not held (the first that fails), for the log.
enum class Miss : uint8_t { None, NotTracked, NotFists, NotFree, Thumbs, Forward, Side, Below };

inline const char* MissName(Miss m) {
    switch (m) {
        case Miss::None: return "held";
        case Miss::NotTracked: return "the head or a hand not tracked";
        case Miss::NotFists: return "not both fists (grip and trigger)";
        case Miss::NotFree: return "a hand holds something";
        case Miss::Thumbs: return "a thumb is off its thumb rest";
        case Miss::Forward: return "a fist too far ahead or behind";
        case Miss::Side: return "a fist not at its side of the ribs";
        case Miss::Below: return "a fist too high or too low";
    }
    return "?";
}

// Where a hand is against the head, level (cm): ahead, out to its own side (the left hand to the
// left), and below.
struct Place {
    float forward = 0.0f, side = 0.0f, below = 0.0f;
};

// The head's level forward and right (X and Z; Y is up) from its turn.
inline void Level(const float q[4], float forward[3], float right[3]) {
    // (0, 0, -1) turned by q (x, y, z, w).
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    float f[3] = {-(2.0f * (x * z + w * y)), -(2.0f * (y * z - w * x)), -(1.0f - 2.0f * (x * x + y * y))};
    float len = std::sqrt(f[0] * f[0] + f[2] * f[2]);
    if (!(len > 1.0e-3f)) {
        f[0] = 0.0f;
        f[2] = -1.0f;
        len = 1.0f;
    }
    forward[0] = f[0] / len;
    forward[1] = 0.0f;
    forward[2] = f[2] / len;
    right[0] = -forward[2];
    right[1] = 0.0f;
    right[2] = forward[0];
}

inline Place PlaceOf(const PoseInput& in, int side) {
    float forward[3], right[3];
    Level(in.headQ, forward, right);
    float d[3];
    for (int k = 0; k < 3; ++k) d[k] = (in.hand[side][k] - in.head[k]) * 100.0f;
    Place p;
    p.forward = d[0] * forward[0] + d[2] * forward[2];
    const float r = d[0] * right[0] + d[2] * right[2];
    p.side = side == 0 ? -r : r;
    p.below = -d[1];
    return p;
}

inline Miss Check(const Settings& s, const PoseInput& in, Place out[2]) {
    if (!in.headValid || !in.handValid[0] || !in.handValid[1]) return Miss::NotTracked;
    for (int side = 0; side < 2; ++side) {
        if (!(in.grip[side] >= kFist && in.trigger[side] >= kFist)) return Miss::NotFists;
    }
    if (!in.free[0] || !in.free[1]) return Miss::NotFree;
    if (s.thumbs) {
        for (int side = 0; side < 2; ++side) {
            if (in.rest[side] == 0) return Miss::Thumbs;  // -1: no sensor, not asked
        }
    }
    const float k = std::isfinite(in.scale) && in.scale > 0.0f ? in.scale : 1.0f;
    for (int side = 0; side < 2; ++side) {
        out[side] = PlaceOf(in, side);
        if (!s.forward.In(out[side].forward, k)) return Miss::Forward;
        if (!s.side.In(out[side].side, k)) return Miss::Side;
        if (!s.below.In(out[side].below, k)) return Miss::Below;
    }
    return Miss::None;
}

struct StanceOut {
    bool fire = false;     // the stance held its time: the toggle now
    bool holding = false;  // in the stance now (counting, or fired and not yet let go)
    bool began = false;    // the stance was taken this image (for the log)
    bool dropped = false;  // ... and let go before its time
    Miss miss = Miss::None;
    uint64_t heldMs = 0;
    Place place[2];
};

// The stance's beat: fires once when held `hold` (or `hold_off` while Raiken is on); then not
// again until the stance is let go.
class Stance {
public:
    StanceOut Update(const Settings& s, const PoseInput& in) {
        StanceOut out;
        out.miss = s.on ? Check(s, in, out.place) : Miss::NotTracked;
        const bool in_ = out.miss == Miss::None;
        if (!in_) {
            out.dropped = held_ && !fired_;
            out.heldMs = held_ ? in.now - since_ : 0;
            held_ = fired_ = false;
            return out;
        }
        if (!held_) {
            held_ = true;
            fired_ = false;
            since_ = in.now;
            out.began = true;
        }
        out.holding = true;
        out.heldMs = in.now - since_;
        const uint64_t need = in.active ? s.holdOffMs : s.holdMs;
        if (!fired_ && out.heldMs >= need) {
            fired_ = true;
            out.fire = true;
        }
        return out;
    }
    bool held() const { return held_; }

private:
    bool held_ = false;
    bool fired_ = false;
    uint64_t since_ = 0;
};

// --- The flurry's dash target -----------------------------------------------------------------

// An enemy, on the ground against Jin (cm: dx, dy).
struct Foe {
    uint64_t who = 0;
    float dx = 0.0f, dy = 0.0f;
};

struct Pick {
    int index = -1;
    float gap = 0.0f;     // cm on the ground
    float off = 180.0f;   // degrees from the nearer of the gaze and the fist's way
    bool byGaze = false;
};

inline float OffHeading(float dx, float dy, float heading) {
    const float len = std::sqrt(dx * dx + dy * dy);
    if (!(len > 1.0f) || !std::isfinite(heading)) return 180.0f;
    float c = (dx * std::cos(heading) + dy * std::sin(heading)) / len;
    c = c < -1.0f ? -1.0f : (c > 1.0f ? 1.0f : c);
    return std::acos(c) * 57.29578f;
}

// The enemy a punch dashes to: beyond kNear and within `reach` on the ground, within `cone` of
// the gaze (`gazeKnown`, radians) or of the fist's flat way (`wayKnown`, radians); the one
// nearest the aim (within 10 degrees, the nearer). `avoid` (the chain's last): another one first.
inline Pick Choose(const Settings& s, const Foe* foes, int n, bool gazeKnown, float gaze, bool wayKnown,
                   float way, uint64_t avoid) {
    Pick best, fallback;
    for (int i = 0; foes && i < n; ++i) {
        if (!foes[i].who) continue;
        const float gap = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
        if (!std::isfinite(gap) || gap < kNear || gap > s.reach) continue;
        const float byGaze = gazeKnown ? OffHeading(foes[i].dx, foes[i].dy, gaze) : 180.0f;
        const float byWay = wayKnown ? OffHeading(foes[i].dx, foes[i].dy, way) : 180.0f;
        const float off = std::fmin(byGaze, byWay);
        if (!(off <= s.cone)) continue;
        Pick& into = foes[i].who == avoid ? fallback : best;
        const bool better = into.index < 0 || (std::fabs(off - into.off) > 10.0f ? off < into.off : gap < into.gap);
        if (better) {
            into.index = i;
            into.gap = gap;
            into.off = off;
            into.byGaze = byGaze <= byWay;
        }
    }
    return best.index >= 0 ? best : fallback;
}

// The chain: open for `chain` s after a landed dash punch; the next dash prefers another enemy.
class Chain {
public:
    void Landed(uint64_t who, uint64_t nowMs) {
        last_ = who;
        at_ = nowMs;
        ++links_;
    }
    void Missed() { *this = Chain{}; }
    bool Open(uint64_t nowMs, float chainS) const {
        return at_ != 0 && nowMs >= at_ && static_cast<float>(nowMs - at_) <= chainS * 1000.0f;
    }
    uint64_t Avoid(uint64_t nowMs, float chainS) {
        if (!Open(nowMs, chainS)) {
            links_ = 0;
            return 0;
        }
        return last_;
    }
    int links() const { return links_; }

private:
    uint64_t last_ = 0;
    uint64_t at_ = 0;
    int links_ = 0;
};

// --- The electricity on Jin's body ----------------------------------------------------------

// The game's particle systems tried for it, in order, after raiken.txt's own `fx_name`s: every
// one found is used (each on the joints below). Names whose hashes are in the game's data
// (core_common.sprig, read 2026-12-11; which of them are psys the game says: a name that is not
// a particle system is passed over): the lightning effect's parts, the sparks' bursts, the glow's
// flash and the embers'.
inline constexpr const char* kFxDefaults[] = {"lightning_02", "lightning_03", "lightning_04",
                                              "lightning_05", "lightning_06", "sparks_burst",
                                              "sparks_start", "glow_flash",   "embers_burst"};
inline constexpr int kFxDefaultCount = static_cast<int>(sizeof(kFxDefaults) / sizeof(kFxDefaults[0]));
// At most this many psys at once (each started on every joint).
inline constexpr int kMostFx = 3;

// Jin's joints (ProxyPose.h, the game's palette indices; GrassTouch.h uses the arms'), the fists
// first: two of each there, so they are the brightest.
struct FxJoint {
    int32_t index;
    const char* name;
    int weight;  // effects started on it
};
inline constexpr FxJoint kFxJoints[] = {
    {513, "left fist", 2},     {561, "right fist", 2},    {505, "left forearm", 1},
    {553, "right forearm", 1}, {499, "left upper arm", 1}, {546, "right upper arm", 1},
    {10, "chest", 1},          {5, "spine", 1},           {3, "hips", 1},
    {596, "left shin", 1},     {617, "right shin", 1},
};
inline constexpr int kFxJointCount = static_cast<int>(sizeof(kFxJoints) / sizeof(kFxJoints[0]));
inline constexpr int FxSlots() {
    int n = 0;
    for (const FxJoint& j : kFxJoints) n += j.weight;
    return n;
}

// The place on a joint of the `k`-th effect there (cm, in the joint's frame): a little apart so
// two on one fist do not sit on each other.
inline void FxPlace(int k, float out[4]) {
    out[0] = k == 0 ? 0.0f : 3.0f;
    out[1] = k == 0 ? 0.0f : -2.0f;
    out[2] = 0.0f;
    out[3] = 1.0f;
}

}  // namespace tsv::raiken
