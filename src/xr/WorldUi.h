#pragma once

#include <cmath>

// The game's UI in the eyes, out of a fight (docs/FLOATING-UI.md, "Prompts in the world").
//
// The owner, 2026-12-04 (bout 174): "You can't see quest objectives, and you can't see where
// the interact symbols are. We need those on for now, since we don't have the VR
// implementation for them." The HUD split gives the eyes the world without the game's UI
// layer (HudSplitRules.h CleanWorld), so what the game draws IN the world (the interact
// prompts over things, the objective's marker and its distance, the guiding wind's prompts,
// the enemies' awareness meters) was in neither the eyes nor the HUD's quads.
//
// Now, out of a fight, the UI pass's own pixels are drawn over each eye's world again: the
// same mask as the HUD's quads (shaders/hud.hlsl: only what the UI pass changed, no black
// bars, no layer over the whole image), but over the part of the image the quads do NOT show
// (the middle; the five parts stay on the quads, so nothing is shown twice). Each eye's
// image is the game's camera for that eye (AER), so the game drew its markers for that eye
// and they land where they belong in the world. In a fight (the game's fight flag, or an
// enemy of the census near or attacking) the eyes go back to the clean world: no glints and
// no telegraphs in VR (docs/COMBAT-DESIGN.md). Between the two it eases (Ease).
//
// Header only, no Windows or D3D: tests/world_ui_selftest.cpp.
namespace tsv::worldui {

inline constexpr float kFightHold = 3.0f;    // s a fight is still a fight after its last sign
inline constexpr float kFightRadius = 15.0f; // m: a census enemy this near is a fight

// What says "a fight" this moment.
struct Signs {
    bool gameFlag = false;   // the game's fight flag on Jin (roommove::GameFight)
    float nearest = -1.0f;   // m to the nearest living enemy of the census, -1 for none
    int attacking = 0;       // census enemies attacking now
};

inline bool FightNow(const Signs& s, float radius) {
    return s.gameFlag || s.attacking > 0 ||
           (s.nearest >= 0.0f && std::isfinite(s.nearest) && s.nearest <= radius);
}

// A fight lasts kFightHold after its last sign, so the UI does not blink in and out in the
// lulls of one (an enemy steps back, the flag drops for a frame).
class FightHold {
public:
    bool Update(bool now, float dt) {
        if (now) {
            left_ = kFightHold;
        } else if (dt > 0.0f && std::isfinite(dt)) {
            left_ = left_ > dt ? left_ - dt : 0.0f;
        }
        return left_ > 0.0f;
    }
    bool fight() const { return left_ > 0.0f; }

private:
    float left_ = 0.0f;
};

// Whether the UI is wanted in the eyes: `prompts` on, and not in a fight unless `fightClean`
// is off.
inline bool Wanted(bool prompts, bool fightClean, bool fight) {
    return prompts && !(fightClean && fight);
}

// The UI's share in the eyes, 0 to 1: it moves linearly over `time` seconds toward the goal,
// and is given out smoothed (no pop at either end). time <= 0: at once.
class Ease {
public:
    float Update(bool on, float dt, float time) {
        const float goal = on ? 1.0f : 0.0f;
        if (!(time > 0.0f) || !std::isfinite(dt)) {
            t_ = goal;
        } else if (dt > 0.0f) {
            const float step = dt / time;
            t_ = t_ < goal ? (t_ + step < goal ? t_ + step : goal)
                           : (t_ - step > goal ? t_ - step : goal);
        }
        return value();
    }
    float value() const { return t_ * t_ * (3.0f - 2.0f * t_); }
    float linear() const { return t_; }

private:
    float t_ = 0.0f;
};

// The game's prompt line in a fight (hud::PromptPart, bout 202). In a fight the eyes are clean,
// so "LOW HEALTH! PRESS (+) TO HEAL." and "PRESS (+) TO SPEND 3 RESOLVE TO REVIVE." were
// nowhere: Jin lay downed for 10 s (00:04:16.5 to 00:04:26.1) and the player could not see how
// to get up. The line is shown on a quad of its own while Jin needs it: downed (the game's life
// state 2, or no health while not dead) or low on health. The game says "low" at 40 and at 1 of
// his 200 (bout 202), so low is at or under kLowHealth of the most health seen; the most is at
// least kStartHealth, Jin's health at the start of the game, so a save loaded hurt is not taken
// for full.
inline constexpr float kLowHealth = 0.3f;
inline constexpr float kStartHealth = 200.0f;
inline constexpr int kLifeDowned = 2;  // gamemove::kDowned
inline constexpr int kLifeDead = 3;    // gamemove::kDead

//
// The UI audit (2026-12-10, docs/UI-AUDIT.md): in the 13:17 session the quad went on and off 78
// times while Jin was downed, every 15 to 80 ms ("hud: Jin needs the game's prompt line ...
// life state 2" then "hud: Jin is past it (... life state 0, not read)" 27 ms later): on the
// frames where Jin's state was not read, the line counted as not needed. Now a value not read
// this time is the last one read: only a read says Jin got up or healed.
class PromptLine {
public:
    // healthRead / lifeRead: whether those were read this time.
    bool Update(bool healthRead, float health, bool lifeRead, int life) {
        if (healthRead && std::isfinite(health)) {
            healthKnown_ = true;
            health_ = health;
            if (health > most_) most_ = health;
        }
        if (lifeRead) {
            lifeKnown_ = true;
            life_ = life;
        }
        const bool dead = lifeKnown_ && life_ == kLifeDead;
        const bool downed = lifeKnown_ && life_ == kLifeDowned;
        const bool low = healthKnown_ && health_ <= kLowHealth * most_;  // no health too
        need_ = !dead && (downed || low);
        return need_;
    }
    bool need() const { return need_; }
    float most() const { return most_; }

private:
    float most_ = kStartHealth;
    bool need_ = false;
    bool healthKnown_ = false;
    float health_ = 0.0f;
    bool lifeKnown_ = false;
    int life_ = 0;
};

// The prompt line's share on its quad: only where the eyes do not show the game's UI (the
// world UI's share is `uiShare`), times its own eased want.
inline float PromptShare(float uiShare, float wanted) {
    const float clean = 1.0f - (uiShare < 0.0f ? 0.0f : (uiShare > 1.0f ? 1.0f : uiShare));
    const float w = wanted < 0.0f ? 0.0f : (wanted > 1.0f ? 1.0f : wanted);
    return clean * w;
}

// The mode passed to shaders/hud.hlsl (mask.w): 0 the HUD's quads (the parts), 1 the eyes with
// the quads shown (everything but the parts), 2 the eyes without the quads (the whole image).
inline float EyesMode(bool quadsShown) { return quadsShown ? 1.0f : 2.0f; }

// The shader's `where` for a pixel, as hud.hlsl computes it (for the test): `quads` is the
// HUD's own (the parts or the band, 0 to 1).
inline float Where(float quads, float mode) {
    auto saturate = [](float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); };
    float where = quads + (1.0f - 2.0f * quads) * saturate(mode);  // lerp(q, 1 - q, mode)
    where = where + (1.0f - where) * saturate(mode - 1.0f);         // lerp(where, 1, mode - 1)
    return where;
}

}  // namespace tsv::worldui
