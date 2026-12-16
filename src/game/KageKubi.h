#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "game/Mushin.h"

// Kage-Kubi (影首, "Shadow Head"), Jin's second ability (docs/KAGE-KUBI.md, the owner's design of
// 2026-12-06). Pure logic, no game code, tested in tests/kage_kubi_selftest.cpp; KageKubiGame.cpp
// and RealHit.cpp tie it to the game.
//
// > "A skill that you activate by holding the Tanto and clicking RS for something that blinks
// > you to the closest enemy and cuts their head off with that elite enemy animation."
// > "It should also drop smoke on the decapitated enemy so it can start an assassination chain."
//
// The trigger: the tanto in Jin's right hand (or at his hip, `autodraw`: snatched into the hand
// in the blink) and a tap of the right stick click with an enemy targeted (R3Tap.h decides each
// tap; no target, and it is the crouch's). The target: the nearest enemy in front within
// `range` (Mushin's pick, the census and every enemy near, AllFoes.h). Refused with no enemy,
// in a cutscene or a menu, on the horse, downed or dead, while a game move or a standoff has
// Jin, while it cools down, and without the Resolve it costs (when Resolve can be read).
// The blink: the headset goes black (`fade`), Jin is pulled to him at the dash's speed
// (roommove::SetDash, the standoff chain's and Mushin's mover) while it is dark, and the view
// comes back with Jin in front of him; then the pair: the game's own move on him (Pair).
// The smoke: once he is dead, the game's own smoke bomb is dropped on him (the quick-fire tool
// and RB, as the torso gadgets throw it, its flight turned onto him), and for `smoke time` the
// enemies near it may be assassinated with the tanto and Kage-Kubi cools down in `chain` only.
namespace tsv::kagekubi {

// The ability's one name, for the log, the settings and the docs.
inline constexpr const char* kName = "Kage-Kubi";

// --- Settings (kage_kubi.txt, a development switch: on with no file) ------------------------

inline constexpr float kRangeDefault = 800.0f;  // cm: "about 8 m"
inline constexpr float kRangeLeast = 200.0f;
inline constexpr float kRangeMost = 1500.0f;
inline constexpr uint64_t kCooldownDefaultMs = 0;  // none (2026-12-11: Ki is the only limiter)
inline constexpr uint64_t kCooldownMostMs = 120000;
inline constexpr float kCostDefault = 1.0f;  // the game's Resolve unit (free while not known)
inline constexpr float kCostMost = 10.0f;
// The black-out: in over kFadeOutMs, held `fade` (long enough for an 8 m pull at the dash's
// speed, StandoffDash.h kDashFastest), back over kFadeInMs. 0 turns it off.
// 2026-12-10, the owner: "The blink should be instant": the pull is the blink's own (kBlinkSpeed,
// 8 m in about 0.1 s), so the black-out is short too.
inline constexpr uint64_t kFadeDefaultMs = 150;
inline constexpr uint64_t kFadeMostMs = 1500;
inline constexpr uint64_t kFadeOutMs = 40;
inline constexpr uint64_t kFadeInMs = 150;
// The blink's pull (OwnDash.h DashPull with these): at most `blink speed` (m/s), most of the gap
// closed in kBlinkPullTime. The dash's own is 22 m/s and 0.05 s.
inline constexpr float kBlinkSpeedDefault = 8000.0f;  // cm/s
inline constexpr float kBlinkSpeedLeast = 2000.0f;
inline constexpr float kBlinkSpeedMost = 20000.0f;
inline constexpr float kBlinkPullTime = 0.012f;  // s
// The slowdown (2026-12-10, the owner: "when you do this R3 click, you should get 3 seconds of
// time slowdown so that you can aim your hit and hit it. And that way it drops smoke in slow
// motion"): the world at `slow` from the tap for `slow_time`, Jin at his real speed (Mushin's
// jin layer, the focus slot), then eased back over kSlowEaseMs. `slow 1` or `slow_time 0`: none.
inline constexpr float kSlowDefault = 0.1f;
inline constexpr float kSlowLeast = 0.05f;
inline constexpr uint64_t kSlowTimeDefaultMs = 3000;
inline constexpr uint64_t kSlowTimeMostMs = 10000;
inline constexpr uint64_t kSlowEaseMs = 500;
// The smoke chain: the smoke counts as live this long after it is dropped (the game's smoke
// cloud lasts about that), within `smoke radius` of where it was dropped; meanwhile the next
// Kage-Kubi waits `chain` instead of `cooldown`.
inline constexpr uint64_t kChainDefaultMs = 1500;
inline constexpr uint64_t kSmokeDefaultMs = 10000;
inline constexpr uint64_t kSmokeMostMs = 60000;
inline constexpr float kSmokeRadiusDefault = 400.0f;  // cm
inline constexpr float kSmokeRadiusLeast = 100.0f;
inline constexpr float kSmokeRadiusMost = 1500.0f;

// The tanto at the hip (2026-12-10, the owner: "I was in range of plenty of enemies and I didn't
// teleport"): the tap is Kage-Kubi's with the tanto in the right hand OR in its sheath at the
// hip (`autodraw`), and then the tanto is snatched into the right hand during the blink, as soon
// as the right grip is down (within kAutoDrawMs of the start). `autodraw 0`: only in the hand.
inline constexpr uint64_t kAutoDrawMs = 2000;

// The smoke assassinations (2026-12-10, the owner: "it should teleport, assassinate the first
// person it targets, and then when it drops a smoke bomb, that's when you would do VR
// assassinations"): while Kage-Kubi's smoke lives, an enemy standing in it is blinded, and the
// player's own stab of the tanto (or the katana, `smoke katana 1`) at his neck (any side) or into
// his back (Jin behind him, the blade into his torso) kills him at once: the mod's killing hit
// through his guard, no game move (Jin's body and the blade stay the player's). One after the
// other, as long as the smoke lives (the chain).
enum class SmokeKill : uint8_t { Off, Neck, Back, Both };
inline constexpr float kSmokeNeckDefault = 30.0f;   // cm from his neck to where the blade met him
inline constexpr float kSmokeNeckLeast = 5.0f;
inline constexpr float kSmokeNeckMost = 60.0f;
inline constexpr float kSmokeConeDefault = 80.0f;   // degrees round from the middle of his back
inline constexpr float kSmokeConeLeast = 10.0f;
inline constexpr float kSmokeConeMost = 180.0f;
inline constexpr float kBackLow = 80.0f;    // cm over his feet: his back, hips to shoulders
inline constexpr float kBackHigh = 175.0f;

inline const char* SmokeKillName(SmokeKill k) {
    switch (k) {
        case SmokeKill::Off: return "off";
        case SmokeKill::Neck: return "the neck";
        case SmokeKill::Back: return "the back";
        case SmokeKill::Both: return "the neck or the back";
    }
    return "?";
}

// What the cut is (docs/KAGE-KUBI.md "The cut").
//   Stab (the default, after bout 213): no game move, so the tanto stays in the player's hand.
//     On arrival the player's own tanto stab on him (his health falls) is the cut, or at
//     kStabMs at the latest the mod's own: a killing hit through RealHit's hit path (through
//     his guard), so his death reaction is the game's own hit-death.
//   Assassinate: the game's tanto assassination on him (GameMove.h Kind::Assassination, the
//     tanto's own button aimed at him): an experiment on aware enemies; the game takes the
//     tanto for its move.
//   Finisher, Heavy: X or Y aimed at him (+0x530) with his health lowered (the first build).
//     Bout 213: the game's X took the tanto into its sheath ("smacked into holster") and did
//     not land. Kept only to compare.
// Whatever the cut, he dies: if he still lives after it, the mod's killing hit (kRetryMs).
enum class Pair : uint8_t { Stab, Assassinate, Finisher, Heavy };

inline const char* PairName(Pair p) {
    switch (p) {
        case Pair::Stab: return "tanto stab";
        case Pair::Assassinate: return "assassination";
        case Pair::Finisher: return "finisher";
        case Pair::Heavy: return "heavy";
    }
    return "?";
}

// Whether the cut is one of the game's moves (Jin's body and the tanto are the game's then).
inline bool GameMovePair(Pair p) { return p != Pair::Stab; }

// The head (docs/KAGE-KUBI.md "The animation"): the game decides in its scripts whether a kill
// dismembers, so at the kill the mod may call the game's own dismemberment natives on him
// (SETUP_DISMEMBERMENT +0x6A1010, DISMEMBER +0x68F3D0, flung off with joint -1). Which of his
// fragment rows ([person+0x28]+0x398, 16 bytes {key, data}) is the head is not known yet: the
// rows are always logged at the kill, and `head key <hex>` (that row, when he has it) or
// `head row <n>` (his n-th row, an experiment) cut it. Off by default: only the log.
enum class Head : uint8_t { Off, Key, Row };
inline constexpr int kMostRows = 32;

struct Settings {
    bool on = false;  // off until it has its animation (2026-12-06): the file turns it on, "off" in it off
    float range = kRangeDefault;
    uint64_t cooldownMs = kCooldownDefaultMs;
    float cost = kCostDefault;
    uint64_t fadeMs = kFadeDefaultMs;
    Pair pair = Pair::Stab;
    bool smoke = true;       // "smoke 0" drops none
    bool smokeCost = false;   // "smoke cost 1": the dropped smoke bomb is one of Jin's
    uint64_t chainMs = kChainDefaultMs;
    uint64_t smokeMs = kSmokeDefaultMs;
    float smokeRadius = kSmokeRadiusDefault;
    Head head = Head::Off;
    uint64_t headKey = 0;
    int headRow = 0;
    bool autoDraw = true;     // "autodraw 0": the tanto must be in the hand already
    SmokeKill smokeKill = SmokeKill::Both;
    bool smokeKatana = true;  // "smoke katana 0": only the tanto assassinates in the smoke
    float smokeNeck = kSmokeNeckDefault;
    float smokeCone = kSmokeConeDefault;
    float blinkSpeed = kBlinkSpeedDefault;
    float slow = kSlowDefault;            // the world's scale in the slowdown (1: none)
    uint64_t slowMs = kSlowTimeDefaultMs;  // how long, from the tap
    // `aware 1`: any enemy in front may be the target, aware of Jin or not (the gate before
    // 2026-12-16). By default only an unaware one, or one in Kage-Kubi's own live smoke (Eligible).
    bool awareOk = false;
};

// Whether the tap slows the world.
inline bool Slows(const Settings& s) { return s.slow < 1.0f && s.slowMs > 0; }

// The world's scale `ms` after the tap: `slow` through `slow_time`, then back to 1 over
// kSlowEaseMs; 1 with no slowdown.
inline float SlowScale(uint64_t ms, const Settings& s) {
    if (!Slows(s)) return 1.0f;
    if (ms < s.slowMs) return s.slow;
    const uint64_t eased = ms - s.slowMs;
    if (eased >= kSlowEaseMs) return 1.0f;
    const float t = static_cast<float>(eased) / static_cast<float>(kSlowEaseMs);
    return s.slow + (1.0f - s.slow) * t;
}

// The slowdown's whole length (the hold and the ease), 0 with none.
inline uint64_t SlowAllMs(const Settings& s) { return Slows(s) ? s.slowMs + kSlowEaseMs : 0; }

// Which of his `n` fragment rows (their keys) the head cut takes, or -1: none asked, or he has
// no such row.
inline int PickHeadRow(const uint64_t* keys, int n, const Settings& s) {
    if (n <= 0 || n > kMostRows) return -1;
    if (s.head == Head::Row) return s.headRow < n ? s.headRow : -1;
    if (s.head == Head::Key) {
        for (int i = 0; i < n; ++i) {
            if (keys[i] == s.headKey && s.headKey != 0) return i;
        }
    }
    return -1;
}

// Words on any line: "off", "range 8" (m), "cooldown 8" (s), "cost 1" (Resolve), "fade 0.35"
// (s, 0 none), "pair finisher|heavy", "smoke 0|1", "smoke cost 0|1", "smoke time 10" (s),
// "smoke radius 4" (m), "chain 1.5" (s), "head key <hex>", "head row <n>", "head off",
// "autodraw 0|1", "smoke kill neck|back|both|off", "smoke katana 0|1", "smoke neck 30" (cm),
// "smoke cone 80" (deg), "blink speed 80" (m/s), "slow 0.1" (the world's scale, 1 none),
// "slow_time 3" (s, 0 none), "aware 0|1" (1: aware targets too). A number out of range leaves
// the default.
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    if (!exists) {
        return s;
    }
    s.on = true;  // the file is there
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
        double v = 0.0;
        if (w == "off") {
            s.on = false;
        } else if (w == "on") {
            s.on = true;
        } else if (w == "range" && next && mushin::Number(words[i + 1], &v)) {
            ++i;
            if (v * 100.0 >= kRangeLeast && v * 100.0 <= kRangeMost) {
                s.range = static_cast<float>(v * 100.0);
            }
        } else if (w == "cooldown" && next && mushin::Number(words[i + 1], &v)) {
            ++i;
            if (v * 1000.0 <= kCooldownMostMs) s.cooldownMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
        } else if (w == "cost" && next && mushin::Number(words[i + 1], &v)) {
            ++i;
            if (v <= kCostMost) s.cost = static_cast<float>(v);
        } else if (w == "fade" && next && mushin::Number(words[i + 1], &v)) {
            ++i;
            if (v * 1000.0 <= kFadeMostMs) s.fadeMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
        } else if (w == "pair" && next) {
            ++i;
            if (words[i] == "stab") s.pair = Pair::Stab;
            if (words[i] == "assassinate") s.pair = Pair::Assassinate;
            if (words[i] == "finisher") s.pair = Pair::Finisher;
            if (words[i] == "heavy") s.pair = Pair::Heavy;
        } else if (w == "chain" && next && mushin::Number(words[i + 1], &v)) {
            ++i;
            if (v * 1000.0 <= kCooldownMostMs) s.chainMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
        } else if (w == "smoke" && next && words[i + 1] == "cost" && i + 2 < count) {
            if (words[i + 2] == "0" || words[i + 2] == "1") s.smokeCost = words[i + 2] == "1";
            i += 2;
        } else if (w == "smoke" && next && words[i + 1] == "time" && i + 2 < count) {
            if (mushin::Number(words[i + 2], &v) && v * 1000.0 <= kSmokeMostMs) {
                s.smokeMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
            }
            i += 2;
        } else if (w == "smoke" && next && words[i + 1] == "radius" && i + 2 < count) {
            if (mushin::Number(words[i + 2], &v) && v * 100.0 >= kSmokeRadiusLeast &&
                v * 100.0 <= kSmokeRadiusMost) {
                s.smokeRadius = static_cast<float>(v * 100.0);
            }
            i += 2;
        } else if (w == "head" && next && words[i + 1] == "off") {
            s.head = Head::Off;
            ++i;
        } else if (w == "head" && next && words[i + 1] == "key" && i + 2 < count) {
            uint64_t key = 0;
            if (mushin::Hex(words[i + 2], &key) && key != 0) {
                s.head = Head::Key;
                s.headKey = key;
            }
            i += 2;
        } else if (w == "head" && next && words[i + 1] == "row" && i + 2 < count) {
            if (mushin::Number(words[i + 2], &v) && v < kMostRows && v == std::floor(v)) {
                s.head = Head::Row;
                s.headRow = static_cast<int>(v);
            }
            i += 2;
        } else if (w == "blink" && next && words[i + 1] == "speed" && i + 2 < count) {
            if (mushin::Number(words[i + 2], &v) && v * 100.0 >= kBlinkSpeedLeast &&
                v * 100.0 <= kBlinkSpeedMost) {
                s.blinkSpeed = static_cast<float>(v * 100.0);
            }
            i += 2;
        } else if (w == "slow" && next && mushin::Number(words[i + 1], &v)) {
            ++i;
            if (v >= kSlowLeast && v <= 1.0) s.slow = static_cast<float>(v);
        } else if ((w == "slow_time" || w == "slowtime") && next && mushin::Number(words[i + 1], &v)) {
            ++i;
            if (v >= 0.0 && v * 1000.0 <= kSlowTimeMostMs) s.slowMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
        } else if (w == "aware" && next && (words[i + 1] == "0" || words[i + 1] == "1")) {
            s.awareOk = words[i + 1] == "1";
            ++i;
        } else if (w == "autodraw" && next && (words[i + 1] == "0" || words[i + 1] == "1")) {
            s.autoDraw = words[i + 1] == "1";
            ++i;
        } else if (w == "smoke" && next && words[i + 1] == "kill" && i + 2 < count) {
            const std::string& k = words[i + 2];
            if (k == "off") s.smokeKill = SmokeKill::Off;
            if (k == "neck") s.smokeKill = SmokeKill::Neck;
            if (k == "back") s.smokeKill = SmokeKill::Back;
            if (k == "both") s.smokeKill = SmokeKill::Both;
            i += 2;
        } else if (w == "smoke" && next && words[i + 1] == "katana" && i + 2 < count) {
            if (words[i + 2] == "0" || words[i + 2] == "1") s.smokeKatana = words[i + 2] == "1";
            i += 2;
        } else if (w == "smoke" && next && words[i + 1] == "neck" && i + 2 < count) {
            if (mushin::Number(words[i + 2], &v) && v >= kSmokeNeckLeast && v <= kSmokeNeckMost) {
                s.smokeNeck = static_cast<float>(v);
            }
            i += 2;
        } else if (w == "smoke" && next && words[i + 1] == "cone" && i + 2 < count) {
            if (mushin::Number(words[i + 2], &v) && v >= kSmokeConeLeast && v <= kSmokeConeMost) {
                s.smokeCone = static_cast<float>(v);
            }
            i += 2;
        } else if (w == "smoke" && next && (words[i + 1] == "0" || words[i + 1] == "1")) {
            s.smoke = words[i + 1] == "1";
            ++i;
        }
    }
    return s;
}

// --- The trigger ------------------------------------------------------------------------------

// Whether a tap of the right stick click may be Kage-Kubi's: the switch on and the tanto in Jin's
// right hand, or at his hip with `autodraw`. Whether it is then decided by the pose job, which
// picks the target (R3Tap.h): no target, and the tap is the crouch's after all.
inline bool TakesClick(bool on, bool tantoHeld, bool tantoAtHip = false, bool autoDraw = false) {
    return on && (tantoHeld || (tantoAtHip && autoDraw));
}

// --- Refusals ---------------------------------------------------------------------------------

enum class Refuse : uint8_t {
    None,
    Off,
    NotReady,  // the game's code was not as expected (byte checks): never
    NoTanto,   // the tanto left the hand between the click and the check
    Dead,
    Downed,
    Cutscene,
    Menu,
    Mounted,
    Standoff,  // a standoff, its dash chain, or Mushin's focus has Jin
    Busy,      // a game move (a finisher, an assassination, a Kage-Kubi) has Jin's body
    Cooldown,
    Resolve,
    NoEnemy,
    Seen,      // enemies in front within range, but every one is aware of Jin (in a fight with
               // him) and none is in Kage-Kubi's live smoke (Eligible)
};

inline const char* RefuseName(Refuse r) {
    switch (r) {
        case Refuse::None: return "none";
        case Refuse::Off: return "kage_kubi.txt says off";
        case Refuse::NotReady: return "the game's code is not as expected";
        case Refuse::NoTanto: return "the tanto is neither in the hand nor at the hip";
        case Refuse::Dead: return "Jin is dead";
        case Refuse::Downed: return "Jin is downed";
        case Refuse::Cutscene: return "a cutscene";
        case Refuse::Menu: return "a menu";
        case Refuse::Mounted: return "on the horse (or his mount cannot be read)";
        case Refuse::Standoff: return "a standoff or Mushin has Jin";
        case Refuse::Busy: return "a game move has Jin";
        case Refuse::Cooldown: return "still cooling down";
        case Refuse::Resolve: return "not enough Resolve";
        case Refuse::NoEnemy: return "no enemy in front within range";
        case Refuse::Seen: return "every enemy in front is aware of Jin (in a fight), none in the smoke";
    }
    return "?";
}

struct Situation {
    uint64_t now = 0;
    bool ready = true;  // the game's code checked
    bool tantoHeld = false;
    bool dead = false;
    bool downed = false;
    bool cutscene = false;
    bool menu = false;
    bool mounted = false;
    bool standoff = false;
    bool busy = false;
    bool resolveKnown = false;
    float resolve = 0.0f;
};

// --- The smoke chain --------------------------------------------------------------------------

struct Smoke {
    uint64_t at = 0;  // when it was dropped (0: never)
    bool placeKnown = false;
    float place[3] = {};  // where (cm, the world)
};

// Whether the smoke dropped at `smoke.at` still counts at `now`.
inline bool SmokeLive(const Smoke& smoke, uint64_t now, const Settings& s) {
    return smoke.at != 0 && now >= smoke.at && now - smoke.at < s.smokeMs;
}

// Whether `at` is in the live smoke: within `smoke radius` of it on the flat, and 3 m up or down.
inline bool InSmoke(const Smoke& smoke, uint64_t now, const Settings& s, const float at[3]) {
    if (!SmokeLive(smoke, now, s) || !smoke.placeKnown) {
        return false;
    }
    const float dx = at[0] - smoke.place[0], dy = at[1] - smoke.place[1];
    const float dz = at[2] - smoke.place[2];
    const float flat = std::sqrt(dx * dx + dy * dy);
    return std::isfinite(flat) && flat <= s.smokeRadius && std::fabs(dz) <= 300.0f;
}

// The wait after a Kage-Kubi: `chain` while its smoke is live (the next blink from the smoke),
// `cooldown` otherwise; never longer than the cooldown.
inline uint64_t CooldownMs(const Smoke& smoke, uint64_t now, const Settings& s) {
    if (SmokeLive(smoke, now, s)) {
        return s.chainMs < s.cooldownMs ? s.chainMs : s.cooldownMs;
    }
    return s.cooldownMs;
}

// --- The proper conditions (2026-12-16) -------------------------------------------------------
//
// The owner, 2026-12-14: "Kage-Kubi can be done whenever. It should be gated to its proper
// conditions." Kage-Kubi is a shadow kill: the tanto's assassination with a blink. The design
// (2026-12-06): it "starts an assassination chain" with its smoke, and the game's own rule for an
// assassination is the stealth check (+0x8E8E90, docs/KAGE-KUBI.md "The aware enemies in the
// smoke"): the target unaware of Jin, or Jin vanished in smoke. Until then any enemy in front
// within range was taken, in the middle of an open fight too, so with Ki full it went whenever.
// Now the target must be:
//   - unaware of Jin: no list of the mod has him in a fight with Jin (debugtools::InFight, the
//     tanto's assassination's own rule, Tanto.h), or
//   - inside Kage-Kubi's own live smoke (InSmoke): blinded, as the game's smoke takes the aware
//     (the chain: blink, cut, smoke, blink again, the owner's "assassination chain").
// `aware 1` in kage_kubi.txt takes the aware ones too (the gate before).
inline bool Eligible(bool aware, bool inSmoke, const Settings& s) {
    return s.awareOk || !aware || inSmoke;
}

// The gate: the click's refusal, in order (the first that applies), or None.
class Gate {
public:
    Refuse Check(const Situation& in, const Settings& s, uint64_t* left = nullptr) const {
        if (left) *left = 0;
        if (!s.on) return Refuse::Off;
        if (!in.ready) return Refuse::NotReady;
        if (!in.tantoHeld) return Refuse::NoTanto;
        if (in.dead) return Refuse::Dead;
        if (in.downed) return Refuse::Downed;
        if (in.cutscene) return Refuse::Cutscene;
        if (in.menu) return Refuse::Menu;
        if (in.mounted) return Refuse::Mounted;
        if (in.standoff) return Refuse::Standoff;
        if (in.busy || running_) return Refuse::Busy;
        if (last_ != 0) {
            const uint64_t wait = CooldownMs(smoke_, in.now, s);
            if (in.now < last_ + wait) {
                if (left) *left = last_ + wait - in.now;
                return Refuse::Cooldown;
            }
        }
        if (in.resolveKnown && s.cost > 0.0f && in.resolve + 1e-3f < s.cost) {
            return Refuse::Resolve;
        }
        return Refuse::None;
    }

    // A Kage-Kubi began (the cooldown counts from here) and runs until Finished.
    void Started(uint64_t now) {
        last_ = now;
        running_ = true;
    }
    void Finished() { running_ = false; }
    bool running() const { return running_; }
    uint64_t lastAt() const { return last_; }

    void SmokeDropped(uint64_t now, const float* place) {
        smoke_.at = now ? now : 1;
        smoke_.placeKnown = place != nullptr;
        for (int k = 0; k < 3; ++k) smoke_.place[k] = place ? place[k] : 0.0f;
    }
    const Smoke& smoke() const { return smoke_; }

private:
    uint64_t last_ = 0;
    bool running_ = false;
    Smoke smoke_;
};

// --- The target -------------------------------------------------------------------------------

// The nearest enemy in front (45 degrees either side of the gaze) within range: Mushin's pick.
inline int PickTarget(const mushin::Foe* foes, int n, bool headingKnown, float heading,
                      const Settings& s, float* apart = nullptr) {
    return mushin::PickDashTarget(foes, n, headingKnown, heading, s.range, apart);
}

// --- The target while Jin moves (2026-12-11) ---------------------------------------------------
//
// The owner: "The Kage-Kubi spell only works when you're not moving, and it should work while
// you're moving as well." The log (12:27:05-12:27:14, running up a slope at 3.2-6.2 m/s toward a
// group): six taps found "no target within 8.0 m in front", and the census a second later had the
// nearest at 16.1, 12.4, 9.4 m; the halberdman the 7th tap took at 6.6 m was at 9.5 m 0.8 s before
// (an 8 m reach the enemies walk into when Jin stands, but that a running Jin taps from just
// outside), and 3 or 4 listed within 20 m were "not on the flat" (more than 2.5 m up the slope).
// The gaze was known and the cone was not the cause (the one taken was in it).
// So, while Jin moves: the reach grows by what he covers in kLeadS (at most kLeadMostCm), and
// the height allowed grows with the distance on a slope (kSlope, at most kHeightMostCm), never
// below the flat dash's 2.5 m (AllFoes.h kDashHeight), so a tower's archer is still left out.
inline constexpr float kLeadS = 0.75f;          // s of Jin's own speed added to the reach
inline constexpr float kLeadMostCm = 400.0f;    // at most this much more
inline constexpr float kMovingCmS = 80.0f;      // slower than this: standing (no lead)
inline constexpr float kHeightLeastCm = 250.0f;  // AllFoes.h kDashHeight
inline constexpr float kSlope = 0.35f;           // cm up per cm on the flat (about 19 degrees)
inline constexpr float kHeightMostCm = 500.0f;

// The reach for a tap with Jin moving at `speedCmS` on the flat.
inline float Reach(float range, float speedCmS) {
    if (!(speedCmS >= kMovingCmS) || !std::isfinite(speedCmS)) return range;
    const float lead = speedCmS * kLeadS;
    return range + (lead < kLeadMostCm ? lead : kLeadMostCm);
}

// How far above or below Jin's feet one `flat` cm away may stand and still be a target.
inline float HeightAllowed(float flat) {
    const float slope = flat * kSlope;
    if (!(slope > kHeightLeastCm)) return kHeightLeastCm;
    return slope < kHeightMostCm ? slope : kHeightMostCm;
}

// Each listed enemy's verdict, for the pick and for the log.
enum class Miss : uint8_t { Target, Far, Height, Behind, Unread, Aware };

inline const char* MissName(Miss m) {
    switch (m) {
        case Miss::Target: return "in front, in reach";
        case Miss::Far: return "too far";
        case Miss::Height: return "too high or low";
        case Miss::Behind: return "off the gaze";
        case Miss::Unread: return "his place not read";
        case Miss::Aware: return "aware of Jin, not in the smoke";
    }
    return "?";
}

struct Seen {
    float dx = 0.0f, dy = 0.0f, dz = 0.0f;  // from Jin's feet, cm
};

// One enemy: `flat` cm on the flat, `offDeg` degrees off the gaze (0 with no gaze).
inline Miss Judge(const Seen& e, bool headingKnown, float heading, float reach, float* flat = nullptr,
                  float* offDeg = nullptr) {
    const float cm = std::sqrt(e.dx * e.dx + e.dy * e.dy);
    if (flat) *flat = cm;
    if (offDeg) *offDeg = 0.0f;
    if (!std::isfinite(cm) || !std::isfinite(e.dz)) return Miss::Unread;
    float cosOff = 1.0f;
    if (headingKnown && cm > 1.0f) {
        cosOff = (e.dx * std::cos(heading) + e.dy * std::sin(heading)) / cm;
        if (offDeg) {
            const float c = cosOff > 1.0f ? 1.0f : (cosOff < -1.0f ? -1.0f : cosOff);
            *offDeg = std::acos(c) * 57.29578f;
        }
    }
    if (cm > reach) return Miss::Far;
    if (std::fabs(e.dz) > HeightAllowed(cm)) return Miss::Height;
    if (cosOff < mushin::kConeCos) return Miss::Behind;
    return Miss::Target;
}

// The nearest Target of `n`, or -1; `why` (optional, n long) gets each one's verdict.
// `barred` (optional, n long): those not Eligible (aware, not in the smoke): in front and in
// reach they are Miss::Aware, never the target; the nearest eligible one is taken instead.
inline int Pick(const Seen* seen, int n, bool headingKnown, float heading, float reach,
                Miss* why = nullptr, float* apart = nullptr, const bool* barred = nullptr) {
    int best = -1;
    float bestCm = 0.0f;
    for (int i = 0; i < n; ++i) {
        float cm = 0.0f;
        Miss m = Judge(seen[i], headingKnown, heading, reach, &cm);
        if (m == Miss::Target && barred && barred[i]) m = Miss::Aware;
        if (why) why[i] = m;
        if (m == Miss::Target && (best < 0 || cm < bestCm)) {
            best = i;
            bestCm = cm;
        }
    }
    if (apart && best >= 0) *apart = bestCm;
    return best;
}

// Whether any of `n` verdicts is Miss::Aware (the refusal is Refuse::Seen, not NoEnemy).
inline bool AnyAware(const Miss* why, int n) {
    for (int i = 0; i < n; ++i) {
        if (why[i] == Miss::Aware) return true;
    }
    return false;
}

// One enemy for the log: "A27000 9.6 m, 12 deg off, +0.3 m: too far".
inline int SeenText(char* out, size_t size, uint64_t who, float flat, float dz, float offDeg, Miss m) {
    return std::snprintf(out, size, "%06llX %.1f m, %.0f deg off, %+.1f m: %s",
                         static_cast<unsigned long long>(who & 0xFFFFFF), flat / 100.0f, offDeg,
                         dz / 100.0f, MissName(m));
}

// Jin's speed on the flat from his feet each image: smoothed over about kSmoothMs; a jump
// faster than kJumpCmS (a blink, a load) or a gap over kGapMs starts it again.
class MoveSpeed {
public:
    static constexpr uint64_t kSmoothMs = 150;
    static constexpr uint64_t kGapMs = 500;
    static constexpr float kJumpCmS = 2500.0f;

    float Note(uint64_t now, float x, float y) {
        if (!std::isfinite(x) || !std::isfinite(y)) return speed_;
        if (!known_ || now - at_ > kGapMs) {  // the first, after a gap, or the clock went back
            speed_ = 0.0f;
            Keep(now, x, y);
            return speed_;
        }
        if (now == at_) return speed_;  // the same tick of the clock (~16 ms): wait for the next
        const float dt = static_cast<float>(now - at_);
        const float dx = x - x_, dy = y - y_;
        const float v = std::sqrt(dx * dx + dy * dy) * 1000.0f / dt;
        Keep(now, x, y);
        if (!(v <= kJumpCmS)) {
            speed_ = 0.0f;
            return speed_;
        }
        const float a = dt / (dt + static_cast<float>(kSmoothMs));
        speed_ += (v - speed_) * a;
        return speed_;
    }
    // The speed now, 0 if the last image is older than kGapMs.
    float At(uint64_t now) const { return known_ && now - at_ <= kGapMs ? speed_ : 0.0f; }

private:
    void Keep(uint64_t now, float x, float y) {
        known_ = true;
        at_ = now;
        x_ = x;
        y_ = y;
    }
    bool known_ = false;
    uint64_t at_ = 0;
    float x_ = 0.0f, y_ = 0.0f;
    float speed_ = 0.0f;
};

// --- The black-out on the headset -------------------------------------------------------------

// How dark the view is `ms` after the click (0 to 1): in over kFadeOutMs, held `fade`, back
// over kFadeInMs. Nothing with `fade 0`.
inline float Fade(uint64_t ms, const Settings& s) {
    if (s.fadeMs == 0) return 0.0f;
    const float t = static_cast<float>(ms);
    const float out = static_cast<float>(kFadeOutMs);
    const float hold = out + static_cast<float>(s.fadeMs);
    const float end = hold + static_cast<float>(kFadeInMs);
    if (t >= end) return 0.0f;
    if (t < out) return t / out;
    if (t < hold) return 1.0f;
    return 1.0f - (t - hold) / static_cast<float>(kFadeInMs);
}

// --- The blink and the pair (the camera update, RealHit.cpp) -----------------------------------

// The pull: arrived within kArrive cm (the dash's, StandoffDash.h kDashArrive), or at
// kBlinkMostMs; then the cut, if he is within kPairReach cm, else it missed (a wall between).
inline constexpr float kArrive = 160.0f;
inline constexpr float kPairReach = 300.0f;
inline constexpr uint64_t kBlinkMostMs = 700;
// The stab: the player's own tanto stab on him within this after arrival is the cut (his health
// fell); else the mod's killing hit then.
inline constexpr uint64_t kStabMs = 400;
// A game move's pair has Jin until the move is over (GameMove.h); never longer than this.
inline constexpr uint64_t kPairMostMs = 4000;
// After the cut: his death is waited for (the game's script takes a hit an image or two later:
// bout 213 judged "not killed" in the same image as the hit, and both died 0.1 s later). Still
// alive every kRetryMs: the mod's killing hit again, up to kMostRetries; given up at kDeathMostMs.
inline constexpr uint64_t kRetryMs = 300;
inline constexpr int kMostRetries = 3;
inline constexpr uint64_t kDeathMostMs = 1500;

enum class Step : uint8_t { Off, Blink, Strike, Pair, Death, Done };
enum class Event : uint8_t { Nothing, Arrived, TooFar, Gone, Kill, Retry, Dead, Survived };

inline const char* StepName(Step s) {
    switch (s) {
        case Step::Off: return "off";
        case Step::Blink: return "blink";
        case Step::Strike: return "strike";
        case Step::Pair: return "pair";
        case Step::Death: return "death";
        case Step::Done: return "done";
    }
    return "?";
}

class Run {
public:
    // `gameMove`: the cut is one of the game's moves (GameMovePair), else the stab.
    void Start(uint64_t now, uint64_t target, bool gameMove = false) {
        step_ = Step::Blink;
        at_ = now;
        target_ = target;
        gameMove_ = gameMove;
        retries_ = 0;
        deathAt_ = retryAt_ = pairAt_ = 0;
    }
    // `apart`: cm on the flat to him, or below 0 when it cannot be read; `alive`: he still is.
    Event Blink(uint64_t now, float apart, bool alive) {
        if (step_ != Step::Blink) return Event::Nothing;
        if (!alive) {
            step_ = Step::Done;
            return Event::Gone;
        }
        const bool arrived = apart >= 0.0f && apart <= kArrive;
        if (!arrived && now - at_ < kBlinkMostMs) return Event::Nothing;
        if (arrived || (apart >= 0.0f && apart <= kPairReach)) {
            step_ = gameMove_ ? Step::Pair : Step::Strike;
            pairAt_ = now;
            return Event::Arrived;
        }
        step_ = Step::Done;
        return Event::TooFar;
    }
    // The stab's window: `struck` the player's own stab landed on him (or he is dead already).
    // Kill: the cut is now (the caller makes the killing hit if he still lives).
    // `stabMs`: the player's window (StabWindowMs: longer in the slowdown, to aim the hit).
    Event Strike(uint64_t now, bool struck, uint64_t stabMs = kStabMs) {
        if (step_ != Step::Strike) return Event::Nothing;
        if (!struck && now - pairAt_ < stabMs) return Event::Nothing;
        ToDeath(now);
        return Event::Kill;
    }
    // The player's stab in the window became one of the game's moves (StabAnim.h: the stab's
    // own animation): the run waits for it as for a pair (PairOver), then makes sure of his death.
    bool StrikeToPair(uint64_t now) {
        if (step_ != Step::Strike) return false;
        step_ = Step::Pair;
        gameMove_ = true;
        pairAt_ = now;
        return true;
    }
    // The game's move is over (it landed and played out, or missed), or took too long.
    bool PairOver(uint64_t now, bool moveRunning) {
        if (step_ != Step::Pair) return false;
        if (!moveRunning || now - pairAt_ >= kPairMostMs) {
            ToDeath(now);
            return true;
        }
        return false;
    }
    // His death after the cut: Dead, a Retry of the killing hit, or Survived (given up).
    Event Death(uint64_t now, bool dead) {
        if (step_ != Step::Death) return Event::Nothing;
        if (dead) {
            step_ = Step::Done;
            return Event::Dead;
        }
        if (now - deathAt_ >= kDeathMostMs) {
            step_ = Step::Done;
            return Event::Survived;
        }
        if (retries_ < kMostRetries && now - retryAt_ >= kRetryMs) {
            ++retries_;
            retryAt_ = now;
            return Event::Retry;
        }
        return Event::Nothing;
    }
    void Stop() { step_ = Step::Off; }
    Step step() const { return step_; }
    bool gameMove() const { return gameMove_; }
    int retries() const { return retries_; }
    uint64_t target() const { return target_; }
    uint64_t startedAt() const { return at_; }
    uint64_t deathAt() const { return deathAt_; }
    uint64_t pairAt() const { return pairAt_; }

private:
    void ToDeath(uint64_t now) {
        step_ = Step::Death;
        deathAt_ = now;
        retryAt_ = now;
    }
    Step step_ = Step::Off;
    bool gameMove_ = false;
    int retries_ = 0;
    uint64_t at_ = 0;
    uint64_t pairAt_ = 0;
    uint64_t deathAt_ = 0;
    uint64_t retryAt_ = 0;
    uint64_t target_ = 0;
};

// The player's window for his own stab, from the arrival (`tapToArrival` ms after the tap):
// kStabMs, or in the slowdown what is left of its hold, at least kStabMs ("3 seconds ... so that
// you can aim your hit and hit it"). After it, the mod's killing hit.
inline uint64_t StabWindowMs(const Settings& s, uint64_t tapToArrival) {
    if (!Slows(s) || tapToArrival >= s.slowMs) return kStabMs;
    const uint64_t left = s.slowMs - tapToArrival;
    return left > kStabMs ? left : kStabMs;
}

// --- The smoke bomb (the pad, HeadTracking.cpp) ------------------------------------------------
//
// The game's own smoke bomb, as the torso gadgets throw it (docs/TORSO-GADGETS.md): ask the
// game's quick-fire tool for the smoke bomb (19), wait until it is Jin's tool (at most
// kSelectMostMs: else he has not learned it, or the tool cannot be read), then RB for kPressMs,
// then the player's own choice back once it was launched (or at kRestoreMs).
inline constexpr int kAmmoSmoke = 19;   // TorsoGadgets.h kAmmoSmoke
inline constexpr int kCraftSmoke = 16;  // TorsoGadgets.h CraftKind(Item::Smoke)
inline constexpr uint64_t kSelectMostMs = 400;
inline constexpr uint64_t kPressMs = 120;
inline constexpr uint64_t kRestoreMs = 1500;

enum class DropStep : uint8_t { Idle, Select, Press, Restore };
enum class DropEvent : uint8_t { Nothing, Selected, NotTaken, Pressed, Restored };

struct DropOut {
    int select = -1;      // ask the game for this tool (its saved choice) now
    bool rb = false;      // hold RB on the pad
    int restore = -1;     // put this saved choice back
    DropEvent event = DropEvent::Nothing;
};

class SmokeDrop {
public:
    // A drop is asked for; `mine` the player's saved choice now (-2 not readable).
    bool Ask(uint64_t now, int mine) {
        if (step_ != DropStep::Idle) return false;
        step_ = DropStep::Select;
        at_ = now;
        mine_ = mine;
        return true;
    }
    // `tool`: the game's quick-fire tool now (-2 not readable); `launched`: the bomb's launch
    // was seen since the press; `busy`: the torso gadgets are throwing (nothing is pressed then).
    DropOut Update(uint64_t now, int tool, bool launched, bool busy) {
        DropOut out;
        switch (step_) {
            case DropStep::Idle: break;
            case DropStep::Select:
                if (busy) {
                    at_ = now;  // the gadgets' throw first
                    break;
                }
                out.select = kAmmoSmoke;
                if (tool == kAmmoSmoke) {
                    step_ = DropStep::Press;
                    at_ = now;
                    out.rb = true;
                    out.event = DropEvent::Selected;
                } else if (now - at_ >= kSelectMostMs) {
                    step_ = DropStep::Restore;
                    at_ = now - kRestoreMs;  // nothing thrown: back at once
                    out.event = DropEvent::NotTaken;
                }
                break;
            case DropStep::Press:
                out.select = kAmmoSmoke;
                if (now - at_ < kPressMs) {
                    out.rb = true;
                } else {
                    step_ = DropStep::Restore;
                    at_ = now;
                    out.event = DropEvent::Pressed;
                }
                break;
            case DropStep::Restore:
                if (launched || now - at_ >= kRestoreMs) {
                    step_ = DropStep::Idle;
                    out.restore = mine_ >= 0 && mine_ != kAmmoSmoke ? mine_ : -1;
                    out.event = DropEvent::Restored;
                }
                break;
        }
        return out;
    }
    DropStep step() const { return step_; }
    bool busy() const { return step_ != DropStep::Idle; }

private:
    DropStep step_ = DropStep::Idle;
    uint64_t at_ = 0;
    int mine_ = -1;
};

// The smoke bomb's count as the game sets it while Kage-Kubi's drop is under way (`window`):
// with `smoke cost 0` the throw's spend is not written (the count stays), unless the mod gave
// him the one he threw (`toppedUp`: he had none). Returns the count to write.
inline int KeepCount(bool window, bool cost, bool toppedUp, int was, int wanted) {
    if (!window || cost || toppedUp || wanted >= was) {
        return wanted;
    }
    return was;
}

// With `smoke cost 0` and none left, the mod gives him one to throw (spent by the throw).
inline bool TopUp(bool cost, int count) { return !cost && count == 0; }

// The bomb's flight onto him: from `from` to `to` (cm) in `seconds` under gravity `gz` (cm/s/s,
// below 0), the velocity to give it. False if it cannot be made (no time, not finite).
inline bool Lob(const float from[3], const float to[3], float gz, float seconds, float out[3]) {
    if (!(seconds > 0.05f) || !std::isfinite(gz)) return false;
    for (int k = 0; k < 2; ++k) out[k] = (to[k] - from[k]) / seconds;
    out[2] = (to[2] - from[2] - 0.5f * gz * seconds * seconds) / seconds;
    return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
}
inline constexpr float kLobSeconds = 0.35f;

// --- The smoke assassinations (RealHit's hit path) ---------------------------------------------

// The blade that met him.
enum class Blade : uint8_t { Tanto, Katana, Other };

enum class SmokeWhy : uint8_t {
    Yes,
    Off,        // kage_kubi.txt off, or `smoke kill off`
    NoSmoke,    // he is not in a live Kage-Kubi smoke
    Blade,      // not the tanto (nor the katana with `smoke katana 1`)
    NotStab,    // a long or slow cut
    Downed,     // he is down already (his suffering is the game's)
    NotThere,   // not at his neck, and not into his back from behind (or not the part asked)
};

inline const char* SmokeWhyText(SmokeWhy w) {
    switch (w) {
        case SmokeWhy::Yes: return "a smoke assassination";
        case SmokeWhy::Off: return "smoke assassinations are off";
        case SmokeWhy::NoSmoke: return "he is not in Kage-Kubi's smoke";
        case SmokeWhy::Blade: return "not the tanto or the katana";
        case SmokeWhy::NotStab: return "not a stab (a long or slow cut)";
        case SmokeWhy::Downed: return "he is down already";
        case SmokeWhy::NotThere: return "neither at his neck nor into his back";
    }
    return "?";
}

struct SmokeHit {
    bool inSmoke = false;       // his feet in the live smoke (InSmoke)
    Blade blade = Blade::Other;
    bool stab = false;          // a thrust, or a short hard cut (Backstab.h Stab)
    bool downed = false;
    float neck = NAN;           // cm from where the blade met him to his neck
    float backAngle = NAN;      // Backstab.h BackAngle: 0 Jin straight behind him
    float height = NAN;         // cm over his feet where the blade met him
};

// Where a smoke assassination landed, for the log: the neck first.
enum class SmokePart : uint8_t { None, Neck, Back };
inline const char* SmokePartName(SmokePart p) {
    return p == SmokePart::Neck ? "neck" : p == SmokePart::Back ? "back" : "none";
}

// The whole rule, in this order (the first that fails is the reason); `part` the part it took.
inline SmokeWhy JudgeSmoke(const Settings& s, const SmokeHit& in, SmokePart* part = nullptr) {
    if (part) *part = SmokePart::None;
    if (!s.on || s.smokeKill == SmokeKill::Off) return SmokeWhy::Off;
    if (!in.inSmoke) return SmokeWhy::NoSmoke;
    if (in.blade == Blade::Other || (in.blade == Blade::Katana && !s.smokeKatana)) {
        return SmokeWhy::Blade;
    }
    if (!in.stab) return SmokeWhy::NotStab;
    if (in.downed) return SmokeWhy::Downed;
    const bool neckAsked = s.smokeKill == SmokeKill::Neck || s.smokeKill == SmokeKill::Both;
    const bool backAsked = s.smokeKill == SmokeKill::Back || s.smokeKill == SmokeKill::Both;
    const bool atNeck = std::isfinite(in.neck) && in.neck <= s.smokeNeck;
    const bool behind = std::isfinite(in.backAngle) && in.backAngle <= s.smokeCone;
    const bool torso = std::isfinite(in.height) && in.height >= kBackLow && in.height <= kBackHigh;
    if (neckAsked && atNeck) {
        if (part) *part = SmokePart::Neck;
        return SmokeWhy::Yes;
    }
    if (backAsked && behind && torso) {
        if (part) *part = SmokePart::Back;
        return SmokeWhy::Yes;
    }
    return SmokeWhy::NotThere;
}

// The chain's count: the n-th smoke assassination since the smoke at `smokeAt` was dropped.
class SmokeChain {
public:
    int Note(uint64_t smokeAt) {
        if (smokeAt != at_) {
            at_ = smokeAt;
            count_ = 0;
        }
        return ++count_;
    }

private:
    uint64_t at_ = 0;
    int count_ = 0;
};

}  // namespace tsv::kagekubi
