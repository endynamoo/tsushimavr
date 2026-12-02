#pragma once

// sparks.txt: sparks wherever the blade meets something solid, as when it blocks. No game
// code here, so it can be tested on its own (contact_sparks_selftest).
//
// What the blade meets is told by the game's surface type (NativeDrop.h kSurfaces). Sparks
// come from everything but what has no surface, water, bodies, cloth and leaves. A touch
// gives one burst at once if it came fast enough, and a scrape along a surface gives a stream
// of them, a few a second, not one for each image.

#include <cmath>
#include <cstdint>

#include "render/SparkMath.h"

namespace tsv::contactsparks {

// What kind of surface, for how strong the sparks are and for the log.
enum class Kind : uint8_t { None, Hard, Wood, Ground, Unknown, Count };

inline Kind KindOf(int surface) {
    switch (surface) {
        case 2:   // Stone
        case 3:   // SolidMetal
        case 4:   // Ice
        case 12:  // Tile
        case 23:  // RiverRock
            return Kind::Hard;
        case 5:  // Bamboo
        case 7:  // Wood
            return Kind::Wood;
        // The ground never sparks (the owner, bout 23: "grass and dirt should not").
        case 9:   // Dirt
        case 11:  // Gravel
        case 10:  // Grass: the ground where grass grows, not the blades of grass
        case 14:  // Sand
        case 15:  // Snow
        case 17:  // Ash
        case 18:  // Mud
        case 19:  // PackedDirt
        case 20:  // Straw
        case 22:  // Moss
            return Kind::Ground;
        case 0:  // Unspecified: solid for the rays, of no material that the game names
            return Kind::Unknown;
        default:  // not known, Leaves, Water, Body, Fabric, Leather, Puddle, RedGoo, Ink
            return Kind::None;
    }
}

inline const char* KindName(Kind kind) {
    switch (kind) {
        case Kind::Hard: return "hard";
        case Kind::Wood: return "wood";
        case Kind::Ground: return "ground";
        case Kind::Unknown: return "unspecified";
        default: return "none";
    }
}

// The materials that stop hands and the blade even without the flag that the rays look for
// (groundray::CastHard): metal ornaments, for example. Not Unspecified, which may be an
// invisible wall, and nothing soft.
inline bool Hard(int surface) {
    switch (surface) {
        case 2:   // Stone
        case 3:   // SolidMetal
        case 4:   // Ice
        case 5:   // Bamboo
        case 7:   // Wood
        case 12:  // Tile
        case 23:  // RiverRock
            return true;
        default:
            return false;
    }
}

// A part of a person that the blade met: armour if it is hard. Their flesh is Body (8).
inline bool Armour(int surface) { return KindOf(surface) == Kind::Hard; }

inline float Strength(Kind kind) {
    switch (kind) {
        case Kind::Hard: return 1.0f;
        case Kind::Wood: return 0.6f;
        case Kind::Ground: return 0.0f;  // not the ground: tree, wall and rock only
        case Kind::Unknown: return 0.6f;  // part of trees (bout 21)
        default: return 0.0f;
    }
}

// Bout 23: "tiny and only on tree/wall/rock", "from swing/thrust, not simply from being in
// contact", "1 spark per hit". So one small burst when a swing or thrust comes into it at
// kImpact or more, none while it rests or scrapes, and the next only after it has left.
inline constexpr float kSize = 0.5f;        // the burst's size (SparkMath.h Burst::size)
inline constexpr float kImpact = 150.0f;    // cm/s into it at least: a swing or a thrust
inline constexpr float kHardest = 600.0f;   // cm/s: the strongest burst
inline constexpr float kScrape = 30.0f;     // cm/s along it at least, for a stream
inline constexpr float kFastScrape = 500.0f;
inline constexpr float kStream = 0.08f;     // s between bursts of a stream
inline constexpr float kNewAfter = 0.1f;    // s without touching: the next touch is new
inline constexpr float kElsewhere = 25.0f;  // cm from the last burst: a new touch too

// What touches in one update.
struct Touch {
    bool on = false;
    float at[3] = {};     // in the world (cm)
    float out[3] = {};    // the way the surface faces
    float impact = 0.0f;  // cm/s that the player's blade came in at, there
    float slide[3] = {};  // cm/s that the drawn blade slides along it, there
    int surface = -1;
};

// One burst to show, and the tick for the hand that holds the blade.
struct Made {
    sparks::Burst burst;
    float tick = 0.0f;  // 0 to 1
    bool scrape = false;
};

class Stream {
public:
    // `dt` in seconds since the last update. True when a burst is due now.
    bool Update(const Touch& touch, float dt, Made* made) {
        if (!(dt >= 0.0f && dt < 1.0f)) {
            dt = 0.0f;
        }
        since_ += dt;
        const Kind kind = KindOf(touch.surface);
        const bool ok = touch.on && kind != Kind::None && Strength(kind) > 0.0f &&
                        std::isfinite(touch.at[0] + touch.at[1] + touch.at[2]);
        if (!ok) {
            quiet_ += dt;
            if (quiet_ > kNewAfter) {
                touching_ = false;
            }
            return false;
        }
        quiet_ = 0.0f;
        const bool fresh = !touching_;  // one per hit: a new one only after it has left
        touching_ = true;
        const float slide = std::sqrt(Dot(touch.slide, touch.slide));
        float power = 0.0f;
        bool scrape = false;
        if (fresh) {
            if (!(touch.impact >= kImpact)) {
                Remember(touch.at);  // a gentle touch: none, and a scrape may follow
                return false;
            }
            power = 0.35f + 0.65f * Clamp((touch.impact - kImpact) / (kHardest - kImpact));
        } else {
            return false;  // resting or scraping: no more (one per hit)
        }
        power = std::fmax(0.05f, std::fmin(1.0f, power * Strength(kind)));
        *made = Made();
        Made& m = *made;
        for (int k = 0; k < 3; ++k) {
            m.burst.at[k] = touch.at[k];
            // Off the surface, up, and on the way that it slides.
            m.burst.away[k] = touch.out[k] + (k == 2 ? 0.6f : 0.0f) +
                              (slide > 1.0f ? 0.8f * touch.slide[k] / slide : 0.0f);
        }
        m.burst.power = power;
        m.burst.seed = 0x9E3779B9u * ++count_;
        m.burst.size = kSize;
        m.tick = scrape ? 0.15f + 0.25f * power : 0.25f + 0.5f * power;
        m.scrape = scrape;
        since_ = 0.0f;
        Remember(touch.at);
        return true;
    }

    unsigned count() const { return count_; }

private:
    static float Dot(const float a[3], const float b[3]) {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    }
    static float Distance(const float a[3], const float b[3]) {
        const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
        return std::sqrt(Dot(d, d));
    }
    static float Clamp(float v) { return std::fmax(0.0f, std::fmin(1.0f, v)); }
    void Remember(const float at[3]) {
        for (int k = 0; k < 3; ++k) {
            last_[k] = at[k];
        }
    }

    bool touching_ = false;
    float quiet_ = 1.0e9f;
    float since_ = 1.0e9f;
    float last_[3] = {};
    unsigned count_ = 0;
};

// One cut or touch on a person: sparks only from armour, at most one in `kPersonGap` s.
inline constexpr float kPersonGap = 0.1f;

}  // namespace tsv::contactsparks
