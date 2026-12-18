#pragma once

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "game/MushinGrip.h"
#include "game/MushinLoco.h"
#include "game/MushinSpeed.h"
#include "game/MushinStance.h"
#include "game/OwnDash.h"

// Mushin (無心, "no-mind": the samurai's calm, clear focus in combat), Jin's first ability
// (docs/MUSHIN.md, the owner's design of 2026-12-04). Pure logic, no game code, tested in
// tests/mushin_selftest.cpp; Mushin.cpp ties it to the game.
//
// > "This is the first ability. Name it from the lore, something a samurai would do,
// > signifying focus and slowed-down time. Whenever your hand is at your scabbard and you push
// > the hilt up with the left stick, you get a few seconds of focus."
// > "Make it the dash strike that we use. And make it always hit. Make it strong."
//
// The stance (2026-12-18, MushinStance.h: the owner, "change the button for Mushin to a gesture
// similar to raiken ... that way sprint gets a dedicated button"): a weapon held, the other hand a
// fist (or on the handle), both chambered at the ribs, the thumbs on the rests, held 0.3 s; held
// 1 s again ends it. Until then it was the kick: the left grip on the scabbard, the sword in it,
// and L3 (KickEdge; `kick l3` in mushin.txt brings it back for a test; L3 is the game's sprint
// and the koiguchi's otherwise). Begun by the kick the hilt comes up
// (NativeDraw's thumb push). The world slows to `slow` for `time` real seconds, through the
// game's clock: one slot, the focus slot, that the standoff's kick shares (SlotOwner). The
// player's hands and view stay real time. Outside a standoff it needs `resolve` of the game's
// Resolve (Jin +0x43A4) to begin and then drains it while it runs (ResolveDrain: `drain` s per
// Resolve in real time, `swing` more per draw-cut; ends with End::Resolve at 0) when that can
// be read, none while infinite_resolve.txt is on, and waits `cooldown` before the next. Jin runs
// at `speed` times the game's sprint in it (MushinSpeed.h).
//
// The strike: the first draw-cut in the focus (the drawn blade, the right hand fast) is the
// Mushin strike: the mod pulls Jin to the nearest enemy in front (PickDashTarget) and makes its
// own hit as he arrives; a blade that touches an enemy first is the strike on him. No game
// animation takes Jin's body in the focus (RouteStrike, after bout 220; `strike dive|x` brings
// back the game's move, docs/MUSHIN.md "The dive strike"). It always lands, ignores his guard and
// does `damage` times the weapon's (PlanStrike), as every real hit in the focus does at least
// (MushinHitAmount).
namespace tsv::mushin {

// The ability's one name, for the log, the settings and the docs: a one-line rename.
inline constexpr const char* kName = "Mushin";

// --- Settings (mushin.txt) -----------------------------------------------------------------

inline constexpr float kSlowDefault = 0.1f;  // the owner: 0.3 was not noticeable
inline constexpr float kSlowLeast = 0.05f;
inline constexpr float kSlowMost = 1.0f;
inline constexpr uint64_t kTimeDefaultMs = 15000;  // the owner: 15 s, 5 s per Resolve (3 Resolve)
inline constexpr uint64_t kTimeLeastMs = 500;
inline constexpr uint64_t kTimeMostMs = 60000;
inline constexpr uint64_t kCooldownDefaultMs = 0;  // none (2026-12-11: Ki is the only limiter)
inline constexpr uint64_t kCooldownMostMs = 120000;
inline constexpr float kDamageDefault = 6.0f;  // times the weapon's: a basic enemy dies
inline constexpr float kDamageLeast = 1.0f;
inline constexpr float kDamageMost = 100.0f;
inline constexpr uint64_t kToggleDebounceMs = 400;  // a toggle's kick, then not again so soon
inline constexpr float kResolveDefault = 1.0f;  // the game's unit
inline constexpr float kResolveMost = 10.0f;
// The drain (the owner, 2026-12-08: "When it turns on, it ticks at a rate where one full Resolve
// drains in about 3 seconds, and each swing takes a small percentage more, maybe 2 to 3% more per
// swing. So you can use it, but it drains. Five swings should take about 5 Resolve, maybe 4 if
// you're fast enough."). `drain <s>`: real seconds per Resolve while it runs (0: the old cost,
// `resolve` once at the start). `swing <Resolve>`: each draw-cut (a strike handed on) costs this
// much more. `swing_rate <pct>`: each draw-cut also makes the drain this much faster, compounding.
//
// The defaults, from bout 240's chain (2026-12-08 18:58:18.955 on: 5 draw-cut strikes at +1.7,
// +4.0, +6.0, +7.6 and +9.0 s, about 9.5 s for the five kills): by time 9.5 / 3 = 3.17 Resolve;
// the owner's 5 leaves 1.83 for five swings, 0.37 each: `swing 0.35` (4.9 in all). A fast chain
// is bounded by the settle (1 s) and the strike's own time: about 1.4 s a kill (bout 240's
// quickest gap, 1.36 s), so five in about 6.5 s: 2.17 + 1.75 = 3.9, the owner's "maybe 4".
// Read as a rate, "2 to 3% more per swing" (swing_rate 2.5) would make the chain only 3.3: the
// rate needs about 22% a swing to reach 5, so the per-swing cost is the default reading and
// swing_rate (default 0) is there to try the other.
inline constexpr float kDrainDefault = 3.0f;    // s per Resolve, real time
inline constexpr float kDrainLeast = 0.5f;
inline constexpr float kDrainMost = 60.0f;
inline constexpr float kSwingDefault = 0.35f;   // Resolve per draw-cut
inline constexpr float kSwingMost = 5.0f;
inline constexpr float kSwingRateMost = 100.0f; // % per draw-cut
inline constexpr float kSpendStep = 0.1f;       // Resolve is taken in steps of this
inline constexpr float kResolveEmpty = 0.05f;   // at or under this, it ran out
inline constexpr uint64_t kDrainGapMostMs = 500;  // one image's gap counts at most this
// Jin + this is his Resolve, a float in the game's units (InfiniteResolve.h kResolveAt,
// docs/RE-NOTES.md "Jin's Resolve"; static, build v1053.9.1110.1020). Used only when the
// game's code there matched at the start (infiniteresolve::PlaceKnown), unless mushin.txt
// gives "resolve at" itself.
inline constexpr uint32_t kResolveAtDefault = 0x43A4;
inline constexpr float kReachDefault = 800.0f;  // cm: the dash goes this far
inline constexpr float kReachLeast = 100.0f;
inline constexpr float kReachMost = 2000.0f;
// The first dash of a focus closes the distance (the owner, 2026-12-07: "the threshold is kind
// of short right now. You kind of expect it to kick off earlier. So go ahead and double it or
// triple it ... This is really only more for the first dash in to close the distance").
inline constexpr float kReachFirstDefault = 2000.0f;  // cm ("reach first <m>")
inline constexpr float kReachFirstMost = 3000.0f;
// The chain's settle after each strike ("settle <s>"; Focus below, kRestHand).
inline constexpr uint64_t kSettleDefaultMs = 1000;
inline constexpr uint64_t kSettleMostMs = 5000;
// Jin at his own speed in the focus (docs/MUSHIN.md "Jin at real speed"): the share of the
// world's slowdown he escapes, 1 (normal real speed, the owner's choice) to 0 (slowed with it).
inline constexpr float kJinShareDefault = 1.0f;
inline constexpr float kJinMostFactor = 20.0f;  // the least `slow` (0.05) escaped in full
// The effects (docs/MUSHIN.md "The effects"): the wind burst's strength at the start (0: none),
// and the lightning's chance on every `lightning every`-th dash strike.
inline constexpr float kWindDefault = 1.0f;
// How much of the wind trails behind Jin as he moves in the focus (MushinWind.h TrailBlend).
inline constexpr float kWindTrailDefault = 1.0f;
inline constexpr float kLightningDefault = 0.33f;
inline constexpr int kLightningEveryDefault = 3;
inline constexpr int kLightningEveryMost = 20;

// --- The strike's move: the game's dive (docs/MUSHIN.md "The dive strike") -------------------
//
// The owner, after bout 210: "we have too much control of attack animation used but I recommend
// dive strike." Until then the strike was X (Jin's light combo, 74BF08798839B183/84) aimed at the
// enemy while the mod pulled the two together: in bout 210 all three started "at other 0" (no
// target of the game's), swung in the air 4 to 8 m short, never landed, and the mod's late hit
// killed. The dive is the game's own gap-closer: the perfect dodge's dash strike (the hero's
// permission `DashAttack`, +0x17CB580 in the exe's list). After a perfect dodge X makes the game
// ask its ability C35806AF2D079700 with reason 117 (AI) and a target spec at the enemy, and Jin
// starts move 9D0BD26E2ABECFEF at him in the same frame (bout 108, 19:04:57.854/.855; bout 71,
// 08:54:04.513/.635); it hit 337 ms later for 126 (flags 03C00041). The mod asks the same ability
// itself (+0x873320, the call the game's own reactions use) with a spec of its own at the target.
// Other candidates, with their keys (none better for a dash; docs/MUSHIN.md lists them): the
// standoff's strike (stance D7D440FC6D06B4B3 -> D7CBEA709BDF3A9C, needs the standoff's pair), the
// parry counter (C35806AF769BB7FF -> 598BA50B2450B1AC, no distance), the light combo (X) and the
// heavy (522BABA1B8C7943C/D/E); SprintAttack, JumpAttack, RunBash, ChargingBull and
// DescendingTalons are permission names in the exe whose ability keys are data only, never logged.
// Since bout 220 the default is neither: `Own`, the mod's own hit (RouteStrike below); `strike
// dive` and `strike x` in mushin.txt bring the game's move back, as it was until then.
enum class StrikeMove : uint8_t { Own, Dive, X };
inline const char* StrikeMoveName(StrikeMove m) {
    return m == StrikeMove::Own    ? "the mod's own hit (no game move)"
           : m == StrikeMove::Dive ? "the game's dive (the perfect dodge's dash strike)"
                                   : "X";
}
inline constexpr uint64_t kDiveAsk = 0xC35806AF2D079700ull;   // the ability asked
inline constexpr uint64_t kDiveMove = 0x9D0BD26E2ABECFEFull;  // the move it starts
// The ability is a name for four rows of the katana's (its +0x360 list, read live 2026-12-08:
// DIVE-RESEARCH-2026-12-08.md), of which the game starts the one whose own conditions pass: the
// dash strike 9D0BD26E2ABECFEF, and E67A4894AAAB7606 (the X after a perfect dodge started it in
// the 2026-12-08 log, a paired kill both times), 2F29C02A0D2562AB and A9200AE201B3E152.
inline bool DiveRow(uint64_t move) {
    return move == kDiveMove || move == 0xE67A4894AAAB7606ull || move == 0x2F29C02A0D2562ABull ||
           move == 0xA9200AE201B3E152ull;
}
//
// Why the game said no to every one of the mod's asks (66 of 66 in the logs of bouts 213 to
// 219, so every strike was X, and X on an unaware enemy was the game's assassination: the owner
// after bout 219, "it should just slash through the enemy and do a dive strike. If we don't
// have a dive strike, then we don't have the skill"). [static, build v1053.9.1110.1020] With
// reason 117 the evaluator (+0xB0EDD0) looks for the key only among the moves that lead on from
// the katana's current move (its +0x5E8, the list at +0x30, through +0xB114C0), and only in a
// group whose reasons hold 117 and whose script conditions pass (+0xC879B0): the perfect
// dodge's window. With reason 123 (+0xB0F01D: cmp reason, 0x7B) it takes the key straight from
// the katana's own moves (+0x872E00) whatever it is doing, and only the move's own conditions
// are checked: the game's own way to ask a move by its key (it asks 00006F0921F7FEBD so, and was
// answered yes from three different current moves, bouts 69 to 108). So the dive is asked with
// reason 123 first, then with 117 (the perfect dodge's, if Jin is in its window).
inline constexpr int kDiveReason = 123;       // by its key, from any of the katana's moves
inline constexpr int kDiveReasonDodge = 117;  // the perfect dodge's ("AI"): in its window only
// The ask is made again on each camera update while Jin's action has not changed (the game asked
// it 18 times in 120 ms in bout 71, until the dodge let go), up to kDiveMostAsks in kDiveAskMs.
inline constexpr uint64_t kDiveAskMs = 200;
inline constexpr int kDiveMostAsks = 8;

// Whether the dive is asked again now: `asked` asks so longest, the first `sinceFirst` ms ago, and
// whether Jin has started something since (his action changed, or a move of his began).
inline bool AskDiveAgain(uint64_t sinceFirst, int asked, bool started) {
    return !started && asked > 0 && asked < kDiveMostAsks && sinceFirst < kDiveAskMs;
}

// The dive asked in the game's counter window (the slow motion of a perfect dodge or parry:
// RealHit.cpp DodgeCounter, TantoImpale). Why the dodge's were refused (the log of 2026-12-08,
// build/housekeeping/captures/DIVE-RESEARCH-2026-12-08.md): asked at the first image of the
// slow motion (157 to 235 ms after B) and for only 200 ms (8 asks) of real time, which at the
// time scale 0.10 is 20 ms of the game's: Jin was still in the dodge (his action unchanged),
// and the game said no to both reasons each time. The game's own X, pressed by the fallback at
// +300 ms, started the same ability's counter (E67A4894AAAB7606, a row of C35806AF2D079700) at
// +500 ms, 140 to 200 ms after the slow motion ended; the tanto parry's ask, made 740 ms into
// its window as the parry's pair let go, started the dive at once. So in a window the ask is
// made on every image until the dive starts: while the slow motion lasts and
// kDiveWindowGraceMs after it ends, up to kDiveWindowMostMs after the first ask; X only then.
inline constexpr uint64_t kDiveWindowGraceMs = 200;
inline constexpr uint64_t kDiveWindowMostMs = 900;  // under the dive's 1.2 s to land
inline constexpr int kDiveWindowMostAsks = 150;      // a safety net (about 110 images in 900 ms)
// `slowNow`: the game's slow motion still on; `sinceSlowEnded`: how long ago it ended (when
// not on). `started`: Jin's move began since the first ask.
inline bool AskDiveInWindow(uint64_t sinceFirst, int asked, bool started, bool slowNow,
                            uint64_t sinceSlowEnded) {
    return !started && asked > 0 && asked < kDiveWindowMostAsks &&
           sinceFirst < kDiveWindowMostMs && (slowNow || sinceSlowEnded < kDiveWindowGraceMs);
}

struct Settings {
    bool on = false;          // mushin.txt is there
    // A toggle (the owner, 2026-12-06): the kick turns it on, the next kick turns it off; no
    // timer, no cap and no end after the strike. `timer` in mushin.txt brings the timed focus back.
    bool toggle = true;
    float slow = kSlowDefault;
    uint64_t timeMs = kTimeDefaultMs;
    uint64_t cooldownMs = kCooldownDefaultMs;
    float damage = kDamageDefault;
    float resolve = kResolveDefault;  // needed to begin (spent at the start with "drain 0")
    float drain = kDrainDefault;      // "drain <s>": s per Resolve while it runs (0: off)
    float swing = kSwingDefault;      // "swing <Resolve>": more per draw-cut
    float swingRate = 0.0f;           // "swing_rate <pct>": the drain this much faster per draw-cut
    float speed = mushinspeed::kSpeedDefault;  // "speed <x>": his run x the sprint (1: off)
    uint32_t resolveAt = kResolveAtDefault;  // Jin + this is Resolve (a float)
    bool resolveAtGiven = false;      // "resolve at <hex>" in the file (not the game's checked place)
    bool resolveInt = false;          // "resolve int": it is an int32 there
    bool resolveProbe = false;        // "resolve probe": log what a heal (D-pad down) changes
    float reach = kReachDefault;           // "reach <m>": the later dashes
    float reachFirst = kReachFirstDefault; // "reach first <m>": the first dash of a focus
    uint64_t settleMs = kSettleDefaultMs;  // "settle <s>": no new dash this long after a strike
    bool dash = true;                 // "nodash": the strike is the player's own hit, no dash
    StrikeMove strike = StrikeMove::Own;   // "strike own|dive|x": the dash's hit, or the game's move
    uint64_t diveKey = kDiveAsk;      // "dive key <hex>": the ability the dive asks
    uint64_t tag = 0;                 // "tag <hex>": one more tag on the strike's hit (dismember)
    float jin = kJinShareDefault;     // "jin <0..1>": how much of the slowdown Jin escapes
    float wind = kWindDefault;        // "wind <0..1>": the burst at the start (0: none)
    float windTrail = kWindTrailDefault;  // "wind trail <0..1>": the wake behind him (0: none)
    float lightning = kLightningDefault;          // "lightning <0..1>": the chance
    int lightningEvery = kLightningEveryDefault;  // "lightning every <n>": on every n-th dash
    // His footing in the focus (MushinGrip.h, the owner 2026-12-07: "very ice skatey"): "grip
    // <1..8>" the walk/run's acceleration limit times this, "turn <1..4>" his turn times this,
    // "stop <0..1>" s for the stop once the stick is let go (0: the game's slide), "top
    // <300..3000>" cm/s his fastest step.
    mushingrip::Tuning move;
    // "hilt escape": NativeDraw's one-second escape draw with both hands on the hilt comes back
    // (off: a resting hand never draws, the owner 2026-12-07; MushinHilt.h).
    bool hiltEscape = false;
    // "locomotion native" (MushinLoco.h; the owner 2026-12-08, bout 231: "way too sticky"): Jin's
    // whole walk/run on his own clock in the focus, no layers on top; "locomotion layered" (the
    // default) keeps the path of 2026-12-07 (the solve on his clock, grip, turn, stop, top,
    // momentum).
    mushinloco::Mode loco = mushinloco::kModeDefault;
    // The stance that begins and ends it (MushinStance.h): "stance off", "stance hold <s>",
    // "stance end <s>", "stance upright <deg>".
    mushinstance::Settings stance;
    // "kick l3" (2026-12-18): the old kick (the left grip on the scabbard and L3) begins and ends
    // it again, for a test. Without it a left stick click is the game's sprint (and with the
    // scabbard held the koiguchi's, Koiguchi.h), never Mushin's.
    bool l3Kick = false;
};

inline bool Spacing(char ch) { return ch == ' ' || ch == ',' || ch == '\t' || ch == '\n' || ch == '\r'; }

inline bool Number(const std::string& w, double* out) {
    if (w.empty() || !((w[0] >= '0' && w[0] <= '9') || w[0] == '.')) {
        return false;
    }
    char* end = nullptr;
    const double v = std::strtod(w.c_str(), &end);
    if (!end || *end != 0 || !std::isfinite(v)) {
        return false;
    }
    *out = v;
    return true;
}

// A hex number, with or without 0x.
inline bool Hex(const std::string& w, uint64_t* out) {
    if (w.empty()) {
        return false;
    }
    const char* s = w.c_str();
    if (w.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
    }
    if (!*s) {
        return false;
    }
    char* end = nullptr;
    const unsigned long long v = std::strtoull(s, &end, 16);
    if (!end || *end != 0) {
        return false;
    }
    *out = v;
    return true;
}

// Words on any line: "slow 0.3", "time 3", "cooldown 8", "damage 6", "resolve 1",
// "resolve at 1A2C" (hex), "resolve int", "resolve probe", "reach 8" (m), "nodash",
// "tag 7024FE720265" (hex), "strike own|dive|x", "dive key C35806AF2D079700" (hex), "grip 3",
// "turn 2", "stop 0.08", "top 900", "hilt escape", "locomotion native|layered", "drain 3",
// "swing 0.35", "swing_rate 0", "speed 2", "stance off", "stance hold 0.3", "stance end 1",
// "stance upright 30", "kick l3". A number out of
// range leaves the default.
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    s.on = exists;
    constexpr int kMostWords = 64;
    std::string words[kMostWords];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < kMostWords; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (!Spacing(ch)) {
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
        if (w == "slow" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v >= kSlowLeast && v <= kSlowMost) s.slow = static_cast<float>(v);
        } else if (w == "toggle") {
            s.toggle = true;
        } else if (w == "timer") {
            s.toggle = false;
        } else if (w == "time" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v * 1000.0 >= kTimeLeastMs && v * 1000.0 <= kTimeMostMs) {
                s.timeMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
            }
        } else if (w == "cooldown" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v * 1000.0 <= kCooldownMostMs) s.cooldownMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
        } else if (w == "damage" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v >= kDamageLeast && v <= kDamageMost) s.damage = static_cast<float>(v);
        } else if (w == "settle" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v * 1000.0 <= kSettleMostMs) s.settleMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
        } else if (w == "reach" && next && words[i + 1] == "first" && i + 2 < count) {
            if (Number(words[i + 2], &v) && v * 100.0 >= kReachLeast &&
                v * 100.0 <= kReachFirstMost) {
                s.reachFirst = static_cast<float>(v * 100.0);
            }
            i += 2;
        } else if (w == "reach" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v * 100.0 >= kReachLeast && v * 100.0 <= kReachMost) s.reach = static_cast<float>(v * 100.0);
        } else if (w == "resolve" && next && words[i + 1] == "at" && i + 2 < count) {
            uint64_t at = 0;
            if (Hex(words[i + 2], &at) && at > 0 && at < 0x10000) {
                s.resolveAt = static_cast<uint32_t>(at);
                s.resolveAtGiven = true;
            }
            i += 2;
        } else if (w == "resolve" && next && words[i + 1] == "int") {
            s.resolveInt = true;
            ++i;
        } else if (w == "resolve" && next && words[i + 1] == "probe") {
            s.resolveProbe = true;
            ++i;
        } else if (w == "resolve" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v >= 0.0 && v <= kResolveMost) s.resolve = static_cast<float>(v);
        } else if (w == "drain" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v == 0.0 || (v >= kDrainLeast && v <= kDrainMost)) s.drain = static_cast<float>(v);
        } else if (w == "swing" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v <= kSwingMost) s.swing = static_cast<float>(v);
        } else if (w == "swing_rate" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v <= kSwingRateMost) s.swingRate = static_cast<float>(v);
        } else if (w == "speed" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v >= mushinspeed::kSpeedLeast && v <= mushinspeed::kSpeedMost) {
                s.speed = static_cast<float>(v);
            }
        } else if (w == "jin" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v <= 1.0) s.jin = static_cast<float>(v);
        } else if (w == "wind" && next && words[i + 1] == "trail" && i + 2 < count) {
            if (Number(words[i + 2], &v) && v <= 1.0) s.windTrail = static_cast<float>(v);
            i += 2;
        } else if (w == "wind" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v <= 1.0) s.wind = static_cast<float>(v);
        } else if (w == "lightning" && next && words[i + 1] == "every" && i + 2 < count) {
            if (Number(words[i + 2], &v) && v >= 1.0 && v <= kLightningEveryMost) {
                s.lightningEvery = static_cast<int>(v + 0.5);
            }
            i += 2;
        } else if (w == "lightning" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v <= 1.0) s.lightning = static_cast<float>(v);
        } else if (w == "nodash") {
            s.dash = false;
        } else if (w == "strike" && next && (words[i + 1] == "own" || words[i + 1] == "dive" ||
                                             words[i + 1] == "x" || words[i + 1] == "X")) {
            s.strike = words[i + 1] == "own"    ? StrikeMove::Own
                       : words[i + 1] == "dive" ? StrikeMove::Dive
                                                : StrikeMove::X;
            ++i;
        } else if (w == "dive" && next && words[i + 1] == "key" && i + 2 < count) {
            uint64_t key = 0;
            if (Hex(words[i + 2], &key) && key != 0) s.diveKey = key;
            i += 2;
        } else if (w == "tag" && next) {
            uint64_t tag = 0;
            if (Hex(words[i + 1], &tag)) s.tag = tag;
            ++i;
        } else if (w == "locomotion" && next) {
            mushinloco::Mode m;
            if (mushinloco::ParseMode(words[i + 1], &m)) s.loco = m;
            ++i;
        } else if (w == "kick" && next && (words[i + 1] == "l3" || words[i + 1] == "L3")) {
            s.l3Kick = true;
            ++i;
        } else if (w == "stance" && next && (words[i + 1] == "off" || words[i + 1] == "on")) {
            s.stance.on = words[i + 1] == "on";
            ++i;
        } else if (w == "stance" && next && (words[i + 1] == "hold" || words[i + 1] == "end") &&
                   i + 2 < count) {
            if (Number(words[i + 2], &v) && v >= mushinstance::kHoldLeast &&
                v <= mushinstance::kHoldMost) {
                (words[i + 1] == "hold" ? s.stance.holdMs : s.stance.endMs) =
                    static_cast<uint64_t>(v * 1000.0 + 0.5);
            }
            i += 2;
        } else if (w == "stance" && next && words[i + 1] == "upright" && i + 2 < count) {
            if (Number(words[i + 2], &v) && v <= mushinstance::kUprightMost) {
                s.stance.upright = static_cast<float>(v);
            }
            i += 2;
        } else if (w == "hilt" && next && words[i + 1] == "escape") {
            s.hiltEscape = true;
            ++i;
        } else if (w == "grip" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v >= mushingrip::kGripLeast && v <= mushingrip::kGripMost) {
                s.move.grip = static_cast<float>(v);
            }
        } else if (w == "turn" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v >= mushingrip::kTurnLeast && v <= mushingrip::kTurnMost) {
                s.move.turn = static_cast<float>(v);
            }
        } else if (w == "stop" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v <= mushingrip::kStopMost) s.move.stop = static_cast<float>(v);
        } else if (w == "top" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v >= mushingrip::kTopLeast && v <= mushingrip::kTopMost) {
                s.move.top = static_cast<float>(v);
            }
        }
    }
    return s;
}

// --- The kick: one code path for Mushin and the standoff ------------------------------------

// A firm push up on the left stick is a kick; it must come back under kKickRearm first for the
// next one to count (one push is one kick; a stick already pushed when it starts is none).
inline constexpr float kKickStick = 0.7f;
inline constexpr float kKickRearm = 0.3f;

struct Kicked {
    bool kicked = false;
    bool byStick = false;  // the push up (else L3)
};

// L3 going down, or the left stick going over kKickStick up after it was under kKickRearm.
// Call it every image, whatever else is true, so that the edges are kept.
// The kick is the left stick CLICK only (the owner, bout 155); the push up is kept behind this.
inline constexpr bool kStickKick = false;

class KickEdge {
public:
    Kicked Update(bool click, float stickUp) {
        Kicked k;
        const bool clicked = click && !clickWas_;
        clickWas_ = click;
        const bool pushed = stickUp >= kKickStick && stickArmed_;
        if (stickUp >= kKickStick) {
            stickArmed_ = false;
        } else if (stickUp < kKickRearm) {
            stickArmed_ = true;
        }
        k.kicked = clicked || pushed;
        k.byStick = pushed && !clicked;
        return k;
    }

private:
    bool clickWas_ = false;
    bool stickArmed_ = false;
};

// --- The focus: its lifetime, its cooldown, its Resolve -------------------------------------

// The strike's slow motion lasts this long after the strike is handed to the game (real ms),
// even past `time`: the dash and the cut play slowed, then time is the game's again.
inline constexpr uint64_t kAfterStrikeMs = 1500;
// Toggled on (the chain), the strike re-arms as soon as it is over, but never sooner than this.
inline constexpr uint64_t kRearmMs = 400;
// The settle (the owner, 2026-12-07, after four dashes in 1.3 s: "you jump around too fast to even
// react. It should be like you jump, you slice, you give it a second, you look to the next guy,
// and you slice"): once a strike is over, no new dash for `settle` s ("settle <s>", 0 to 5; swings
// meanwhile are the blade's own hits), and then only a new slice: the hand must first come under
// kRestHand (the last swing's follow-through and recoil never count).
inline constexpr float kRestHand = 120.0f;  // cm/s against his body: at rest
// Never longer than this (real ms), whatever happens.
inline constexpr uint64_t kCapMs = 65000;
// The draw-cut: the drawn blade in the right hand, the wrist this fast (cm/s), as the
// standoff's draw-cut (StandoffInput.h Hold).
inline constexpr float kStrikeHand = 300.0f;

enum class End : uint8_t {
    None, Timer, StrikeOver, Sheathed, Cutscene, Menu, Death, Off, Standoff, Cap, Kicked, Resolve,
    RaikenPose,    // Raiken (Raiken.h): the stance again
    RaikenWeapon,  // Raiken: a weapon in a hand
    StancePose,    // the stance again (MushinStance.h, the toggle)
};

inline const char* EndName(End e) {
    switch (e) {
        case End::None: return "none";
        case End::Timer: return "its time is up";
        case End::StrikeOver: return "the strike is over";
        case End::Sheathed: return "the sword was sheathed";
        case End::Cutscene: return "a cutscene";
        case End::Menu: return "a menu";
        case End::Death: return "Jin died";
        case End::Off: return "mushin.txt was removed";
        case End::Standoff: return "a challenge (its slow beats own the focus slot)";
        case End::Cap: return "the cap";
        case End::Kicked: return "kicked off (the toggle)";
        case End::Resolve: return "Resolve ran out";
        case End::RaikenPose: return "the Raiken stance again (the toggle)";
        case End::RaikenWeapon: return "a weapon in a hand (Raiken is for the fists)";
        case End::StancePose: return "the stance again (the toggle)";
    }
    return "?";
}

enum class Refuse : uint8_t { None, Cooldown, Resolve, Locked };

inline const char* RefuseName(Refuse r) {
    switch (r) {
        case Refuse::None: return "none";
        case Refuse::Cooldown: return "still cooling down";
        case Refuse::Resolve: return "not enough Resolve";
        case Refuse::Locked: return "locked until Jin's first challenge";
    }
    return "?";
}

// The drain of one focus (kDrainDefault): its time in real ms and its draw-cuts, owed in Resolve
// and taken in kSpendStep steps. Only spent while Resolve is known (none in a standoff or with
// infinite_resolve.txt); its tally (what it cost or would have) is kept either way, for the log.
class ResolveDrain {
public:
    void Begin(uint64_t now) {
        *this = ResolveDrain{};
        last_ = now;
    }
    // Each image of the focus: `struck` a draw-cut was handed on now, `known` Resolve can be
    // read, `have` what Jin has (before this image's spend). Returns the Resolve to take now;
    // `*empty` when it ran out (all he has left is taken).
    float Update(uint64_t now, bool struck, bool known, float have, const Settings& s,
                 bool* empty) {
        *empty = false;
        uint64_t gap = now > last_ ? now - last_ : 0;
        if (gap > kDrainGapMostMs) gap = kDrainGapMostMs;
        last_ = now;
        timeMs_ += gap;
        if (s.drain > 0.0f) {
            const double t = gap / 1000.0 / s.drain * rate_;
            byTime_ += t;
            owed_ += t;
        }
        if (struck) {
            ++swings_;
            if (s.swing > 0.0f) {
                bySwings_ += s.swing;
                owed_ += s.swing;
            }
            if (s.swingRate > 0.0f) rate_ *= 1.0 + s.swingRate / 100.0;
        }
        if (!known) {
            owed_ = 0.0;  // nothing to take: free
            return 0.0f;
        }
        float spend = 0.0f;
        if (owed_ >= kSpendStep) {
            const double steps = std::floor(owed_ / kSpendStep + 1e-6);
            spend = static_cast<float>(steps * kSpendStep);
            owed_ -= steps * kSpendStep;
            if (owed_ < 0.0) owed_ = 0.0;
        }
        const bool draining = s.drain > 0.0f || spend > 0.0f;
        if (draining && have - spend <= kResolveEmpty) {
            *empty = true;
            spend = have > 0.0f ? have : 0.0f;
            owed_ = 0.0;
        }
        return spend;
    }
    uint64_t timeMs() const { return timeMs_; }
    int swings() const { return swings_; }
    double byTime() const { return byTime_; }      // Resolve the time cost (or would have)
    double bySwings() const { return bySwings_; }  // ... and the draw-cuts
    double rate() const { return rate_; }          // the drain's factor now (swing_rate)

private:
    uint64_t last_ = 0;
    uint64_t timeMs_ = 0;
    int swings_ = 0;
    double byTime_ = 0.0;
    double bySwings_ = 0.0;
    double owed_ = 0.0;
    double rate_ = 1.0;
};

struct FocusInput {
    uint64_t now = 0;          // real ms
    bool on = false;           // mushin.txt
    bool scabbard = false;     // the left grip holds the scabbard
    bool stored = false;       // the sword is in the scabbard
    bool held = false;         // the sword is drawn, in the right hand
    // A blade in a hand, any of the weapon table's (JinArms.h StrikeReady): the draw-cut's blade
    // (docs/NO-KATANA.md). `held` alone still decides the sheathe that ends the focus.
    bool bladeInHand = false;
    float handSpeed = 0.0f;    // the right wrist, cm/s (large when it is not tracked)
    bool click = false;        // L3 down
    float stickUp = 0.0f;      // the left stick's push up
    bool cutscene = false;     // a scripted camera or a movie
    bool menu = false;         // the pause menu or the title
    bool dead = false;         // Jin has no health
    bool standoff = false;     // a challenge runs (ChallengeGame.h: its slow beats own the focus)
    bool resolveKnown = false; // Resolve can be read
    // The owner: on a new game, not before the first mission's flashback teaches the standoff.
    // Locked only after the intro battle is seen and before any standoff (CameraProbe.cpp).
    bool unlocked = true;
    float resolve = 0.0f;      // what Jin has
    bool struck = false;       // the strike was handed to the game this image
    // The strike is not over yet: the game's move still has Jin's body, its dive is still being
    // asked, or its late hit is still to come (realhit). The chain re-arms only after.
    bool strikeBusy = false;
    // Raiken (Raiken.h, docs/RAIKEN.md): the same focus begun by the fists' stance instead of the
    // kick. `raikenOn`: raiken.txt (and the game known); `raikenKick`: the stance was held this
    // image (RaikenGame.h TakeStance); `raikenCost`: its Ki (Ki.h Ability::Raiken: 1 once, no
    // drain); `weaponInHand`: a weapon in either hand (Raiken ends, and never begins).
    bool raikenOn = false;
    bool raikenKick = false;
    // Mushin's stance (MushinStance.h) was held its time this image (Mushin.cpp TakeStance): it
    // begins Mushin's own focus, and ends it while it runs.
    bool stance = false;
    float raikenCost = 1.0f;
    bool weaponInHand = false;
};

struct FocusOutput {
    bool started = false;      // the focus begins now: the hilt comes up, deep pulse
    bool byStick = false;
    Refuse refused = Refuse::None;  // a kick that did not start it: a light buzz
    uint64_t cooldownLeft = 0;      // with Refuse::Cooldown
    float spend = 0.0f;        // Resolve to take now
    End ended = End::None;     // the focus ends now, and why: a light tick
    bool drawCut = false;      // the draw-cut this image: the strike, if an enemy is in front
    float scale = 1.0f;        // the focus slot as wanted now
    bool rearmed = false;      // toggled on: the strike is ready again (the chain)
    // A draw-cut's speed now that is no dash (toggled on): in the settle (`settleLeft` ms to go)
    // or, after it, the last swing not yet come to rest (`followThrough`).
    bool settleRefused = false;
    uint64_t settleLeft = 0;
    bool followThrough = false;
    // The focus is Raiken's (begun by the stance): `started`, `ended`, `refused` and `spend` are
    // Raiken's then (its Ki row, its log, its banner).
    bool raiken = false;
    // The stance while Mushin's own (the kick's) focus runs: nothing changes (a light buzz).
    bool raikenBusy = false;
    bool byStance = false;     // `started` by the stance (MushinStance.h), not the kick
};

class Focus {
public:
    FocusOutput Update(const FocusInput& in, const Settings& s) {
        FocusOutput out;
        const Kicked kick = edge_.Update(in.click, mushin::kStickKick ? in.stickUp : 0.0f);
        out.raiken = raiken_;
        if (active_) {
            drawnSeen_ = drawnSeen_ || in.held;
            if (in.struck && !struckAt_) {
                struckAt_ = in.now;
            }
            End end = End::None;
            if (raiken_ ? !in.raikenOn : !in.on) end = End::Off;
            else if (in.dead) end = End::Death;
            else if (in.cutscene) end = End::Cutscene;
            else if (in.menu) end = End::Menu;
            else if (in.standoff) end = End::Standoff;
            else if (raiken_ && in.weaponInHand) end = End::RaikenWeapon;
            else if (raiken_ && in.raikenKick && in.now - startAt_ >= kToggleDebounceMs) end = End::RaikenPose;
            else if (!raiken_ && in.stance && in.now - startAt_ >= kToggleDebounceMs) end = End::StancePose;
            else if (drawnSeen_ && in.stored) end = End::Sheathed;  // the owner, bout 210: sheathing ends it
            // The kick that ends it needs the scabbard held too (the owner, 2026-12-06).
            else if (s.toggle && kick.kicked && in.scabbard && in.now - startAt_ >= kToggleDebounceMs) end = End::Kicked;
            else if (!s.toggle && struckAt_ && !in.strikeBusy && in.now - struckAt_ >= kAfterStrikeMs) end = End::StrikeOver;
            else if (!s.toggle && !struckAt_ && in.now - startAt_ >= s.timeMs) end = End::Timer;
            else if (!s.toggle && in.now - startAt_ >= kCapMs) end = End::Cap;
            // The drain (ResolveDrain): spent each image, and the focus ends when it runs out.
            bool empty = false;
            // Raiken: its cost once at the start, no drain (Ki.h Ability::Raiken).
            out.spend = raiken_ ? 0.0f
                                : drain_.Update(in.now, in.struck, in.resolveKnown, in.resolve, s, &empty);
            if (end == End::None && empty) end = End::Resolve;
            // The chain (the owner, bout 210): toggled on, the strike re-arms once it is over, so
            // the next draw-cut dashes to the next enemy. Over: the game's move and its late hit
            // are done (bout 210: the late hit came 2.4 s after the strike, so a re-arm at 1.5 s
            // could dash to him again), and at least kRearmMs since it went to the game. Not a
            // fixed 1.5 s: bout 212's chain waited on it ("should've been much smoother").
            // The settle (kSettleDefaultMs): from the moment the strike is over.
            if (struckAt_ && in.strikeBusy) overAt_ = 0;
            if (struckAt_ && !in.strikeBusy && !overAt_) overAt_ = in.now ? in.now : 1;
            if (end == End::None && s.toggle && struckAt_ && overAt_ &&
                in.now - struckAt_ >= kRearmMs && in.now - overAt_ >= s.settleMs) {
                struckAt_ = 0;
                overAt_ = 0;
                needRest_ = true;  // a new slice, not the last one's follow-through
                out.rearmed = true;
            }
            if (end != End::None) {
                active_ = false;
                out.ended = end;
                cooldownUntil_ = in.now + (s.toggle ? kToggleDebounceMs : s.cooldownMs);
            } else {
                if (needRest_ && in.handSpeed < kRestHand) needRest_ = false;
                if (!raiken_ && in.raikenKick) out.raikenBusy = true;
                // No draw-cut in Raiken's focus: its strikes are the fists' (RealHit's flurry).
                const bool fast = !raiken_ && (in.held || in.bladeInHand) && in.handSpeed >= kStrikeHand &&
                                  in.handSpeed < 1.0e8f;
                if (fast && !struckAt_ && !needRest_) {
                    out.drawCut = true;
                } else if (fast && s.toggle) {
                    out.settleRefused = true;
                    out.followThrough = !struckAt_;
                    out.settleLeft = struckAt_ ? SettleLeft(in.now, s.settleMs) : 0;
                }
            }
        // Only with the left grip on the scabbard (the owner, 2026-12-06: "it should only
        // activate when your hand is on the scabbard and you have grip being pressed"); L3
        // alone, the sword drawn, used to start it too.
        } else if (((kick.kicked && in.on && in.scabbard) || (in.stance && in.on) ||
                    (in.raikenKick && in.raikenOn && !in.weaponInHand)) &&
                   !in.standoff && !in.dead && !in.cutscene && !in.menu) {
            // The stance wins over a kick in the same image: the hands are at the ribs.
            const bool byRaiken = in.raikenKick && in.raikenOn && !in.weaponInHand;
            const float cost = byRaiken ? in.raikenCost : s.resolve;
            out.raiken = byRaiken;
            // The stance wins over a kick in the same image too (the hands are at the ribs).
            out.byStance = !byRaiken && in.stance && in.on;
            if (!in.unlocked) {
                out.refused = Refuse::Locked;
            } else if (in.now < cooldownUntil_) {
                out.refused = Refuse::Cooldown;
                out.cooldownLeft = cooldownUntil_ - in.now;
            } else if (in.resolveKnown && cost > 0.0f && in.resolve < cost) {
                out.refused = Refuse::Resolve;
            } else {
                active_ = true;
                raiken_ = byRaiken;
                drawnSeen_ = false;
                struckAt_ = 0;
                overAt_ = 0;
                needRest_ = false;  // the first entry: the draw itself is the slice
                startAt_ = in.now;
                out.started = true;
                out.byStick = kick.byStick;
                // "drain 0": the old cost, once; else the drain takes it as it runs. Raiken: its
                // cost once, always.
                out.spend = byRaiken ? (in.resolveKnown ? cost : 0.0f)
                                     : (in.resolveKnown && !(s.drain > 0.0f) ? s.resolve : 0.0f);
                drain_.Begin(in.now);
            }
        }
        if (!active_ && out.ended == End::None && !out.started) {
            raiken_ = false;
        }
        out.scale = active_ ? s.slow : 1.0f;
        return out;
    }

    bool active() const { return active_; }
    // The focus running now is Raiken's (begun by the stance).
    bool raiken() const { return active_ && raiken_; }
    // The strike may still come: the focus runs and nothing was handed to the game yet.
    bool strikeArmed() const { return active_ && !struckAt_; }
    uint64_t startedAt() const { return startAt_; }
    const ResolveDrain& drain() const { return drain_; }
    // A kick now would be Mushin's (the left stick click is not the test marker then).
    bool kickWouldCount(const FocusInput& in) const {
        // The sword in the scabbard or drawn (the owner, bout 160: Mushin in a fight).
        // The left hand on the scabbard, the katana drawn or not (bout 164: L3 alone fired it
        // by mistake; L3 is also the test mark).
        return in.on && in.scabbard && !active_ && !in.standoff;
    }

private:
    KickEdge edge_;
    ResolveDrain drain_;
    bool active_ = false;
    // ms of the settle left: all of it while the strike is still on.
    uint64_t SettleLeft(uint64_t now, uint64_t settleMs) const {
        if (!overAt_) return settleMs > kRearmMs ? settleMs : kRearmMs;
        const uint64_t a = now - overAt_ < settleMs ? settleMs - (now - overAt_) : 0;
        const uint64_t b = now - struckAt_ < kRearmMs ? kRearmMs - (now - struckAt_) : 0;
        return a > b ? a : b;
    }

    bool drawnSeen_ = false;
    bool raiken_ = false;     // this focus is Raiken's
    uint64_t overAt_ = 0;     // the strike was over (not busy) from then
    bool needRest_ = false;   // re-armed: the hand must come to rest before a new slice
    uint64_t struckAt_ = 0;
    uint64_t startAt_ = 0;
    uint64_t cooldownUntil_ = 0;
};

// --- The focus slot: one owner at a time ----------------------------------------------------
//
// The standoff's kick and Mushin are one ability: they share one of the game's clock slots,
// never the cutscene skip's. In a standoff the standoff owns it (its 6 s draw-cut window and
// its own scale); elsewhere Mushin.

enum class Owner : uint8_t { None, Standoff, Mushin };

inline const char* OwnerName(Owner o) {
    switch (o) {
        case Owner::None: return "nobody";
        case Owner::Standoff: return "the challenge";
        case Owner::Mushin: return kName;
    }
    return "?";
}

struct SlotWant {
    Owner owner = Owner::None;
    float scale = 1.0f;
};

inline SlotWant Arbitrate(float standoff, float mushin) {
    if (standoff < 1.0f) {
        return {Owner::Standoff, standoff};
    }
    if (mushin < 1.0f) {
        return {Owner::Mushin, mushin};
    }
    return {};
}

// The game's time scale (+0x149EE00) is the least of its slots under 1 (times those over 1),
// so with the focus slot at `focus` it reads `focus` with no slow motion of the game's own. The
// game's own (after a perfect parry or dodge, 0.1; a pause, 0) is a scale clearly under it.
// What BlockHit's counter window (SlowMotion.h) must see: the game's own, or 1.
inline float GameOwnScale(float read, float focus) {
    if (!(focus < 1.0f) || !std::isfinite(read)) {
        return read;
    }
    return read < focus - 0.02f ? read : 1.0f;
}

// The in-game VR menu's pause on the focus slot (CutsceneSkipGame.cpp): 0 stops the game's time,
// and with it the gameplay camera's posing; a page that keeps the play view (the samurai
// creator's preview) asks for a near stop instead. `keep` outside 0.001..0.25 is the full stop.
inline constexpr float kMenuKeepLeast = 0.001f, kMenuKeepMost = 0.25f;
inline float MenuPauseScale(float keep) {
    return keep >= kMenuKeepLeast && keep <= kMenuKeepMost ? keep : 0.0f;
}

// Whether the XR thread puts the menu's scale in the slot itself: the pause is on, the slot does
// not hold it yet, and the game's thread (which puts it at its next image) has not looked for
// `quietMs`: its camera stopped at 0, so it never will.
inline constexpr uint64_t kMenuQuietMs = 150;
inline bool MenuScaleFromHere(bool menuPause, float want, float applied, uint64_t quietMs) {
    return menuPause && want != applied && quietMs >= kMenuQuietMs;
}
// And the let-go: the pause is off, the slot still holds what the menu put there (`menuHolds`),
// and the game's thread has been quiet as long: its camera stopped at that 0, so it will not put
// the slot back itself (2026-12-16 09:28:13: Back, then Resume 0.9 s later, waited for a second
// of quiet that the XR thread never checked again; the view stood on the floating screen).
inline bool MenuReleaseFromHere(bool menuPause, bool menuHolds, uint64_t quietMs) {
    return !menuPause && menuHolds && quietMs >= kMenuQuietMs;
}

// The skip looks at 5, 3, 1; the focus at 3, 1, 5, never the other's.
inline constexpr int kFocusSlots[] = {3, 1, 5};
inline constexpr int kSkipSlots[] = {5, 3, 1};

// The first of `candidates` that the game does not use (exactly 1, no callback) and that is
// not `other` (the other user's slot), or -1. `scales`/`calls`: the game's slots, `count` many.
inline int PickFree(const float* scales, void* const* calls, int count, const int* candidates,
                    int n, int other) {
    for (int i = 0; i < n; ++i) {
        const int s = candidates[i];
        if (s != other && s >= 0 && s < count && scales[s] == 1.0f && calls[s] == nullptr) {
            return s;
        }
    }
    return -1;
}

// --- The dash's target ----------------------------------------------------------------------

struct Foe {
    float dx = 0.0f, dy = 0.0f;  // from Jin, cm
};

// The nearest of `foes` within `reach` and kConeCos of `heading` (radians), or -1. With no
// heading known, the nearest within reach.
inline constexpr float kConeCos = 0.70710678f;  // 45 degrees either side
inline int PickDashTarget(const Foe* foes, int n, bool headingKnown, float heading, float reach,
                          float* apart = nullptr) {
    const float fx = std::cos(heading), fy = std::sin(heading);
    int best = -1;
    float bestCm = reach;
    for (int i = 0; i < n; ++i) {
        const float cm = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
        if (!std::isfinite(cm) || cm > bestCm) {
            continue;
        }
        if (headingKnown && cm > 1.0f && (foes[i].dx * fx + foes[i].dy * fy) / cm < kConeCos) {
            continue;
        }
        best = i;
        bestCm = cm;
    }
    if (apart && best >= 0) {
        *apart = bestCm;
    }
    return best;
}

// The enemies this focus's strikes were meant to kill (the chain, the owner after bout 210):
// the next draw-cut never dashes to one of them, even while the game still lists him (his health
// above 0 until the strike's hit is made). Cleared as the focus begins.
class StruckList {
public:
    static constexpr int kMost = 16;
    void Clear() { n_ = 0; }
    void Add(uintptr_t who) {
        if (!who || Has(who)) return;
        if (n_ < kMost) {
            who_[n_++] = who;
        } else {
            for (int i = 1; i < kMost; ++i) who_[i - 1] = who_[i];  // the oldest goes
            who_[kMost - 1] = who;
        }
    }
    bool Has(uintptr_t who) const {
        for (int i = 0; i < n_; ++i) {
            if (who_[i] == who) return true;
        }
        return false;
    }
    int size() const { return n_; }

private:
    uintptr_t who_[kMost] = {};
    int n_ = 0;
};

// PickDashTarget over `foes` (and who each is), leaving out those in `struck`; -1 if none.
inline int PickNextDashTarget(const Foe* foes, const uintptr_t* who, int n, const StruckList& struck,
                              bool headingKnown, float heading, float reach,
                              float* apart = nullptr, int* skipped = nullptr) {
    constexpr int kMostFoes = 64;
    Foe left[kMostFoes];
    int index[kMostFoes];
    int m = 0, out = 0;
    for (int i = 0; i < n && m < kMostFoes; ++i) {
        if (struck.Has(who[i])) {
            ++out;
            continue;
        }
        left[m] = foes[i];
        index[m++] = i;
    }
    if (skipped) *skipped = out;
    const int pick = PickDashTarget(left, m, headingKnown, heading, reach, apart);
    return pick >= 0 ? index[pick] : -1;
}

// --- The first dash and a group (the owner, 2026-12-07) -------------------------------------
//
// "But account for enemies that are closely grouped together." The first dash of a focus reaches
// `reachFirst` (20 m) to close the distance; later ones `reach` (8 m). For the first:
//   - an enemy within kGroupCm of the way there, met before the target, is the edge of the
//     group: the dash goes to him instead (Edge), never through the group to the far one;
//   - a target beyond `reach` with another enemy within kGroupCm of him would land Jin inside
//     the group: the dash stops kStandoffCm short of him, with no hit (Short); the next
//     draw-cut, now within `reach`, is the strike.
// Within `reach` everything is as before (Normal).
inline constexpr float kGroupCm = 300.0f;
inline constexpr float kStandoffCm = 350.0f;

enum class DashKind : uint8_t { None, Normal, Edge, Short };

inline const char* DashKindName(DashKind k) {
    switch (k) {
        case DashKind::None: return "none";
        case DashKind::Normal: return "the strike";
        case DashKind::Edge: return "the strike on the group's edge (one on the way, met first)";
        case DashKind::Short: return "stops short of the group (no hit: closes the distance)";
    }
    return "?";
}

// The next dash (not the first) goes to the one the player LOOKS at (the owner, 2026-12-07: "you
// look to the next guy, and you slice"): within kGazeConeDeg of the head's heading and `reach`,
// the nearest to the gaze line; only with no one there, the nearest in front (PickDashTarget).
inline constexpr float kGazeConeDeg = 25.0f;

struct DashPlan {
    int pick = -1;               // into `foes`, or -1
    bool byGaze = false;         // a later dash: chosen by the gaze (else the nearest in front)
    float gazeOff = 0.0f;        // degrees off the gaze, with byGaze
    DashKind kind = DashKind::None;
    float apart = 0.0f;          // cm to him
    float stopAt = 0.0f;         // Short: cm from him where the dash stops
    int crowd = 0;               // others within kGroupCm of him
    int wanted = -1;             // the nearest in front before the group was seen (Edge's)
};

// Whether `o` lies within kGroupCm of the way from Jin (the origin) to `t`, met before Jin is
// at the strike's distance from `t`: how far along it (cm), or a negative.
inline float OnTheWay(const Foe& o, const Foe& t) {
    const float len = std::sqrt(t.dx * t.dx + t.dy * t.dy);
    if (!(len > 1.0f)) return -1.0f;
    const float along = (o.dx * t.dx + o.dy * t.dy) / len;
    if (!(along > 0.0f) || along >= len - owndash::kArrive) return -1.0f;
    const float side = std::fabs(o.dx * t.dy - o.dy * t.dx) / len;
    return side <= kGroupCm ? along : -1.0f;
}

inline int CrowdAround(const Foe* foes, const bool* skip, int n, int t) {
    int c = 0;
    for (int i = 0; i < n; ++i) {
        if (i == t || skip[i]) continue;
        const float dx = foes[i].dx - foes[t].dx, dy = foes[i].dy - foes[t].dy;
        if (dx * dx + dy * dy <= kGroupCm * kGroupCm) ++c;
    }
    return c;
}

// The dash for a draw-cut: `first` the first of this focus. Those in `struck` are left out.
inline DashPlan PlanDash(const Foe* foes, const uintptr_t* who, int n, const StruckList& struck,
                         bool headingKnown, float heading, float reach, float reachFirst,
                         bool first, int* skipped = nullptr) {
    DashPlan p;
    constexpr int kMostFoes = 64;
    if (n > kMostFoes) n = kMostFoes;
    bool skip[kMostFoes] = {};
    for (int i = 0; i < n; ++i) skip[i] = struck.Has(who[i]);
    const float longest = first && reachFirst > reach ? reachFirst : reach;
    if (!first && headingKnown) {
        const float fx = std::cos(heading), fy = std::sin(heading);
        const float cone = std::cos(kGazeConeDeg * 0.017453293f);
        int best = -1;
        float bestCos = -2.0f;
        for (int i = 0; i < n; ++i) {
            if (skip[i]) continue;
            const float cm = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
            if (!std::isfinite(cm) || cm > reach || !(cm > 1.0f)) continue;
            const float c = (foes[i].dx * fx + foes[i].dy * fy) / cm;
            if (c >= cone && c > bestCos) {
                bestCos = c;
                best = i;
            }
        }
        if (best >= 0) {
            if (skipped) {
                int out = 0;
                for (int i = 0; i < n; ++i) out += skip[i] ? 1 : 0;
                *skipped = out;
            }
            p.pick = best;
            p.apart = std::sqrt(foes[best].dx * foes[best].dx + foes[best].dy * foes[best].dy);
            p.kind = DashKind::Normal;
            p.byGaze = true;
            p.gazeOff = std::acos(bestCos > 1.0f ? 1.0f : bestCos) * 57.29578f;
            return p;
        }
    }
    float apart = 0.0f;
    int t = PickNextDashTarget(foes, who, n, struck, headingKnown, heading, longest, &apart,
                               skipped);
    if (t < 0) return p;
    p.pick = t;
    p.apart = apart;
    p.kind = DashKind::Normal;
    if (!first) return p;
    int edge = -1;
    float nearest = 1.0e9f;
    for (int i = 0; i < n; ++i) {
        if (i == t || skip[i]) continue;
        const float along = OnTheWay(foes[i], foes[t]);
        if (along >= 0.0f && along < nearest) {
            nearest = along;
            edge = i;
        }
    }
    if (edge >= 0) {
        p.wanted = t;
        t = edge;
        p.pick = t;
        p.apart = std::sqrt(foes[t].dx * foes[t].dx + foes[t].dy * foes[t].dy);
        p.kind = DashKind::Edge;
    }
    p.crowd = CrowdAround(foes, skip, n, t);
    if (p.crowd > 0 && p.apart > reach) {
        p.kind = DashKind::Short;
        p.stopAt = kStandoffCm;
    }
    return p;
}

// --- The kill effects of the mod's own strike (the owner, bout 227) ---------------------------
//
// "I didn't notice any difference with dismemberment, gashes, or blood ... double check that the
// code is actually doing something." Mushin's (and the standoff's) own dash hit went past the
// real hit's effects: no dismemberment, no gashes, and the death counted as the game's. Each one
// made now goes the real hit's way (RealHit ToDismember: dismember.txt, gash.txt, the death
// probe), as a cut along the dash at least kStrikeCutSpeed fast: a firm cut's power (over 1,
// DamagePower.h kCutFirm 2500), so a killing strike may cut a part off.
inline constexpr float kStrikeCutSpeed = 3000.0f;  // cm/s

struct KillEffects {
    bool route = false;     // to the real hit's effects (dismember, gash, the death's owner)
    bool kill = false;      // a killing cut (only that may dismember)
    float speed = 0.0f;     // the cut's speed, cm/s
    float move[3] = {};     // the cut's motion: along the dash, on the ground (0: not known)
    const char* why = "";
};

// `made`: the hit was made; `health` his before it, `amount` the hit's; `way` Jin to him on the
// ground (cm, any length); `tipSpeed` the blade's tip now (cm/s; a faster swing counts).
inline KillEffects PlanKillEffects(bool made, float health, float amount, const float way[2],
                                   float tipSpeed) {
    KillEffects k;
    if (!made) {
        k.why = "the hit failed";
        return k;
    }
    k.route = true;
    k.kill = !(health > amount);
    k.speed = std::isfinite(tipSpeed) && tipSpeed > kStrikeCutSpeed && tipSpeed < 1.0e5f
                  ? tipSpeed
                  : kStrikeCutSpeed;
    const float len = way && std::isfinite(way[0]) && std::isfinite(way[1])
                          ? std::sqrt(way[0] * way[0] + way[1] * way[1])
                          : 0.0f;
    if (len > 1.0e-3f) {
        k.move[0] = way[0] / len * k.speed;
        k.move[1] = way[1] / len * k.speed;
    }
    k.why = k.kill ? "a killing cut" : "not a kill: the gash only";
    return k;
}

// --- The strike's damage --------------------------------------------------------------------

struct StrikePlan {
    float amount = 0.0f;   // the strike's damage: the weapon's times `damage`
    bool kills = false;
    float lowerTo = 0.0f;  // his health just before X, so that X's own hit makes it `amount`
    float fallback = 0.0f; // the player's hit if X does not land (after the lowering)
};

// `plain`: the weapon's damage (the game's X does that much); `health`: his now.
inline StrikePlan PlanStrike(float plain, float health, float damage) {
    StrikePlan p;
    p.amount = plain * damage;
    p.kills = !(health > p.amount);
    // X's own hit takes `plain`: lowered so that it kills, or takes the rest of `amount`.
    p.lowerTo = p.kills ? plain * 0.5f : health - (p.amount - plain);
    if (p.lowerTo > health) {
        p.lowerTo = health;  // never raised
    }
    if (!(p.lowerTo > 0.0f)) {
        p.lowerTo = plain * 0.5f;
    }
    // After the lowering he has lowerTo: the fallback takes what X would have.
    p.fallback = p.kills ? (plain > p.lowerTo ? plain : p.lowerTo + 1.0f) : plain;
    return p;
}

// --- Cutting through guards (no_guard_cut.txt turns it off) ---------------------------------

enum class GuardCut : uint8_t { Kept, Cut, Mushin };

inline const char* GuardCutName(GuardCut g) {
    switch (g) {
        case GuardCut::Kept: return "his guard stops it";
        case GuardCut::Cut: return "it cuts through his guard (guard cut)";
        case GuardCut::Mushin: return "it cuts through his guard (Mushin)";
    }
    return "?";
}

// What happens to a real hit that an enemy's guard (his weapon, his shield, his guard window)
// would stop. The owner, 2026-12-04: "you can cut through the enemy's guard. This is a buff for
// Jin". In Mushin always, whatever the switch.
inline GuardCut DecideGuard(bool guardCutOn, bool mushinActive) {
    if (mushinActive) {
        return GuardCut::Mushin;
    }
    return guardCutOn ? GuardCut::Cut : GuardCut::Kept;
}

// The same with the swing's power (2026-12-15, enemy_guards.txt `cut`, EnemyGuard.h): the guard
// cut only for a swing of `cutPower` or more; a softer one is stopped by his guard. `cutPower` 0
// (or not a number): every swing, as above.
inline GuardCut DecideGuard(bool guardCutOn, bool mushinActive, float power, float cutPower) {
    const GuardCut g = DecideGuard(guardCutOn, mushinActive);
    if (g != GuardCut::Cut || !(cutPower > 0.0f)) {
        return g;
    }
    return power >= cutPower ? GuardCut::Cut : GuardCut::Kept;
}

// A real hit's damage in Mushin (not the strike): `damage` times, for every hit in the focus.
inline float FocusAmount(float amount, bool mushinActive, float damage) {
    return mushinActive ? amount * damage : amount;
}

// --- No game animation in the focus (after bout 220) ----------------------------------------
//
// The owner after bout 220 (2026-12-06): "When I was using the skill, it worked good, but the
// moment I went to attack the enemy, it kept trying to lock me in this blocking animation. So I
// think it's better if we just don't have animations and are just able to keep slicing through
// the enemy without getting locked into an animation or a finisher. And then it should be a lot
// better after that."
// In bout 220 every strike went to the game: the dive was asked and refused (reason 117), then X
// aimed at him, and the game's move ("finisher: START, the game has his body") held Jin 1.3 to
// 1.9 s a strike (20:58:19 to 20:58:33); each real swing in it was "the game's move is playing:
// no hit". Now nothing of the game's takes Jin's body while the focus runs: no game move (no
// dive, no X), no finisher or end of a downed enemy's suffering, no paired reaction (a deflect,
// a captured block, the game's own block of an enemy's attack: no LB for the game) and no
// killing swing handed to the game. Every swing that connects is the mod's own hit at Mushin's
// damage, on every enemy the blade passes through (SecondTarget.h: the blade itself cuts on). The
// draw-cut's dash stays, as the mod moving Jin (RoomMove.cpp's pull, StandoffDash.h DashPull):
// his body stays the player's, and the hit is made as he arrives (StepOwnDash). The slowed world,
// Jin's real speed and momentum and the wind are no animations and stay. "nodash" leaves the
// dash out; "strike dive" or "strike x" bring the game's move back for the strike.

// How the strike is made. `drawCut`: the draw-cut chose him for the dash (the blade has not
// touched him); else the blade's own hit is the strike.
enum class StrikeRoute : uint8_t {
    OwnHit,    // the mod's own hit on him, now (the blade's ray)
    OwnDash,   // the mod pulls Jin to him and makes its own hit as he arrives
    GameMove,  // the game's dive or X (strike dive|x, as until bout 220)
    None,      // nothing: a draw-cut with no dash
};

inline StrikeRoute RouteStrike(StrikeMove move, bool dash, bool drawCut) {
    if (move != StrikeMove::Own && dash) {
        return StrikeRoute::GameMove;
    }
    if (!drawCut) {
        return StrikeRoute::OwnHit;
    }
    return dash ? StrikeRoute::OwnDash : StrikeRoute::None;
}

inline const char* StrikeRouteName(StrikeRoute r) {
    switch (r) {
        case StrikeRoute::OwnHit: return "the mod's own hit, Jin keeps his body";
        case StrikeRoute::OwnDash: return "the mod's own dash and hit, Jin keeps his body";
        case StrikeRoute::GameMove: return "the game's move (strike dive|x)";
        case StrikeRoute::None: return "none";
    }
    return "?";
}

// The mod's dash (StrikeRoute::OwnDash), as the standoff's dash chain (StandoffDash.h): Jin
// alone is pulled to him (DashPull: most of 8 m in about 0.35 s), the hit is made as they are
// kOwnDashArrive apart on the ground, or at kOwnDashHitMs at the latest (a ray from Jin's chest
// to his, from wherever he is); the pull lets go as the hit is made, and the strike is missed if
// no hit could be made by kOwnDashMs (something stayed in between).
// One dash for Mushin and the standoff (OwnDash.h, 2026-12-06): these are its names here.
inline constexpr float kOwnDashArrive = owndash::kArrive;  // cm on the ground
inline constexpr uint64_t kOwnDashHitMs = owndash::kHitMs;
inline constexpr uint64_t kOwnDashMs = owndash::kMissMs;

using OwnDashStep = owndash::Step;

// `apart`: cm on the ground between them (negative: not known); `sinceMs` since the draw-cut.
inline OwnDashStep StepOwnDash(float apart, uint64_t sinceMs) {
    return owndash::StepAt(apart, sinceMs);
}

// A real hit's damage in the focus, the strike's and every other's: the strike's (`damage` times
// the weapon's `plain`, PlanStrike), or `damage` times the hit's own `amount` (by how hard and
// where it landed) if that is more. A kill whenever it suffices: an amount of exactly his
// `health` is raised past it.
inline float MushinHitAmount(float amount, float plain, float health, float damage) {
    const float focus = amount * damage;
    const float strike = plain * damage;
    float a = focus > strike ? focus : strike;
    if (!std::isfinite(a)) {
        a = std::isfinite(strike) ? strike : 0.0f;
    }
    if (std::isfinite(health) && health > 0.0f && !(a > health) && !(a < health)) {
        a = health + 1.0f;
    }
    return a;
}

// --- Jin at real speed in the focus (docs/MUSHIN.md "Jin at real speed") ---------------------
//
// The game has a time dilation per character (+0x9A9080 adds one, +0x9A9580 takes it away by
// its id; the game's own hit-stop puts 0.2 on both fighters of a hit): his animation's time step
// and his moves are multiplied by it, on top of the world's clock. In the focus Jin gets the
// inverse of the focus slot's scale, so he moves at his normal real speed in the slowed world.

// The factor for Jin while the focus slot holds `scale`: scale^-share (1/scale with the whole
// share), never under 1 or over kJinMostFactor; 1 when nothing is slowed.
inline float JinFactor(float scale, float share) {
    if (!std::isfinite(scale) || !(scale > 0.0f) || !(scale < 1.0f) || !std::isfinite(share) ||
        !(share > 0.0f)) {
        return 1.0f;
    }
    const float f = std::pow(scale, -(share > 1.0f ? 1.0f : share));
    if (!std::isfinite(f) || f <= 1.0f) {
        return 1.0f;
    }
    return f > kJinMostFactor ? kJinMostFactor : f;
}

// How much longer than at normal speed one of Jin's moves takes in real time while the focus
// slot holds `scale` and he escapes `share` of it (JinFactor): 1 at his real speed (the default),
// 1/scale with "jin 0". The game's moves (GameMove.h) stretch their real-ms times by it.
inline float MoveStretch(float scale, float share) {
    if (!std::isfinite(scale) || !(scale > 0.0f) || !(scale < 1.0f)) {
        return 1.0f;
    }
    const float s = 1.0f / (scale * JinFactor(scale, share));
    if (!std::isfinite(s) || s <= 1.0f) {
        return 1.0f;
    }
    return s > kJinMostFactor ? kJinMostFactor : s;
}

// What to do with Jin's dilation this frame (the game's thread). `held`: the mod has one on him
// (`heldJin`, factor `heldFactor`); `present`: its id is still in that Jin's own list (the game
// clears every dilation on a load, so it may be gone); `renew`: it is due to be made again (each
// lasts a short while by itself, so a mod that stops calling leaves Jin at 1 soon). In this
// order: forget it (not ours to take away any more: another Jin, or the game took it), take it
// away (the focus ended, its scale changed, or a renewal), add one (`want` over 1).
struct JinStep {
    bool forget = false;
    bool remove = false;
    bool add = false;
};

inline bool SameFactor(float a, float b) { return std::fabs(a - b) <= 1e-3f * (a > b ? a : b); }

inline JinStep PlanJin(float want, uintptr_t jin, bool held, uintptr_t heldJin, bool present,
                       float heldFactor, bool renew) {
    JinStep step;
    bool keep = false;
    if (held) {
        if (heldJin != jin || !present) {
            step.forget = true;
        } else if (want > 1.0f && SameFactor(want, heldFactor) && !renew) {
            keep = true;
        } else {
            step.remove = true;
        }
    }
    step.add = !keep && jin != 0 && want > 1.0f;
    return step;
}

// --- The effects: lightning on a dash strike -------------------------------------------------

// The `n`-th dash strike (from 1) may call lightning on the enemy it hit: every `every`-th, when
// `roll` (0 to 1) is under `chance`.
inline bool LightningRoll(int n, int every, float roll, float chance) {
    return every > 0 && n > 0 && n % every == 0 && roll < chance;
}

}  // namespace tsv::mushin
