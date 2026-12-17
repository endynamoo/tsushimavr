#pragma once

// An enemy's shield stops the player's drawn blade at any speed (shield_stop.txt). No game or Windows
// code here (weapon_collide_selftest); ShieldStopGame.cpp reads the shields, CameraProbe.cpp moves the
// hand.
//
// The owner, 2026-12-17 (headset, bout 370): "You can slowly pass the katana through it when it should
// be blocked but when a fast swing approaches it is correctly blocked."
//
// What a swing does to his guard is RealHit.cpp's (Meet, GuardStagger.h), and it looks only at swings
// that count: a slow blade met nothing at all, and the drawn one went through the wood. Now his shield
// is a plate (WeaponCollide.h Plate) the blade is held against: the hand that holds it is drawn where
// the stopped blade is, as at a wall. The shield itself does not move for it, nothing is worn and
// nobody is hurt.
//
// The swing is still judged by where the PLAYER's blade is, not the stopped one (Unstopped): so a swing
// his guard stops still meets his guard, wears it and recoils, and one that may go through (his guard
// broken or knocked away, slow motion, Mushin) is let through by the plate too: it does not stand then
// (RealHit.h ShieldStands).
//
// shield_stop.txt (shipped, empty: these numbers); live, any line:
//   off
//   low <0|1>      0: with his guard down a real swing goes by the shield and lands, as in bout 370 (the
//                  owner: "Guarding feels fair"), and only a slow blade is stopped by the wood; 1: the wood
//                  stops that swing too (0)
//   most <cm>      how far past the shield the hand may have the blade before it is let through (60)
//   thick <cm>     the board's thickness (5)
//   face <cm>      where the board is along the shield's Y from its handle (his outer side is below 0);
//                  no word: from its box
//   grow <x>       its outline, times this (1)

#include <cmath>
#include <cstdint>
#include <string>

#include "game/DeathProbe.h"  // NextWord, NumberWord
#include "game/WeaponCollide.h"

namespace tsv::shieldstop {

struct Config {
    bool on = false;
    bool low = false;
    float most = 60.0f;
    float thick = 5.0f;
    float face = NAN;
    float grow = 1.0f;
};
inline bool Same(const Config& a, const Config& b) {
    return a.on == b.on && a.low == b.low && a.most == b.most && a.thick == b.thick && a.grow == b.grow &&
           (a.face == b.face || (std::isnan(a.face) && std::isnan(b.face)));
}

inline Config Parse(bool exists, const std::string& text) {
    Config c;
    c.on = exists;
    size_t at = 0;
    std::string word, value;
    while (deathprobe::NextWord(text, &at, &word)) {
        float v = 0.0f;
        const auto number = [&](float lo, float hi) {
            const size_t back = at;
            if (deathprobe::NextWord(text, &at, &value) && deathprobe::NumberWord(value, lo, hi, &v)) return true;
            at = back;
            return false;
        };
        if (word == "off") c.on = false;
        else if (word == "low" && number(0.0f, 1.0f)) c.low = v > 0.5f;
        else if (word == "most" && number(5.0f, 120.0f)) c.most = v;
        else if (word == "thick" && number(0.5f, 20.0f)) c.thick = v;
        else if (word == "face" && number(-30.0f, 30.0f)) c.face = v;
        else if (word == "grow" && number(0.5f, 1.5f)) c.grow = v;
    }
    return c;
}

// Whether the plate holds the blade: always against a raised guard or a slow blade, and once the blade is
// held there. With his guard down a swing (`speed` cm/s at the tip) goes by, unless `low` says wood is wood.
inline constexpr float kSwing = 300.0f;  // a swing that is meant (RealHit.cpp MeantAfter)
inline bool Holds(const Config& c, bool guardUp, bool held, float speed) {
    return c.low || guardUp || held || !(speed >= kSwing);
}

// The plate of a shield from the game's box of it (cm, its own space: low and high corners). Its board
// lies across X and Z; Y is its thickness, handle and boss in it, so the board is taken to be at the
// middle of its outer half [guess: `face` tunes it]. A long one is a rectangle, else a disc. False: a
// box that is not a shield's.
inline bool PlateOf(const float low[3], const float high[3], const Config& c, weaponcollide::Plate* out) {
    float size[3];
    for (int k = 0; k < 3; ++k) {
        size[k] = high[k] - low[k];
        if (!std::isfinite(size[k])) return false;
    }
    if (!(size[0] >= 20.0f && size[0] <= 200.0f && size[2] >= 20.0f && size[2] <= 200.0f && size[1] >= 0.0f &&
          size[1] <= 60.0f)) {
        return false;
    }
    weaponcollide::Plate p;
    p.on = true;
    p.round = std::fabs(size[0] - size[2]) <= 0.2f * std::fmax(size[0], size[2]);
    p.halfX = 0.5f * size[0] * c.grow;
    p.halfZ = 0.5f * size[2] * c.grow;
    p.midX = 0.5f * (low[0] + high[0]);
    p.midZ = 0.5f * (low[2] + high[2]);
    p.half = 0.5f * c.thick;
    p.y = std::isfinite(c.face) ? c.face : 0.75f * low[1] + 0.25f * high[1];
    p.most = c.most;
    *out = p;
    return true;
}

// A shield as the other half of a pair: nothing moves it.
inline weaponcollide::Shape ShapeOf(const weaponcollide::Plate& p) {
    weaponcollide::Shape s;
    s.plate = p;
    s.mass = 1.0e6f;
    return s;
}

// Where a point of the stopped blade is on the player's own: the stop taken back.
inline void Unstopped(const bladetouch::Correction& fix, const float pivot[3], const float drawn[3], float out[3]) {
    bladetouch::Correction back;
    float rel[3];
    for (int k = 0; k < 3; ++k) {
        back.turn[k] = -fix.turn[k];
        rel[k] = drawn[k] - pivot[k] - fix.move[k];
    }
    bladetouch::PlaceDirection(back, rel, rel);
    for (int k = 0; k < 3; ++k) out[k] = pivot[k] + rel[k];
}

}  // namespace tsv::shieldstop
