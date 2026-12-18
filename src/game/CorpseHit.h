#pragma once

// corpse_hits.txt (2026-12-18): a blade, fist or foot meeting a corpse that stays a ragdoll is felt
// and heard. The owner: "I slashed at dead enemys they are missing a slash sound and reaction but
// it's a good start since you can still dismember them."
//
// Pure: no game or Windows code (corpse_hit_selftest). RagdollGame.cpp (Touch) uses it.
//
// The game ignores hits on the dead, so RealHit's Meet (the game's own hit sound and reaction) never
// runs for a corpse. Instead, each time the player's blade ENTERS one of a corpse's 12 bodies fast
// enough (a slash), or a fist or foot drives into one (a strike):
//   - the sound: the game's own cue at the contact (the audio spawn +0x5B4600, ChiHomuraGame.h
//     SoundPlayOnce). A slash plays `wpn_hero_katana_hit_flesh` (the cue the game spawns at the
//     katana's real hit on flesh: bout 370's shield lines heard it there), a firm one adds
//     `fx_blood_light` (heard at the same hits). The audio spawn has no volume, so the blade's
//     speed scales the sound by its layers: a light slash one cue, a firm one two. A strike plays
//     `wpn_club_hit_flesh` [a guess: a blunt weapon's flesh hit, one of the names matched to the
//     game's cue table, never heard posted by the game near a fist];
//   - the reaction: an impulse at the struck body along the blade's (or fist's) motion, scaled by
//     its speed and capped (KickOf), a share of it (`jolt`) given to the whole man, so a slash that
//     cuts nothing off still jolts him; it wakes a sleeping corpse;
//   - the blood: the game's blood along the cut through gash.txt's own path (as any real hit:
//     blood.txt and the game's Blood option decide), for a slash only;
//   - a pulse in the hand that did it (PulseOf; the hand nearest the blade's hilt: BladeHand).
// One per corpse each `gap` (a slow drag through him is never a machine gun: a body already in the
// blade is not entered again, and the drag is under `slash` anyway); one sound across all corpses
// each kSoundGapS.
//
// corpse_hits.txt words (no file: nothing of it; the file: all of it):
//   off                 nothing (the file kept)
//   no_sound, no_kick, no_blood, no_pulse   leave one part out
//   slash 300           cm/s: the least speed of a blade that enters a body (a slash)
//   strike 300          cm/s: the least closing speed of a fist (a strike)
//   foot 600            cm/s: the least closing speed of a foot (a kick; higher than a fist's, so that
//                       running over a corpse in the game's own stride is not a kick) [a guess]
//   firm 700            cm/s: a slash this fast is firm (the second layer, the strongest pulse)
//   kick 1              the impulse, x (0 to 3)
//   jolt 0.3            the share of the impulse the whole man takes (0 to 1)
//   bounce 0.6          a blow's downward part turned up by this (0 to 1): a chop on a man lying on the
//                       ground would only press him into it, so he rebounds instead (the selftest: a
//                       5 m/s chop straight down moved a sleeping corpse's arm 0.1 cm without it)
//   gap 250             ms between two hits on one corpse (50 to 2000)
//   pulse 1             the controller's pulse, x (0 to 2)
//   cue <name>          the slash's cue; `wet <name|none>` the firm layer; `thud <name|none>` the strike's

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "game/EffectCatalogue.h"
#include "game/RagdollAlive.h"

namespace tsv::ragdoll::corpsehit {

inline constexpr const char* kFile = "corpse_hits.txt";
inline constexpr const char* kSlashCue = "wpn_hero_katana_hit_flesh";
inline constexpr const char* kWetCue = "fx_blood_light";
inline constexpr const char* kThudCue = "wpn_club_hit_flesh";

struct Settings {
    bool on = false;
    bool sound = true, kick = true, blood = true, pulse = true;
    float slash = 300.0f;   // cm/s
    float strike = 300.0f;  // cm/s
    float foot = 600.0f;    // cm/s
    float firm = 700.0f;    // cm/s
    float kickScale = 1.0f;
    float jolt = 0.3f;
    float bounce = 0.6f;
    float gapMs = 250.0f;
    float pulseScale = 1.0f;
    std::string cue = kSlashCue;
    std::string wet = kWetCue;    // empty: none
    std::string thud = kThudCue;  // empty: none
    bool operator==(const Settings&) const = default;
};

inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    if (!exists) return s;
    s.on = true;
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
        const auto name = [&](std::string* out) {
            const size_t back = at;
            if (!deathprobe::NextWord(text, &at, &value) || value.empty() || value.size() > 63) {
                at = back;
                return;
            }
            for (char c : value) {
                const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
                if (!ok) {
                    at = back;
                    return;
                }
            }
            *out = value == "none" ? std::string() : value;
        };
        if (word == "off") s.on = false;
        else if (word == "on") s.on = true;
        else if (word == "no_sound") s.sound = false;
        else if (word == "no_kick") s.kick = false;
        else if (word == "no_blood") s.blood = false;
        else if (word == "no_pulse") s.pulse = false;
        else if (word == "slash" && number(50.0f, 3000.0f)) s.slash = v;
        else if (word == "strike" && number(50.0f, 3000.0f)) s.strike = v;
        else if (word == "foot" && number(50.0f, 3000.0f)) s.foot = v;
        else if (word == "firm" && number(50.0f, 5000.0f)) s.firm = v;
        else if (word == "kick" && number(0.0f, 3.0f)) s.kickScale = v;
        else if (word == "jolt" && number(0.0f, 1.0f)) s.jolt = v;
        else if (word == "bounce" && number(0.0f, 1.0f)) s.bounce = v;
        else if (word == "gap" && number(50.0f, 2000.0f)) s.gapMs = v;
        else if (word == "pulse" && number(0.0f, 2.0f)) s.pulseScale = v;
        else if (word == "cue") name(&s.cue);
        else if (word == "wet") name(&s.wet);
        else if (word == "thud") name(&s.thud);
    }
    return s;
}

inline int Describe(const Settings& s, char* out, size_t size) {
    if (!s.on) return std::snprintf(out, size, "off: a blade or fist on a corpse is not heard or felt beyond its push");
    return std::snprintf(out, size,
                         "on: a slash from %.0f cm/s (firm from %.0f), a fist from %.0f cm/s, a foot from %.0f, one a corpse each "
                         "%.0f ms; sound %s (cue %s, firm layer %s, strike %s), kick %s x%.2f (jolt %.2f, bounce %.2f), blood %s, "
                         "pulse %s x%.2f",
                         s.slash, s.firm, s.strike, s.foot, s.gapMs, s.sound ? "yes" : "no",
                         s.cue.empty() ? "none" : s.cue.c_str(), s.wet.empty() ? "none" : s.wet.c_str(),
                         s.thud.empty() ? "none" : s.thud.c_str(), s.kick ? "yes" : "no", s.kickScale, s.jolt, s.bounce,
                         s.blood ? "yes" : "no", s.pulse ? "yes" : "no", s.pulseScale);
}

// --- What a contact is ------------------------------------------------------------------------------

enum class Tier : uint8_t { None, Light, Firm };
inline const char* TierName(Tier t) { return t == Tier::Firm ? "firm" : t == Tier::Light ? "light" : "none"; }

inline constexpr float kFullSpeed = 12.0f;  // m/s: the fastest swing counted (gain 1)
inline constexpr float kLeastGain = 0.2f;

struct Hit {
    bool hit = false;
    Tier tier = Tier::None;
    float speed = 0.0f;  // m/s: the blade's across him, a fist's or foot's into him
    float gain = 0.0f;   // 0.2 .. 1 by the speed
};

// The speed that counts: a blade's whole relative speed (it cuts in any direction), a fist's or
// foot's closing speed (into the body, along the contact's normal).
inline float SpeedOf(alive::By k, const alive::Contact& c) {
    if (!c.met || !Finite(c.rel)) return 0.0f;
    if (k == alive::By::Blade) return Length(c.rel);
    const float closing = Dot(c.rel, c.normal);
    return std::isfinite(closing) && closing > 0.0f ? closing : 0.0f;
}

// Whether this contact is a hit: the source ENTERED the body this image (`wasIn` false), it is the
// player's (not another corpse's), fast enough, and the corpse's last hit is `gap` back (`sinceS`
// seconds since it; a large number when none).
inline Hit Judge(const Settings& s, alive::By k, const alive::Contact& c, bool wasIn, double sinceS) {
    Hit h;
    if (!s.on || !c.met || wasIn || k == alive::By::Body) return h;
    if (!(sinceS * 1000.0 >= static_cast<double>(s.gapMs))) return h;
    const float speed = SpeedOf(k, c);
    const float least = (k == alive::By::Blade ? s.slash : k == alive::By::Hand ? s.strike : s.foot) / 100.0f;
    if (!(speed >= least) || !(speed > 0.0f)) return h;
    h.hit = true;
    h.speed = speed;
    h.tier = k == alive::By::Blade && speed * 100.0f >= s.firm ? Tier::Firm : Tier::Light;
    h.gain = Clamp(speed / kFullSpeed, kLeastGain, 1.0f);
    return h;
}

// --- The reaction ------------------------------------------------------------------------------------

// kg: what drives the push behind each source (a blade and the arm behind it at RagdollDrive's
// KillImpulse share, a fist, a foot with the leg behind it).
inline constexpr float kKickMassBlade = 2.4f;
inline constexpr float kKickMassHand = 1.5f;
inline constexpr float kKickMassFoot = 3.0f;
inline constexpr float kLeastKick = 6.0f;   // N s: the jolt of the weakest hit counted
inline constexpr float kMostKick = 60.0f;   // N s (about 0.7 m/s on the whole 85 kg man)

inline float KickMass(alive::By k) {
    return k == alive::By::Blade ? kKickMassBlade : k == alive::By::Hand ? kKickMassHand : kKickMassFoot;
}

// The impulse (N s, world, Z up) at the contact: along the source's motion across him (`rel`), its
// downward part turned up by `bounce` (he lies on the ground: a chop rebounds him), its size the
// speed times KickMass, at least kLeastKick and at most kMostKick, times `kick`. Zero when the motion
// has no direction or `kick` is 0.
inline Vec3 KickOf(const Settings& s, alive::By k, const alive::Contact& c, float speed) {
    if (!s.kick || !(s.kickScale > 0.0f) || !c.met || !std::isfinite(speed) || !(speed > 0.0f)) return Vec3{};
    if (!Finite(c.rel)) return Vec3{};
    Vec3 way = c.rel;
    if (way.z < 0.0f) way.z = -way.z * Clamp(s.bounce, 0.0f, 1.0f);
    const float l = Length(way);
    if (!(l > 1e-4f)) return Vec3{};
    const float size = Clamp(speed * KickMass(k), kLeastKick, kMostKick) * s.kickScale;
    return way * (size / l);
}

// --- The hand and its pulse ------------------------------------------------------------------------

// Which hand holds the blade: the one whose hand is nearer its hilt (0 the left, 1 the right). With
// one hand known, that one; with none, -1.
inline int BladeHand(Vec3 hilt, bool leftOk, Vec3 left, bool rightOk, Vec3 right) {
    if (!Finite(hilt)) return rightOk ? 1 : leftOk ? 0 : -1;
    if (leftOk && rightOk) return Length(left - hilt) < Length(right - hilt) ? 0 : 1;
    return rightOk ? 1 : leftOk ? 0 : -1;
}

// The pulse (0 .. 1) for a hit's gain: a firm slash at least 0.6. A foot's is 0 (no controller).
inline float PulseOf(const Settings& s, alive::By k, const Hit& h) {
    if (!s.pulse || !h.hit || k == alive::By::Foot || k == alive::By::Body) return 0.0f;
    float p = 0.25f + 0.55f * h.gain;
    if (h.tier == Tier::Firm) p = std::fmax(p, 0.6f);
    return Clamp(p * s.pulseScale, 0.0f, 1.0f);
}

// --- The sound ---------------------------------------------------------------------------------------

inline constexpr double kSoundGapS = 0.06;  // s: one hit sound across all corpses in this

// The cues of a hit, in order (up to 2): a slash's cue, a firm one's wet layer; a strike's thud.
// Their 64-bit name hashes (EffectCatalogue.h NameHash, as the audio spawn takes them).
struct Cues {
    int count = 0;
    uint64_t id[2] = {};
    const char* name[2] = {};
};
inline Cues CuesOf(const Settings& s, alive::By k, const Hit& h) {
    Cues c;
    if (!s.sound || !h.hit) return c;
    const auto add = [&](const std::string& n) {
        if (n.empty() || c.count >= 2) return;
        c.id[c.count] = fxcat::NameHash(n.c_str());
        c.name[c.count] = n.c_str();
        ++c.count;
    };
    if (k == alive::By::Blade) {
        add(s.cue);
        if (h.tier == Tier::Firm) add(s.wet);
    } else if (k == alive::By::Hand || k == alive::By::Foot) {
        add(s.thud);
    }
    return c;
}

}  // namespace tsv::ragdoll::corpsehit
