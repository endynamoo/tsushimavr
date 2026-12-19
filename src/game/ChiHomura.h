#pragma once

#include <cmath>
#include <cstdint>
#include <string>

#include "game/EffectCatalogue.h"
#include "game/Mushin.h"
#include "game/WeaponTypes.h"
#include "render/FlameMath.h"

// Chi-Homura (血焔, "blood blaze"), a life-stealing fire on Jin's katana (docs/CHI-HOMURA.md, the
// owner's design of 2026-12-06). Pure logic, no game code, tested in
// tests/chi_homura_selftest.cpp; ChiHomuraGame.cpp ties it to the game.
//
// > "Research what the Legends samurai drain health skill is. I want to use its sword graphics
// > for a skill that needs a name relating to life steal and fire. Left grip on scabbard, right
// > grip on katana, R3 click and the effect starts on sword and around Jin to give him an aura
// > of it."
//
// The Legends ability is the Samurai's Spirit Pull, inside the exe the vampire sword
// (`RoleAbilityVampsword`, `VampLeech`, `VampSwordHeal`, beside `FireBladeLegends`):
// build/housekeeping/captures/LIFE-FIRE-SKILL-2026-12-06.md.
//
// The trigger: the left grip on the scabbard and the right grip on the katana's hilt (the sword
// sheathed or drawn), then a tap of the right stick click (R3), which the game then never sees
// (it comes before the crouch and Kage-Kubi's tanto tap). While it burns (`time`, or until the
// sword goes back into its scabbard after it was drawn), each hit Jin lands gives him back a
// share (`steal`) of the health it took. The game's effects (2026-12-08): its particle systems
// ("psys", by name: EffectCatalogue.h) on the katana (`blade <word>`, default the fire blade) and
// on Jin (`aura <word>`, default a body burn), found in the katana's or Jin's prefab table and
// instanced the way the game's TRIGGER_PSYS does (no joint: the psys carries its own attach).
// A name no table holds is never spawned. The first spawn (+0x5B4600) turned out to be the
// game's audio events: it stays for `sound <hex>` and the drain's blood-shot sound.
namespace tsv::chihomura {

// The skill's one name, for the log, the settings and the docs.
inline constexpr const char* kName = "Chi-Homura";

// --- Settings (chi_homura.txt, a development switch: on with no file) ------------------------

// 0: no time limit, it burns until it is turned off (the owner, 2026-12-11: a toggle; the sword's
// trigger hold, R3 or its sign again turns it off). `time <s>` still sets a limit.
inline constexpr uint64_t kTimeDefaultMs = 0;
inline constexpr uint64_t kTimeLeastMs = 1000;  // a limit at least this (0 is none)
inline constexpr uint64_t kTimeMostMs = 120000;
inline constexpr float kStealDefault = 0.25f;  // of the health a hit took
inline constexpr float kStealMost = 2.0f;
inline constexpr uint64_t kCooldownDefaultMs = 0;  // none (2026-12-11: Ki is the only limiter)
inline constexpr uint64_t kCooldownMostMs = 600000;
inline constexpr float kCostDefault = 1.0f;  // the game's Resolve unit (free while not known)
inline constexpr float kCostMost = 10.0f;
inline constexpr int kMostIds = 4;  // effect IDs per place
// The blade: points along the katana's local Z (cm from its root), one effect each.
inline constexpr int kBladePointsDefault = 3;
inline constexpr int kBladePointsMost = 8;
inline constexpr float kBladeFromDefault = 20.0f;
inline constexpr float kBladeToDefault = 80.0f;
inline constexpr float kBladeMost = 150.0f;
// The aura: on Jin's root (his feet), this far up.
inline constexpr float kAuraUpDefault = 90.0f;
inline constexpr float kAuraUpMost = 250.0f;
// The drain: the effect on the enemy, this far above his feet.
inline constexpr float kDrainUp = 120.0f;
// A one-shot effect (not a looping one) is spawned again this often while it burns.
inline constexpr uint64_t kEveryDefaultMs = 400;
inline constexpr uint64_t kEveryLeastMs = 50;
inline constexpr uint64_t kEveryMostMs = 10000;
// A looping effect fades out over this at the end (seconds, the game's Stop).
inline constexpr float kFadeDefault = 0.4f;
inline constexpr float kFadeMost = 5.0f;
// The probe: effects spawned within this of Jin (cm) are logged too.
inline constexpr float kProbeRadiusDefault = 500.0f;
inline constexpr float kProbeRadiusMost = 5000.0f;
// The drain's default effect: the blood shot the game spawns in its own code (+0xC3A7E4,
// blood_shot.cpp), so a drain shows even before the probe finds the vampire sword's.
inline constexpr uint64_t kBloodShot = 0xBEC8C1DA3C341B99ull;

struct Ids {
    uint64_t id[kMostIds] = {};
    int count = 0;
    void Add(uint64_t v) {
        if (v != 0 && v != ~0ull && count < kMostIds) id[count++] = v;
    }
};

// The catalogue's defaults (EffectCatalogue.h, checked by the selftest): the blade's fire
// ("fireblade", entry 0), the aura's body burn ("burn", entry 7).
inline constexpr int kBladeFxDefault = 0;
inline constexpr int kAuraFxDefault = 7;

// How it is lit (2026-12-08). Bouts 236-237: the right stick click (R3) also crouches and is
// Kage-Kubi's, and every tap there was refused; the owner: move it off R3. Then a HOLD: the pose
// (the left grip on or near the scabbard, the right on or near the hilt, or drawn with the left
// grip on the scabbard) and the right TRIGGER held together for `hold` (0.5 s).
//
// 2026-12-11 (the owner, headset): "Let's make it so if it's a sword class weapon, so like a
// katana or like a Mongol weapon or something like that, that is not a tanto, let's make it so
// right trigger starts that skill, because left on the scabbard is going to lock you out if
// you're ever dual wielding or anything like that." So the default (`gesture trigger`) is the
// right trigger held for `hold` while the RIGHT hand holds a sword-class weapon (SwordInRight:
// the katana drawn, or an enemy's sword taken: saber, elite sword, hook sword, an enemy's katana;
// never the tanto, never bare hands); no scabbard grip. `gesture pose` brings back the scabbard
// and hilt pose with the trigger, `gesture click` the old R3 tap with the pose, `gesture both`
// takes the trigger or the tap.
//
// 2026-12-17 (the owner, bout 373): "Remove chi homura from RT with kantana": the default is
// `gesture sign`, its hand sign alone (hand_signs.txt); `gesture trigger` brings the hold back.
enum class Gesture : uint8_t { Trigger, PoseHold, Click, Both, Sign };

inline const char* GestureName(Gesture g) {
    switch (g) {
        case Gesture::Trigger: return "trigger (the right trigger held with a sword in the right hand)";
        case Gesture::PoseHold: return "pose (the scabbard and the hilt gripped and the right trigger held)";
        case Gesture::Click: return "click (the pose and a right stick click tap)";
        case Gesture::Both: return "the sword's trigger hold or the pose and a click tap";
        case Gesture::Sign: return "sign (its hand sign alone)";
    }
    return "?";
}

inline constexpr uint64_t kHoldDefaultMs = 500;
inline constexpr uint64_t kHoldLeastMs = 100;
inline constexpr uint64_t kHoldMostMs = 3000;

// Where the fire comes from (2026-12-10, the owner: "There's no visual feedback right now ... We
// need some sort of crazy looking flame"): `fx game` the game's own particle systems (EffectCatalogue.h)
// and ours only when none of them started on the blade; `fx own` only ours (render/FlameMath.h,
// shaders/flame.hlsl: tongues of fire along the drawn blade and round Jin); `fx both` (the default)
// both at once. Ours is always there: it needs nothing from the game but the blade's place.
enum class FxSource : uint8_t { Game, Own, Both };

inline const char* FxSourceName(FxSource f) {
    switch (f) {
        case FxSource::Game: return "game";
        case FxSource::Own: return "own";
        case FxSource::Both: return "both";
    }
    return "?";
}

// Whether the game's particle systems are looked up and started at all.
inline bool GameFx(FxSource f) { return f != FxSource::Own; }
// Whether our own fire is drawn: always with `own` and `both`; with `game` while no game psys
// burns on the blade (the guaranteed fallback).
inline bool OwnFx(FxSource f, bool gameBladeRuns) { return f != FxSource::Game || !gameBladeRuns; }

// Our fire's tuning (`fx size`, `fx intensity`, `fx points`, `fx aura`); FlameMath.h keeps the
// same ranges (checked in ChiHomuraGame.cpp).
inline constexpr float kFxSizeLeast = 0.25f, kFxSizeMost = 4.0f;
inline constexpr float kFxIntensityMost = 4.0f;
inline constexpr int kFxPointsDefault = 12, kFxPointsMost = 14;
inline constexpr int kFxAuraDefault = 6, kFxAuraMost = 6;

struct Settings {
    bool on = true;  // on with no file; "off" in it turns it off
    // "test" / "always": it lights by itself whenever the katana is drawn in the hand (free, no
    // cooldown, burning while it stays drawn, out at the sheathe): the fire seen with no gesture.
    bool test = false;
    Gesture gesture = Gesture::Sign;  // "gesture trigger|pose|click|both"
    uint64_t holdMs = kHoldDefaultMs;  // "hold <s>": how long the right trigger is held
    uint64_t timeMs = kTimeDefaultMs;
    float steal = kStealDefault;
    uint64_t cooldownMs = kCooldownDefaultMs;
    float cost = kCostDefault;
    bool sheatheEnds = false;  // "sheathe 1": the sheathe after a draw puts it out (a toggle by
                               // default since 2026-12-11: it stays lit, seen again on the draw)
    Ids blade;                // "effect <hex|name>": psys names (hashes) for the blade (up to 4)
    Ids aura;                 // "aura <hex|name>": psys names (hashes) round Jin (up to 4)
    int bladeFx = kBladeFxDefault;  // "blade <word>": a catalogue entry (-1: "blade off")
    int auraFx = kAuraFxDefault;    // "aura <word>": a catalogue entry (-1: "aura off")
    int drainFx = -1;         // "drain <word>": a catalogue entry on each drained enemy
    Ids sounds;               // "sound <hex>": the game's audio events on the katana (up to 4)
    uint64_t drain = kBloodShot;  // "drain <hex>": the drain's sound, "drain 0" none
    int bladePoints = kBladePointsDefault;
    float bladeFrom = kBladeFromDefault;
    float bladeTo = kBladeToDefault;
    int bladeJoint = -1;  // "blade joint <n>": the katana's joint (-1 its root)
    float auraUp = kAuraUpDefault;
    int auraJoint = -1;   // "aura joint <n>": Jin's joint (-1 his root)
    uint64_t everyMs = kEveryDefaultMs;
    float fade = kFadeDefault;
    bool probe = false;   // "probe": log the effects the game spawns near Jin (read only)
    float probeRadius = kProbeRadiusDefault;
    bool list = false;    // "list": log the particle systems the katana's and Jin's prefab
                          // tables hold, once (also done by itself when a name is not found)
    bool listSounds = false;  // "list sounds": the audio bank's 328 events, once
    bool cycle = false;   // "cycle": each R3 tap while it burns puts the next particle system of
                          // that list on the blade, its hash logged (no cooldown, the clock restarts)
    int cycleFrom = -1;   // "cycle <n>": start at the list's n-th (from 0)
    FxSource fx = FxSource::Both;  // "fx game|own|both"
    float fxSize = 1.0f;           // "fx size <x>" (fx_size): our fire's tongues, 0.25 to 4
    float fxIntensity = 1.0f;      // "fx intensity <x>" (fx_intensity): its light, 0 to 4
    int fxPoints = kFxPointsDefault;  // "fx points <n>": its tongues along the blade, 1 to 14
    int fxAura = kFxAuraDefault;      // "fx aura <n>": its tongues round Jin, 0 (none) to 6
    uint64_t fxKey = 0;            // "fx_key <hex|name>": a game psys for the blade, before all else
    // "fx color <name|r g b>": a preset of flame::kRamps (black-red by default, the owner's pick of
    // 2026-12-10), or -1 with fxRgb (0..1, or 0..255) for one colour of the player's.
    int fxColor = flame::kRampDefault;
    float fxRgb[3] = {1.0f, 0.1f, 0.04f};
    float fxIgnite = flame::kIgniteDefault;  // "fx ignite <s>": the fire runs up the blade
    float fxDie = flame::kDieDefault;        // "fx die <s>": it dies down the blade
};

namespace detail {
// A whole number, -1 allowed (joints).
inline bool Joint(const std::string& w, int* out) {
    if (w == "-1" || w == "root") {
        *out = -1;
        return true;
    }
    double v = 0.0;
    if (!mushin::Number(w, &v) || v != std::floor(v) || v > 4095.0) return false;
    *out = static_cast<int>(v);
    return true;
}
// A catalogue word, "off"/"none" (-1), or neither (false).
inline bool FxWord(const std::string& w, int* out) {
    if (w == "off" || w == "none") {
        *out = -1;
        return true;
    }
    const fxcat::Entry* e = fxcat::Find(w);
    if (!e) return false;
    *out = fxcat::IndexOf(e);
    return true;
}
// A psys by its hash (hex) or its name (hashed as the game does): a name has a letter past
// 'f' or an '_' (so "fire_blade" is a name, "0xD455F559C25A223A" and "beef" are hex).
inline bool PsysId(const std::string& w, uint64_t* out) {
    bool name = false;
    for (size_t i = 0; i < w.size(); ++i) {
        const char c = w[i];
        if (c == '_' || (c >= 'g' && c <= 'z' && !(i == 1 && c == 'x' && w[0] == '0'))) name = true;
    }
    if (name) {
        *out = fxcat::NameHash(w);
        return *out != 0;
    }
    return mushin::Hex(w, out);
}
inline bool Seconds(const std::string& w, uint64_t least, uint64_t most, uint64_t* out) {
    double v = 0.0;
    if (!mushin::Number(w, &v)) return false;
    const double ms = v * 1000.0;
    if (ms < static_cast<double>(least) || ms > static_cast<double>(most)) return false;
    *out = static_cast<uint64_t>(ms + 0.5);
    return true;
}
}  // namespace detail

// Words on any line: "off", "on", "time 12" (s), "steal 0.25" (of the damage), "cooldown 30" (s),
// "cost 1" (Resolve), "sheathe 0|1", "blade <word>" / "aura <word>" / "drain <word>" (a catalogue
// entry: "blade fireblade", "blade ashes", "aura glow"; "blade off", "aura off"), "effect
// <hex|name>" (a psys for the blade, up to 4), "aura <hex|name>" (up to 4), "sound <hex>" (an
// audio event on the katana, up to 4), "drain <hex>" (the drain's sound, "drain 0": none),
// "blade points 3", "blade from 20" / "blade to 80" (cm), "blade joint <n>", "aura up 90" (cm),
// "aura joint <n>", "every 0.4" (s), "fade 0.4" (s), "probe", "probe radius 5" (m), "list",
// "list sounds", "cycle", "cycle <n>", "test" / "always" (lit whenever the katana is drawn),
// "gesture sign|trigger|pose|click|both" (sign, the default: its hand sign alone; trigger, also "hold": the right trigger with a
// sword in the right hand; pose: the scabbard and hilt pose and the right trigger; click: the old
// R3 tap with the pose; both: the trigger or the tap), "hold 0.5" (s), "fx game|own|both", "fx size <x>" / "fx_size", "fx intensity <x>" / "fx_intensity",
// "fx points <n>", "fx aura <n>|off", "fx_key <hex|name>", "fx color <name|r g b>", "fx ignite
// <s>", "fx die <s>". A number out of range leaves the default.
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    if (!exists) {
        return s;
    }
    constexpr int kMostWords = 64;
    std::string words[kMostWords];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < kMostWords; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (!mushin::Spacing(ch)) {
            word += (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
        } else if (!word.empty()) {
            words[count++] = word;
            word.clear();
        }
    }
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        const bool next = i + 1 < count;
        const std::string& n1 = next ? words[i + 1] : w;
        const bool next2 = i + 2 < count;
        double v = 0.0;
        uint64_t id = 0;
        if (w == "off") {
            s.on = false;
        } else if (w == "on") {
            s.on = true;
        } else if (w == "test" || w == "always") {
            s.test = true;
        } else if (w == "gesture" && next) {
            if (n1 == "trigger" || n1 == "hold" || n1 == "sword") {
                s.gesture = Gesture::Trigger;
            } else if (n1 == "pose" || n1 == "scabbard") {
                s.gesture = Gesture::PoseHold;
            } else if (n1 == "click" || n1 == "r3") {
                s.gesture = Gesture::Click;
            } else if (n1 == "both") {
                s.gesture = Gesture::Both;
            } else if (n1 == "sign" || n1 == "none") {
                s.gesture = Gesture::Sign;
            }
            ++i;
        } else if (w == "hold" && next) {
            detail::Seconds(n1, kHoldLeastMs, kHoldMostMs, &s.holdMs);
            ++i;
        } else if (w == "probe" && next && n1 == "radius" && next2) {
            if (mushin::Number(words[i + 2], &v) && v * 100.0 <= kProbeRadiusMost && v > 0.0) {
                s.probeRadius = static_cast<float>(v * 100.0);
            }
            i += 2;
        } else if (w == "probe") {
            s.probe = true;
        } else if (w == "list" && next && n1 == "sounds") {
            s.listSounds = true;
            ++i;
        } else if (w == "list") {
            s.list = true;
        } else if (w == "cycle") {
            s.cycle = true;
            if (next && mushin::Number(n1, &v) && v == std::floor(v) && v >= 0.0 && v < 1048576.0) {
                s.cycleFrom = static_cast<int>(v);
                ++i;
            }
        } else if (w == "fx" && next && (n1 == "game" || n1 == "own" || n1 == "both")) {
            s.fx = n1 == "game" ? FxSource::Game : n1 == "own" ? FxSource::Own : FxSource::Both;
            ++i;
        } else if ((w == "fx_size" || w == "fx_intensity") && next) {
            const bool size = w == "fx_size";
            if (mushin::Number(n1, &v) && v >= (size ? kFxSizeLeast : 0.0) &&
                v <= (size ? kFxSizeMost : kFxIntensityMost)) {
                (size ? s.fxSize : s.fxIntensity) = static_cast<float>(v);
            }
            ++i;
        } else if (w == "fx" && next && next2 && (n1 == "color" || n1 == "colour")) {
            const std::string& n2 = words[i + 2];
            const int preset = flame::RampIndex(n2.c_str());
            double rgb[3] = {};
            if (preset >= 0) {
                s.fxColor = preset;
                i += 2;
            } else if (i + 4 < count && mushin::Number(n2, &rgb[0]) &&
                       mushin::Number(words[i + 3], &rgb[1]) && mushin::Number(words[i + 4], &rgb[2])) {
                const bool bytes = rgb[0] > 1.0 || rgb[1] > 1.0 || rgb[2] > 1.0;
                bool ok = true;
                for (int k = 0; k < 3; ++k) ok = ok && rgb[k] >= 0.0 && rgb[k] <= (bytes ? 255.0 : 1.0);
                if (ok) {
                    s.fxColor = -1;
                    for (int k = 0; k < 3; ++k) s.fxRgb[k] = static_cast<float>(bytes ? rgb[k] / 255.0 : rgb[k]);
                }
                i += 4;
            } else {
                i += 2;
            }
        } else if (w == "fx" && next && next2 &&
                   (n1 == "size" || n1 == "intensity" || n1 == "points" || n1 == "aura" ||
                    n1 == "ignite" || n1 == "die")) {
            const std::string& n2 = words[i + 2];
            if (mushin::Number(n2, &v)) {
                if (n1 == "size" && v >= kFxSizeLeast && v <= kFxSizeMost) {
                    s.fxSize = static_cast<float>(v);
                } else if (n1 == "intensity" && v >= 0.0 && v <= kFxIntensityMost) {
                    s.fxIntensity = static_cast<float>(v);
                } else if (n1 == "points" && v == std::floor(v) && v >= 1.0 && v <= kFxPointsMost) {
                    s.fxPoints = static_cast<int>(v);
                } else if (n1 == "aura" && v == std::floor(v) && v >= 0.0 && v <= kFxAuraMost) {
                    s.fxAura = static_cast<int>(v);
                } else if (n1 == "ignite" && v >= 0.0 && v <= flame::kIgniteMost) {
                    s.fxIgnite = static_cast<float>(v);
                } else if (n1 == "die" && v >= 0.0 && v <= flame::kDieMost) {
                    s.fxDie = static_cast<float>(v);
                }
            } else if (n1 == "aura" && (n2 == "off" || n2 == "none")) {
                s.fxAura = 0;
            }
            i += 2;
        } else if ((w == "fx_key" || w == "fxkey") && next) {
            if (detail::PsysId(n1, &id) && id != ~0ull) s.fxKey = id;
            ++i;
        } else if (w == "time" && next) {
            if (n1 == "0") {
                s.timeMs = 0;  // no limit: until it is turned off
            } else {
                detail::Seconds(n1, kTimeLeastMs, kTimeMostMs, &s.timeMs);
            }
            ++i;
        } else if (w == "cooldown" && next) {
            detail::Seconds(n1, 0, kCooldownMostMs, &s.cooldownMs);
            ++i;
        } else if (w == "every" && next) {
            detail::Seconds(n1, kEveryLeastMs, kEveryMostMs, &s.everyMs);
            ++i;
        } else if (w == "steal" && next) {
            if (mushin::Number(n1, &v) && v <= kStealMost) s.steal = static_cast<float>(v);
            ++i;
        } else if (w == "cost" && next) {
            if (mushin::Number(n1, &v) && v <= kCostMost) s.cost = static_cast<float>(v);
            ++i;
        } else if (w == "fade" && next) {
            if (mushin::Number(n1, &v) && v <= kFadeMost) s.fade = static_cast<float>(v);
            ++i;
        } else if (w == "sheathe" && next && (n1 == "0" || n1 == "1")) {
            s.sheatheEnds = n1 == "1";
            ++i;
        } else if (w == "effect" && next) {
            if (detail::PsysId(n1, &id)) s.blade.Add(id);
            ++i;
        } else if (w == "sound" && next) {
            if (mushin::Hex(n1, &id)) s.sounds.Add(id);
            ++i;
        } else if (w == "aura" && next && n1 == "up" && next2) {
            if (mushin::Number(words[i + 2], &v) && v <= kAuraUpMost) {
                s.auraUp = static_cast<float>(v);
            }
            i += 2;
        } else if (w == "aura" && next && n1 == "joint" && next2) {
            detail::Joint(words[i + 2], &s.auraJoint);
            i += 2;
        } else if (w == "aura" && next) {
            int fx = -1;
            if (detail::FxWord(n1, &fx)) {
                s.auraFx = fx;
            } else if (detail::PsysId(n1, &id)) {
                s.aura.Add(id);
            }
            ++i;
        } else if (w == "drain" && next) {
            int fx = -1;
            if (n1 == "0" || n1 == "off") {
                s.drain = 0;
                s.drainFx = -1;
            } else if (n1 != "none" && detail::FxWord(n1, &fx)) {
                s.drainFx = fx;
            } else if (mushin::Hex(n1, &id) && id != ~0ull) {
                s.drain = id;
            }
            ++i;
        } else if (w == "blade" && next &&
                   !(n1 == "points" || n1 == "from" || n1 == "to" || n1 == "joint")) {
            int fx = -1;
            if (detail::FxWord(n1, &fx)) s.bladeFx = fx;
            ++i;
        } else if (w == "blade" && next && next2) {
            const std::string& n2 = words[i + 2];
            if (n1 == "points" && mushin::Number(n2, &v) && v == std::floor(v) && v >= 1.0 &&
                v <= kBladePointsMost) {
                s.bladePoints = static_cast<int>(v);
            } else if (n1 == "from" && mushin::Number(n2, &v) && v <= kBladeMost) {
                s.bladeFrom = static_cast<float>(v);
            } else if (n1 == "to" && mushin::Number(n2, &v) && v <= kBladeMost) {
                s.bladeTo = static_cast<float>(v);
            } else if (n1 == "joint") {
                detail::Joint(n2, &s.bladeJoint);
            }
            i += 2;
        }
    }
    return s;
}

// The colours `fx color` chose (flame::Ramp): the heart, the middle and the edge, the darkness and
// the rim; its name for the log.
inline const char* FxColor(const Settings& s, float color[3][3], float* dark, float* rim) {
    if (s.fxColor >= 0 && s.fxColor < flame::kRampCount) {
        const flame::Ramp& r = flame::kRamps[s.fxColor];
        for (int c = 0; c < 3; ++c) {
            for (int k = 0; k < 3; ++k) color[c][k] = r.color[c][k];
        }
        *dark = r.dark;
        *rim = r.rim;
        return r.name;
    }
    flame::RampFrom(s.fxRgb, color);
    *dark = 0.0f;
    *rim = 0.0f;
    return "your own (r g b)";
}

// --- The weapon's class -------------------------------------------------------------------------

// Chi-Homura is a skill of the katana CLASS, not of one sword. The weapon system being built on
// feat/weapon-system (docs/WEAPON-SYSTEM.md there) names a class `weapon::WeaponClass` with its
// traits (`kKatanaClass`, `kTantoClass`); when it lands, `katanaClass` here becomes a trait of
// that class and IsKatanaClass its one test. Until then the class lives here, in its own names.
struct WeaponClass {
    const char* name = "";
    bool katanaClass = false;  // drawn from a scabbard by the hilt: Chi-Homura's pose is its
};
inline constexpr WeaponClass kKatanaClass{"katana", true};
inline constexpr WeaponClass kTantoClass{"tanto", false};
inline constexpr WeaponClass kNoWeapon{"none", false};

inline bool IsKatanaClass(const WeaponClass& w) { return w.katanaClass; }

// --- The pose and the click ---------------------------------------------------------------------

// The owner (2026-12-07, headset): "Even if the scabbard is floating or whatever, just go ahead
// and allow it to be triggered whenever you put the katana-class weapons sheathed and do that
// gesture." So with the blade in its scabbard the hands only have to be ON or NEAR it, as the
// sword's own state reports them (NativeDraw.h `hold` and `reach`): a held grip counts, and so
// does a pressed grip within these of where it would take hold. A scabbard that is not where the
// game has it (moved, floating) is measured where it is, and the left hand's distance is not
// known at all when nothing can be taken from it: then its pressed grip is enough.
inline constexpr float kNearScabbard = 60.0f;  // cm (the draw itself takes hold within 24)
inline constexpr float kNearHilt = 35.0f;      // cm (the draw itself takes hold within 20)

// The hands and the sword, as the pose job sees them each image.
struct Grips {
    WeaponClass weapon = kKatanaClass;  // the weapon whose scabbard and hilt these are
    bool known = false;        // the sword's state is known
    bool katanaRight = true;   // the katana is the right hand's (not dual wield's left)
    bool inScabbard = false;   // the blade is in its scabbard (stored, sheathed, being drawn,
                               // or sliding with the blade still in it)
    bool held = false;         // drawn, in the hand
    bool grip[2] = {};         // the sword's grips pressed (left, right)
    bool hold[2] = {};         // the left grip holds the scabbard, the right the hilt
    float reach[2] = {-1.0f, -1.0f};  // cm from each hand to where it takes hold, below 0 not known
};

// Why the pose is (or is not) Chi-Homura's.
enum class Pose : uint8_t {
    Held,
    NotKatana,    // the weapon is not of the katana class
    LeftHanded,   // the katana is the left hand's (dual wield)
    Unknown,      // the sword's state is not known
    NoScabbard,   // the left grip is not on or near the scabbard
    NoHilt,       // the right grip is not on or near the hilt
    NotSheathed,  // the blade is neither in its scabbard nor in the hand (dropped)
};

inline const char* PoseName(Pose p) {
    switch (p) {
        case Pose::Held: return "held";
        case Pose::NotKatana: return "the weapon is not of the katana class";
        case Pose::LeftHanded: return "the katana is in the left hand (dual wield)";
        case Pose::Unknown: return "the sword's state is not known";
        case Pose::NoScabbard: return "the left grip is not on or near the scabbard";
        case Pose::NoHilt: return "the right grip is not on or near the hilt";
        case Pose::NotSheathed: return "the sword is neither sheathed nor in the hand";
    }
    return "?";
}

// The gate's pose. Sheathed (the owner's gesture): the left grip on or near the scabbard and the
// right grip on or near the hilt. Drawn (as before): the left grip holds the scabbard and the
// sword is in the right hand.
inline Pose PoseOf(const Grips& g) {
    if (!IsKatanaClass(g.weapon)) return Pose::NotKatana;
    if (!g.katanaRight) return Pose::LeftHanded;
    if (!g.known) return Pose::Unknown;
    if (g.inScabbard) {
        const bool left = g.hold[0] || (g.grip[0] && (g.reach[0] < 0.0f || g.reach[0] <= kNearScabbard));
        const bool right = g.hold[1] || (g.grip[1] && g.reach[1] >= 0.0f && g.reach[1] <= kNearHilt);
        if (!left) return Pose::NoScabbard;
        if (!right) return Pose::NoHilt;
        return Pose::Held;
    }
    if (g.held) return g.hold[0] ? Pose::Held : Pose::NoScabbard;
    return Pose::NotSheathed;
}

// Whether a tap of the right stick click is Chi-Homura's (and so never the game's crouch nor
// Kage-Kubi's): the switch on and the pose held. A tap that is then refused is still taken.
// With `cycle`, every tap while it burns is its (the next effect), whatever the hands do.
inline bool TakesClick(bool on, bool pose, bool cycleBurning = false) {
    return on && (pose || cycleBurning);
}

// Whether the right stick click's tap is looked at at all (`gesture click` or `both`).
inline bool ClickGesture(const Settings& s) {
    return s.gesture == Gesture::Click || s.gesture == Gesture::Both;
}
// Whether the sword's trigger hold is looked at (`gesture trigger` or `both`).
inline bool TriggerGesture(const Settings& s) {
    return s.gesture == Gesture::Trigger || s.gesture == Gesture::Both;
}
// Whether the pose's trigger hold is looked at (`gesture pose`).
inline bool PoseGesture(const Settings& s) { return s.gesture == Gesture::PoseHold; }

// The pose's hold (`gesture pose`): the pose and the right trigger together for `holdMs` light
// it, once; letting go of either (or losing the pose) arms it again. A trigger already held when
// the pose comes counts from then. The pose job's thread.
class TriggerHold {
public:
    // True on the image the hold completes.
    bool Update(uint64_t now, bool pose, bool trigger, uint64_t holdMs) {
        if (!(pose && trigger)) {
            since_ = 0;
            fired_ = false;
            return false;
        }
        if (fired_) return false;
        if (since_ == 0) since_ = now ? now : 1;
        if (now >= since_ && now - since_ >= holdMs) {
            fired_ = true;
            return true;
        }
        return false;
    }
    bool holding() const { return since_ != 0 && !fired_; }

private:
    uint64_t since_ = 0;
    bool fired_ = false;
};

// --- The sword's trigger (`gesture trigger`) ---------------------------------------------------

// What the right hand holds, as the pose job sees it each image.
struct RightHand {
    bool known = false;   // the katana's state is known (the pose job has the hands)
    bool katana = false;  // the katana drawn, in the right hand
    int32_t taken = -1;   // an enemy's weapon held in the right hand: its game type (WeaponTypes.h)
    bool tanto = false;   // the tanto in the right hand (alone, or pinched beside the katana)
    float speed = 0.0f;   // cm/s of the right wrist against Jin's body (large: not tracked)
};

// Why the right hand is (or is not) Chi-Homura's.
enum class Wield : uint8_t {
    Sword,     // a sword-class weapon in the right hand
    Unknown,   // the hands are not known
    Tanto,     // the tanto is in the right hand (Kage-Kubi's; also the dual wield pinch)
    NotSword,  // an enemy's weapon that is not a sword (a spear, a dagger...)
    Empty,     // bare hands
};

inline const char* WieldName(Wield w) {
    switch (w) {
        case Wield::Sword: return "a sword in the right hand";
        case Wield::Unknown: return "the hands are not known";
        case Wield::Tanto: return "the tanto is in the right hand";
        case Wield::NotSword: return "the right hand's weapon is not a sword";
        case Wield::Empty: return "no sword in the right hand";
    }
    return "?";
}

// A game type of the sword class (WeaponTypes.h Kind::Sword: katana, saber, hook sword, elite
// sword). The tanto (6) and the grenadier's dagger (46) are daggers, not swords.
inline bool SwordType(int32_t type) {
    return weapontypes::Is(type, weapontypes::Kind::Sword);
}

inline Wield WieldOf(const RightHand& h) {
    if (!h.known) return Wield::Unknown;
    if (h.tanto) return Wield::Tanto;
    if (h.katana || SwordType(h.taken)) return Wield::Sword;
    if (h.taken >= 0) return Wield::NotSword;
    return Wield::Empty;
}

// A swing: the right wrist this fast against Jin's body (Mushin.h kStrikeHand, the draw-cut's
// strike). The hold's clock starts again while the hand moves this fast, so a trigger squeezed
// through a fight is not a cast: the hold is half a second with the sword still.
inline constexpr float kSwingHand = 300.0f;
inline bool Swinging(const RightHand& h) { return !(h.speed < kSwingHand); }

// The sword's hold: the right trigger held `holdMs` with a sword in the right hand, the hand not
// swinging, lights it once; let go of the trigger to arm it again. The press must begin with the
// sword already in the hand (a trigger held when the sword comes counts only after a let-go),
// and a press another feature took (`spent`: the dual wield pinch took the tanto with it) never
// counts. The pose job's thread.
class SwordTrigger {
public:
    // True on the image the hold completes.
    bool Update(uint64_t now, bool armed, bool trigger, bool swinging, bool spent, uint64_t holdMs) {
        if (!trigger) {
            counting_ = false;
            fired_ = false;
            waitRelease_ = false;
            return false;
        }
        if (spent || !armed) waitRelease_ = true;
        if (waitRelease_ || fired_) {
            counting_ = false;
            return false;
        }
        if (!counting_ || swinging) {
            counting_ = true;
            since_ = now;
        }
        if (now - since_ >= holdMs) {
            fired_ = true;
            counting_ = false;
            return true;
        }
        return false;
    }
    bool holding() const { return counting_; }
    // Waiting for the trigger to be let go (held before the sword came, or taken by another).
    bool waiting() const { return waitRelease_; }

private:
    uint64_t since_ = 0;
    bool counting_ = false;
    bool fired_ = false;
    bool waitRelease_ = false;
};

// --- What the player feels and reads -------------------------------------------------------------

// 2026-12-11, the log: it lit once, then each hold was "still cooling down (12.0 s left)" and the
// owner could not tell. Each answer to a hold has its own feel: lit, one long strong pulse in
// both hands; cooling down, two short ticks in the right hand (and the seconds left on the
// banner); any other refusal, one light buzz.
enum class Feel : uint8_t { Lit, Cooldown, Refused };

// One pulse of a feel: `atMs` after the answer, `strength` 0..1, `ms` long, both hands or the
// right only.
struct Pulse {
    uint64_t atMs = 0;
    float strength = 0.0f;
    unsigned ms = 0;
    bool both = false;
};
inline constexpr int kMostPulses = 2;
// The feel's pulses; returns how many.
inline int PulsesOf(Feel f, Pulse out[kMostPulses]) {
    switch (f) {
        case Feel::Lit:
            out[0] = {0, 0.8f, 160, true};
            return 1;
        case Feel::Cooldown:
            out[0] = {0, 0.45f, 40, false};
            out[1] = {140, 0.45f, 40, false};
            return 2;
        case Feel::Refused:
            out[0] = {0, 0.25f, 60, true};
            return 1;
    }
    return 0;
}

// The banner's line for a cooldown refusal: "Chi-Homura: cooling down, 12 s". Whole seconds,
// rounded up (never "0 s" while it still waits).
inline std::string CooldownBanner(uint64_t leftMs, const char* name = kName) {
    const uint64_t s = (leftMs + 999) / 1000;
    return std::string(name) + ": cooling down, " + std::to_string(s) + " s";
}
inline constexpr uint64_t kBannerMs = 1500;

// `test`: whether it lights by itself now: the switch on, `test`, the katana known to be drawn in
// the hand, and not burning already. The gate then runs as for a click, but free, with no
// cooldown and no pose (TestGate).
inline bool TestLights(const Settings& s, bool known, bool held, bool active) {
    return s.on && s.test && known && held && !active;
}
// `test`: while it burns and the katana stays drawn its clock starts again (no time limit).
inline bool TestKeeps(const Settings& s, bool known, bool held, bool active) {
    return s.on && s.test && active && known && held;
}
// `test`'s settings for the gate: no cost, no cooldown.
inline Settings TestGate(Settings s) {
    s.cost = 0.0f;
    s.cooldownMs = 0;
    return s;
}

// --- Refusals ---------------------------------------------------------------------------------

enum class Refuse : uint8_t {
    None,
    Off,
    NotReady,  // no Jin
    NoPose,    // the pose was let go between the click and the check
    Dead,
    Downed,
    Cutscene,
    Menu,
    Mounted,
    Busy,      // a game move (a finisher, an assassination) or Kage-Kubi has Jin
    Burning,   // it burns already
    Cooldown,
    Resolve,
};

inline const char* RefuseName(Refuse r) {
    switch (r) {
        case Refuse::None: return "none";
        case Refuse::Off: return "chi_homura.txt says off";
        case Refuse::NotReady: return "Jin is not found";
        case Refuse::NoPose: return "the grips let go of the scabbard or the hilt";
        case Refuse::Dead: return "Jin is dead";
        case Refuse::Downed: return "Jin is downed";
        case Refuse::Cutscene: return "a cutscene";
        case Refuse::Menu: return "a menu";
        case Refuse::Mounted: return "on the horse";
        case Refuse::Busy: return "a game move or Kage-Kubi has Jin";
        case Refuse::Burning: return "it burns already";
        case Refuse::Cooldown: return "still cooling down";
        case Refuse::Resolve: return "not enough Resolve";
    }
    return "?";
}

struct Situation {
    uint64_t now = 0;
    bool ready = true;
    bool pose = false;
    bool dead = false;
    bool downed = false;
    bool cutscene = false;
    bool menu = false;
    bool mounted = false;
    bool busy = false;
    bool resolveKnown = false;
    float resolve = 0.0f;
};

// --- The burn ---------------------------------------------------------------------------------

enum class End : uint8_t { None, Time, Sheathed, Dead, Cutscene, Menu, Off, Toggled };

inline const char* EndName(End e) {
    switch (e) {
        case End::None: return "none";
        case End::Time: return "its time is up";
        case End::Sheathed: return "the sword went back into its scabbard";
        case End::Dead: return "Jin is dead or downed";
        case End::Cutscene: return "a cutscene";
        case End::Menu: return "a menu";
        case End::Off: return "chi_homura.txt says off";
        case End::Toggled: return "turned off (its gesture or sign again)";
    }
    return "?";
}

struct Watch {
    uint64_t now = 0;
    bool on = true;
    bool known = false;   // the sword's state is known
    // In its scabbard (stored or sheathed). A blade that only slides in the scabbard, with the
    // hand on the hilt and nothing pulled, is neither drawn nor sheathed: bout 227 began there
    // and the watchdog's snap back to sheathed ended it as "sheathed after a draw" 6.6 s in.
    bool sheathed = false;
    bool drawn = false;   // out, in the hand: only this counts as the draw before a sheathe
    bool dead = false;    // dead or downed
    bool cutscene = false;
    bool menu = false;
};

// The click's gate and the burn's clock. The cooldown counts from the end.
class Burn {
public:
    Refuse Check(const Situation& in, const Settings& s, uint64_t* left = nullptr) const {
        if (left) *left = 0;
        if (!s.on) return Refuse::Off;
        if (!in.ready) return Refuse::NotReady;
        if (!in.pose) return Refuse::NoPose;
        if (in.dead) return Refuse::Dead;
        if (in.downed) return Refuse::Downed;
        if (in.cutscene) return Refuse::Cutscene;
        if (in.menu) return Refuse::Menu;
        if (in.mounted) return Refuse::Mounted;
        if (in.busy) return Refuse::Busy;
        if (active_) return Refuse::Burning;
        const uint64_t cooldown = s.cycle ? 0 : s.cooldownMs;  // `cycle`: a search, no wait
        if (endedAt_ != 0 && in.now < endedAt_ + cooldown) {
            if (left) *left = endedAt_ + cooldown - in.now;
            return Refuse::Cooldown;
        }
        if (in.resolveKnown && s.cost > 0.0f && in.resolve + 1e-3f < s.cost) {
            return Refuse::Resolve;
        }
        return Refuse::None;
    }

    // It begins at `now`; `drawn` whether the sword is out of its scabbard now.
    void Start(uint64_t now, bool drawn) {
        active_ = true;
        startedAt_ = now;
        drawnSeen_ = drawn;
    }

    // `cycle`: a tap while it burns starts its clock again, so the search is never cut short.
    void Extend(uint64_t now) {
        if (active_) startedAt_ = now;
    }

    // Each image while it burns: the reason it ends now, or None.
    End Update(const Watch& w, const Settings& s) {
        if (!active_) return End::None;
        End end = End::None;
        if (w.known && w.drawn) drawnSeen_ = true;
        if (!w.on) {
            end = End::Off;
        } else if (w.dead) {
            end = End::Dead;
        } else if (w.cutscene) {
            end = End::Cutscene;
        } else if (w.menu) {
            end = End::Menu;
        } else if ((s.sheatheEnds || s.test) && w.known && w.sheathed && drawnSeen_) {
            end = End::Sheathed;  // `test` always goes out at the sheathe
        } else if (s.timeMs > 0 && w.now >= startedAt_ + s.timeMs) {
            end = End::Time;
        }
        if (end != End::None) {
            active_ = false;
            endedAt_ = w.now ? w.now : 1;
        }
        return end;
    }

    // The toggle: its gesture or sign while it burns turns it off. False if it was not burning.
    bool Stop(uint64_t now) {
        if (!active_) return false;
        active_ = false;
        endedAt_ = now ? now : 1;
        return true;
    }

    bool active() const { return active_; }
    uint64_t startedAt() const { return startedAt_; }
    uint64_t endedAt() const { return endedAt_; }
    bool drawnSeen() const { return drawnSeen_; }

private:
    bool active_ = false;
    bool drawnSeen_ = false;
    uint64_t startedAt_ = 0;
    uint64_t endedAt_ = 0;
};

// --- The drain ----------------------------------------------------------------------------------

// What a hit took from its target: the game's amount (below 0 is damage; its killing blow is
// -3.4e38) kept to the health he had. 0 for no damage, a heal, or a target already at 0.
inline float Dealt(float amount, float targetHealth) {
    if (!std::isfinite(targetHealth) || !(targetHealth > 0.0f)) return 0.0f;
    if (std::isnan(amount) || !(amount < 0.0f)) return 0.0f;
    const float took = -amount;  // +inf for -inf: kept below
    return took < targetHealth ? took : targetHealth;
}

// Jin's health after a drain of `share` of `dealt`, never above `most`, never lowered. Returns
// `health` unchanged when he is at 0 (dead or downed: a drain never revives) or nothing reads.
inline float Drained(float health, float most, float dealt, float share) {
    if (!std::isfinite(health) || !std::isfinite(most) || !(health > 0.0f) || !(most > 0.0f)) {
        return health;
    }
    if (!(dealt > 0.0f) || !(share > 0.0f) || !std::isfinite(dealt)) return health;
    const float after = health + dealt * share;
    if (!std::isfinite(after)) return health;
    if (after > most) return health < most ? most : health;
    return after;
}

// --- The effects' places ------------------------------------------------------------------------

// The `i`-th of `n` points along the blade (cm along its local Z): spread evenly from `from` to
// `to`, the middle one when there is only one.
inline float BladePoint(int i, int n, float from, float to) {
    if (n <= 1) return 0.5f * (from + to);
    if (i < 0) i = 0;
    if (i > n - 1) i = n - 1;
    return from + (to - from) * static_cast<float>(i) / static_cast<float>(n - 1);
}

// Whether a one-shot effect is due again (`last` 0: never spawned).
inline bool Due(uint64_t now, uint64_t last, uint64_t everyMs) {
    return last == 0 || now >= last + everyMs;
}

// --- The probe ----------------------------------------------------------------------------------

// Where a spawned effect is, as the probe sees it.
enum class Seen : uint8_t { Elsewhere, OnJin, OnJinsThing, ByJin, NearJin };

inline const char* SeenName(Seen s) {
    switch (s) {
        case Seen::Elsewhere: return "elsewhere";
        case Seen::OnJin: return "ON JIN";
        case Seen::OnJinsThing: return "on one of Jin's things (katana, scabbard, ...)";
        case Seen::ByJin: return "spawned by Jin";
        case Seen::NearJin: return "near Jin";
    }
    return "?";
}

// `entityIsJin`, `entityIsJins` (its parent or its holder is Jin), `ownerIsJin`, and
// `distance` (cm from Jin's feet to its place, below 0 when not known).
inline Seen Classify(bool entityIsJin, bool entityIsJins, bool ownerIsJin, float distance,
                     float radius) {
    if (entityIsJin) return Seen::OnJin;
    if (entityIsJins) return Seen::OnJinsThing;
    if (ownerIsJin) return Seen::ByJin;
    if (distance >= 0.0f && distance <= radius) return Seen::NearJin;
    return Seen::Elsewhere;
}

// The probe's memory of what it logged: each effect ID once per place kind.
class Seen1 {
public:
    static constexpr int kMost = 512;
    // True the first time (id, kind) is seen; false after, or once full.
    bool First(uint64_t id, Seen kind) {
        const uint64_t key = id ^ (static_cast<uint64_t>(kind) * 0x9E3779B97F4A7C15ull);
        for (int i = 0; i < count_; ++i) {
            if (keys_[i] == key) return false;
        }
        if (count_ >= kMost) return false;
        keys_[count_++] = key;
        return true;
    }
    int count() const { return count_; }

private:
    uint64_t keys_[kMost] = {};
    int count_ = 0;
};

// --- The library's names -------------------------------------------------------------------------

// Whether `n` bytes read from the game's memory start with a name or a path: 4 to 63 of letters,
// digits and _ . / \ : - (a space inside), at least 3 letters, ended by a 0 within the `n`. Copied
// to `out` when it is.
inline bool LooksLikeName(const char* bytes, size_t n, char* out, size_t outSize) {
    size_t len = 0;
    int letters = 0;
    for (; len < n; ++len) {
        const char c = bytes[len];
        if (c == 0) break;
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        const bool ok = letter || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '/' ||
                        c == '\\' || c == ':' || c == '-' || (c == ' ' && len > 0);
        if (!ok) return false;
        letters += letter ? 1 : 0;
    }
    if (len == n || len < 4 || len > 63 || letters < 3 || len + 1 > outSize) return false;
    for (size_t i = 0; i < len; ++i) out[i] = bytes[i];
    out[len] = 0;
    return true;
}

// Where an effect is put, for choosing one by its name.
enum class Place : uint8_t { Blade, Aura, Drain };

inline const char* PlaceName(Place p) {
    switch (p) {
        case Place::Blade: return "blade";
        case Place::Aura: return "aura";
        case Place::Drain: return "drain";
    }
    return "?";
}

namespace detail {
inline bool Has(const std::string& low, const char* word) {
    return low.find(word) != std::string::npos;
}
}  // namespace detail

// How well an effect's name fits a place, 0 not at all. The blade: a fire on a blade or a sword
// (the Legends `FireBladeLegends`, Way of the Flame's burning sword); the aura: a fire, an ember
// or an aura on a body; the drain: the vampire sword's leech or drain (the Legends Spirit Pull).
inline int NameScore(const char* name, Place place) {
    if (!name || !name[0]) return 0;
    std::string low;
    for (const char* c = name; *c; ++c) {
        low += (*c >= 'A' && *c <= 'Z') ? static_cast<char>(*c - 'A' + 'a') : *c;
    }
    using detail::Has;
    const bool fire = Has(low, "fire") || Has(low, "flame") || Has(low, "burn") ||
                      Has(low, "ember") || Has(low, "blaze") || Has(low, "ignit") ||
                      Has(low, "inferno");
    const bool weapon = Has(low, "blade") || Has(low, "sword") || Has(low, "katana") ||
                        Has(low, "weapon") || Has(low, "melee");
    const bool burst = Has(low, "impact") || Has(low, "explo") || Has(low, "_hit");
    int score = 0;
    switch (place) {
        case Place::Blade:
            if (Has(low, "fireblade") || Has(low, "fire_blade") || Has(low, "flameblade") ||
                Has(low, "flame_blade") || Has(low, "burningblade") || Has(low, "burning_blade") ||
                Has(low, "firesword") || Has(low, "fire_sword") || Has(low, "burning_sword")) {
                score = 6;
            } else if (fire && weapon) {
                score = 4;
            }
            break;
        case Place::Aura:
            if (Has(low, "aura") && (fire || Has(low, "vamp"))) {
                score = 5;
            } else if (fire && !weapon &&
                       (Has(low, "aura") || Has(low, "body") || Has(low, "char") ||
                        Has(low, "hero") || Has(low, "player") || Has(low, "self") ||
                        Has(low, "ember"))) {
                score = 3;
            }
            break;
        case Place::Drain:
            if (Has(low, "vamp") || Has(low, "leech") || Has(low, "drain") ||
                Has(low, "siphon") || Has(low, "lifesteal") || Has(low, "life_steal")) {
                score = 5;
            } else if (Has(low, "spirit") && Has(low, "pull")) {
                score = 4;
            }
            break;
    }
    if (score > 0 && Has(low, "legend")) ++score;
    if (score > 1 && burst) score -= 1;
    return score;
}

// `cycle`: the index of the next effect to try, from `at` (below 0: none yet) in a library of
// `count`, wrapping round; -1 for an empty library.
inline int CycleNext(int at, int count) {
    if (count <= 0) return -1;
    if (at < 0) return 0;
    return (at + 1) % count;
}

// The game's effect library: a sorted array of 16-byte entries, the 64-bit ID first (the game
// compares them signed, +0x5B5526). Whether `id` is in it.
inline bool InLibrary(const uint64_t* entries, int count, uint64_t id) {
    int lo = 0, hi = count - 1;
    const int64_t want = static_cast<int64_t>(id);
    while (lo <= hi) {
        const int mid = lo + (hi - lo) / 2;
        const int64_t got = static_cast<int64_t>(entries[mid * 2]);
        if (got == want) return true;
        if (got < want) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return false;
}

}  // namespace tsv::chihomura
