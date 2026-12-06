#pragma once

// The game's own bow animation carries the look (bow_nock.txt's "anim"). The owner after bout
// 197: "to give more control to the animation", and asked what that means: "let the game
// animate more: blend more of the game's own draw and aim animation in (arms, string, arrow),
// with my hands steering less exactly." No game code here, so it is tested on its own
// (tests/bow_anim_selftest.cpp).
//
// Until then Jin's arms were all the player's while the bow was out (the arms' IK to the
// controllers, NativeArms.h), and the nocked arrow was laid on the line between the posed
// hands (ArrowNock.h). Now, while an arrow is nocked or drawn (and for the game's release after
// a shot), his arms are mostly the game's own aim and draw:
//
//   the line   the game's two hands (as its animation poses them, wrists 513 and 561) are
//              turned together about the middle of his shoulders, the short way, until the
//              game's line from the right wrist to the left one lies along the player's (the
//              controllers' wrists): the game's draw, aimed where the player aims (Align)
//   the share  each hand then goes `anim` (0.75) of the way to that turned game hand from the
//              player's (Mix): the game's draw length, its grip and its elbows, the player's
//              aim. The arrow is laid on the hands' line only by the player's share, so the
//              game's own arrow in the right hand shows the rest; the string is the game's
//              own (bow_bend.txt off, as since bout 107)
//   the ramp   the share comes in over 0.25 s at the nock (with the lock-in), stays through
//              the game's release for 0.45 s after a shot, and goes in 0.3 s after that or at
//              a let-down (Ramp)
//
// The player's hands still decide everything the game is told: the nock (at the string,
// BowNock.h), the draw from the pull (RT past the start), the release (the right grip), and
// the aim, which is the arrow's line between the posed hands: both shares of each hand lie along
// the player's line, so that line points where the player's does.
//
// Space: Jin's model space, cm; hands as NativeArms.h's HandTarget.

#include <cmath>
#include <cstdint>

#include "game/NativeArms.h"
#include "game/VrBow.h"

namespace tsv::bowanim {

inline constexpr float kDegree = 0.0174532925f;
inline constexpr float kInTime = 0.25f;    // s for the game's share to come in (the lock-in's)
inline constexpr float kOutTime = 0.3f;    // s for it to go
inline constexpr uint64_t kReleaseMs = 450;  // the game's release after a shot keeps it
inline constexpr float kShortLine = 8.0f;  // cm: wrists nearer than this have no line
inline constexpr float kMostTurn = 1.92f;  // radians (110 degrees): a game line further off
                                           // the player's is not the bow's: not used

// Whether the game's animation should have the arms: an arrow on the string, or the game's
// release just after a shot.
inline bool Wanted(vrbow::Stage stage, bool arrow, bool releasing) {
    const bool onString = arrow && (stage == vrbow::Stage::Nocked ||
                                    stage == vrbow::Stage::Drawing ||
                                    stage == vrbow::Stage::Full);
    return onString || releasing;
}

inline float Smooth(float t) {
    const float u = std::fmax(0.0f, std::fmin(1.0f, t));
    return u * u * (3.0f - 2.0f * u);
}

// 0 to 1: how far the game's share is in, eased at both ends. A `dt` that is not 0 to 0.5 s
// changes nothing.
class Ramp {
public:
    float Update(bool on, float dt) {
        if (dt >= 0.0f && dt <= 0.5f) {
            time_ = on ? std::fmin(1.0f, time_ + dt / kInTime)
                       : std::fmax(0.0f, time_ - dt / kOutTime);
        }
        return share();
    }
    float share() const { return Smooth(time_); }
    void Reset() { time_ = 0.0f; }

private:
    float time_ = 0.0f;
};

// The game's share of the arms now: bow_nock.txt's `anim` (0 to 1) as far as the ramp is in.
inline float GameShare(float anim, float ramp) {
    if (!std::isfinite(anim) || !std::isfinite(ramp)) {
        return 0.0f;
    }
    return std::fmax(0.0f, std::fmin(1.0f, anim)) * std::fmax(0.0f, std::fmin(1.0f, ramp));
}

// The hand of a posed arm as a target, as NativeArms.h's BlendFromHand reads it: `hand` the
// hand joint's matrix (16 floats, rows X Y Z, the place at 12), `side` 0 left, 1 right.
inline nativearms::HandTarget FromHand(const float hand[16], int side) {
    nativearms::HandTarget t{};
    const float sign = side == 0 ? 1.0f : -1.0f;  // fingers +X left, -X right
    for (int i = 0; i < 3; ++i) {
        t.wrist[i] = hand[12 + i];
        t.fingers[i] = sign * hand[i];
        t.thumb[i] = -sign * hand[8 + i];
    }
    return t;
}

// The turn (a 3x3 rotation, row-major, applied as out = M v) the short way from the unit
// vector `from` onto the unit vector `to`. False when they are opposite (no one short way) or
// not unit.
struct Turn {
    float m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    float angle = 0.0f;  // radians
};

inline bool ShortTurn(const float from[3], const float to[3], Turn* out) {
    const float lf = std::sqrt(nativearms::Dot(from, from));
    const float lt = std::sqrt(nativearms::Dot(to, to));
    if (!(std::fabs(lf - 1.0f) < 0.01f) || !(std::fabs(lt - 1.0f) < 0.01f)) {
        return false;
    }
    float axis[3];
    nativearms::Cross(from, to, axis);
    const float c = std::fmax(-1.0f, std::fmin(1.0f, nativearms::Dot(from, to)));
    const float s = std::sqrt(nativearms::Dot(axis, axis));
    if (c < -0.999f) {
        return false;
    }
    Turn t;
    t.angle = std::atan2(s, c);
    if (s > 1.0e-6f) {
        for (float& a : axis) {
            a /= s;
        }
        // Rodrigues: R = c I + s [k]x + (1 - c) k k^T.
        const float k[3] = {axis[0], axis[1], axis[2]};
        const float cross[3][3] = {{0.0f, -k[2], k[1]}, {k[2], 0.0f, -k[0]}, {-k[1], k[0], 0.0f}};
        for (int r = 0; r < 3; ++r) {
            for (int col = 0; col < 3; ++col) {
                t.m[r][col] =
                    (r == col ? c : 0.0f) + s * cross[r][col] + (1.0f - c) * k[r] * k[col];
            }
        }
    }
    *out = t;
    return true;
}

inline void Apply(const Turn& t, const float v[3], float out[3]) {
    const float r[3] = {t.m[0][0] * v[0] + t.m[0][1] * v[1] + t.m[0][2] * v[2],
                        t.m[1][0] * v[0] + t.m[1][1] * v[1] + t.m[1][2] * v[2],
                        t.m[2][0] * v[0] + t.m[2][1] * v[1] + t.m[2][2] * v[2]};
    out[0] = r[0];
    out[1] = r[1];
    out[2] = r[2];
}

// The unit line from the right wrist to the left one (where the arrow goes), or false.
inline bool WristLine(const nativearms::HandTarget hands[2], float out[3]) {
    for (int i = 0; i < 3; ++i) {
        out[i] = hands[0].wrist[i] - hands[1].wrist[i];
    }
    const float size = std::sqrt(nativearms::Dot(out, out));
    if (!(size >= kShortLine) || !std::isfinite(size)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        out[i] /= size;
    }
    return true;
}

// The game's hands (`game`, 0 left 1 right) turned together about `pivot` the short way, so
// that the game's line (the right wrist to the left) lies along the player's (`player`'s).
// `angle` gets the turn (radians). False, `out` untouched, when either line is too short, the
// lines are opposite, or the turn is over kMostTurn.
inline bool Align(const nativearms::HandTarget game[2], const nativearms::HandTarget player[2],
                  const float pivot[3], nativearms::HandTarget out[2], float* angle) {
    float g[3], p[3];
    Turn t;
    if (!WristLine(game, g) || !WristLine(player, p) || !ShortTurn(g, p, &t) ||
        !(t.angle <= kMostTurn)) {
        return false;
    }
    for (int side = 0; side < 2; ++side) {
        const float from[3] = {game[side].wrist[0] - pivot[0], game[side].wrist[1] - pivot[1],
                               game[side].wrist[2] - pivot[2]};
        float turned[3];
        Apply(t, from, turned);
        for (int i = 0; i < 3; ++i) {
            out[side].wrist[i] = pivot[i] + turned[i];
        }
        Apply(t, game[side].fingers, out[side].fingers);
        Apply(t, game[side].thumb, out[side].thumb);
    }
    if (angle) {
        *angle = t.angle;
    }
    return true;
}

// The hand `share` (0 to 1) of the way from the player's to the game's: the wrist along the
// straight line, the fingers' and the thumb's ways mixed and made unit again (as
// NativeArms.h's BlendFromHand; where they cancel out, the nearer end).
inline nativearms::HandTarget Mix(const nativearms::HandTarget& player,
                                  const nativearms::HandTarget& game, float share) {
    const float u = std::isfinite(share) ? std::fmax(0.0f, std::fmin(1.0f, share)) : 0.0f;
    nativearms::HandTarget m{};
    for (int i = 0; i < 3; ++i) {
        m.wrist[i] = player.wrist[i] + (game.wrist[i] - player.wrist[i]) * u;
        m.fingers[i] = player.fingers[i] * (1.0f - u) + game.fingers[i] * u;
        m.thumb[i] = player.thumb[i] * (1.0f - u) + game.thumb[i] * u;
    }
    float across[3];
    nativearms::Cross(m.fingers, m.thumb, across);
    if (!(nativearms::Dot(across, across) > 1.0e-4f) || !nativearms::Normalize(m.fingers) ||
        !nativearms::Normalize(m.thumb)) {
        const nativearms::HandTarget& nearer = u < 0.5f ? player : game;
        for (int i = 0; i < 3; ++i) {
            m.fingers[i] = nearer.fingers[i];
            m.thumb[i] = nearer.thumb[i];
        }
    }
    return m;
}

// Both hands for the bow at the game's share `share`: the game's turned onto the player's
// line about `pivot` (the middle of the shoulders), then mixed in. False (`out` the player's)
// when the game's hands cannot be turned onto the line (Align).
inline bool Hands(const nativearms::HandTarget game[2], const nativearms::HandTarget player[2],
                  const float pivot[3], float share, nativearms::HandTarget out[2],
                  float* angle) {
    nativearms::HandTarget turned[2];
    out[0] = player[0];
    out[1] = player[1];
    if (angle) {
        *angle = 0.0f;
    }
    if (!(share > 0.0f) || !Align(game, player, pivot, turned, angle)) {
        return false;
    }
    for (int side = 0; side < 2; ++side) {
        out[side] = Mix(player[side], turned[side], share);
    }
    return true;
}

// How much of the arrow is laid on the hands' line (ArrowNock.h's lock-in share) with the
// game's share of the arms: the player's share of it, so the game's own arrow shows the rest.
inline float LaidShare(float lock, float gameShare) {
    const float g = std::isfinite(gameShare) ? std::fmax(0.0f, std::fmin(1.0f, gameShare)) : 0.0f;
    const float l = std::isfinite(lock) ? std::fmax(0.0f, std::fmin(1.0f, lock)) : 0.0f;
    return l * (1.0f - g);
}

}  // namespace tsv::bowanim
