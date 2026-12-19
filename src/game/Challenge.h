#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "game/ChallengeOverhaul.h"  // the war horn, the Oni wave, the terror
#include "game/Mushin.h"     // Spacing, Number
#include "game/ThumbRest.h"

// The challenge (2026-12-08, bout 232): what replaced the scripted standoff. Pure logic, no game
// code, tested in tests/challenge_selftest.cpp; ChallengeGame.cpp ties it to the game, and
// docs/CHALLENGE.md is the player's page.
//
// The owner, bout 232: the scripted standoff "was all wrong. I ended up turned around, I couldn't
// pull the sword all the way out. It should just be very natural. We don't need to make it
// scripted. When we hit standoff, just send the enemies toward Jin normally. No cutscene." And:
// "we'll use the Iai Flash. When you do a standoff, any weapon pull does the flash, and you get
// the same kind of slowdown effect after the slash hits. That way you can chain those hits
// together."
//
// So:
//   - The trigger is the thumb-rest gesture (ThumbRest.h): the left grip on the scabbard, the
//     katana in it, the left thumb on the thumb rest for a beat. Nothing of the game's standoff
//     is started (no D-pad up), no camera, no walk-up, no kick, no held Y.
//   - On the challenge, the enemies near Jin in front (`radius`) are alerted the game's way (their
//     encounters' alarm: FortressGame.h RaiseAlarmFor) and come at him and fight as they would.
//   - While it lasts, ANY draw or pull is an Iai Flash: the katana from its scabbard, the tanto
//     from its sheath, an enemy's weapon taken, a weapon force-pulled into the hand, whatever the
//     hand's speed. The flash is Iai rework 2's own cut (`strike own`, RealHit.cpp IaiCut) on the
//     enemy in front within `reach`, one not cut yet in this challenge first.
//   - A cut that lands slows the time x`slow` for `window` (real) seconds: the old standoff
//     chain's beat. Another draw or pull (a sheathe and a draw, or a pull) flashes the next enemy,
//     in the beat or after it: the hits chain, up to `chain`.
//   - It ends when no enemy is near for kQuietMs (the fight is over), after `time` seconds with
//     no flash, once `chain` cuts landed (after the last beat), or on Jin's death, a cutscene or
//     a menu.
namespace tsv::challenge {

inline constexpr const char* kName = "challenge";

// --- Settings (challenge.txt: on with no file, "off" in it turns it off) ----------------------

// Bout 240: the owner did the gesture as the fight began, the Mongols coming from 26 to 38 m
// (the census, 18:52:20-23), and 15 m (the old start's) had nobody: "no challenge" twice. A
// standoff begins at that distance, so 40 m.
inline constexpr float kRadiusDefault = 4000.0f;  // cm: who is alerted
inline constexpr float kRadiusLeast = 300.0f;
inline constexpr float kRadiusMost = 6000.0f;
// The start's look around, for the log when nobody is within `radius`: how near the nearest is.
inline constexpr float kSurveyCm = 6000.0f;
// The slow beat after a cut ("beat <s>"; "window" until 2026-12-09). Since the chain-slash
// (2026-12-09) there is no beat unless `slow` asks for one: the owner, "this time no slow motion.
// That's the challenge with this one."
inline constexpr uint64_t kBeatDefaultMs = 1500;
inline constexpr uint64_t kBeatLeastMs = 200;
inline constexpr uint64_t kBeatMostMs = 6000;
inline constexpr float kSlowDefault = 1.0f;  // none (the old standoff's x0.2 with "slow 0.2")
inline constexpr float kSlowLeast = 0.05f;
inline constexpr float kSlowMost = 1.0f;
inline constexpr int kChainDefault = 5;  // the old chain's most
inline constexpr int kChainMost = 20;
inline constexpr uint64_t kTimeDefaultMs = 30000;  // no flash this long: over
inline constexpr uint64_t kTimeLeastMs = 5000;
inline constexpr uint64_t kTimeMostMs = 600000;
inline constexpr float kReachDefault = 250.0f;  // cm: Iai rework 2's reach (Iai.h kReachDefault)
inline constexpr float kReachLeast = 100.0f;
inline constexpr float kReachMost = 400.0f;
// The front: 45 degrees either side of the gaze (Iai.h PickTarget's cone).
inline constexpr float kConeCos = 0.70710678f;

// --- The chain-slash (2026-12-09) ------------------------------------------------------------
// The owner: "Make the standoff chain-slash just like Mushin can. When we do a standoff and we
// slash the first enemy, if we immediately slash again we go to the next one, and the next one --
// but this time no slow motion." And, more forgiving: about 1.2 s, "a moderate swing counts", Jin's
// legendary swordsmanship carrying the player: the player's slash starts it, the dash and the cut
// to the next enemy are fast and assisted.
//
// After a cut lands (a flash or a link), a slash of the blade in hand within `window` (real s) is a
// chain link: Mushin's own dash (OwnDash.h: Jin pulled to him at up to 22 m/s, the mod's own hit as
// he arrives, through his guard) on the next living enemy within `dash` m and 90 degrees either
// side of the gaze, nearest first, one not cut yet. Real time all along. No slash in the window, a
// slash with nobody to go to, or a link that misses: the chain ends and the fight goes on (a draw
// still flashes). The game's own standoff chain (the Y taps) needs the game's standoff, which the
// challenge never starts (it was removed with the scripted standoff), so it is the mod's dash.
inline constexpr uint64_t kFollowDefaultMs = 2000;  // "window <s>" (was 1.2 s; owner 2026-12-09: more forgiving)
inline constexpr uint64_t kFollowLeastMs = 200;
inline constexpr uint64_t kFollowMostMs = 5000;
inline constexpr float kDashDefault = 800.0f;  // cm: Mushin's reach ("dash <m>")
inline constexpr float kDashLeast = 200.0f;
inline constexpr float kDashMost = 2000.0f;
inline constexpr float kChainConeCos = 0.0f;  // 90 degrees either side of the gaze
// A slash (SlashWatch below): the right wrist against Jin's body this fast (cm/s; "slash <cm/s>").
// Lenient: Mushin's draw-cut needs 300 (Mushin.h kStrikeHand); a moderate swing is enough here.
inline constexpr float kSlashDefault = 200.0f;  // was 250 (owner 2026-12-09: slashes were missed)
inline constexpr float kSlashLeast = 100.0f;
inline constexpr float kSlashMost = 2000.0f;

// The first flash (bout 237, the owner: "if you do the standoff and you're supposed to do the
// flash skill, then it should ALWAYS trigger on the first draw ... It should only be harder to do
// in regular combat"). Until a cut has landed in this challenge, a draw or pull takes the nearest
// enemy within `first` (default: the challenge's whole `radius`), 90 degrees either side of the
// gaze first, else the nearest any way at all: never a plain draw while anyone is near.
inline constexpr float kFirstConeCos = 0.0f;
inline constexpr float kFirstLeast = 100.0f;
// The challenge's cuts kill (`sure`, the default): his health and 1 at least, up to this many
// times the weapon's (a brute or a boss with more is heavily hurt, not killed).
inline constexpr float kSureMost = 40.0f;

// The fight is over when no living enemy has been within `radius` this long (real ms), counted
// from kGraceMs after the start (the census may need a moment).
inline constexpr uint64_t kQuietMs = 4000;
inline constexpr uint64_t kGraceMs = 1000;
// A flash's cut is made on the game's thread's next camera update: its answer within this long,
// or the flash is taken as missed.
inline constexpr uint64_t kCutWaitMs = 1000;
// A chain link's dash and cut (OwnDash.h: the pull's slack past 8 m, then 0.65 s at most).
inline constexpr uint64_t kLinkWaitMs = 2000;
// Never longer than this in all, whatever happens.
inline constexpr uint64_t kCapMs = 300000;
inline constexpr int kMostStruck = 32;

struct Settings {
    bool on = true;
    float radius = kRadiusDefault;
    uint64_t beatMs = kBeatDefaultMs;  // "beat <s>": the slow beat (only with `slow` under 1)
    float slow = kSlowDefault;
    int chain = kChainDefault;         // "max <n>" (or "chain <n>"): the most cuts
    bool chainOn = true;               // "chain on|off": the chain-slash
    uint64_t followMs = kFollowDefaultMs;  // "window <s>": a slash this soon after a cut chains
    float dash = kDashDefault;         // "dash <m>": how far a link reaches
    float slash = kSlashDefault;       // "slash <cm/s>": the wrist speed of a slash
    uint64_t timeMs = kTimeDefaultMs;
    float reach = kReachDefault;
    bool stick = false;  // "stick": the left stick's touch starts it, not the thumb rest
    // The start gesture (ThumbRest.h, fix/challenge-gesture2): "rest <s>" the thumb's rest,
    // "grace <s>" a lift or a lost hold forgiven, "sheathed" only the scabbard's katana starts it.
    uint64_t restMs = kRestBeatMs;
    uint64_t graceMs = kThumbGraceMs;
    bool sheathed = false;
    float first = kRadiusDefault;  // cm: the first flash's range ("first 15", m); see kFirstConeCos
    bool firstSet = false;         // "first" given (else it follows `radius`)
    bool front = false;  // "front": the start needs an enemy in front (before bout 237: any near)
    bool sure = true;    // the cuts kill (kSureMost); "nokill": Iai's own damage (iai.txt)
    // The challenge overhaul (ChallengeOverhaul.h).
    bool horn = true;                         // "horn on|off|<m>": the war horn
    float hornM = kHornDefault;               // who hears it
    uint64_t hornEveryMs = kHornEveryDefaultMs;  // "horn_every <s>"
    bool oni = true;                          // "oni on|off": a fortified place's Oni wave
    int oniPerLevel = kOniPerLevelDefault;    // "oni_per_level <n>"
    bool leader = true;                       // "leader on|off": the wave's leader
    bool terror = true;                       // "terror on|off|<m>"
    float terrorCm = kTerrorDefault;
    uint64_t terrorMs = kTerrorTimeDefaultMs; // "terror_time <s>"
    // 2026-12-18 (the owner: "Challenge at this point can be just a thumbrest trigger to call all
    // enemies toward you and give you one extra ki and fill it for the iai flash, after the flash max
    // ki goes back to what it was before"): `mode call` (the default) is the start's alert and Ki's
    // extra slot, filled, for the Iai Flash's own chain (IaiGame.cpp), and no run of its own;
    // `mode classic` the challenge as it was (its flashes, chain-slash, beat and terror).
    bool call = true;
};

inline bool operator==(const Settings& a, const Settings& b) {
    return a.on == b.on && a.radius == b.radius && a.beatMs == b.beatMs && a.slow == b.slow &&
           a.chain == b.chain && a.chainOn == b.chainOn && a.followMs == b.followMs &&
           a.dash == b.dash && a.slash == b.slash && a.timeMs == b.timeMs && a.reach == b.reach && a.stick == b.stick &&
           a.restMs == b.restMs && a.graceMs == b.graceMs && a.sheathed == b.sheathed &&
           a.first == b.first && a.firstSet == b.firstSet && a.front == b.front &&
           a.sure == b.sure && a.horn == b.horn && a.hornM == b.hornM &&
           a.hornEveryMs == b.hornEveryMs && a.oni == b.oni && a.oniPerLevel == b.oniPerLevel &&
           a.leader == b.leader && a.terror == b.terror && a.terrorCm == b.terrorCm &&
           a.terrorMs == b.terrorMs && a.call == b.call;
}

// Words on any line: "off", "radius 15" (m), "window 1.2" (s: the chain-slash's window),
// "chain on|off" (the chain-slash), "max 5" (or "chain 5": the most cuts), "dash 8" (m: a link's
// reach), "slash 250" (cm/s: a slash), "slow 0.2" and "beat 1.5" (s: a slow beat after each cut),
// "time 30" (s), "reach 2.5" (m), "stick", "first 15" (m: the first flash's range), "front"
// (the start needs an enemy in front), "nokill" (Iai's damage, not a kill), "rest 0.4" (s: the
// thumb's rest that starts it), "grace 0.25" (s: a lift forgiven), "sheathed" (a drawn katana
// starts nothing). The overhaul's (ChallengeOverhaul.h): "horn off" or "horn 200" (m: who hears the
// war horn), "horn_every 30" (s), "oni off" (no Oni wave at a fortified place), "oni_per_level 1",
// "leader off", "terror off" or "terror 15" (m: who is terrified), "terror_time 20" (s). A number
// out of range leaves the default.
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    (void)exists;  // on with no file
    constexpr int kMostWords = 48;
    std::string words[kMostWords];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < kMostWords; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (!mushin::Spacing(ch)) {
            word += ch;
        } else if (!word.empty()) {
            words[count++] = word;
            word.clear();
        }
    }
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        double v = 0.0;
        const auto number = [&](double least, double most) {
            if (i + 1 >= count || !mushin::Number(words[i + 1], &v)) return false;
            ++i;
            return v >= least && v <= most;
        };
        const bool toggle = i + 1 < count && (words[i + 1] == "on" || words[i + 1] == "off");
        if (w == "mode" && i + 1 < count && (words[i + 1] == "call" || words[i + 1] == "classic")) {
            s.call = words[++i] == "call";
        } else if ((w == "horn" || w == "oni" || w == "leader" || w == "terror") && toggle) {
            const bool on = words[++i] == "on";
            (w == "horn" ? s.horn : w == "oni" ? s.oni : w == "leader" ? s.leader : s.terror) = on;
        } else if (w == "horn") {
            if (number(kHornLeast, kHornMost)) s.hornM = static_cast<float>(v);
        } else if (w == "horn_every") {
            if (number(kHornEveryLeastMs / 1000.0, kHornEveryMostMs / 1000.0)) {
                s.hornEveryMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
            }
        } else if (w == "oni_per_level") {
            if (number(1.0, kOniPerLevelMost)) s.oniPerLevel = static_cast<int>(v + 0.5);
        } else if (w == "terror") {
            if (number(kTerrorLeast / 100.0, kTerrorMost / 100.0)) s.terrorCm = static_cast<float>(v * 100.0);
        } else if (w == "terror_time") {
            if (number(kTerrorTimeLeastMs / 1000.0, kTerrorTimeMostMs / 1000.0)) {
                s.terrorMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
            }
        } else if (w == "off") {
            s.on = false;
        } else if (w == "on") {
            s.on = true;
        } else if (w == "stick") {
            s.stick = true;
        } else if (w == "sheathed") {
            s.sheathed = true;
        } else if (w == "rest") {
            if (number(kRestLeastMs / 1000.0, kRestMostMs / 1000.0)) {
                s.restMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
            }
        } else if (w == "grace") {
            if (number(0.0, kThumbGraceMostMs / 1000.0)) s.graceMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
        } else if (w == "front") {
            s.front = true;
        } else if (w == "nokill") {
            s.sure = false;
        } else if (w == "kill") {
            s.sure = true;
        } else if (w == "first") {
            if (number(kFirstLeast / 100.0, kRadiusMost / 100.0)) {
                s.first = static_cast<float>(v * 100.0);
                s.firstSet = true;
            }
        } else if (w == "radius") {
            if (number(kRadiusLeast / 100.0, kRadiusMost / 100.0)) s.radius = static_cast<float>(v * 100.0);
        } else if (w == "window") {
            if (number(kFollowLeastMs / 1000.0, kFollowMostMs / 1000.0)) {
                s.followMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
            }
        } else if (w == "beat") {
            if (number(kBeatLeastMs / 1000.0, kBeatMostMs / 1000.0)) {
                s.beatMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
            }
        } else if (w == "slow") {
            if (number(kSlowLeast, kSlowMost)) s.slow = static_cast<float>(v);
        } else if (w == "chain" && i + 1 < count && (words[i + 1] == "on" || words[i + 1] == "off")) {
            s.chainOn = words[++i] == "on";
        } else if (w == "chain" || w == "max") {
            if (number(1.0, kChainMost)) s.chain = static_cast<int>(v + 0.5);
        } else if (w == "dash") {
            if (number(kDashLeast / 100.0, kDashMost / 100.0)) s.dash = static_cast<float>(v * 100.0);
        } else if (w == "slash") {
            if (number(kSlashLeast, kSlashMost)) s.slash = static_cast<float>(v);
        } else if (w == "time") {
            if (number(kTimeLeastMs / 1000.0, kTimeMostMs / 1000.0)) {
                s.timeMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
            }
        } else if (w == "reach") {
            if (number(kReachLeast / 100.0, kReachMost / 100.0)) s.reach = static_cast<float>(v * 100.0);
        }
    }
    if (!s.firstSet) s.first = s.radius;
    return s;
}

// --- What came into the hand --------------------------------------------------------------

enum class Source : uint8_t { None, Katana, Tanto, Foreign, Pull };

inline const char* SourceName(Source s) {
    switch (s) {
        case Source::None: return "nothing";
        case Source::Katana: return "the katana drawn from its scabbard";
        case Source::Tanto: return "the tanto drawn from its sheath";
        case Source::Foreign: return "an enemy's weapon taken";
        case Source::Pull: return "a weapon pulled into the hand";
    }
    return "?";
}

// --- The target -----------------------------------------------------------------------------

struct Foe {
    uintptr_t who = 0;
    float dx = 0.0f, dy = 0.0f;  // from Jin, cm on the ground
};

inline bool StruckAlready(uintptr_t who, const uintptr_t* struck, int n) {
    for (int i = 0; i < n; ++i) {
        if (struck[i] == who) return true;
    }
    return false;
}

// The enemy for a flash: within `reach` cm and 45 degrees either side of `heading` (radians; any
// way with no heading); the nearest one not struck yet in this challenge, else the nearest. -1
// for none.
inline int PickTarget(const Foe* foes, int n, bool headingKnown, float heading, float reach,
                      const uintptr_t* struck, int nStruck, float* apart = nullptr,
                      float coneCos = kConeCos) {
    const float fx = std::cos(heading), fy = std::sin(heading);
    int best = -1;
    float bestCm = 0.0f;
    bool bestFresh = false;
    for (int i = 0; i < n; ++i) {
        if (!foes[i].who) continue;
        const float cm = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
        if (!std::isfinite(cm) || cm > reach) continue;
        if (headingKnown && cm > 1.0f && (foes[i].dx * fx + foes[i].dy * fy) / cm < coneCos) {
            continue;
        }
        const bool fresh = !StruckAlready(foes[i].who, struck, nStruck);
        if (best < 0 || (fresh && !bestFresh) || (fresh == bestFresh && cm < bestCm)) {
            best = i;
            bestCm = cm;
            bestFresh = fresh;
        }
    }
    if (apart && best >= 0) *apart = bestCm;
    return best;
}

// How a flash's enemy was found (the log's).
enum class Pick : uint8_t { None, Chain, FirstFront, FirstAnyWay };

inline const char* PickName(Pick p) {
    switch (p) {
        case Pick::None: return "nobody";
        case Pick::Chain: return "the chain's gates (in reach, 45 deg either side)";
        case Pick::FirstFront: return "the first flash: the one looked at within 90 deg either side";
        case Pick::FirstAnyWay: return "the first flash: none in front, the nearest any way";
    }
    return "?";
}

// The first flash's enemy in front (2026-12-15, fix/iai-flash): within `range` cm and 90 degrees
// either side of the gaze (any way with no gaze), the one LOOKED AT: the least share of the 90
// degrees off the gaze plus half the share of `range` away; one not cut yet first, and one within
// kFirstDashCm (the dash's most, so the first flash flies Jin in rather than cutting him from afar)
// before one beyond it. 12-15 08:58:16: the first flash cut an Oni 17.5 m away "by a ray from
// above him", with no dash (the dash went to 8 m only). -1 for none.
inline constexpr float kFirstDashCm = kDashMost;
inline int PickFirstLooked(const Foe* foes, int n, bool headingKnown, float heading, float range,
                           const uintptr_t* struck, int nStruck, float* apart = nullptr) {
    const float fx = std::cos(heading), fy = std::sin(heading);
    int best = -1;
    float bestScore = 0.0f, bestCm = 0.0f;
    bool bestFresh = false, bestNear = false;
    for (int i = 0; i < n; ++i) {
        if (!foes[i].who) continue;
        const float cm = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
        if (!std::isfinite(cm) || cm > range) continue;
        float off = 0.0f;  // the share of 90 degrees off the gaze
        if (headingKnown && cm > 1.0f) {
            float c = (foes[i].dx * fx + foes[i].dy * fy) / cm;
            if (c < kFirstConeCos) continue;
            c = c > 1.0f ? 1.0f : c;
            off = std::acos(c) / 1.57079633f;
        }
        const float score = off + 0.5f * cm / (range > 1.0f ? range : 1.0f);
        const bool fresh = !StruckAlready(foes[i].who, struck, nStruck);
        const bool nearby = cm <= kFirstDashCm;
        const bool better = best < 0 || (fresh && !bestFresh) ||
                            (fresh == bestFresh && nearby && !bestNear) ||
                            (fresh == bestFresh && nearby == bestNear && score < bestScore);
        if (better) {
            best = i;
            bestScore = score;
            bestCm = cm;
            bestFresh = fresh;
            bestNear = nearby;
        }
    }
    if (apart && best >= 0) *apart = bestCm;
    return best;
}

// The flash's enemy, by the challenge's gates: the FIRST flash (no cut landed yet: `first`) takes
// the nearest within `s.first` cm, 90 degrees either side of the gaze, else the nearest any way;
// later ones PickTarget's (`s.reach`, 45 degrees). -1 for none.
inline int PickFlashTarget(bool first, const Foe* foes, int n, bool headingKnown, float heading,
                           const Settings& s, const uintptr_t* struck, int nStruck, float* apart,
                           Pick* how) {
    *how = Pick::None;
    if (!first) {
        const int i = PickTarget(foes, n, headingKnown, heading, s.reach, struck, nStruck, apart);
        if (i >= 0) *how = Pick::Chain;
        return i;
    }
    const float range = s.first > s.reach ? s.first : s.reach;
    int i = PickFirstLooked(foes, n, headingKnown, heading, range, struck, nStruck, apart);
    if (i >= 0) {
        *how = Pick::FirstFront;
        return i;
    }
    i = PickTarget(foes, n, false, heading, range, struck, nStruck, apart);
    if (i >= 0) *how = Pick::FirstAnyWay;
    return i;
}

// A chain link's enemy (the chain-slash): the nearest within `range` cm and 90 degrees either side
// of `heading` (any way with no heading) that was not cut yet in this challenge. -1 for none.
inline int PickChainTarget(const Foe* foes, int n, bool headingKnown, float heading, float range,
                           const uintptr_t* struck, int nStruck, float* apart = nullptr) {
    const float fx = std::cos(heading), fy = std::sin(heading);
    int best = -1;
    float bestCm = 0.0f;
    for (int i = 0; i < n; ++i) {
        if (!foes[i].who || StruckAlready(foes[i].who, struck, nStruck)) continue;
        const float cm = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
        if (!std::isfinite(cm) || cm > range) continue;
        if (headingKnown && cm > 1.0f &&
            (foes[i].dx * fx + foes[i].dy * fy) / cm < kChainConeCos) {
            continue;
        }
        if (best < 0 || cm < bestCm) {
            best = i;
            bestCm = cm;
        }
    }
    if (apart && best >= 0) *apart = bestCm;
    return best;
}

// --- The slash (the chain-slash's) ------------------------------------------------------------
// The right wrist's speed against Jin's body (MushinHilt.h BodyHandSpeed: his run and the dash's
// pull are no slash), with a blade in the hand. Lenient, but never the last cut's follow-through:
// after a cut (Rearm) the hand must first slow (under kSlashRest, or to half its fastest since) for
// kSlashSettleMs at least, and then a slash is the wrist at `slash` cm/s and kSlashRise faster than
// its slowest since: a new swing, whichever way.
inline constexpr float kSlashRest = 150.0f;   // cm/s
inline constexpr float kSlashRise = 120.0f;   // cm/s over the slowest since it slowed
inline constexpr uint64_t kSlashSettleMs = 120;
inline constexpr float kSlashUnknown = 1.0e8f;  // a speed this big: the hand is not tracked

class SlashWatch {
public:
    // One image; true on the image a slash starts.
    bool Update(uint64_t now, float speed, bool blade, float slash) {
        if (!blade || !std::isfinite(speed) || speed >= kSlashUnknown) {
            armed_ = false;
            peak_ = 0.0f;
            return false;
        }
        if (!armed_) {
            if (speed > peak_) peak_ = speed;
            if (now - since_ >= kSlashSettleMs && (speed < kSlashRest || speed <= peak_ * 0.5f)) {
                armed_ = true;
                trough_ = speed;
            }
            return false;
        }
        if (speed < trough_) trough_ = speed;
        if (speed >= slash && speed >= trough_ + kSlashRise) {
            Rearm(now);
            peak_ = speed;
            return true;
        }
        return false;
    }
    // A cut was made: its swing is spent.
    void Rearm(uint64_t now) {
        armed_ = false;
        peak_ = 0.0f;
        since_ = now;
    }
    bool armed() const { return armed_; }

private:
    bool armed_ = false;
    float peak_ = 0.0f;
    float trough_ = 0.0f;
    uint64_t since_ = 0;
};

// The times the weapon's damage of a challenge's cut: `base` (Iai's `damage`), raised so that it
// kills him (his health and 1) with `sure`, up to kSureMost.
inline float CutTimes(bool sure, float plain, float health, float base) {
    if (!sure || !(plain > 0.0f) || !std::isfinite(plain) || !std::isfinite(health)) return base;
    float need = (health + 1.0f) / plain;
    if (need > kSureMost) need = kSureMost;
    return need > base ? need : base;
}

// --- The challenge's life -----------------------------------------------------------------
//   Off    until the thumb-rest gesture (`trigger`) with an enemy near: Started (alert them);
//   Live   a draw or pull with an enemy in reach is a Flash (the strike goes out: Cutting); with
//          none in reach, NoTarget;
//   Cut    the strike's answer: landed, the slow beat for `window` (Landed), the chain counts;
//          not landed, Missed; no answer in kCutWaitMs, Missed too. Back to Live (the beat runs
//          on in Live: a draw in it flashes the next enemy at once);
// It ends (Ended, back to Off) on `abort`, when no enemy is near for kQuietMs, after `time` with
// no flash, once `chain` cuts landed and their last beat is over, or at kCapMs.

enum class Step : uint8_t { Off, Live, Cut };

inline const char* StepName(Step s) {
    switch (s) {
        case Step::Off: return "off";
        case Step::Live: return "live";
        case Step::Cut: return "cutting";
    }
    return "?";
}

enum class Event : uint8_t {
    None,
    Started,   // the gesture: alert the enemies near
    NoFoes,    // the gesture, but no enemy near: nothing started
    Again,     // the gesture while one runs: nothing
    Flash,     // a draw or pull: the cut goes out on `target`
    NoTarget,  // a draw or pull, but no enemy in reach in front: a plain draw
    Busy,      // a draw or pull while the last flash's cut is still out: nothing
    Landed,    // the cut landed (the chain counts): the chain-slash's window opens
    Missed,    // the cut did not land (or no answer); a link's miss ends the chain-slash
    Link,      // a slash in the window: Mushin's dash and cut on `target` (the chain-slash)
    NoLink,    // a slash in the window, but nobody to go to: the chain-slash ends
    Lapsed,    // no slash in the window: the chain-slash ends, the fight goes on
    BeatOver,  // the slow beat is over: the time back to normal
    Ended,     // the challenge is over (End says why)
};

inline const char* EventName(Event e) {
    switch (e) {
        case Event::None: return "none";
        case Event::Started: return "started";
        case Event::NoFoes: return "no enemy near";
        case Event::Again: return "already running";
        case Event::Flash: return "flash";
        case Event::NoTarget: return "no target";
        case Event::Busy: return "busy";
        case Event::Landed: return "landed";
        case Event::Missed: return "missed";
        case Event::Link: return "chain link";
        case Event::NoLink: return "no one to chain to";
        case Event::Lapsed: return "the chain window lapsed";
        case Event::BeatOver: return "beat over";
        case Event::Ended: return "ended";
    }
    return "?";
}

enum class End : uint8_t { None, FightOver, Timeout, AllCut, Abort, Off, Cap };

inline const char* EndName(End e) {
    switch (e) {
        case End::None: return "none";
        case End::FightOver: return "no enemy near any more: the fight is over";
        case End::Timeout: return "no flash for `time` seconds";
        case End::AllCut: return "the chain's every cut landed";
        case End::Abort: return "Jin died, a cutscene or a menu";
        case End::Off: return "challenge.txt says off";
        case End::Cap: return "the longest a challenge may run";
    }
    return "?";
}

struct Input {
    uint64_t now = 0;           // real ms
    bool trigger = false;       // the thumb-rest gesture fired this image
    int foesNear = 0;           // living hostile people within `radius`
    bool abort = false;         // Jin dead or downed, a cutscene, a menu
    Source draw = Source::None; // something came into a hand this image
    bool target = false;        // with `draw`: an enemy in reach in front (PickTarget)
    uintptr_t targetWho = 0;
    bool answered = false;      // the cut's answer came (RealHit)
    bool landed = false;        // ... and it landed
    bool slash = false;         // a slash in the chain's window (Run::WatchSlash said so)
    uintptr_t linkWho = 0;      // with `slash`: the next enemy (PickChainTarget), 0 none
};

struct Output {
    Event event = Event::None;
    Event second = Event::None;  // a second event on the same image (BeatOver with a Flash)
    End end = End::None;
    float scale = 1.0f;          // the time scale the challenge wants now
    bool flash = false;          // send the cut on `target` now
    bool dash = false;           // send the chain link's dash and cut on `target` now
    uintptr_t target = 0;
    int chain = 0;               // cuts landed so far
    bool link = false;           // with Landed or Missed: the cut was a chain link's
    uint64_t sinceLand = 0;      // with Link: ms since the last cut landed
    uint64_t sinceSlash = 0;     // with Link: ms since the last link's slash (0: the first link)
    Win won = Win::None;         // the challenge was won on this image (the terror's), once
    uint64_t fightMs = 0;        // with `won`: ms from the start to the win
};

class Run {
public:
    // The pose job, each image before Update: the slash watch (SlashWatch); true when this image's
    // slash is a chain link to look for (a challenge runs, no cut is out, the window is open and
    // the chain is not full). `speed`: the right wrist against Jin's body, cm/s.
    bool WatchSlash(uint64_t now, float speed, bool blade, const Settings& s) {
        const bool slash = slash_.Update(now, speed, blade, s.slash);
        return slash && step_ == Step::Live && ChainOpen(now) && chain_ < s.chain && s.chainOn;
    }

    Output Update(const Input& in, const Settings& s) {
        Output out;
        if (step_ == Step::Off) {
            if (in.trigger && s.on) {
                if (in.foesNear <= 0) {
                    out.event = Event::NoFoes;
                } else {
                    step_ = Step::Live;
                    startAt_ = lastAt_ = nearAt_ = in.now;
                    chain_ = 0;
                    nStruck_ = 0;
                    won_ = false;
                    slowUntil_ = 0;
                    followUntil_ = 0;
                    slashAt_ = 0;
                    link_ = false;
                    out.event = Event::Started;
                }
            }
            out.chain = chain_;
            return out;
        }
        // Running.
        End end = End::None;
        if (!s.on) {
            end = End::Off;
        } else if (in.abort) {
            end = End::Abort;
        } else if (in.now - startAt_ >= kCapMs) {
            end = End::Cap;
        }
        if (in.foesNear > 0 || in.now - startAt_ < kGraceMs) {
            nearAt_ = in.now;
        }
        if (end == End::None && step_ == Step::Cut) {
            if (in.answered) {
                out.link = link_;
                if (in.landed) {
                    ++chain_;
                    slowUntil_ = s.slow < 1.0f ? in.now + s.beatMs : 0;
                    followUntil_ = s.chainOn && chain_ < s.chain ? in.now + s.followMs : 0;
                    landAt_ = in.now;
                    slash_.Rearm(in.now);
                    out.event = Event::Landed;
                    if (chain_ >= s.chain && !won_) {
                        won_ = true;
                        out.won = Win::ChainFull;
                        out.fightMs = in.now - startAt_;
                    }
                } else {
                    followUntil_ = 0;  // a link's miss ends the chain; a flash's had none open
                    out.event = Event::Missed;
                }
                step_ = Step::Live;
            } else if (in.now - cutAt_ >= CutWaitMs()) {
                out.link = link_;
                followUntil_ = 0;
                out.event = Event::Missed;
                step_ = Step::Live;
            } else if (in.draw != Source::None) {
                out.event = Event::Busy;
            }
        } else if (end == End::None) {
            if (in.trigger) {
                out.event = Event::Again;
            }
            if (in.draw != Source::None) {
                if (chain_ >= s.chain) {
                    out.event = Event::NoTarget;  // the chain is full: a plain draw
                } else if (in.target && in.targetWho) {
                    step_ = Step::Cut;
                    cutAt_ = lastAt_ = in.now;
                    link_ = false;
                    followUntil_ = 0;
                    out.event = Event::Flash;
                    out.flash = true;
                    out.target = in.targetWho;
                    if (nStruck_ < kMostStruck && !StruckAlready(in.targetWho, struck_, nStruck_)) {
                        struck_[nStruck_++] = in.targetWho;
                    }
                } else {
                    out.event = Event::NoTarget;
                }
            } else if (in.slash && ChainOpen(in.now) && chain_ < s.chain && s.chainOn) {
                followUntil_ = 0;
                if (in.linkWho) {
                    step_ = Step::Cut;
                    cutAt_ = lastAt_ = in.now;
                    link_ = true;
                    out.event = Event::Link;
                    out.dash = true;
                    out.target = in.linkWho;
                    out.sinceLand = in.now - landAt_;
                    out.sinceSlash = slashAt_ ? in.now - slashAt_ : 0;
                    slashAt_ = in.now;
                    if (nStruck_ < kMostStruck && !StruckAlready(in.linkWho, struck_, nStruck_)) {
                        struck_[nStruck_++] = in.linkWho;
                    }
                } else {
                    out.event = Event::NoLink;
                }
            } else if (followUntil_ && in.now >= followUntil_) {
                followUntil_ = 0;
                out.event = Event::Lapsed;
            }
        }
        // The beat's end, told once.
        if (beatWas_ && !Slowed(in.now) && out.event != Event::Landed) {
            (out.event == Event::None ? out.event : out.second) = Event::BeatOver;
        }
        beatWas_ = Slowed(in.now);
        if (end == End::None && step_ == Step::Live && !Slowed(in.now)) {
            if (in.now - nearAt_ >= kQuietMs) {
                end = End::FightOver;
            } else if (chain_ >= s.chain) {
                end = End::AllCut;
            } else if (in.now - lastAt_ >= s.timeMs) {
                end = End::Timeout;
            }
        }
        if (end != End::None) {
            if (!won_ && chain_ >= kWinCuts && end != End::Abort && end != End::Off &&
                end != End::Cap) {
                won_ = true;
                out.won = Win::EndedWithCuts;
                out.fightMs = in.now - startAt_;
            }
            (out.event == Event::None ? out.event : out.second) = Event::Ended;
            out.end = end;
            step_ = Step::Off;
            slowUntil_ = 0;
            followUntil_ = 0;
            beatWas_ = false;
            out.flash = false;
            out.dash = false;
        }
        out.scale = step_ != Step::Off && Slowed(in.now) ? s.slow : 1.0f;
        out.chain = chain_;
        return out;
    }

    Step step() const { return step_; }
    // No cut has landed yet in this challenge: a draw is the FIRST flash (PickFlashTarget).
    bool First() const { return step_ != Step::Off && chain_ == 0; }
    bool active() const { return step_ != Step::Off; }
    bool Slowed(uint64_t now) const { return step_ != Step::Off && slowUntil_ && now < slowUntil_; }
    int chain() const { return chain_; }
    // The chain-slash's window is open: a slash now chains to the next enemy.
    bool ChainOpen(uint64_t now) const {
        return step_ == Step::Live && followUntil_ && now < followUntil_;
    }
    // The cut out is a chain link's (Mushin's dash), not a flash's.
    bool Linking() const { return step_ == Step::Cut && link_; }
    uint64_t startAt() const { return startAt_; }
    const uintptr_t* struck() const { return struck_; }
    int struckCount() const { return nStruck_; }

private:
    Step step_ = Step::Off;
    uint64_t startAt_ = 0;
    uint64_t lastAt_ = 0;   // the start or the last flash: `time` counts from it
    uint64_t nearAt_ = 0;   // an enemy was last near
    uint64_t cutAt_ = 0;
    uint64_t slowUntil_ = 0;
    uint64_t followUntil_ = 0;  // the chain-slash's window, 0 shut
    uint64_t landAt_ = 0;       // the last cut landed
    uint64_t slashAt_ = 0;      // the last link's slash (0: none yet in this challenge)
    bool link_ = false;         // the cut out (or just answered) is a link's
    SlashWatch slash_;
    // A link's dash may take its pull's time (up to 20 m at 22 m/s) and owndash's miss time.
    uint64_t CutWaitMs() const { return link_ ? kLinkWaitMs : kCutWaitMs; }
    bool beatWas_ = false;
    bool won_ = false;  // the win was told in this challenge
    int chain_ = 0;
    uintptr_t struck_[kMostStruck] = {};
    int nStruck_ = 0;
};

}  // namespace tsv::challenge
