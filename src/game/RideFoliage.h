#pragma once

// Riding and the world's distances (foliage.txt's ride words, docs/RIDE-POPIN.md). On foot
// the foliage layers stay exactly as set; on a horse moving at `ride_speed` or more, the grass's
// far end, every mesh's LOD (`bushes`, LOD_ADJUST) and the sun's shadow distance reach further
// by the ride factors, ramped like any other layer change (FoliageLayers.h Ramp, MaskClock).
// Also the grass tile list's census for the probe: which tiles the game lists around the camera,
// which of them are not loaded yet, and how near the nearest missing one is, ahead of the rider.
// No game or Windows code here, so the logic can be tested on its own.
//
// The tile list [static, build v1053.9.1110.1020]: the tile pass (+0x7987CD) walks
// [[+0x33B09C0]+0x3A0], count [+0x3A8], 0x48 bytes a tile. A tile: +0x08 its resource, +0x10..
// +0x1C the cells x0, y0, x1, y1 (int; the box is x0*c .. (x1-1)*c, c = 39.0625 cm at +0x113A40C),
// +0x20 an int whose sign bit must be set for the tile to be looked at. The resource's dword at
// +0x9C (+0x626F90 -> +0x7E10C0, the sign bit) says it is loaded; a tile without it is skipped
// (or put on the pass's second list), so it is not drawn: grass that is not loaded yet.

#include "game/FoliageLayers.h"

#include <cmath>
#include <cstdint>

namespace tsv::foliage::ride {

inline constexpr float kSmoothing = 0.5f;     // s, the speed's low-pass
inline constexpr double kGap = 1.0;            // s without a sample: start again
inline constexpr float kJumpCm = 5000.0f;      // a jump this far between samples: start again
inline constexpr float kOffShare = 0.6f;       // under this share of ride_speed ...
inline constexpr double kOffHold = 4.0;        // ... for this long: the riding tune ends

// The horse's horizontal speed in m/s (positions in cm, Z up), smoothed, and its heading.
class SpeedMeter {
public:
    float Update(double now, const float pos[3]) {
        if (have_ && now == last_) return speed_;  // the same sample again
        if (!have_ || !(now - last_ > 0.0) || now - last_ > kGap) {
            Start(now, pos);
            return speed_;
        }
        const float dt = static_cast<float>(now - last_);
        const float dx = pos[0] - pos_[0], dy = pos[1] - pos_[1];
        const float cm = std::sqrt(dx * dx + dy * dy);
        if (!(cm == cm) || cm > kJumpCm) {
            Start(now, pos);
            return speed_;
        }
        const float v = cm / dt / 100.0f;
        const float k = dt / kSmoothing;
        speed_ += (v - speed_) * (k > 1.0f ? 1.0f : k);
        if (cm > 1.0f) {
            const float kk = k > 1.0f ? 1.0f : k;
            dir_[0] += (dx / cm - dir_[0]) * kk;
            dir_[1] += (dy / cm - dir_[1]) * kk;
            const float n = std::sqrt(dir_[0] * dir_[0] + dir_[1] * dir_[1]);
            if (n > 1e-4f) {
                dir_[0] /= n;
                dir_[1] /= n;
            }
        }
        last_ = now;
        pos_[0] = pos[0];
        pos_[1] = pos[1];
        pos_[2] = pos[2];
        return speed_;
    }
    void Reset() {
        have_ = false;
        speed_ = 0.0f;
    }
    float speed() const { return speed_; }
    const float* dir() const { return dir_; }  // unit, XY

private:
    void Start(double now, const float pos[3]) {
        have_ = true;
        last_ = now;
        speed_ = 0.0f;
        for (int i = 0; i < 3; ++i) pos_[i] = pos[i];
    }
    bool have_ = false;
    double last_ = 0.0;
    float pos_[3] = {};
    float speed_ = 0.0f;
    float dir_[2] = {1.0f, 0.0f};
};

// On at `speed` or more in the saddle; off when he gets off, or after kOffHold s under
// kOffShare of it (a horse slowing for a turn keeps the distances).
class Gate {
public:
    bool Update(bool mounted, float speed, float rideSpeed, double now) {
        if (!mounted) {
            on_ = false;
            return on_;
        }
        if (speed >= rideSpeed) {
            on_ = true;
            fast_ = now;
        } else if (on_ && speed >= rideSpeed * kOffShare) {
            fast_ = now;
        } else if (on_ && now - fast_ >= kOffHold) {
            on_ = false;
        }
        return on_;
    }
    bool on() const { return on_; }

private:
    bool on_ = false;
    double fast_ = 0.0;
};

inline float ValidFactor(float f) { return InRange(f, kRideLeast, kRideMost) ? f : 1.0f; }

// The ride factors on the layers (before a big battle's cap). The grass ring, its morph and the
// flowers are left as on foot; far and bushes are multiplied and kept in their ranges.
inline Targets Apply(Targets t, const Settings& s, bool riding) {
    if (!riding || !s.ride || s.off) return t;
    const float f = t.scale[kFar] * ValidFactor(s.rideFar);
    const float b = t.scale[kBushes] * ValidFactor(s.rideBushes);
    t.scale[kFar] = f > kMost[kFar] ? kMost[kFar] : f;
    t.scale[kBushes] = b > kMost[kBushes] ? kMost[kBushes] : b;
    return t;
}

// The shadow scale (shadow_distance.txt's, before the cap) while riding.
inline float Shadows(float scale, const Settings& s, bool riding) {
    if (!riding || !s.ride || s.off) return scale;
    const float v = scale * ValidFactor(s.rideShadows);
    return v > kMost[kShadows] ? kMost[kShadows] : v;
}

// --- The tile census ---------------------------------------------------------------------
inline constexpr uintptr_t kTileList = 0x33B09C0;   // a pointer; the list at +0x3A0, count +0x3A8
inline constexpr uint32_t kListAt = 0x3A0;
inline constexpr uint32_t kCountAt = 0x3A8;
inline constexpr uint32_t kTileBytes = 0x48;
inline constexpr uint32_t kTileResource = 0x08;
inline constexpr uint32_t kTileCells = 0x10;         // x0, y0, x1, y1
inline constexpr uint32_t kTileFlag = 0x20;          // sign bit set: looked at
inline constexpr uint32_t kResourceLoaded = 0x9C;    // sign bit set: loaded
inline constexpr float kCell = 39.0625f;             // cm
inline constexpr int kMostTiles = 4096;
inline constexpr float kAheadCos = 0.5f;             // within 60 degrees of the travel

struct Tile {
    int32_t cells[4] = {};  // x0, y0, x1, y1
    bool looked = false;    // +0x20's sign bit
    bool loaded = false;    // the resource's
};

struct Census {
    int listed = 0, looked = 0, loaded = 0, missing = 0, missingAhead = 0;
    float nearestMissing = -1.0f;       // m, horizontal; -1: none
    float nearestMissingAhead = -1.0f;  // m, within 60 degrees of the travel
    float farthestLoaded = -1.0f;       // m, the listed reach
    float nearestListed = -1.0f;        // m (about 0 where there is grass under him)
};

// Horizontal distance (cm) from `cam` to the tile's box, and the unit direction to its centre.
inline float TileDistance(const Tile& t, const float cam[2], float toward[2]) {
    const float x0 = t.cells[0] * kCell, y0 = t.cells[1] * kCell;
    const float x1 = (t.cells[2] - 1) * kCell, y1 = (t.cells[3] - 1) * kCell;
    const float cx = cam[0] < x0 ? x0 : (cam[0] > x1 ? x1 : cam[0]);
    const float cy = cam[1] < y0 ? y0 : (cam[1] > y1 ? y1 : cam[1]);
    const float dx = cx - cam[0], dy = cy - cam[1];
    const float mx = (x0 + x1) * 0.5f - cam[0], my = (y0 + y1) * 0.5f - cam[1];
    const float n = std::sqrt(mx * mx + my * my);
    toward[0] = n > 1e-3f ? mx / n : 0.0f;
    toward[1] = n > 1e-3f ? my / n : 0.0f;
    return std::sqrt(dx * dx + dy * dy);
}

inline void Count(Census& c, const Tile& t, const float cam[2], const float travel[2]) {
    ++c.listed;
    if (!t.looked || t.cells[2] <= t.cells[0] || t.cells[3] <= t.cells[1]) return;
    ++c.looked;
    float toward[2];
    const float m = TileDistance(t, cam, toward) / 100.0f;
    if (!(m == m)) return;
    if (c.nearestListed < 0.0f || m < c.nearestListed) c.nearestListed = m;
    if (t.loaded) {
        ++c.loaded;
        if (m > c.farthestLoaded) c.farthestLoaded = m;
        return;
    }
    ++c.missing;
    if (c.nearestMissing < 0.0f || m < c.nearestMissing) c.nearestMissing = m;
    const bool ahead = m <= 0.0f || toward[0] * travel[0] + toward[1] * travel[1] >= kAheadCos;
    if (ahead) {
        ++c.missingAhead;
        if (c.nearestMissingAhead < 0.0f || m < c.nearestMissingAhead) c.nearestMissingAhead = m;
    }
}

// A tile from its 0x48 bytes and its resource's loaded dword.
inline Tile ReadTile(const uint8_t* bytes, int32_t loadedWord) {
    Tile t;
    for (int i = 0; i < 4; ++i) {
        const uint8_t* p = bytes + kTileCells + 4 * i;
        const int32_t v = static_cast<int32_t>(static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
                                 (static_cast<uint32_t>(p[2]) << 16) |
                                 (static_cast<uint32_t>(p[3]) << 24));
        t.cells[i] = v;
    }
    const uint8_t* f = bytes + kTileFlag;
    t.looked = (f[3] & 0x80) != 0;
    t.loaded = loadedWord < 0;
    return t;
}

}  // namespace tsv::foliage::ride
