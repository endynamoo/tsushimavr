#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "game/Mushin.h"
#include "game/OwnDash.h"

// Iai Flash (居合, "being present": the sword art in which the draw IS the cut). Reworked
// 2026-12-07 (phase 1 of build/housekeeping/captures/IAI-REWORK-RESEARCH-2026-12-07.md). The
// owner: "What this should do instead is just replace or look for the address for the perfect
// parry slash and just do one of those, but in real-time speed instead of slow down." Pure logic,
// no game code, tested in tests/iai_selftest.cpp; IaiGame.cpp and RealHit.cpp (IaiStep) tie it to
// the game, docs/IAI-FLASH.md is the whole story.
//
// How it triggers (as before). The blade comes free of the scabbard (NativeDraw: Sliding -> Held)
// with the drawing hand FAST (`speed`, cm/s against Jin, the best image from kBeforeMs before the
// blade is free to kAfterMs after) and moving ACROSS the draw line (`across` degrees or more off
// the scabbard's axis). Either hand.
//
// What it does now. The nearest enemy in front (45 degrees either side of the gaze; one who is
// attacking first) within `reach` (2 m: the parry counter covers no distance) gets the game's own
// perfect-parry counter: the mod asks Jin's katana for its ability `key` (C35806AF769BB7FF) at him
// by key, reason 123 then 117 (RealHit.cpp AskDive, the call Mushin's dive uses), and the game
// plays it at the world's own speed. No dash, no pull, no hitch, no time slowed by the mod. If the
// game starts nothing, `fallback own`: the mod's own hit, only if he is within the blade's 1.6 m,
// `damage` times the weapon's. Then `cooldown` (default 0: none), given back when nothing at all happened.
//
// Rework 2 (2026-12-08, bout 230). The one flash of the session (12:06:36, exit 794 cm/s, an
// enemy 1.7 m away) was refused: the parry counter (reasons 123 and 117 both "no") exists only
// inside a perfect parry's window, and Iai fires outside one. Its fallback then FAILED, "no ray
// reached him", at 0.8 m: one ray from Jin's chest to his. And the owner's draws left the
// scabbard at 30 to 250 cm/s when casual, 411 to 794 when meant (bout 230: 30, 46, 70, 132, 218,
// 246, 252 against 411, 479, 794). So now:
//   - `strike own` (the default): no game move asked at all. The mod's own cut, at once, on him
//     (IaiCut in RealHit.cpp: a fan of rays from Jin's chest, hips and from behind him, and from
//     beyond the enemy back at him; if none reaches him, his own collision part with no ray),
//     `damage` times the weapon's, through his guard: the game's hit, and its hit reaction.
//   - `strike dive`: the perfect dodge's dash strike (C35806AF2D079700, as Mushin's dive, the
//     dodge counter and the tanto impale ask it) at him first; the own cut if it starts nothing.
//   - `strike counter`: the rework-1 way (the parry counter, then the own cut).
//   The speed is 300 by default (over every casual draw, under every meant one) and the reach
//   2.5 m; the cooldown stays.
//
// Reach and the dash (2026-12-10, fix/iai-reach-dash). The owner: "sometimes I do it and
// sometimes I don't ... see when I'm trying to do it and I can't, and just make it so I can do it
// at those times". The day's log (test/combined-2026-12-10b): 19 draws that were not flashes, 18 of
// them "no enemy within 2.5 m in front" (three with one or two enemies near: 13:36:37, 13:48:14,
// 13:48:29), one "pulled straight along the scabbard ... 16 deg; needs 30" (14:13:58), one inside
// Mushin (kept: Mushin takes the draw). The challenge's first flash, which DASHES in, always
// worked. So now:
//   - `dash` (on by default): with no enemy in the near cut's reach, the nearest living enemy
//     within `dash_reach` (8 m) and `dash_cone` (60 degrees either side of the gaze) gets the
//     dash and cut (Mushin's own dash, as the challenge's first flash: Jin pulled to him in real
//     time, the own hit as he arrives, `damage` times the weapon's, through his guard). Within
//     `reach` (now 3 m by default) it is today's own cut with no dash.
//   - `across` is 10 degrees by default (was 30: the 16-degree draw of 14:13:58 counts).
//   - `reach` may go to 10 m; `#` starts a comment to the end of its line (iai.txt's comment
//     "needs the dash (queued)" was read as the old word `dash`).
//   - every draw that is not a flash logs the nearest living enemy's distance and angle.
//
// Detection and usability (2026-12-15, fix/iai-flash; docs/IAI-FLASH.md has the log's table). At
// `speed 35` all 17 draws of 12-14 and 12-15 flashed, 11 of them empty (nobody near), and the far
// ones needed only a 60-degree cone (19.5 m). Now: the blade out within `draw_time` (0.8 s) and
// the hand at `speed` 35 (every logged draw passes; a slow one over 0.8 s is a plain draw); the enemy LOOKED AT (Choose: `cone` near,
// narrowing to `far_cone` at `dash_reach`); a soft tick on the hilt when a draw would strike
// (ReadyCue, `ready_tick`); one numbered log line per draw.
//
// Inside Mushin it is nothing of its own: the draw is its draw-cut, and the log says so. In a
// challenge (Challenge.h, which replaced the scripted standoff on 2026-12-08) every draw or pull
// is the challenge's flash, whatever its speed: the challenge sends this same own cut itself.
namespace tsv::iai {

inline constexpr const char* kName = "Iai";

// --- The game's keys (static and logged, build v1053.9.1110.1020; Mushin.h, docs/MUSHIN.md) ----

// The perfect parry's counter: the ability the game asks after a perfect parry and X, and the
// moves it starts (the second maybe a variant), from the `ability:` and `move:` lines of bouts 59
// to 212. It covers no distance.
inline constexpr uint64_t kCounterAsk = 0xC35806AF769BB7FFull;
inline constexpr uint64_t kCounterMove = 0x598BA50B2450B1ACull;
inline constexpr uint64_t kCounterMoveB = 0xB9EA921BFD74396Dull;

inline bool CounterMove(uint64_t key) { return key == kCounterMove || key == kCounterMoveB; }

// --- Settings (iai.txt: on with no file, "off" in it turns it off) ----------------------------

// The draw's exit speed, the drawing wrist against Jin (cm/s). The standoff's draw-cut counts
// from 300 (StandoffInput.h kDrawRate, "a fast draw at 900 cm/s"), Mushin's from 300 (Mushin.h
// kStrikeHand); 51 logged Mushin draw-cuts were 302 to 1221 at their first image over 300 (median
// 329, 90th percentile 597, bouts 105 to 225). 800 is a deliberate, snapping draw, not a casual one.
// Bout 230 (rework 2): casual draws 30 to 252 cm/s, meant ones 411 to 794: 300 between them.
// Owner 2026-12-08: "bring that all the way down" (was 300); bout 230's draws the owner wanted to
// count left at 46 and 70. Kept on 2026-12-15 (fix/iai-flash): the logs of 12-14 and 12-15 had 17
// draws, the six meant ones at 138 to 447 cm/s, the rest at 88 to 273; a slow draw is told apart by
// its time instead (`draw_time`).
// 2026-12-17 (the owner: "Iai Flash triggers too easily and ends up feeling like an accident"): back
// up. Bout 230: casual draws 30 to 252 cm/s, meant ones 411 to 794; bouts 357 to 369: 18 draws
// counted at 137 to 357. The owner, later that day: "Iai flash should be 260 then no? So it's seen when
// you draw fast but not slow?": just over the fastest casual draw.
inline constexpr float kSpeedDefault = 260.0f;
inline constexpr float kSpeedLeast = 10.0f;
inline constexpr float kSpeedMost = 4000.0f;
// Degrees off the draw line (the scabbard's axis) the hand must move: a pull straight along it
// is about 0, a sweeping cut 40 to 90.
// 2026-12-11 (was 10): the owner, "Iai Flash should always trigger when you draw fast no matter
// what": by default the speed alone decides (`across` may still ask for a cut across the line).
inline constexpr float kAcrossDefault = 0.0f;
// cm on the ground: how far the enemy may be. The counter covers no distance, and real parries
// were 0.8 to 1.3 m apart; 1 to 3 m.
inline constexpr float kReachDefault = 300.0f;  // 2026-12-10 (was 2.5 m): the owner's live tune
// The own cut after an ask that started nothing: up to this much past `reach` (he moved).
inline constexpr float kReachSlack = 50.0f;
inline constexpr float kReachLeast = 100.0f;
inline constexpr float kReachMost = 1000.0f;  // 2026-12-10: up to 10 m (was 3)
// The dash (2026-12-10): beyond `reach`, the nearest enemy within `dash_reach` cm and `dash_cone`
// degrees either side of the gaze gets Mushin's own dash and cut.
inline constexpr float kDashReachDefault = 800.0f;
inline constexpr float kDashReachLeast = 200.0f;
inline constexpr float kDashReachMost = 2000.0f;  // the census lists 20 m (AllFoes.h)
inline constexpr float kDashConeDefault = 60.0f;
inline constexpr float kDashConeLeast = 10.0f;
inline constexpr float kDashConeMost = 90.0f;
// In the air (2026-12-11, the owner: "even in the air"): a dash may go to an enemy this far below
// Jin's feet (a jump, a fall, a leap off a roof), as well as AllFoes.h kDashHeight above or below.
inline constexpr float kDashBelow = 1500.0f;
inline bool DashableFromJin(float dz, float level) {
    return std::isfinite(dz) && dz <= level && dz >= -(level > kDashBelow ? level : kDashBelow);
}
// The fallback hit: only this near (the blade's reach, OwnDash.h kArrive), never a pull.
inline constexpr float kBladeReach = owndash::kArrive;
// The fallback hit: times the weapon's damage.
inline constexpr float kDamageDefault = 4.0f;
inline constexpr float kDamageLeast = 1.0f;
inline constexpr float kDamageMost = 100.0f;
inline constexpr uint64_t kCooldownDefaultMs = 0;  // none (2026-12-11: Ki is the only limiter)
inline constexpr uint64_t kCooldownMostMs = 120000;
inline constexpr float kCostDefault = 0.0f;  // the game's Resolve unit; 0: free
inline constexpr float kCostMost = 10.0f;
// The draw's time (2026-12-15, `draw_time`): from the blade starting to slide out to it coming free,
// real ms. Every draw of 12-14 and 12-15 took 93 to 536 ms (Sliding -> Held in the log; the meant
// ones 93 to 321): a slow, deliberate draw over this long is a plain draw, the one way to draw the
// katana with no flash (at `speed 35` every draw flashed). 0: any time.
inline constexpr uint64_t kDrawMsDefault = 800;
inline constexpr uint64_t kDrawMsLeast = 100;
inline constexpr uint64_t kDrawMsMost = 3000;
// The target's cone (2026-12-15): `cone` degrees either side of the gaze within `reach` (generous:
// the 16:26:17 cut was on an enemy 0.9 m away 59 deg off it), then narrowing from `dash_cone` at
// `reach` to `far_cone` at `dash_reach`, so a far enemy is one you look at (12-14 16:36:16: 19.5 m
// at 15 deg; 12-15 09:06:18: 11.8 m at 29 deg).
inline constexpr float kConeDefault = 60.0f;
inline constexpr float kConeLeast = 20.0f;
inline constexpr float kConeMost = 90.0f;
inline constexpr float kFarConeDefault = 15.0f;
inline constexpr float kFarConeLeast = 5.0f;
inline constexpr float kFarConeMost = 90.0f;
// The ready tick (2026-12-15, `ready_tick`): with the hand on the hilt of the sheathed katana, the
// state is looked at this often, and a tick is felt as it becomes ready (a flash would strike
// someone), no sooner than kReadyGapMs after the last one.
inline constexpr uint64_t kReadyEveryMs = 200;
inline constexpr uint64_t kReadyGapMs = 600;
inline constexpr float kReadyTick = 0.2f;   // subtle (the flash's own pulse is 1.0)
inline constexpr float kMissTick = 0.12f;   // `miss_pulse`: a draw that was not a flash
// The window round the blade coming free (real ms).
inline constexpr uint64_t kBeforeMs = 60;
inline constexpr uint64_t kAfterMs = 150;
// `probe`: the time scale and the rest every kProbeEveryMs for kProbeMs after the ask.
inline constexpr uint64_t kProbeEveryMs = 100;
inline constexpr uint64_t kProbeMs = 1500;
// The run gives up after this long, whatever the game's move says (a safety net).
inline constexpr uint64_t kRunMostMs = 4000;
// The game's time scale under this during the counter is the game slowing time (phase 2).
inline constexpr float kRealTime = 0.95f;

enum class Fallback : uint8_t { Own, None };

// What a flash does first (rework 2): the mod's own cut at once, or a game move asked at him
// (the dive, or the parry counter) with the own cut if the game starts nothing.
enum class StrikeKind : uint8_t { Own, Dive, Counter };

inline const char* StrikeKindName(StrikeKind k) {
    switch (k) {
        case StrikeKind::Own: return "the mod's own cut at once (no game move)";
        case StrikeKind::Dive: return "the perfect dodge's dash strike (the dive)";
        case StrikeKind::Counter: return "the game's perfect-parry counter";
    }
    return "?";
}

// The words of the first Iai Flash (12-06), now ignored with one log line.
enum Removed : uint32_t {
    kRemovedDash = 1u << 0,
    kRemovedHitch = 1u << 1,
    kRemovedSlow = 1u << 2,
    kRemovedPerfect = 1u << 3,
    kRemovedAim = 1u << 4,
    kRemovedStrong = 1u << 5,
    kRemovedNoDash = 1u << 6,
};
inline constexpr const char* kRemovedWords[] = {"dash", "hitch", "slow", "perfect",
                                                "aim",  "strong", "nodash"};
inline constexpr int kRemovedCount = 7;

inline constexpr float kFxStrengthDefault = 1.0f;
inline constexpr float kFxStrengthMost = 2.0f;
inline constexpr float kSoundVolumeDefault = 0.8f;
// 2026-12-18 second round (the owner: "Any fast pull should trigger it so it's more of a sword
// style"; "an impact frame and a bit of slowmo"; "the slomo and iai flash chain cost 1 ki per
// kill"): the pull in hand (PullWatch), the slow motion after a paid kill and its chain.
inline constexpr float kPullZoneDefault = 35.0f;       // cm round the hilt's place at the hip
inline constexpr float kPullZoneMost = 100.0f;
inline constexpr uint64_t kPullTimeMsDefault = 300;    // from leaving the hip to fast
inline constexpr uint64_t kPullCooldownMsDefault = 1000;
inline constexpr uint64_t kChainGapMsDefault = 300;    // between two flashes of the chain
inline constexpr float kSlowSDefault = 2.0f;           // 0: none, else 1 to 3
inline constexpr float kSlowDepthDefault = 0.3f;       // the world's time scale in it
inline constexpr uint32_t kSlowReturnMs = 500;         // the last of it, back to 1
inline constexpr float kChainCostDefault = 1.0f;       // Ki per kill (ki.txt `cost iai`)

struct Settings {
    bool on = true;
    float speed = kSpeedDefault;
    float across = kAcrossDefault;
    float reach = kReachDefault;
    uint64_t cooldownMs = kCooldownDefaultMs;
    float cost = kCostDefault;
    StrikeKind strike = StrikeKind::Own;  // "strike own|dive|counter"
    uint64_t key = kCounterAsk;     // "key <hex>": the ability asked (with `strike counter`)
    bool keySet = false;            // "key" given: asked whatever `strike` names
    bool kill = false;              // "kill": his health lowered so that the counter kills
    Fallback fallback = Fallback::Own;
    float damage = kDamageDefault;  // the fallback hit's, times the weapon's
    bool probe = false;             // "probe": the time scale and the rest every 100 ms
    uint32_t removed = 0;           // Removed bits: old words seen (ignored)
    bool badKey = false;            // "key" with a bad or 0 number (the default kept)
    bool dash = true;               // "dash on|off": beyond `reach`, the dash and cut
    float dashReach = kDashReachDefault;  // "dash_reach <m>" (or "dash <m>")
    float dashCone = kDashConeDefault;    // "dash_cone <deg>": either side of the gaze
    uint64_t drawMs = kDrawMsDefault;     // "draw_time <s>": the blade free this soon (0: any)
    float cone = kConeDefault;            // "cone <deg>": within `reach`, either side of the gaze
    float farCone = kFarConeDefault;      // "far_cone <deg>": at `dash_reach`
    bool readyTick = true;                // "ready_tick on|off": the tick on the hilt when ready
    bool missPulse = false;               // "miss_pulse on|off": a weak tick when not a flash
    // 2026-12-18 (feat/iai-feedback, IaiFx.h): the flash's own look and sound.
    bool fx = true;                       // "fx on|off": the arc, the dash line, the cut, the edge pulse
    bool sound = true;                    // "sound on|off": the draw's ring and the cut's shing
    float fxStrength = kFxStrengthDefault;    // "fx_strength <0..2>": the look's brightness
    float soundVolume = kSoundVolumeDefault;  // "sound_volume <0..1>"
    bool impact = true;                   // "impact on|off": the impact frame at the cut
    // The pull in hand (PullWatch): the katana already out, a fast stroke out from the hip.
    // The owner, 2026-12-18 (bout 388, regular slashes flashed and one dash went through a house):
    // "Make it so the Iai flash only works when you pull the sword out." and "After that first hit you
    // can get more if you have ki": the pull in hand is off (the first flash is a draw from the
    // scabbard); the chain stroke stays on (in the slow motion a paid kill starts).
    bool pull = false;                            // "pull on|off"
    float pullZone = kPullZoneDefault;            // "pull_zone <cm>" (0: any fast stroke)
    uint64_t pullTimeMs = kPullTimeMsDefault;     // "pull_time <s>"
    uint64_t pullCooldownMs = kPullCooldownMsDefault;  // "pull_cooldown <s>"
    // The slow motion after a kill that paid its Ki, and the chain inside it.
    float slowS = kSlowSDefault;                  // "slow_time <s>" (0: none, 1 to 3)
    float slowDepth = kSlowDepthDefault;          // "slow_depth <scale>" (0.05 to 0.9)
    bool chain = true;                            // "chain on|off": any fast stroke in it flashes
    uint64_t chainGapMs = kChainGapMsDefault;     // "chain_gap <s>"
};

inline bool operator==(const Settings& a, const Settings& b) {
    return a.on == b.on && a.speed == b.speed && a.across == b.across && a.reach == b.reach &&
           a.cooldownMs == b.cooldownMs && a.cost == b.cost && a.key == b.key &&
           a.strike == b.strike && a.keySet == b.keySet &&
           a.kill == b.kill && a.fallback == b.fallback && a.damage == b.damage &&
           a.probe == b.probe && a.removed == b.removed && a.badKey == b.badKey &&
           a.dash == b.dash && a.dashReach == b.dashReach && a.dashCone == b.dashCone &&
           a.drawMs == b.drawMs && a.cone == b.cone && a.farCone == b.farCone &&
           a.readyTick == b.readyTick && a.missPulse == b.missPulse && a.fx == b.fx &&
           a.sound == b.sound && a.fxStrength == b.fxStrength && a.soundVolume == b.soundVolume &&
           a.impact == b.impact && a.pull == b.pull && a.pullZone == b.pullZone &&
           a.pullTimeMs == b.pullTimeMs && a.pullCooldownMs == b.pullCooldownMs && a.slowS == b.slowS &&
           a.slowDepth == b.slowDepth && a.chain == b.chain && a.chainGapMs == b.chainGapMs;
}

// Words on any line: "off", "speed 300" (cm/s), "across 10" (deg), "reach 3" (m, 1 to 10),
// "dash on|off", "dash_reach 8" (m, 2 to 20; "dash 8" too), "dash_cone 60" (deg, 10 to 90),
// "strike own|dive|counter", "draw_time 0.45" (s, 0 any), "cone 60" (deg), "far_cone 15" (deg),
// "ready_tick on|off", "miss_pulse on|off", "fx on|off", "sound on|off", "fx_strength 1" (0 to 2),
// "sound_volume 0.8" (0 to 1), "impact on|off", "pull on|off", "pull_zone 35" (cm, 0 any),
// "pull_time 0.3" (s), "pull_cooldown 1" (s), "slow_time 2" (s, 0 none, 1 to 3), "slow_depth 0.3",
// "chain on|off", "chain_gap 0.3" (s),
// "cooldown 6" (s), "cost 1" (Resolve), "key C35806AF769BB7FF" (hex, not 0), "kill",
// "fallback own|none", "damage 4" (the fallback hit, times the weapon's), "probe". A number out of
// range leaves the default. The old words (hitch, slow, perfect, aim, strong, nodash) are
// ignored, and their numbers with them. `#` starts a comment to the end of the line.
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    (void)exists;  // on with no file
    constexpr int kMostWords = 48;
    std::string words[kMostWords];
    int count = 0;
    std::string word;
    bool comment = false;
    for (size_t i = 0; i <= text.size() && count < kMostWords; ++i) {
        char ch = i < text.size() ? text[i] : ' ';
        if (ch == '#') comment = true;
        if (ch == '\n' || ch == '\r') comment = false;
        if (comment) ch = ' ';
        if (!mushin::Spacing(ch)) {
            word += ch;
        } else if (!word.empty()) {
            words[count++] = word;
            word.clear();
        }
    }
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        const bool next = i + 1 < count;
        double v = 0.0;
        const auto number = [&](double least, double most) {
            if (!next || !mushin::Number(words[i + 1], &v)) return false;
            ++i;
            return v >= least && v <= most;
        };
        // "dash" is a word again (2026-12-10): before the old words' list.
        if (w == "dash") {
            if (next && (words[i + 1] == "on" || words[i + 1] == "off")) {
                s.dash = words[i + 1] == "on";
                ++i;
            } else if (next && mushin::Number(words[i + 1], &v)) {
                ++i;
                if (v >= kDashReachLeast / 100.0 && v <= kDashReachMost / 100.0) {
                    s.dash = true;
                    s.dashReach = static_cast<float>(v * 100.0);
                }
            } else {
                s.dash = true;
            }
            continue;
        }
        if (w == "dash_reach") {
            if (number(kDashReachLeast / 100.0, kDashReachMost / 100.0)) {
                s.dashReach = static_cast<float>(v * 100.0);
            }
            continue;
        }
        if (w == "dash_cone") {
            if (number(kDashConeLeast, kDashConeMost)) s.dashCone = static_cast<float>(v);
            continue;
        }
        if (w == "draw_time") {
            if (next && mushin::Number(words[i + 1], &v)) {
                ++i;
                if (v == 0.0) {
                    s.drawMs = 0;
                } else if (v >= kDrawMsLeast / 1000.0 && v <= kDrawMsMost / 1000.0) {
                    s.drawMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
                }
            }
            continue;
        }
        if (w == "cone") {
            if (number(kConeLeast, kConeMost)) s.cone = static_cast<float>(v);
            continue;
        }
        if (w == "far_cone") {
            if (number(kFarConeLeast, kFarConeMost)) s.farCone = static_cast<float>(v);
            continue;
        }
        if ((w == "ready_tick" || w == "miss_pulse") && next &&
            (words[i + 1] == "on" || words[i + 1] == "off")) {
            (w == "ready_tick" ? s.readyTick : s.missPulse) = words[i + 1] == "on";
            ++i;
            continue;
        }
        // 2026-12-18: the flash's look and sound (IaiFx.h, IaiSynth.h). Before `off`: "fx off" is
        // the look's, not the whole flash's.
        if ((w == "fx" || w == "sound" || w == "impact" || w == "pull" || w == "chain") && next &&
            (words[i + 1] == "on" || words[i + 1] == "off")) {
            (w == "fx" ? s.fx : w == "sound" ? s.sound : w == "impact" ? s.impact : w == "pull" ? s.pull : s.chain) =
                words[i + 1] == "on";
            ++i;
            continue;
        }
        if (w == "pull_zone") {
            if (number(0.0, kPullZoneMost)) s.pullZone = static_cast<float>(v);
            continue;
        }
        if (w == "pull_time" || w == "pull_cooldown" || w == "chain_gap") {
            const double most = w == "pull_cooldown" ? 10.0 : 1.0;
            if (number(w == "pull_time" ? 0.1 : 0.0, most)) {
                const uint64_t ms = static_cast<uint64_t>(v * 1000.0 + 0.5);
                (w == "pull_time" ? s.pullTimeMs : w == "pull_cooldown" ? s.pullCooldownMs : s.chainGapMs) = ms;
            }
            continue;
        }
        if (w == "slow_time") {  // not "slow": an old word of the first Iai Flash, ignored
            if (next && mushin::Number(words[i + 1], &v)) {
                ++i;
                if (v == 0.0 || (v >= 1.0 && v <= 3.0)) s.slowS = static_cast<float>(v);
            }
            continue;
        }
        if (w == "slow_depth") {
            if (number(0.05, 0.9)) s.slowDepth = static_cast<float>(v);
            continue;
        }
        if (w == "fx_strength") {
            if (number(0.0, kFxStrengthMost)) s.fxStrength = static_cast<float>(v);
            continue;
        }
        if (w == "sound_volume") {
            if (number(0.0, 1.0)) s.soundVolume = static_cast<float>(v);
            continue;
        }
        bool old = false;
        for (int k = 0; k < kRemovedCount; ++k) {
            if (k == 0) continue;  // "dash": a word again (above)
            if (w == kRemovedWords[k]) {
                s.removed |= 1u << k;
                old = true;
                if (next && mushin::Number(words[i + 1], &v)) ++i;  // its number too
                break;
            }
        }
        if (old) {
            continue;
        }
        if (w == "off") {
            s.on = false;
        } else if (w == "on") {
            s.on = true;
        } else if (w == "speed") {
            if (number(kSpeedLeast, kSpeedMost)) s.speed = static_cast<float>(v);
        } else if (w == "across") {
            if (number(0.0, 90.0)) s.across = static_cast<float>(v);
        } else if (w == "reach") {
            if (number(kReachLeast / 100.0, kReachMost / 100.0)) s.reach = static_cast<float>(v * 100.0);
        } else if (w == "cooldown") {
            if (number(0.0, kCooldownMostMs / 1000.0)) s.cooldownMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
        } else if (w == "cost") {
            if (number(0.0, kCostMost)) s.cost = static_cast<float>(v);
        } else if (w == "damage") {
            if (number(kDamageLeast, kDamageMost)) s.damage = static_cast<float>(v);
        } else if (w == "kill") {
            s.kill = true;
        } else if (w == "probe") {
            s.probe = true;
        } else if (w == "strike" && next &&
                   (words[i + 1] == "own" || words[i + 1] == "dive" || words[i + 1] == "counter")) {
            s.strike = words[i + 1] == "own"    ? StrikeKind::Own
                       : words[i + 1] == "dive" ? StrikeKind::Dive
                                                : StrikeKind::Counter;
            ++i;
        } else if (w == "fallback" && next && (words[i + 1] == "own" || words[i + 1] == "none")) {
            s.fallback = words[i + 1] == "own" ? Fallback::Own : Fallback::None;
            ++i;
        } else if (w == "key") {
            uint64_t key = 0;
            if (next && mushin::Hex(words[i + 1], &key) && key != 0) {
                s.key = key;
                s.keySet = true;
            } else {
                s.badKey = true;
            }
            if (next) ++i;
        }
    }
    return s;
}

// --- The pull in hand (2026-12-18 second round) ---------------------------------------------------
// The owner: "has some weird threshold that doesn't let you re do until you resheathe the weapon.
// Any fast pull should trigger it so it's more of a sword style." A flash came only as the blade
// left the scabbard (ExitWatch: Sliding -> Held). Now, with the katana already in the hand:
//
//   a PULL   the drawing wrist (against the samurai's body) was within `pull_zone` (35 cm) of the
//            hilt's place at the hip (where the hand holds the sheathed hilt), and within
//            `pull_time` (0.3 s) of last being there it moves at `speed` or more, at least half of
//            that speed AWAY from the hip: a fast stroke out from the hip, as a draw is. Once a
//            pull fired (or was refused), the wrist must come back into the zone to pull again.
//   a CHAIN stroke  inside the slow motion after a paid kill (`chain on`): any fast stroke (a
//            new one: the wrist under half of `speed` since the last flash), from anywhere.
//   a SWING  anything else at `speed` or more (a cut from the guard, a swing that does not start
//            at the hip): never a flash. Counted for the 10 s line.
// `pull_cooldown` (1 s) from the last flash between pulls; `chain_gap` (0.3 s) in the chain.

enum class PullWhy : uint8_t { None, Cooldown, ChainGap };
inline const char* PullWhyName(PullWhy w) {
    switch (w) {
        case PullWhy::Cooldown: return "the pull's cooldown (pull_cooldown)";
        case PullWhy::ChainGap: return "too soon after the chain's last flash (chain_gap)";
        default: return "";
    }
}

struct PullInput {
    uint64_t now = 0;
    bool held = false;       // the katana in the drawing hand (not this image's draw)
    bool drawOpen = false;   // a draw from the scabbard is being decided (ExitWatch open)
    bool known = false;      // the wrist and its speed are known
    bool hipKnown = false;   // the hilt's place at the hip is known
    float wrist[3] = {};     // the drawing wrist against the body (cm)
    float hip[3] = {};       // the hilt's place at the hip, the same way
    float v[3] = {};         // the wrist's velocity (cm/s)
    uint64_t lastFlashAt = 0;  // the last flash (any trigger), 0 none
    bool chain = false;      // the chain's slow motion is on
};

struct Pull {
    bool fired = false;     // a flash
    bool refused = false;   // a pull or chain stroke, too soon (why)
    bool chain = false;     // a chain stroke (else from the hip)
    bool swing = false;     // a fast stroke that is neither (once a stroke)
    PullWhy why = PullWhy::None;
    float speed = 0.0f;
    float away = 0.0f;      // cm/s away from the hip
    float fromHip = 0.0f;   // cm from the hip when it was last in the zone
    uint64_t outMs = 0;     // ms from leaving the zone to fast
};

class PullWatch {
public:
    Pull Update(const PullInput& in, const Settings& s) {
        Pull out;
        if (!s.on || !in.held || !in.known || in.drawOpen) {
            armedAt_ = 0;
            fast_ = false;
            return out;
        }
        const float speed = std::sqrt(in.v[0] * in.v[0] + in.v[1] * in.v[1] + in.v[2] * in.v[2]);
        if (!std::isfinite(speed)) return out;
        float away = speed;
        float apart = 0.0f;
        if (in.hipKnown) {
            const float d[3] = {in.wrist[0] - in.hip[0], in.wrist[1] - in.hip[1], in.wrist[2] - in.hip[2]};
            apart = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            away = apart > 1.0f ? (in.v[0] * d[0] + in.v[1] * d[1] + in.v[2] * d[2]) / apart : 0.0f;
            if (s.pull && s.pullZone > 0.0f && apart <= s.pullZone) {
                armedAt_ = in.now;
                armedApart_ = apart;
            }
        }
        // A new stroke: the wrist slowed to under half the speed since the last one.
        if (speed < 0.5f * s.speed) {
            fast_ = false;
            calm_ = true;
            return out;
        }
        if (speed < s.speed || fast_) return out;
        fast_ = true;  // this stroke is decided now, once
        out.speed = speed;
        out.away = away;
        const bool anyStroke = s.pull && s.pullZone <= 0.0f;
        const bool fromHip = s.pull && (anyStroke || (armedAt_ && in.now - armedAt_ <= s.pullTimeMs &&
                                                      away >= 0.5f * speed));
        const bool chainStroke = in.chain && s.chain && calm_;
        if (!fromHip && !chainStroke) {
            out.swing = true;
            return out;
        }
        out.chain = !fromHip;
        out.fromHip = armedApart_;
        out.outMs = armedAt_ && in.now >= armedAt_ ? in.now - armedAt_ : 0;
        armedAt_ = 0;  // back into the zone for the next pull
        calm_ = false;
        const uint64_t gap = in.chain && s.chain ? s.chainGapMs : s.pullCooldownMs;
        if (in.lastFlashAt && in.now < in.lastFlashAt + gap) {
            out.refused = true;
            out.why = in.chain && s.chain ? PullWhy::ChainGap : PullWhy::Cooldown;
            return out;
        }
        out.fired = true;
        return out;
    }

private:
    uint64_t armedAt_ = 0;    // the wrist last within the zone (0: not since the last pull)
    float armedApart_ = 0.0f;
    bool fast_ = false;       // in a stroke already decided
    bool calm_ = true;        // the wrist slowed since the last flash (the chain's new stroke)
};

// The slow motion's scale `ms` after the last paid kill: `depth` at once, held to kSlowReturnMs
// before its end, then evenly back to 1 at `slowS`. 1 with slow 0.
inline float SlowScale(uint64_t ms, float slowS, float depth) {
    if (!(slowS > 0.0f) || !(depth < 1.0f)) return 1.0f;
    const uint64_t total = static_cast<uint64_t>(slowS * 1000.0f + 0.5f);
    const uint64_t back = total > kSlowReturnMs ? kSlowReturnMs : total;
    const uint64_t hold = total - back;
    if (ms < hold) return depth;
    if (ms >= total) return 1.0f;
    return depth + (1.0f - depth) * static_cast<float>(ms - hold) / static_cast<float>(back);
}

// The flash's cut, for the wound, the dismemberment and the way he falls: the fastest image of the blade from
// the flash until the strike, once it moves like a cut. `known`, `speed`: the cut held so far (cm/s, the hand's
// own motion, the dash taken out).
inline constexpr float kCutLeast = 300.0f;    // cm/s
inline constexpr float kCutMost = 6000.0f;    // faster is a jump of the pose, not a hand
inline bool BetterCut(bool known, float speed, bool nowKnown, float nowSpeed) {
    if (!nowKnown || !(nowSpeed >= kCutLeast) || !(nowSpeed <= kCutMost)) return false;
    return !known || !(speed >= nowSpeed);
}

// A kill by the flash: does it pay its Ki and slow the world (the chain's link)? `free`: Ki costs
// nothing now (ki.txt free, or `cost iai 0`). With less than the cost: no charge and no slow motion
// (the cut killed all the same).
enum class Link : uint8_t { Paid, Free, NotEnough, NoSlow };
inline Link LinkFor(bool killed, bool free, float have, float cost, float slowS) {
    (void)killed;
    if (!(slowS > 0.0f)) return Link::NoSlow;
    if (free || !(cost > 0.0f)) return Link::Free;
    return have + 1e-3f >= cost ? Link::Paid : Link::NotEnough;
}

// The ability a flash asks (none with `strike own`): `key` if given, else the dive's or the
// counter's own.
inline uint64_t AskKey(const Settings& s) {
    if (s.strike == StrikeKind::Own) return 0;
    if (s.keySet) return s.key;
    return s.strike == StrikeKind::Dive ? mushin::kDiveAsk : kCounterAsk;
}

// "dash, hitch" for the log: the old words seen.
inline int DescribeRemoved(uint32_t removed, char* out, size_t size) {
    int n = 0;
    if (size) out[0] = 0;
    for (int k = 0; k < kRemovedCount; ++k) {
        if (!(removed & (1u << k))) continue;
        const int w = std::snprintf(out + n, size > static_cast<size_t>(n) ? size - n : 0, "%s%s",
                                    n ? ", " : "", kRemovedWords[k]);
        if (w < 0 || static_cast<size_t>(n + w) >= size) break;
        n += w;
    }
    return n;
}

// --- The draw's exit: how fast, and how far across the draw line --------------------------

// Degrees between the hand's move `v` and the draw line `axis` (either way along it): 0 straight
// along it, 90 square across. 0 for a hand that does not move or a line that is not known.
inline float AcrossDeg(const float v[3], const float axis[3]) {
    const float vl = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    const float al = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    if (!(vl > 1.0f) || !(al > 1e-4f) || !std::isfinite(vl) || !std::isfinite(al)) {
        return 0.0f;
    }
    float c = std::fabs(v[0] * axis[0] + v[1] * axis[1] + v[2] * axis[2]) / (vl * al);
    c = c > 1.0f ? 1.0f : c;
    return std::acos(c) * 57.2957795f;
}

enum class Why : uint8_t {
    None,
    Slow,       // never `speed` round the exit
    Straight,   // fast, but along the draw line (a pull, not a cut)
    LeftHand,   // the blade left the hand inside the window
    Untracked,  // the hand was not tracked round the exit
    SlowDraw,   // the blade took longer than `draw_time` to come free (2026-12-15)
};

inline const char* WhyName(Why w) {
    switch (w) {
        case Why::None: return "none";
        case Why::Slow: return "too slow";
        case Why::Straight: return "pulled straight along the scabbard, not across";
        case Why::LeftHand: return "the blade left the hand";
        case Why::Untracked: return "the hand was not tracked";
        case Why::SlowDraw: return "drawn too slowly (the blade took too long to clear the scabbard)";
    }
    return "?";
}

struct ExitInput {
    uint64_t now = 0;   // real ms
    bool freed = false; // the blade came free of the scabbard this image
    bool held = false;  // it is in the hand
    bool known = false; // the hand's speed and the line are known this image
    float speed = 0.0f; // the drawing wrist against Jin, cm/s
    float across = 0.0f;  // AcrossDeg of its move
    uint64_t pullMs = 0;  // with `freed`: ms from the blade starting to slide out (0: not known)
};

struct Exit {
    bool decided = false;  // once a draw
    bool flash = false;
    Why why = Why::None;
    float speed = 0.0f;   // the flash's image, or the fastest one
    float across = 0.0f;
    float bestAcross = 0.0f;  // not a flash: the most across of the images fast enough (or 0)
    uint64_t pullMs = 0;      // the draw's time (ExitInput::pullMs at the blade coming free)
};

class ExitWatch {
public:
    // Each image of the pose job, whatever the sword does.
    Exit Update(const ExitInput& in, const Settings& s) {
        Exit out;
        if (in.known) {
            Keep(in.now, in.speed, in.across);
        }
        if (in.freed) {
            open_ = true;
            openAt_ = in.now;
            pullMs_ = in.pullMs;
            sawHand_ = false;
            peak_ = 0.0f;
            peakAcross_ = 0.0f;
            fastAcross_ = 0.0f;
            // The images just before it came free count: the snap starts in the scabbard.
            int best = -1;
            for (int i = 0; i < n_; ++i) {
                if (in.now - at_[i] > kBeforeMs) continue;
                Note(speed_[i], across_[i], s);
                if (Qualifies(speed_[i], across_[i], s) && (best < 0 || speed_[i] > speed_[best])) {
                    best = i;
                }
            }
            // 2026-12-15: a draw that took longer than `draw_time` to clear the scabbard is a
            // plain draw, however fast its last moment.
            if (s.drawMs && in.pullMs > s.drawMs) {
                return Decide(false, Why::SlowDraw, best >= 0 ? speed_[best] : peak_,
                              best >= 0 ? across_[best] : peakAcross_);
            }
            if (best >= 0) {
                return Decide(true, Why::None, speed_[best], across_[best]);
            }
            return out;  // the images after it decide
        }
        if (!open_) {
            return out;
        }
        if (!in.held) {
            return Decide(false, Why::LeftHand, peak_, peakAcross_);
        }
        if (in.known) {
            Note(in.speed, in.across, s);
            if (Qualifies(in.speed, in.across, s)) {
                return Decide(true, Why::None, in.speed, in.across);
            }
        }
        if (in.now - openAt_ >= kAfterMs) {
            const Why why = !sawHand_ ? Why::Untracked : peak_ < s.speed ? Why::Slow : Why::Straight;
            return Decide(false, why, peak_, peakAcross_);
        }
        return out;
    }

    bool open() const { return open_; }

    static bool Qualifies(float speed, float across, const Settings& s) {
        return std::isfinite(speed) && speed >= s.speed && speed < 1.0e5f && across >= s.across;
    }

private:
    static constexpr int kKeep = 16;

    void Keep(uint64_t now, float speed, float across) {
        if (n_ == kKeep) {
            for (int i = 1; i < kKeep; ++i) {
                at_[i - 1] = at_[i];
                speed_[i - 1] = speed_[i];
                across_[i - 1] = across_[i];
            }
            --n_;
        }
        at_[n_] = now;
        speed_[n_] = speed;
        across_[n_] = across;
        ++n_;
    }

    void Note(float speed, float across, const Settings& s) {
        if (!std::isfinite(speed) || speed >= 1.0e5f) return;
        sawHand_ = true;
        if (speed > peak_) {
            peak_ = speed;
            peakAcross_ = across;
        }
        if (speed >= s.speed && across > fastAcross_) fastAcross_ = across;
    }

    Exit Decide(bool flash, Why why, float speed, float across) {
        Exit e;
        e.decided = true;
        e.flash = flash;
        e.why = why;
        e.speed = speed;
        e.across = across;
        e.bestAcross = fastAcross_;
        e.pullMs = pullMs_;
        open_ = false;
        return e;
    }

    uint64_t at_[kKeep] = {};
    float speed_[kKeep] = {};
    float across_[kKeep] = {};
    int n_ = 0;
    bool open_ = false;
    uint64_t openAt_ = 0;
    uint64_t pullMs_ = 0;
    bool sawHand_ = false;
    float peak_ = 0.0f;
    float peakAcross_ = 0.0f;
    float fastAcross_ = 0.0f;
};

// --- Whether a flash may strike now ---------------------------------------------------------

enum class Gate : uint8_t {
    Strike,    // its own
    Mushin,    // the draw is Mushin's draw-cut
    Standoff,  // in a challenge: the draw is the challenge's flash (Challenge.h)
    Off,
    Dead,
    Scene,     // a cutscene or a menu
    Riding,
    Busy,      // the game's move, a finisher, Kage-Kubi: something has Jin's body
    Window,    // the game's own counter window is open: the swing there is its counter
    Cooldown,
    Resolve,
};

inline const char* GateName(Gate g) {
    switch (g) {
        case Gate::Strike: return "it strikes";
        case Gate::Mushin: return "inside Mushin: it is Mushin's draw-cut (its dash, its damage)";
        case Gate::Standoff: return "in a challenge: the draw is the challenge's own flash";
        case Gate::Off: return "iai.txt says off";
        case Gate::Dead: return "Jin is dead or down";
        case Gate::Scene: return "a cutscene or a menu";
        case Gate::Riding: return "on horseback";
        case Gate::Busy: return "something has Jin's body (a game move, a finisher, Kage-Kubi)";
        case Gate::Window:
            return "the game's own counter window is open (a perfect parry or dodge): a swing "
                   "there is its counter";
        case Gate::Cooldown: return "still cooling down";
        case Gate::Resolve: return "not enough Resolve";
    }
    return "?";
}

struct GateInput {
    uint64_t now = 0;
    bool mushin = false;
    bool standoff = false;  // a challenge runs (Challenge.h)
    bool dead = false;
    bool scene = false;
    bool riding = false;
    bool busy = false;
    bool window = false;        // the game's counter window (BlockHit.h CounterWindow)
    bool resolveKnown = false;  // false while infinite_resolve.txt is on: free
    float resolve = 0.0f;
};

class Cooldown {
public:
    Gate Check(const GateInput& in, const Settings& s, uint64_t* left = nullptr) const {
        if (!s.on) return Gate::Off;
        if (in.standoff) return Gate::Standoff;
        if (in.mushin) return Gate::Mushin;
        if (in.dead) return Gate::Dead;
        if (in.scene) return Gate::Scene;
        if (in.riding) return Gate::Riding;
        if (in.busy) return Gate::Busy;
        if (in.window) return Gate::Window;
        if (lastAt_ && in.now < lastAt_ + s.cooldownMs) {
            if (left) *left = lastAt_ + s.cooldownMs - in.now;
            return Gate::Cooldown;
        }
        if (in.resolveKnown && s.cost > 0.0f && in.resolve + 1e-3f < s.cost) return Gate::Resolve;
        return Gate::Strike;
    }
    void Struck(uint64_t now) { lastAt_ = now ? now : 1; }
    // The flash struck at `at` did nothing at all (no counter, no fallback hit): its cooldown is
    // given back. False if a later flash has the cooldown now (or none runs).
    bool Refund(uint64_t at) {
        if (!lastAt_ || lastAt_ != (at ? at : 1)) return false;
        lastAt_ = 0;
        return true;
    }

private:
    uint64_t lastAt_ = 0;
};

// --- The target -----------------------------------------------------------------------------

// Degrees between the gaze `heading` (radians) and a foe at (dx, dy); 0 with no heading.
inline float AimDeg(float dx, float dy, bool headingKnown, float heading) {
    const float cm = std::sqrt(dx * dx + dy * dy);
    if (!headingKnown || !(cm > 1.0f) || !std::isfinite(cm)) return 0.0f;
    float c = (dx * std::cos(heading) + dy * std::sin(heading)) / cm;
    c = c > 1.0f ? 1.0f : c < -1.0f ? -1.0f : c;
    return std::acos(c) * 57.2957795f;
}

struct Foe {
    float dx = 0.0f, dy = 0.0f;  // from Jin, cm on the ground
    bool attacking = false;      // his attack is coming at Jin (the census)
    bool walled = false;         // the dash's line to him found blocked lately (Sight)
};

// The enemy for the counter: within `reach` cm and 45 degrees either side of `heading` (radians;
// any way with no heading, as Mushin.h PickDashTarget), the nearest one who is attacking, else
// the nearest; -1 for none (a plain draw).
inline int PickTarget(const Foe* foes, int n, bool headingKnown, float heading, float reach,
                      float* apart = nullptr, float coneCos = mushin::kConeCos) {
    const float fx = std::cos(heading), fy = std::sin(heading);
    int best = -1;
    float bestCm = 0.0f;
    bool bestAttacking = false;
    for (int i = 0; i < n; ++i) {
        const float cm = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
        if (!std::isfinite(cm) || cm > reach) {
            continue;
        }
        if (headingKnown && cm > 1.0f &&
            (foes[i].dx * fx + foes[i].dy * fy) / cm < coneCos) {
            continue;
        }
        const bool better = best < 0 || (foes[i].attacking && !bestAttacking) ||
                            (foes[i].attacking == bestAttacking && cm < bestCm);
        if (better) {
            best = i;
            bestCm = cm;
            bestAttacking = foes[i].attacking;
        }
    }
    if (apart && best >= 0) {
        *apart = bestCm;
    }
    return best;
}

// The cosine of `deg` either side (the dash's cone).
inline float ConeCos(float deg) { return std::cos(deg / 57.2957795f); }

// What a flash does (2026-12-10): cut him where he is (within `reach`, 45 degrees), dash in and
// cut (beyond it, within `dashReach` and `dashCone`), or nothing (a plain draw).
enum class Reach : uint8_t { None, Cut, Dash };

inline const char* ReachName(Reach r) {
    switch (r) {
        case Reach::None: return "none";
        case Reach::Cut: return "the own cut where he stands";
        case Reach::Dash: return "the dash and cut (Mushin's own dash, real time)";
    }
    return "?";
}

struct Choice {
    Reach reach = Reach::None;
    int pick = -1;
    float apart = 0.0f;  // cm on the ground
    float aim = 0.0f;    // degrees off the gaze (0 with no gaze)
    float cone = 0.0f;   // the cone at his distance (ConeAtDeg)
    int walled = 0;      // dash candidates passed by: their line found blocked (Foe::walled)
};

// The cone either side of the gaze at `cm` (2026-12-15): `cone` within `reach`; beyond it, from
// `dash_cone` at `reach` to `far_cone` at `dash_reach`, in a straight line.
inline float ConeAtDeg(float cm, const Settings& s) {
    if (!(cm > s.reach)) return s.cone;
    if (!(s.dashReach > s.reach)) return s.farCone;
    float t = (cm - s.reach) / (s.dashReach - s.reach);
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return s.dashCone + (s.farCone - s.dashCone) * t;
}

// How well a foe fits the flash (lower is better): the share of his cone he is off the gaze, half
// the share of the most distance he is away, less kAttackingBonus for one whose attack is coming
// within `reach`. So the one looked at is taken before a nearer one at the cone's edge, and a near
// attacker before a far one.
inline constexpr float kDistanceWeight = 0.5f;
inline constexpr float kAttackingBonus = 0.3f;

// The flash's enemy (2026-12-15, by the gaze): every living foe within `reach` (or, with `dash`,
// `dash_reach`) and inside the cone at his distance (ConeAtDeg); the best fit wins. Within `reach`
// it is the cut where he stands, beyond it the dash. With no gaze known: the nearest within `reach`
// any way, never a blind dash.
//
// Rank (2026-12-18, bout 390: READY named 3D13BF85000 at 8.0 m, the draw then chose 3D16534F000 at
// 15.0 m behind a wall and the dash was refused): the same fit, the best `most` in order (ties: the
// first listed, as Choose always took). With `skipWalled`, a dash candidate whose line was found
// blocked (Foe::walled) is passed by and counted in `walled`; one within `reach` never is (the cut
// where he stands has no line to fly). Returns how many were put in `out`.
inline constexpr int kRankMost = 8;
inline int Rank(const Foe* foes, int n, bool headingKnown, float heading, const Settings& s,
                Choice* out, int most, bool skipWalled = true, int* walled = nullptr) {
    if (most > kRankMost) most = kRankMost;
    if (walled) *walled = 0;
    float scores[kRankMost];
    int count = 0;
    const float longest = s.dash && s.dashReach > s.reach ? s.dashReach : s.reach;
    for (int i = 0; i < n && most > 0; ++i) {
        const float cm = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
        if (!std::isfinite(cm) || cm > longest) continue;
        if (!headingKnown && cm > s.reach) continue;
        const float cone = ConeAtDeg(cm, s);
        const float aim = AimDeg(foes[i].dx, foes[i].dy, headingKnown, heading);
        if (headingKnown && cm > 1.0f && aim > cone) continue;
        if (skipWalled && foes[i].walled && cm > s.reach) {
            if (walled) ++*walled;
            continue;
        }
        float score = (cone > 0.0f ? aim / cone : 0.0f) + kDistanceWeight * cm / longest;
        if (foes[i].attacking && cm <= s.reach) score -= kAttackingBonus;
        // Its place: after every one as good or better (strictly less goes before).
        int at = count;
        while (at > 0 && score < scores[at - 1]) --at;
        if (at >= most) continue;
        const int last = count < most ? count : most - 1;
        for (int k = last; k > at; --k) {
            out[k] = out[k - 1];
            scores[k] = scores[k - 1];
        }
        Choice c;
        c.pick = i;
        c.apart = cm;
        c.aim = aim;
        c.cone = cone;
        c.reach = cm <= s.reach ? Reach::Cut : Reach::Dash;
        out[at] = c;
        scores[at] = score;
        if (count < most) ++count;
    }
    return count;
}

// The best fit (Rank's first), with the walled ones passed by counted in `walled`.
inline Choice Choose(const Foe* foes, int n, bool headingKnown, float heading, const Settings& s) {
    Choice best;
    int walled = 0;
    if (Rank(foes, n, headingKnown, heading, s, &best, 1, true, &walled) < 1) best = Choice{};
    best.walled = walled;
    return best;
}

// The dash's line of sight (2026-12-18, bout 390). Rays can be cast only on RealHit's camera
// update, the choice is made on the pose thread: the choice asks for its first kMostTried dash
// candidates' lines (walls or not counted), the camera update casts one ray each and notes the
// answer here, and the next look (the ready tick, the draw) passes the walled ones by. An answer
// older than kSightFreshMs is not known. The dash's start still casts its own rays (at most
// kMostTried: the first, then the next ones the draw gave it) and never flies through a wall.
inline constexpr int kMostTried = 3;
inline constexpr uint64_t kSightFreshMs = 600;
// The ready tick waits this long for an unknown line before it ticks anyway (no ray cast, e.g.
// the camera thread could not cast: the dash's own check still refuses a wall).
inline constexpr uint64_t kSightWaitMs = 400;

enum class Line : uint8_t { Unknown, Clear, Walled };

inline const char* LineName(Line l) {
    switch (l) {
        case Line::Unknown: return "not known";
        case Line::Clear: return "clear";
        case Line::Walled: return "a wall between";
    }
    return "?";
}

// The last answers, one for each enemy (the oldest given up for a new one). Not locked: the
// caller's lock.
class Sight {
public:
    static constexpr int kMost = 8;
    // Returns the line noted for him before (fresh or not), to log changes only.
    Line Note(uintptr_t who, bool walled, uint64_t now) {
        if (!who) return Line::Unknown;
        int slot = 0;
        for (int i = 0; i < kMost; ++i) {
            if (e_[i].who == who) {
                slot = i;
                break;
            }
            if (e_[i].at < e_[slot].at) slot = i;
        }
        const Line was = e_[slot].who == who ? (e_[slot].walled ? Line::Walled : Line::Clear)
                                             : Line::Unknown;
        e_[slot].who = who;
        e_[slot].walled = walled;
        e_[slot].at = now ? now : 1;
        return was;
    }
    Line Of(uintptr_t who, uint64_t now) const {
        if (!who) return Line::Unknown;
        for (int i = 0; i < kMost; ++i) {
            if (e_[i].who != who) continue;
            if (now > e_[i].at + kSightFreshMs) return Line::Unknown;
            return e_[i].walled ? Line::Walled : Line::Clear;
        }
        return Line::Unknown;
    }

private:
    struct Entry {
        uintptr_t who = 0;
        bool walled = false;
        uint64_t at = 0;
    };
    Entry e_[kMost];
};

// The lines to ask for (pose thread): the first kMostTried DASH candidates of the fit, walls not
// counted (so a walled one is looked at again: he may have stepped out). `out` gets their indexes
// into `foes`; returns how many.
inline int SightCandidates(const Foe* foes, int n, bool headingKnown, float heading,
                           const Settings& s, int out[kMostTried]) {
    Choice ranked[kRankMost];
    const int count = Rank(foes, n, headingKnown, heading, s, ranked, kRankMost, false);
    int k = 0;
    for (int i = 0; i < count && k < kMostTried; ++i) {
        if (ranked[i].reach == Reach::Dash) out[k++] = ranked[i].pick;
    }
    return k;
}

// The ready tick and an unknown line (pose thread): true while it should wait for the camera
// update's answer on a dash's first choice (`since`: when it first was unknown, 0 not yet).
inline bool WaitForSight(const Choice& c, Line line, uint64_t since, uint64_t now) {
    if (c.reach != Reach::Dash || line != Line::Unknown) return false;
    return !since || now < since + kSightWaitMs;
}

// The ready tick (2026-12-15): `ready` is whether a draw now would strike someone (the gates pass
// and Choose finds him). True once as it becomes so while the hand is on the hilt, no sooner than
// kReadyGapMs after the last tick; taking the hand off the hilt starts again.
class ReadyCue {
public:
    bool Update(uint64_t now, bool onHilt, bool ready) {
        if (!onHilt) {
            was_ = false;
            return false;
        }
        const bool rise = ready && !was_;
        was_ = ready;
        if (!rise || (lastAt_ && now < lastAt_ + kReadyGapMs)) return false;
        lastAt_ = now ? now : 1;
        return true;
    }

private:
    bool was_ = false;
    uint64_t lastAt_ = 0;
};

// The nearest of `foes` any way and at any distance (for the log of a draw that is not a flash),
// -1 for none; `apart` cm and `aim` degrees off the gaze (0 with no gaze).
inline int Nearest(const Foe* foes, int n, bool headingKnown, float heading, float* apart,
                   float* aim) {
    int best = -1;
    float bestCm = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float cm = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
        if (!std::isfinite(cm)) continue;
        if (best < 0 || cm < bestCm) {
            best = i;
            bestCm = cm;
        }
    }
    if (best >= 0) {
        if (apart) *apart = bestCm;
        if (aim) *aim = AimDeg(foes[best].dx, foes[best].dy, headingKnown, heading);
    }
    return best;
}

// "the nearest alive: 4.2 m, 35 deg off the gaze" / "no enemy alive on the flat within 20 m".
inline int DescribeNearest(int pick, float apart, float aim, bool headingKnown, float radius,
                           char* out, size_t size) {
    if (pick < 0) {
        return std::snprintf(out, size, "no enemy alive on the flat within %.0f m",
                             radius / 100.0f);
    }
    if (!headingKnown) {
        return std::snprintf(out, size, "the nearest alive: %.1f m (the gaze not known)",
                             apart / 100.0f);
    }
    return std::snprintf(out, size, "the nearest alive: %.1f m, %.0f deg off the gaze",
                         apart / 100.0f, aim);
}

// --- After the ask --------------------------------------------------------------------------

enum class Route : uint8_t {
    Counter,   // the game started a move of Jin's: its counter (or what it gave instead)
    Fallback,  // it started nothing: the mod's own hit, he is within reach
    Nothing,   // it started nothing, and no hit: the cooldown is given back
    Own,       // `strike own`: the mod's own cut at once, no game move asked
    Dash,      // the dash and cut (2026-12-10): Mushin's own dash on him, and its hit
};

inline const char* RouteName(Route r) {
    switch (r) {
        case Route::Counter: return "the game's counter";
        case Route::Fallback: return "the fallback hit";
        case Route::Nothing: return "nothing";
        case Route::Own: return "the own cut";
        case Route::Dash: return "the dash and cut";
    }
    return "?";
}

// `started`: a move of Jin's began after the ask (or his action changed); `apart`: cm on the
// ground to him now (negative: not known); `reach`: the most for the own cut (rework 2: the
// flash's reach and kReachSlack; the blade's own reach was too short for a dash's distance).
inline Route RouteAfter(bool started, Fallback fallback, float apart, float reach = kBladeReach) {
    if (started) return Route::Counter;
    if (fallback == Fallback::Own && apart >= 0.0f && apart <= reach) return Route::Fallback;
    return Route::Nothing;
}

inline bool KeepsCooldown(Route r) { return r != Route::Nothing; }

// The reasons the counter is asked with, in order (Mushin.h: 123 by its key, from any of the
// katana's moves; 117 the perfect dodge's, in its window only), and again while nothing started,
// as Mushin's dive (Mushin.h AskDiveAgain: 200 ms, 8 asks).
inline constexpr int kReasons[] = {mushin::kDiveReason, mushin::kDiveReasonDodge};
inline bool AskAgain(uint64_t sinceFirst, int asked, bool started) {
    return mushin::AskDiveAgain(sinceFirst, asked, started);
}

inline const char* ReasonName(int reason) {
    return reason == mushin::kDiveReason        ? "by its key"
           : reason == mushin::kDiveReasonDodge ? "the perfect dodge's window"
                                                : "?";
}

// --- The damage -----------------------------------------------------------------------------

// `kill`: his health just before the ask so that the counter kills him, or 0 to leave it as it
// is. Only when the fallback hit (`damage` times the weapon's `plain`) would kill him too, so a
// brute or a boss (more health) keeps his. Never raised.
inline float KillLowerTo(float plain, float health, float damage) {
    if (!(plain > 0.0f) || !std::isfinite(plain) || !(health > 0.0f) || !std::isfinite(health)) {
        return 0.0f;
    }
    if (health > plain * damage) return 0.0f;
    const float to = plain * 0.5f;
    return to < health ? to : 0.0f;
}

// The fallback hit's damage: `times` the weapon's `plain`; an amount of exactly his `health` is
// raised past it (a kill whenever it suffices, as Mushin.h MushinHitAmount).
inline float HitAmount(float plain, float health, float times) {
    float a = plain * times;
    if (!std::isfinite(a) || a < 0.0f) a = 0.0f;
    if (std::isfinite(health) && health > 0.0f && !(a > health) && !(a < health)) a = health + 1.0f;
    return a;
}

// --- The game's time scale during the counter -----------------------------------------------

// The least of the game's time scale (SlowMotion.h, +0x149EE00) read while the counter runs.
// The slow motion after a real perfect parry belongs to the parry, not to the counter's move,
// so an asked counter should run at 1 (phase 2 compensates if it does not).
class ScaleWatch {
public:
    void Add(float scale) {
        if (!std::isfinite(scale) || scale < 0.0f) return;
        ++reads_;
        if (scale < least_) least_ = scale;
    }
    int reads() const { return reads_; }
    float least() const { return reads_ ? least_ : -1.0f; }  // -1: none read
    bool slowed() const { return reads_ > 0 && least_ < kRealTime; }

private:
    int reads_ = 0;
    float least_ = 1.0e9f;
};

// `probe`: a probe line is due `since` ms after the ask, the last `lastAt` ms after it (or
// `never`).
inline bool ProbeDue(uint64_t since, bool never, uint64_t lastAt) {
    return since <= kProbeMs && (never || since >= lastAt + kProbeEveryMs);
}

// --- The log --------------------------------------------------------------------------------

inline const char* HandName(int side, bool reverse) {
    return side == 0 ? (reverse ? "the left hand (a reverse draw)" : "the left hand")
                     : (reverse ? "the right hand (a reverse draw)" : "the right hand");
}

// "exit 1340 cm/s, across 62 deg" for both log lines.
inline int DescribeExit(float speed, float across, char* out, size_t size) {
    return std::snprintf(out, size, "exit %.0f cm/s, across %.0f deg", speed, across);
}

}  // namespace tsv::iai
