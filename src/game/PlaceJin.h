#pragma once

// Placing Jin somewhere else in the world (docs/PLACE-JIN.md): the pure part, tested offline by
// place_jin_selftest. The game side is PlaceJinGame.cpp.
//
// What the game does [static, build v1053.9.1110.1020]: every warp (a load, fast travel, a
// respawn) goes through the warp object's states (+0x180BD00 has their names). Its state 31,
// SetTransforms (+0x916BC0, entered from the state setter +0x91A3A0), places the hero:
//   1. SetWorldMatrix(hero, matrix) +0x93F2E0: the world matrix (rows: x, y, z axes, then the
//      place, cm) turned into the hero's local turn (+0x110) and place (+0x120), then the
//      entity's vtable +0x160 (TransformChanged +0x5930B0: +0x150, the joints, the physics body,
//      the render proxy);
//   2. vtable +0x178 and +0x180 with a zero vector: his velocity (+0x1E0) and spin (+0x1F0);
//   3. the horse, if he rides: the mod puts the horse he rides ([Jin + 0xAE8]) at his spot with
//      the same SetWorldMatrix at the last place (bout 256: in the saddle, he was back where his
//      horse stood 1.5 s later); under a parent (attached) it still refuses;
//   4. if he is in the world (+0xE2 bit 4): vtable +0x168, CHero's reset after a warp
//      (+0x8F05E0: his locomotion and its timers).
// The mod makes the same calls, in the same order, on the game's thread. What the warp's other
// states do (the black screen, LoadRegion, WaitForTerrainDraw) the mod does its own way: it
// holds Jin at the spot (placed again each image, no velocity) until the game's own ground ray
// finds the ground under it, then puts him on that ground and lets go.
//
// Units: cm, the game's world, Z up. A yaw is in degrees about +Z, 0 facing +X, 90 facing +Y
// (Jin's model space: X forward, Y left, Z up).

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "game/GamePieces.h"

namespace tsv::placejin {

// --- The game's code it calls (found at its place, else by its pattern; GamePieces.h) -----------
// The same patterns as src/core/Signatures.h (place_jin_selftest checks they agree).

enum PieceId : int { kSetWorldMatrix, kTransformChanged, kSetVelocity, kSetSpin, kHeroReset, kPieceCount };

inline constexpr pieces::Piece kPieces[kPieceCount] = {
    {"SetWorldMatrix (+0x93F2E0)", 0x93F2E0,
     "40 53 48 81 EC C0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 B0 00 00 00 48 8B D9 "
     "48 8B 49 38 48 85 C9 74 ?? 80 BB F4 00 00 00 00 74 ?? 48 63 83 F0 00 00 00 48 FF C0 48 C1 "
     "E0 06 48 03 81 78 02 00 00 0F 10 00 0F 10 48 10 0F 29 44 24 20 0F 10 40 20 0F 29 4C 24 30 "
     "0F 10 48 30 EB ?? 0F 28 05 ?? ?? ?? ?? 0F 28 0D ?? ?? ?? ?? 0F 29 44 24 20 0F 28 05 ?? ?? ?? "
     "?? 0F 29 4C 24 30 0F 28 0D ?? ?? ?? ?? 4C 8B CA 0F 29 4C 24 50 33 D2 0F 29 44 24 40 4C 8D 44 "
     "24 20 48 8D 4C 24 60 E8 ?? ?? ?? ?? 48 8D 93 20 01 00 00 45 33 C9 4C 8D 44 24 60 48 8D 4C 24 "
     "60 E8 ?? ?? ?? ??"},
    {"TransformChanged (+0x5930B0, vtable +0x160)", 0x5930B0,
     "40 57 48 83 EC 20 F6 81 E2 00 00 00 04"},
    {"the velocity setter (+0x591F50, vtable +0x178)", 0x591F50,
     "40 53 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 48 8B 8B 28 03 00 00 48 85 C9 74 ?? 48 39 59 40 75 "
     "?? 48 83 C4 20 5B E9 ?? ?? ?? ?? 48 83 C4 20 5B C3 40 53"},
    {"the spin setter (+0x591F80, vtable +0x180)", 0x591F80,
     "40 53 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 48 8B 8B 28 03 00 00 48 85 C9 74 ?? 48 39 59 40 75 "
     "?? 48 83 C4 20 5B E9 ?? ?? ?? ?? 48 83 C4 20 5B C3 49 8B C0"},
    {"CHero's reset after a warp (+0x8F05E0, vtable +0x168)", 0x8F05E0,
     "41 55 41 56 48 83 EC 28 48 89 5C 24 40"},
};
// Their names in src/core/Signatures.h, in the same order.
inline constexpr const char* kSignatureNames[kPieceCount] = {
    "SetWorldMatrix", "EntityTransformChanged", "FragmentVelocity", "EntitySetSpin",
    "HeroTeleportReset"};

// The hero's vtable slots the warp's SetTransforms calls, each checked to be the piece above.
inline constexpr uintptr_t kSlotTransformChanged = 0x160;
inline constexpr uintptr_t kSlotReset = 0x168;
inline constexpr uintptr_t kSlotVelocity = 0x178;
inline constexpr uintptr_t kSlotSpin = 0x180;
inline constexpr uintptr_t kSlotClassId = 0x20;  // `mov eax, 0Fh; ret` for CHero
// Jin's fields (SetWorldMatrix's own reads; ForeignWeapon.h for +0xE2 and +0x150).
inline constexpr uintptr_t kWorldMatrix = 0x150;  // 16 floats, rows, the place last
inline constexpr uintptr_t kParent = 0x38;        // with kAttached set: placed under a parent
inline constexpr uintptr_t kAttached = 0xF4;      // byte
inline constexpr uintptr_t kWorldFlags = 0xE2;    // byte: bit 4 is "in the world"
inline constexpr uint8_t kInWorld = 4;
inline constexpr uintptr_t kBody = 0x328;          // [[Jin + 0x328] + 0x40]: what his ground check
inline constexpr uintptr_t kBodyIgnore = 0x40;     // leaves out (CameraProbe.cpp)

// --- Where to -------------------------------------------------------------------------------

struct Spot {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float yaw = 0.0f;      // degrees about +Z
    bool hasYaw = false;   // no yaw: he keeps the way he faces
};

// The island's reach, with room to spare (the shore spawn is (60334, -266742, -453)): a spot
// further out is a typing mistake, not a place.
inline constexpr float kMostAcross = 2000000.0f;  // cm, |x| and |y|
inline constexpr float kMostHeight = 200000.0f;   // cm, |z|

inline bool Sane(const Spot& s, std::string* why) {
    auto bad = [&](const char* text) {
        if (why) *why = text;
        return false;
    };
    if (!std::isfinite(s.x) || !std::isfinite(s.y) || !std::isfinite(s.z)) {
        return bad("a number is not finite");
    }
    if (s.hasYaw && !std::isfinite(s.yaw)) return bad("the yaw is not finite");
    if (std::fabs(s.x) > kMostAcross || std::fabs(s.y) > kMostAcross) {
        return bad("x or y is further than 20 km from the world's origin");
    }
    if (std::fabs(s.z) > kMostHeight) return bad("z is further than 2 km up or down");
    return true;
}

// place.txt: "x y z" or "x y z yaw" (cm, degrees). Spaces, tabs, commas, semicolons and new
// lines part the numbers; '#' starts a comment to the line's end. Nothing else is allowed.
// `why` (if given) says what is wrong when it returns false. An empty file is not a spot.
inline bool ParseSpot(const std::string& text, Spot* out, std::string* why) {
    auto bad = [&](const std::string& text_) {
        if (why) *why = text_;
        return false;
    };
    float v[4] = {};
    int n = 0;
    size_t at = 0;
    while (at < text.size()) {
        const char c = text[at];
        if (c == '#') {
            while (at < text.size() && text[at] != '\n') ++at;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ',' || c == ';') {
            ++at;
            continue;
        }
        size_t end = at;
        while (end < text.size() && text[end] != ' ' && text[end] != '\t' && text[end] != '\r' &&
               text[end] != '\n' && text[end] != ',' && text[end] != ';' && text[end] != '#') {
            ++end;
        }
        const std::string word = text.substr(at, end - at);
        char* stop = nullptr;
        const float f = std::strtof(word.c_str(), &stop);
        if (!stop || *stop != '\0' || stop == word.c_str()) {
            return bad("\"" + word + "\" is not a number");
        }
        if (n >= 4) return bad("more than four numbers (x y z [yaw])");
        v[n++] = f;
        at = end;
    }
    if (n == 0) return bad("no numbers (write x y z, or x y z yaw)");
    if (n < 3) return bad("fewer than three numbers (write x y z, or x y z yaw)");
    Spot s;
    s.x = v[0];
    s.y = v[1];
    s.z = v[2];
    s.hasYaw = n == 4;
    s.yaw = s.hasYaw ? v[3] : 0.0f;
    if (!Sane(s, why)) return false;
    *out = s;
    return true;
}

// --- The matrix SetWorldMatrix takes ------------------------------------------------------------
// 16 floats, row by row: the x, y and z axes (w 0), then the place (w 1).

inline constexpr float kPi = 3.14159265358979f;

// Facing `yawDeg` about +Z, standing up, at `p`.
inline void YawMatrix(float yawDeg, const float p[3], float m[16]) {
    const float r = yawDeg * kPi / 180.0f;
    const float c = std::cos(r), s = std::sin(r);
    const float rows[16] = {c,    s,    0.0f, 0.0f,  //
                            -s,   c,    0.0f, 0.0f,  //
                            0.0f, 0.0f, 1.0f, 0.0f,  //
                            p[0], p[1], p[2], 1.0f};
    for (int i = 0; i < 16; ++i) m[i] = rows[i];
}

// The way the x axis faces, in degrees about +Z (0 when it points straight up or down).
inline float YawOf(const float m[16]) {
    if (std::fabs(m[0]) < 1e-6f && std::fabs(m[1]) < 1e-6f) return 0.0f;
    return std::atan2(m[1], m[0]) * 180.0f / kPi;
}

// The axes of `current` are a turn (each about 1 long, each square to the others).
inline bool IsTurn(const float m[16]) {
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(m[i])) return false;
    }
    for (int a = 0; a < 3; ++a) {
        const float* u = m + a * 4;
        const float len = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        if (std::fabs(len - 1.0f) > 0.05f) return false;
        for (int b = a + 1; b < 3; ++b) {
            const float* w = m + b * 4;
            if (std::fabs(u[0] * w[0] + u[1] * w[1] + u[2] * w[2]) > 0.05f) return false;
        }
    }
    return true;
}

// The matrix to place him with: the spot's yaw if it has one, else his own heading (from his
// world matrix `current`, upright again); at `p`.
inline void PlaceMatrix(const Spot& s, const float current[16], const float p[3], float m[16]) {
    float yaw = s.yaw;
    if (!s.hasYaw) yaw = current && IsTurn(current) ? YawOf(current) : 0.0f;
    YawMatrix(yaw, p, m);
}

// --- The steps, as the game's thread takes them ---------------------------------------------------

inline constexpr uint64_t kSteadyMs = 1000;     // Jin ready and in play this long before the move
inline constexpr uint64_t kWaitMostMs = 180000; // a request waits this long for him at most
inline constexpr uint64_t kHoldMostMs = 20000;  // held at the spot this long at most
inline constexpr uint64_t kNoRayHoldMs = 6000;  // held this long when no ray can be cast at all
inline constexpr float kRayAbove = 200.0f;      // the ground ray starts this far above the spot
inline constexpr float kRayBelow = 3000.0f;     // and ends this far below it
inline constexpr float kSameGround = 30.0f;     // cm: two rays found the same ground
inline constexpr int kGroundTimes = 3;          // rays in a row on the same ground: it is loaded
inline constexpr float kStandAbove = 2.0f;      // cm above the ground found

enum class Phase { Idle, Waiting, Holding, Done, Failed };

inline const char* PhaseName(Phase p) {
    switch (p) {
        case Phase::Waiting: return "waiting for Jin";
        case Phase::Holding: return "holding him at the spot";
        case Phase::Done: return "done";
        case Phase::Failed: return "failed";
        default: return "idle";
    }
}

// What the game's thread sees at one image.
struct Seen {
    uint64_t now = 0;
    bool ready = false;     // Jin there, the game's code as expected, in the world, not attached
    bool inPlay = false;    // the gameplay camera (not a cutscene, a menu or the title)
    bool sameJin = true;    // the same Jin as when the hold began (a load makes a new one)
    bool rayCast = false;   // a ground ray could be cast this image
    bool rayHit = false;    // and it found ground
    float groundZ = 0.0f;   // there
};

// What to do at this image.
struct Act {
    bool place = false;     // SetWorldMatrix and no velocity, at (spot x, y, z)
    float z = 0.0f;
    bool reset = false;     // then CHero's reset after a warp (vtable +0x168)
    bool log = false;       // a step worth a line: `why`
    const char* why = "";
};

class Placer {
public:
    // A new request replaces one under way.
    void Request(const Spot& s, uint64_t now) {
        spot_ = s;
        phase_ = Phase::Waiting;
        asked_ = now;
        steadySince_ = 0;
        holdSince_ = 0;
        groundTimes_ = 0;
        anyRay_ = false;
        lastGround_ = 0.0f;
        finalZ_ = s.z;
        groundFound_ = false;
    }
    void Cancel() { phase_ = Phase::Idle; }

    Phase phase() const { return phase_; }
    const Spot& spot() const { return spot_; }
    float finalZ() const { return finalZ_; }
    // Done on the ground the ray found (not let go at the spot's height).
    bool groundFound() const { return groundFound_; }
    bool busy() const { return phase_ == Phase::Waiting || phase_ == Phase::Holding; }

    Act Step(const Seen& s) {
        Act a;
        switch (phase_) {
            case Phase::Waiting: {
                if (s.now - asked_ > kWaitMostMs) {
                    phase_ = Phase::Failed;
                    return Logged(a, "Jin was never ready and in play: nothing was moved");
                }
                if (!s.ready || !s.inPlay) {
                    steadySince_ = 0;
                    return a;
                }
                if (!steadySince_) steadySince_ = s.now ? s.now : 1;
                if (s.now - steadySince_ < kSteadyMs) return a;
                phase_ = Phase::Holding;
                holdSince_ = s.now;
                a.place = true;
                a.z = spot_.z;
                a.reset = true;
                return Logged(a, "moved to the spot; holding him there until the ground is found");
            }
            case Phase::Holding: {
                if (!s.sameJin) {
                    phase_ = Phase::Failed;
                    return Logged(a, "Jin changed while he was held (a load?): let go");
                }
                if (!s.ready) {
                    // A menu or the game's own move: wait, but not forever.
                    if (s.now - holdSince_ > kHoldMostMs) {
                        phase_ = Phase::Failed;
                        return Logged(a, "Jin was not ready again before the hold ran out: let go");
                    }
                    return a;
                }
                if (s.rayCast) anyRay_ = true;
                if (s.rayCast && s.rayHit && std::isfinite(s.groundZ)) {
                    if (groundTimes_ > 0 && std::fabs(s.groundZ - lastGround_) <= kSameGround) {
                        ++groundTimes_;
                    } else {
                        groundTimes_ = 1;
                    }
                    lastGround_ = s.groundZ;
                } else if (s.rayCast) {
                    groundTimes_ = 0;
                }
                if (groundTimes_ >= kGroundTimes) {
                    phase_ = Phase::Done;
                    groundFound_ = true;
                    finalZ_ = lastGround_ + kStandAbove;
                    a.place = true;
                    a.z = finalZ_;
                    a.reset = true;
                    return Logged(a, "the ground is there: put on it and let go");
                }
                const uint64_t most = anyRay_ ? kHoldMostMs : kNoRayHoldMs;
                if (s.now - holdSince_ > most) {
                    phase_ = Phase::Done;
                    finalZ_ = spot_.z;
                    a.place = true;
                    a.z = finalZ_;
                    a.reset = true;
                    return Logged(a, anyRay_ ? "no ground found in time: let go at the spot's height"
                                             : "no ray could be cast: let go at the spot's height");
                }
                // Held: placed again, no velocity, no reset.
                a.place = true;
                a.z = spot_.z;
                return a;
            }
            default:
                return a;
        }
    }

private:
    static Act Logged(Act a, const char* why) {
        a.log = true;
        a.why = why;
        return a;
    }

    Spot spot_;
    Phase phase_ = Phase::Idle;
    uint64_t asked_ = 0, steadySince_ = 0, holdSince_ = 0;
    int groundTimes_ = 0;
    bool anyRay_ = false;
    bool groundFound_ = false;
    float lastGround_ = 0.0f;
    float finalZ_ = 0.0f;
};

// --- place.txt --------------------------------------------------------------------------------

// The file is acted on when its text changes after the mod first read it: the text there at
// launch is only remembered, so an old file never moves Jin at the next load.
struct FileWatch {
    bool seen = false;
    std::string last;

    // True when `text` (present or not) is new and should be acted on.
    bool Changed(bool present, const std::string& text) {
        const std::string now = present ? text : std::string();
        if (!seen) {
            seen = true;
            last = now;
            return false;
        }
        if (now == last) return false;
        last = now;
        return present && !now.empty();
    }
};

}  // namespace tsv::placejin
