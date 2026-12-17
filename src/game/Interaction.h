#pragma once

// The interaction system: every world interaction Jin can do (get on his horse, squeeze through a
// gap, crawl through a trapdoor, open a door, pick up an item, talk to somebody, any other prompt
// of the game's) is one registered kind, and this one system owns, for all of them, the range, the
// threshold and WHEN to press (the owner, 2026-12-10, in the headset: "make an interaction class
// that all of these mechanics can pull from. And the interaction class will hold the code for the
// range, the threshold, and when to press the trigger"). Research and design: docs/INTERACTION.md
// (and the older docs/AUTO-INTERACT.md). No game or XR code here (tests/interaction_selftest.cpp,
// tests/auto_interact_selftest.cpp).
//
// Two ways in, both through the same machine per kind:
//
//   walking in   (`auto`) Jin walks, runs or jumps into the kind's zone: it is done for him (the
//                horse, the squeeze, the crawl, loot). The approach, the dwell, the gate after
//                the opposite action, the cooldown and the tries decide when.
//   the trigger  (`trigger`) the player's own VR right trigger, squeezed while a kind's target is
//                in its zone, does that kind's interaction at once, whatever pad button or game
//                call the game really needs (the owner: "those are all right trigger"). The
//                Registry picks the one in range (the game's own prompt first, then the nearest),
//                and while it is taken the trigger stays off the game's pad. Nothing in range, a
//                blade, the bow or a gadget in hand, the fist (grip and trigger together), a menu:
//                the trigger is the player's as before.
//
// Parts, each replaceable on its own:
//
//   the registry   kKinds: one entry per kind (key, log name, opposite action, whether the game's
//                  prompt is its detector, the measured rules). A new kind is one enum value, one
//                  entry, a detector filling its Sample (HeadTracking.cpp PlayAutoInteract), and
//                  nothing else here.
//   the tune       the `tune` block below: OVERTUNED on purpose (2026-12-10), every number the
//                  owner may undertune later, in one place; kOvertuned false is the measured tune.
//   the detectors  (not here) the horse's is CameraProbe's MeasureAutoMount (AutoMount.h); every
//                  prompt kind's is the game's CURRENT CInteract (HandInteractGame.cpp) sorted by
//                  PromptKind.
//   the machine    Machine: the same rules for every kind (zone, approach, dwell, gate, cooldown,
//                  tries, re-arming, blockers, probe, the trigger).
//   the action     a description (Action in Decision: a pad button held, or the kind's direct
//                  game call); HeadTracking.cpp performs it. A kind whose `via` is Call asks its
//                  call on odd tries and presses its button on even ones, so a call the game
//                  says yes to but that does nothing is followed by the game's own button.
//
// auto_interact.txt (optional; every kind's defaults without it), one statement per line, case
// does not matter, `#` starts a comment:
//   off | on | probe                   all kinds (probe: decide and log, act on nothing)
//   trigger on|off   auto on|off       all kinds: the right trigger, walking in
//   <kind> off | on | probe            one kind: horse, squeeze, crawl, door, loot, talk,
//                                      activity, prompt
//   <kind> trigger on|off              the right trigger does it in its zone
//   <kind> auto on|off  |  manual      walking into its zone does it (manual: auto off)
//   <kind> radius <cm>                 the zone (horse: to either side of the saddle; prompts:
//                                      only when the prompt's place is known)
//   <kind> speed <cm/s>                toward it (horse) or along his facing (prompts)
//   <kind> slow <cm/s>                 walking in counts only under this ground speed: a run
//                                      past it does nothing (0: any speed; loot 250)
//   <kind> facing <deg>                the cone he must face it within (0: any way)
//   <kind> face <s> | face off         standing in the zone facing it this long counts too
//   <kind> dwell <s>                   the approach held this long first
//   <kind> shut <s>  ease <s>          after the opposite action (a dismount): nothing for
//                                      `shut`, then the zone grows back over `ease`
//   <kind> cooldown <s>  rearm <s>  tries <n>  hold <ms>
//   <kind> button Y|RT|A|B|X  |  <kind> pad | call
//   talk icon <n>  |  talk text <hex>  a prompt with this action icon or text id is a talk (up
//                                      to 8 each; the `a prompt:` log line names them)
// The older files still work and are read first: auto_mount.txt (the horse: off, probe, range,
// cooldown -> shut, ease) and auto_traverse.txt (squeeze and crawl: off, probe, speed, dwell,
// reach -> radius, angle -> facing, cooldown, rearm, setstate -> call).

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

#include "game/AutoTraverse.h"
#include "game/Walkup.h"

namespace tsv::interaction {

inline constexpr const char* kName = "interact";

// --- The registry ---------------------------------------------------------------------------------

enum class Kind : uint8_t { Horse, Squeeze, Crawl, Door, Loot, Talk, Activity, Prompt, Count };
inline constexpr int kKindCount = static_cast<int>(Kind::Count);

enum class Button : uint8_t { Y, RT, A, B, X };
enum class Via : uint8_t { Pad, Call };

inline const char* ButtonName(Button b) {
    switch (b) {
        case Button::Y: return "Y";
        case Button::RT: return "RT";
        case Button::A: return "A";
        case Button::B: return "B";
        case Button::X: return "X";
    }
    return "?";
}

struct Rules {
    bool on = true;
    bool probe = false;       // decide and log, act on nothing
    bool autoOn = true;       // walking into the zone does it
    bool trigger = true;      // the right trigger in the zone does it
    float radius = 100.0f;    // cm: the zone (reach 1 at its edge); 0: the detector's own zone
    float speed = 40.0f;      // cm/s at it that counts as approaching
    float slow = 0.0f;        // cm/s: walking in only under this ground speed (0: any speed)
    bool stick = false;       // the move stick pushed (kStickMoves) counts as approaching
    bool jump = false;        // a jump or a fall that is not away from it counts too
    float facing = 0.0f;      // degrees: he must face it within this (0: any way)
    float face = -1.0f;       // s standing in the zone facing it that counts too (<0: never)
    float dwell = 0.0f;       // s the approach must hold first
    float shut = 0.0f;        // s after the opposite action with nothing
    float ease = 0.0f;        // s from the hard zone to the full one after that
    float hardScale = 1.0f;   // of the zone, when the gate opens
    float hardSpeed = 0.0f;   // cm/s needed then (eases to `speed`)
    float cooldown = 1.0f;    // s between two walking-in actions of this kind
    float rearm = 0.0f;       // s away from the target before it is acted on again
    int tries = 1;            // walking-in actions on one approach while the target is there
    Button button = Button::Y;
    Via via = Via::Pad;
    uint32_t holdMs = 150;    // how long the pad button is held (longer when the target says so)

    bool operator==(const Rules& o) const {
        return on == o.on && probe == o.probe && autoOn == o.autoOn && trigger == o.trigger &&
               radius == o.radius && speed == o.speed && slow == o.slow && stick == o.stick &&
               jump == o.jump &&
               facing == o.facing && face == o.face && dwell == o.dwell && shut == o.shut &&
               ease == o.ease && hardScale == o.hardScale && hardSpeed == o.hardSpeed &&
               cooldown == o.cooldown && rearm == o.rearm && tries == o.tries &&
               button == o.button && via == o.via && holdMs == o.holdMs;
    }
    bool operator!=(const Rules& o) const { return !(*this == o); }
};

struct KindInfo {
    Kind kind;
    const char* key;      // in auto_interact.txt
    const char* name;     // in the log
    const char* opposite; // the opposite action, for the log (nullptr: none)
    bool prompt;          // its detector is the game's CURRENT prompt (a CInteract)
    Rules measured;       // the measured tune (2026-12-08/09); Config applies the tune block over it
};

namespace detail {
// The horse as measured and live-tuned to 2026-12-09 (docs/AUTO-INTERACT.md section 6).
inline constexpr Rules HorseRules() {
    Rules r;
    r.radius = 150.0f;    // cm to either side of the saddle (was 90)
    r.speed = 5.0f;       // cm/s toward it (was 10)
    r.jump = true;
    r.facing = 45.0f;     // the cone for `face` only: a jump from the side still mounts
    r.face = 0.3f;        // standing in the zone facing the horse 0.3 s gets on too
    r.shut = 1.5f;        // after a dismount (was 3)
    r.ease = 2.5f;        // (was 4)
    r.hardScale = 0.6f;
    r.hardSpeed = 30.0f;  // (was 50)
    r.cooldown = 1.5f;
    r.rearm = 0.0f;
    r.tries = 3;
    r.button = Button::RT;  // the game's mount (ReinMount.h, bout 167)
    r.holdMs = 250;
    return r;
}
// The game's own prompts (its CURRENT CInteract): its INTERACT_DISTANCE and angle are the zone, so
// `radius` and `facing` only apply when the prompt's place is known. `walkIn`: walking in does it.
inline constexpr Rules PromptRules(bool on, bool walkIn = true) {
    Rules r;
    r.on = on;
    r.autoOn = walkIn;
    r.radius = 300.0f;
    r.speed = 40.0f;      // cm/s along his facing
    r.stick = true;       // pushing into it while the gap stops him
    r.facing = 60.0f;
    r.dwell = 0.2f;
    r.cooldown = 3.0f;
    r.rearm = 1.0f;       // the game's prompt flickers off for 0.25 s at times
    r.tries = 1;
    // The game's `Use` (btnk 0): RT, as its prompts show. It was Y until 2026-12-17 (bout 368: Y at a
    // Collect prompt started the heavy attack, and the player's own RT there was turned into Y).
    r.button = Button::RT;
    r.holdMs = 150;
    return r;
}
// An activity (walkup.txt's table): walk up and stand facing it a moment; walking past does not
// start it. The game's SetState first, its button on the next try.
inline constexpr Rules ActivityRules() {
    Rules r = PromptRules(true, true);
    r.radius = 150.0f;
    r.speed = 20.0f;
    r.facing = 60.0f;
    r.face = 0.3f;
    r.dwell = 0.3f;
    r.cooldown = 3.0f;
    r.tries = 2;
    r.via = Via::Call;
    return r;
}
}  // namespace detail

// The kinds, in the order they are decided: the first that acts on an update holds the others off.
inline constexpr KindInfo kKinds[kKindCount] = {
    {Kind::Horse, "horse", "horse mount", "dismount", false, detail::HorseRules()},
    {Kind::Squeeze, "squeeze", "squeeze-through", nullptr, true, detail::PromptRules(true)},
    {Kind::Crawl, "crawl", "crawlspace", nullptr, true, detail::PromptRules(true)},
    // Off when measured: the push of an open hand opens doors (HandInteract.h).
    {Kind::Door, "door", "door", nullptr, true, detail::PromptRules(false)},
    // Loot and supplies (a CItemContainer in the prompt's chain), and walkup.txt's take rows: the
    // game's "Collect" prompt (Walkup.h kCollectText) and the collectibles. Walked up to within
    // reach, or stood at facing it, at a walk: the tune block's kLoot numbers.
    {Kind::Loot, "loot", "pick up", nullptr, true, detail::PromptRules(true, false)},
    // A prompt with a listed talk icon or text (`talk icon`, `talk text`).
    {Kind::Talk, "talk", "talk", nullptr, true, detail::PromptRules(true, false)},
    // An activity named by walkup.txt's text-id table (Walkup.h: a bamboo stand, a shrine's altar,
    // an Inari shrine, a hot spring, a haiku spot, a pillar of honour, a lighthouse): walking up
    // to it and standing facing it starts it, as the horse (docs/WALKUP-INTERACTIONS.md 7).
    {Kind::Activity, "activity", "activity start", nullptr, true, detail::ActivityRules()},
    // Any other prompt of the game's: the right trigger does whatever it offers.
    {Kind::Prompt, "prompt", "the game's prompt", nullptr, true, detail::PromptRules(true, false)},
};

inline const KindInfo& Info(Kind k) { return kKinds[static_cast<int>(k)]; }

inline bool KindByKey(const std::string& key, Kind* out) {
    for (const KindInfo& info : kKinds) {
        if (key == info.key) {
            *out = info.kind;
            return true;
        }
    }
    return false;
}

// =================================================================================================
// THE TUNE (2026-12-10). OVERTUNED ON PURPOSE: the owner, "let's overtune it right now, and then
// we'll undertune it to get it reasonable". Every default number of the system is here; undertune
// by editing this block (or kOvertuned = false: back to the measured tune of 2026-12-09).
// =================================================================================================
inline constexpr bool kOvertuned = true;
namespace tune {
// The right trigger (the player's own, VR).
inline constexpr float kTriggerPress = 0.6f;       // squeezed past this: a press
inline constexpr float kTriggerLetGo = 0.35f;      // and under this: let go
inline constexpr uint64_t kTriggerLatchMs = 400;   // a press waits this long for its target
inline constexpr float kTriggerCooldown = 0.3f;    // s between two trigger actions of a kind
// The horse: the zone around the saddle's front (AutoMount.h: 0.7x it ahead, 1.2x it behind):
// 250 beside, 175 ahead, 300 behind is the whole horse and a metre round it.
inline constexpr float kHorseZone = 250.0f;        // cm (measured 150, live 120)
inline constexpr float kHorseSpeed = 5.0f;         // cm/s at it
inline constexpr float kHorseFacing = 90.0f;       // the cone for standing in it (no facing need)
inline constexpr float kHorseFace = 0.2f;          // s standing in it, anywhere ahead of him
inline constexpr float kHorseShut = 1.0f;          // s after a dismount (measured 1.5)
inline constexpr float kHorseEase = 1.5f;          // s more to the full zone (measured 2.5)
inline constexpr float kHorseCooldown = 0.5f;      // s between tries (measured 1.5)
inline constexpr int kHorseTries = 5;              // (measured 3)
inline constexpr bool kHorseCall = true;           // the game's mount asked by key, then RT
// The game's prompts (squeeze, crawl, door, loot, talk, any prompt).
inline constexpr float kPromptZone = 400.0f;       // cm, only when its place is known (300)
inline constexpr float kPromptSpeed = 20.0f;       // cm/s along his facing (40)
inline constexpr float kPromptFacing = 90.0f;      // deg, when placed (60)
inline constexpr float kPromptDwell = 0.1f;        // s (0.2)
inline constexpr float kPromptCooldown = 1.5f;     // s (3)
inline constexpr float kPromptRearm = 0.5f;        // s (1)
inline constexpr int kPromptTries = 2;             // (1)
// Loot and the game's "Collect" prompts (2026-12-16, the owner at a reward in the headset: "it
// says 'Collect' -- this should be an auto-walk interaction"): walk up to it within reach, or
// stand at it facing it, for a short dwell; at a walk, so running past takes nothing. The game's
// own prompt is CURRENT up to about 3 m away (today's log: 242 to 297 cm on a walk past); the
// owner stood at the reward 100 to 112 cm from it.
inline constexpr float kLootZone = 200.0f;         // cm, when the prompt is placed
inline constexpr float kLootFacing = 60.0f;        // deg: the cone for standing at it
inline constexpr float kLootFace = 0.3f;           // s standing in the zone facing it
inline constexpr float kLootDwell = 0.3f;          // s walking at it in the zone
inline constexpr float kLootSlow = 250.0f;         // cm/s: faster (a run, 385 to his reward) is no walk-up
// Which kinds walking in does (the rest: the right trigger only).
inline constexpr bool kAutoDoor = false;           // an open hand's push opens doors already
inline constexpr bool kAutoLoot = true;            // walking over loot picks it up
inline constexpr bool kAutoTalk = false;           // never talk to everyone walked past
inline constexpr bool kAutoPrompt = false;         // an unknown prompt: only on the trigger
inline constexpr bool kAutoActivity = true;        // walking up to a known activity starts it
}  // namespace tune

// The tune block over a kind's measured rules.
inline void Overtune(Kind k, Rules* r) {
    if (k == Kind::Horse) {
        r->radius = tune::kHorseZone;
        r->speed = tune::kHorseSpeed;
        r->facing = tune::kHorseFacing;
        r->face = tune::kHorseFace;
        r->shut = tune::kHorseShut;
        r->ease = tune::kHorseEase;
        r->cooldown = tune::kHorseCooldown;
        r->tries = tune::kHorseTries;
        r->via = tune::kHorseCall ? Via::Call : Via::Pad;
        return;
    }
    r->on = true;
    r->radius = tune::kPromptZone;
    r->speed = tune::kPromptSpeed;
    r->facing = tune::kPromptFacing;
    r->dwell = tune::kPromptDwell;
    r->cooldown = tune::kPromptCooldown;
    r->rearm = tune::kPromptRearm;
    r->tries = tune::kPromptTries;
    if (k == Kind::Door) r->autoOn = tune::kAutoDoor;
    if (k == Kind::Loot) {  // walked up to, not walked past: within reach, a dwell, at a walk
        r->autoOn = tune::kAutoLoot;
        r->radius = tune::kLootZone;
        r->facing = tune::kLootFacing;
        r->face = tune::kLootFace;
        r->dwell = tune::kLootDwell;
        r->slow = tune::kLootSlow;
    }
    if (k == Kind::Talk) r->autoOn = tune::kAutoTalk;
    if (k == Kind::Prompt) r->autoOn = tune::kAutoPrompt;
    if (k == Kind::Activity) {  // walking past must not start it: the measured zone, a dwell
        const Rules a = detail::ActivityRules();
        r->radius = a.radius;
        r->facing = a.facing;
        r->face = a.face;
        r->dwell = a.dwell;
        r->cooldown = a.cooldown;
        r->autoOn = tune::kAutoActivity;
    }
}

// --- The switch file ------------------------------------------------------------------------------

inline constexpr int kMostIds = 8;

struct Config {
    Rules rules[kKindCount];
    // The talk prompts, by what the game's prompt line says (`talk icon`, `talk text`).
    int talkIcons = 0;
    int talkIcon[kMostIds] = {};
    int talkTexts = 0;
    uint64_t talkText[kMostIds] = {};

    explicit Config(bool overtuned = kOvertuned) {
        for (int i = 0; i < kKindCount; ++i) {
            rules[i] = kKinds[i].measured;
            if (overtuned) Overtune(kKinds[i].kind, &rules[i]);
        }
    }
    Rules& operator[](Kind k) { return rules[static_cast<int>(k)]; }
    const Rules& operator[](Kind k) const { return rules[static_cast<int>(k)]; }
    bool operator==(const Config& o) const {
        for (int i = 0; i < kKindCount; ++i) {
            if (rules[i] != o.rules[i]) return false;
        }
        if (talkIcons != o.talkIcons || talkTexts != o.talkTexts) return false;
        for (int i = 0; i < talkIcons; ++i) {
            if (talkIcon[i] != o.talkIcon[i]) return false;
        }
        for (int i = 0; i < talkTexts; ++i) {
            if (talkText[i] != o.talkText[i]) return false;
        }
        return true;
    }
    bool operator!=(const Config& o) const { return !(*this == o); }
    bool IsTalk(const autotraverse::Facts& f) const {
        for (int i = 0; i < talkIcons; ++i) {
            if (f.icon >= 0 && f.icon == talkIcon[i]) return true;
        }
        for (int i = 0; i < talkTexts; ++i) {
            if (f.text != 0 && f.text == talkText[i]) return true;
        }
        return false;
    }
};

inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

namespace detail {
inline bool Float(const std::string& w, float* out) {
    if (w.empty()) return false;
    char* end = nullptr;
    const float v = std::strtof(w.c_str(), &end);
    if (end == w.c_str() || *end != '\0' || !std::isfinite(v)) return false;
    *out = v;
    return true;
}
inline bool ButtonByName(const std::string& w, Button* out) {
    if (w == "y") *out = Button::Y;
    else if (w == "rt") *out = Button::RT;
    else if (w == "a") *out = Button::A;
    else if (w == "b") *out = Button::B;
    else if (w == "x") *out = Button::X;
    else return false;
    return true;
}
// `on` / `off` after a word (also 1/0); anything else is put back and leaves `out` on.
inline bool OnOff(std::istringstream& in) {
    const std::streampos at = in.tellg();
    std::string v;
    if (in >> v) {
        v = Lower(v);
        if (v == "off" || v == "0" || v == "false") return false;
        if (v == "on" || v == "1" || v == "true") return true;
    }
    in.clear();
    in.seekg(at);
    return true;
}
// One kind's words after its key. Numbers out of range keep the value before. `talk`: the talk
// lists (only for the talk kind).
inline void KindWords(std::istringstream& in, Rules* r, Config* talk) {
    std::string word;
    const auto number = [&](float lo, float hi, float* out) {
        const std::streampos at = in.tellg();
        std::string w;
        float v = 0.0f;
        if (!(in >> w) || !Float(w, &v)) {
            in.clear();
            in.seekg(at);
            return;
        }
        if (v >= lo && v <= hi) *out = v;
    };
    while (in >> word) {
        const std::string w = Lower(word);
        if (w == "off") r->on = false;
        else if (w == "on") r->on = true;
        else if (w == "probe") {
            r->on = true;
            r->probe = true;
        } else if (w == "auto") r->autoOn = OnOff(in);
        else if (w == "manual") r->autoOn = false;
        else if (w == "trigger") r->trigger = OnOff(in);
        else if (w == "radius") number(0.0f, 1000.0f, &r->radius);
        else if (w == "speed") number(0.0f, 500.0f, &r->speed);
        else if (w == "slow") number(0.0f, 2000.0f, &r->slow);
        else if (w == "facing") number(0.0f, 180.0f, &r->facing);
        else if (w == "face") {
            const std::streampos at = in.tellg();
            std::string v;
            if (in >> v && Lower(v) == "off") {
                r->face = -1.0f;
            } else {
                in.clear();
                in.seekg(at);
                number(0.0f, 5.0f, &r->face);
            }
        } else if (w == "dwell") number(0.0f, 3.0f, &r->dwell);
        else if (w == "shut") number(0.0f, 30.0f, &r->shut);
        else if (w == "ease") number(0.0f, 30.0f, &r->ease);
        else if (w == "cooldown") number(0.0f, 30.0f, &r->cooldown);
        else if (w == "rearm") number(0.0f, 20.0f, &r->rearm);
        else if (w == "tries") {
            float n = static_cast<float>(r->tries);
            number(1.0f, 5.0f, &n);
            r->tries = static_cast<int>(n);
        } else if (w == "hold") {
            float ms = static_cast<float>(r->holdMs);
            number(50.0f, 6000.0f, &ms);
            r->holdMs = static_cast<uint32_t>(ms);
        } else if (w == "button") {
            const std::streampos at = in.tellg();
            std::string v;
            Button b;
            if (in >> v && ButtonByName(Lower(v), &b)) {
                r->button = b;
            } else {
                in.clear();
                in.seekg(at);
            }
        } else if (w == "pad") r->via = Via::Pad;
        else if (w == "call") r->via = Via::Call;
        else if (talk && (w == "icon" || w == "text")) {
            const std::streampos at = in.tellg();
            std::string v;
            if (!(in >> v)) break;
            char* end = nullptr;
            if (w == "icon") {
                const long n = std::strtol(v.c_str(), &end, 0);
                if (end != v.c_str() && *end == '\0' && talk->talkIcons < kMostIds) {
                    talk->talkIcon[talk->talkIcons++] = static_cast<int>(n);
                    continue;
                }
            } else {
                const unsigned long long id = std::strtoull(v.c_str(), &end, 16);
                if (end != v.c_str() && *end == '\0' && v[0] != '-' && id != 0 &&
                    talk->talkTexts < kMostIds) {
                    talk->talkText[talk->talkTexts++] = id;
                    continue;
                }
            }
            if (end == v.c_str() || *end != '\0') {
                in.clear();
                in.seekg(at);
            }
        }
    }
}
}  // namespace detail

// auto_interact.txt's text over `base` (the defaults, with the older files applied).
inline Config Parse(const std::string& text, Config base = Config()) {
    Config c = base;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        for (char& ch : line) {
            if (ch == ',' || ch == '=' || ch == '\t' || ch == '\r') ch = ' ';
        }
        std::istringstream in(line);
        std::string first;
        if (!(in >> first)) continue;
        first = Lower(first);
        Kind kind;
        if (KindByKey(first, &kind)) {
            detail::KindWords(in, &c[kind], kind == Kind::Talk ? &c : nullptr);
        } else if (first == "off" || first == "on" || first == "probe") {
            for (Rules& r : c.rules) {
                if (first == "off") r.on = false;
                else if (first == "probe") r.on = r.probe = true;
                else r.on = true;
            }
        } else if (first == "trigger" || first == "auto") {
            const bool on = detail::OnOff(in);
            for (Rules& r : c.rules) {
                if (first == "trigger") r.trigger = on;
                else r.autoOn = on;
            }
        }
    }
    return c;
}

// auto_mount.txt's words onto the horse (AutoMount.h's file, kept working).
inline void ApplyMountFile(const std::string& text, Config* c) {
    Rules& r = (*c)[Kind::Horse];
    std::istringstream in(text);
    std::string word;
    std::string want;
    while (in >> word) {
        const std::string w = Lower(word);
        float v = 0.0f;
        if (!want.empty() && detail::Float(w, &v)) {
            if (want == "range" && v >= 30.0f && v <= 250.0f) r.radius = v;
            else if (want == "cooldown" && v >= 0.0f && v <= 30.0f) r.shut = v;
            else if (want == "ease" && v >= 0.0f && v <= 30.0f) r.ease = v;
            want.clear();
            continue;
        }
        want.clear();
        if (w == "off") r.on = false;
        else if (w == "on") r.on = true;
        else if (w == "probe") r.probe = true;
        else if (w == "range" || w == "cooldown" || w == "ease") want = w;
    }
}

// auto_traverse.txt (AutoTraverse.h's Parse, kept working) onto the squeeze and the crawl: its
// off, probe and setstate, and each number it changed from its own default. Its detector words
// (hide, nonav, text, icon) stay AutoTraverse.h's.
inline void ApplyTraverse(const autotraverse::Config& t, Config* c) {
    const autotraverse::Config d;
    for (Kind k : {Kind::Squeeze, Kind::Crawl}) {
        Rules& r = (*c)[k];
        if (!t.on) {
            r.on = false;
            continue;
        }
        if (t.probe) r.probe = true;
        if (t.setState) r.via = Via::Call;
        if (t.speed != d.speed) r.speed = t.speed;
        if (t.dwell != d.dwell) r.dwell = t.dwell;
        if (t.reach != d.reach) r.radius = t.reach;
        if (t.angle != d.angle) r.facing = t.angle;
        if (t.cooldown != d.cooldown) r.cooldown = t.cooldown;
        if (t.rearm != d.rearm) r.rearm = t.rearm;
    }
}

inline void Describe(Kind k, const Rules& r, char* out, size_t size) {
    const KindInfo& info = Info(k);
    if (!r.on) {
        std::snprintf(out, size, "%s: off", info.name);
        return;
    }
    char face[48] = "no";
    if (r.face >= 0.0f) std::snprintf(face, sizeof(face), "%.1f s within %.0f deg", r.face, r.facing);
    char cone[32] = "any way";
    if (r.facing > 0.0f && r.face < 0.0f) std::snprintf(cone, sizeof(cone), "within %.0f deg", r.facing);
    char slow[48] = "";
    if (r.slow > 0.0f) std::snprintf(slow, sizeof(slow), ", only under %.0f cm/s", r.slow);
    std::snprintf(out, size,
                  "%s: %s; right trigger %s, walking in %s; zone %.0f cm, %.0f cm/s%s%s%s, facing "
                  "it %s, standing facing it %s, dwell %.2f s; %s %.1f s then %.0f%% and %.0f "
                  "cm/s easing over %.1f s; cooldown %.1f s, rearm %.1f s, %d tr%s; %s%s",
                  info.name, r.probe ? "PROBE (logs only)" : "ON", r.trigger ? "on" : "off",
                  r.autoOn ? "on" : "off", r.radius, r.speed, r.stick ? " or the stick" : "",
                  r.jump ? " or a jump" : "", slow, cone, face, r.dwell,
                  info.opposite ? info.opposite : "after the opposite", r.shut,
                  r.hardScale * 100.0f, r.hardSpeed, r.ease, r.cooldown, r.rearm, r.tries,
                  r.tries == 1 ? "y" : "ies",
                  r.via == Via::Call ? "the game's call, then " : "", ButtonName(r.button));
}

// Which kind a CURRENT prompt is: a door's a door, a traversal a squeeze or a crawl (AutoTraverse.h
// PromptOf), then walkup.txt's text-id table (`table`: take = loot, start = an activity, talk), a
// container's loot, a listed talk icon or text a talk, anything else a prompt.
inline Kind PromptKind(const autotraverse::Config& words, const autotraverse::Facts& f,
                       const Config& c, const walkup::Config* table = nullptr) {
    if (table) {
        const int row = walkup::RowOf(*table, f.text);
        if (row >= 0) {
            switch (walkup::kRows[row].act) {
                case walkup::Act::Take: return Kind::Loot;
                case walkup::Act::Start: return Kind::Activity;
                case walkup::Act::Talk: return Kind::Talk;
                case walkup::Act::None: break;
            }
        }
    }
    switch (autotraverse::PromptOf(words, f)) {
        case autotraverse::Prompt::Door: return Kind::Door;
        case autotraverse::Prompt::Squeeze: return Kind::Squeeze;
        case autotraverse::Prompt::Crawl: return Kind::Crawl;
        case autotraverse::Prompt::None: break;
    }
    if (f.container) return Kind::Loot;
    if (c.IsTalk(f)) return Kind::Talk;
    return Kind::Prompt;
}

// --- The gate after the opposite action -----------------------------------------------------------

enum class GateState : uint8_t { Easy, Shut, Hard };

inline const char* GateName(GateState s) {
    switch (s) {
        case GateState::Easy: return "easy";
        case GateState::Shut: return "shut";
        case GateState::Hard: return "hard";
    }
    return "?";
}

struct Gate {
    GateState state = GateState::Easy;
    float scale = 1.0f;   // of the zone; 0 while shut
    float speed = 0.0f;   // cm/s needed
    float eased = 1.0f;   // 0 when it opens hard, 1 fully eased
};

// The gate `off` s after the opposite action (negative or not finite: none this session).
inline Gate GateAt(const Rules& r, float off) {
    Gate g;
    g.speed = r.speed;
    if (!(off >= 0.0f) || !std::isfinite(off) || (r.shut <= 0.0f && r.ease <= 0.0f)) {
        return g;
    }
    if (off < r.shut) {
        g.state = GateState::Shut;
        g.scale = 0.0f;
        g.speed = r.hardSpeed > r.speed ? r.hardSpeed : r.speed;
        g.eased = 0.0f;
        return g;
    }
    const float t = r.ease > 0.0f ? (off - r.shut) / r.ease : 1.0f;
    if (t >= 1.0f) return g;
    const float s = t * t * (3.0f - 2.0f * t);
    const float hard = r.hardSpeed > r.speed ? r.hardSpeed : r.speed;
    g.state = GateState::Hard;
    g.eased = s;
    g.scale = r.hardScale + (1.0f - r.hardScale) * s;
    g.speed = hard + (r.speed - hard) * s;
    return g;
}

// --- What a detector sees, and what may stop it ---------------------------------------------------

inline constexpr float kStickMoves = 0.6f;  // the move stick this far pushes him
inline constexpr float kJumpSpeed = 120.0f; // cm/s up or down: a jump or a fall
inline constexpr float kJumpAway = 20.0f;   // cm/s away from it a jump may have
inline constexpr float kRearmZone = 1.25f;  // out past this much of the full zone: away
inline constexpr uint32_t kMostHoldMs = 6000;  // the longest a target may ask the button held

struct Sample {
    bool present = false;     // a target of this kind is there (his horse; the prompt)
    uintptr_t target = 0;     // which (the horse; the CInteract), for once per approach
    float reach = INFINITY;   // how far into the FULL zone: 1 at its edge (0: the game's zone)
    bool moved = false;       // `approach` and `rise` are known
    float approach = 0.0f;    // cm/s at it
    float speed = NAN;        // cm/s his ground speed, any way (NAN: not known: |approach| then)
    float rise = 0.0f;        // cm/s up (negative: falling)
    float stick = 0.0f;       // the move stick, 0 to 1
    float facingCos = NAN;    // cos of the angle between his facing and the way to it
    float hold = 0.0f;        // s the target needs its button held (the prompt's hold; 0 none)
    bool done = false;        // the action happened (he is in the saddle): no more tries
    bool opposite = false;    // the opposite action happened this update (he got off)
};

struct Blockers {
    bool notPlay = false;   // a menu, a cutscene, out of gameplay
    bool busy = false;      // the sword out, the bow up, a gadget in hand: the button is theirs
    bool fight = false;     // (walking in only: the trigger is the player's own choice)
    bool riding = false;
    bool fist = false;      // the fist stance (hand to hand)
    bool tooFast = false;   // the target moves too fast (a galloping horse)
};

enum class Why : uint8_t {
    Act,        // acting now (or holding the button)
    Off,
    NoTarget,
    Done,       // the action happened: nothing until he is back on foot
    Shut,       // just after the opposite action
    OutOfZone,
    Away,       // not facing it within the cone
    Still,      // not approaching it
    Dwell,      // approaching, waiting the dwell
    Hurried,    // moving faster than the kind's `slow`: walking past it
    Cooldown,
    Taken,      // acted on this approach already: leave it first
    Other,      // another kind acts now
    NotPlay,
    Busy,
    Fight,
    Riding,
    Fist,
    TooFast,
    Manual,     // in its zone: walking in does not do this kind, the right trigger does
};

inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Act: return "acts";
        case Why::Off: return "off";
        case Why::NoTarget: return "nothing there";
        case Why::Done: return "done";
        case Why::Shut: return "just after the opposite action";
        case Why::OutOfZone: return "out of its zone";
        case Why::Away: return "not facing it";
        case Why::Still: return "not moving at it";
        case Why::Dwell: return "moving at it (waiting the dwell)";
        case Why::Hurried: return "too fast: passing it, not walking up";
        case Why::Cooldown: return "just acted";
        case Why::Taken: return "acted on this approach already";
        case Why::Other: return "another kind acts";
        case Why::NotPlay: return "a menu or a cutscene";
        case Why::Busy: return "a weapon or gadget has the button";
        case Why::Fight: return "a fight is on";
        case Why::Riding: return "riding";
        case Why::Fist: return "the fist stance";
        case Why::TooFast: return "it moves too fast";
        case Why::Manual: return "in range: the right trigger does it";
    }
    return "?";
}

inline bool Blocked(Why w) {
    return w == Why::NotPlay || w == Why::Busy || w == Why::Fight || w == Why::Riding ||
           w == Why::Fist || w == Why::TooFast;
}

enum class Event : uint8_t {
    None,
    Act,       // act now: the first on this approach
    Retry,     // act again: still there after the last
    Would,     // probe: it would act now
    Release,   // the pad button let go
    Opposite,  // the opposite action: the gate shuts
    GateMove,  // the gate changed (shut, hard, easy)
    Refused,   // it would act, but a blocker stops it (Decision::why says which)
    Spent,     // `tries` actions and the target is still there: leave it to try again
};

inline const char* EventName(Event e) {
    switch (e) {
        case Event::None: return "none";
        case Event::Act: return "act";
        case Event::Retry: return "retry";
        case Event::Would: return "would";
        case Event::Release: return "release";
        case Event::Opposite: return "opposite";
        case Event::GateMove: return "gate";
        case Event::Refused: return "refused";
        case Event::Spent: return "spent";
    }
    return "?";
}

struct Decision {
    Event event = Event::None;
    Why why = Why::NoTarget;
    bool hold = false;        // hold the pad button now
    bool call = false;        // this action is the kind's game call (no button this try)
    bool byTrigger = false;   // the player's right trigger was for this kind this update
    uintptr_t target = 0;
    Gate gate;
    float off = -1.0f;        // s since the opposite action, -1 none
    bool inZone = false;
    bool approaching = false; // moving at it enough, a jump, the stick, or facing it long enough
    int tries = 0;
    uint32_t holdMs = 0;      // how long the button is held this time
};

// A kind whose `via` is Call: its call on odd tries, its button on even ones.
inline bool CallThisTry(const Rules& r, int tryNumber) {
    return r.via == Via::Call && (tryNumber % 2) == 1;
}

// How long the button is held: the kind's, or the target's own hold and a quarter second more.
inline uint32_t HoldMs(const Rules& r, const Sample& s) {
    uint32_t ms = r.holdMs;
    if (s.hold > 0.0f && std::isfinite(s.hold)) {
        const float want = s.hold * 1000.0f + 250.0f;
        if (want > static_cast<float>(ms)) {
            ms = want >= static_cast<float>(kMostHoldMs) ? kMostHoldMs : static_cast<uint32_t>(want);
        }
    }
    return ms;
}

// --- The machine: one per kind --------------------------------------------------------------------

class Machine {
public:
    // `others` true: another kind is acting now (the registry's lock). `pressed`: the player's
    // right trigger was pressed for this kind (the registry's pick); Decision::byTrigger says it
    // was used (acted, refused by a blocker, or nothing to do now it is pressing already).
    Decision Update(const Rules& r, const Sample& s, const Blockers& b, uint64_t now,
                    bool others = false, bool pressed = false) {
        Decision d;
        // A press in progress runs out whatever happens next.
        if (pressAt_ != 0) {
            if (now - pressAt_ < holdMs_) {
                d.hold = true;
            } else {
                pressAt_ = 0;
                d.event = Event::Release;
            }
            d.target = taken_;
            d.holdMs = holdMs_;
        }
        if (s.opposite) {
            oppositeAt_ = now == 0 ? 1 : now;
            if (d.event == Event::None) d.event = Event::Opposite;
        }
        d.off = oppositeAt_ != 0 && now >= oppositeAt_
                    ? static_cast<float>(now - oppositeAt_) / 1000.0f
                    : -1.0f;
        d.gate = GateAt(r, d.off);
        if (d.gate.state != gateWas_) {
            gateWas_ = d.gate.state;
            if (d.event == Event::None) d.event = Event::GateMove;
        }
        if (!r.on) {
            const uint64_t keep = oppositeAt_;
            *this = Machine();
            oppositeAt_ = keep;
            d.why = Why::Off;
            d.hold = false;
            return d;
        }
        // Away from the one acted on (gone, another, or out past the full zone) for `rearm` s:
        // a new approach.
        const bool away = !s.present || s.target != taken_ || !(s.reach <= kRearmZone) || s.done;
        if (away && taken_ != 0) {
            if (awaySince_ == 0) awaySince_ = now == 0 ? 1 : now;
            if (static_cast<float>(now - awaySince_) >= r.rearm * 1000.0f && pressAt_ == 0) {
                taken_ = 0;
                tries_ = 0;
                awaySince_ = 0;
            }
        } else {
            awaySince_ = 0;
        }
        if (s.done) {
            tries_ = 0;
            taken_ = 0;
            Reset();
            d.why = Why::Done;
            d.tries = 0;
            return d;
        }
        d.tries = tries_;
        d.target = d.target ? d.target : s.target;
        if (!s.present) {
            Reset();
            d.why = Why::NoTarget;
            return d;
        }
        // The right trigger: the player's own press at it, in its full zone (the game's own, for
        // a prompt): at once, whatever the gate after a dismount, the approach or the tries.
        if (pressed && r.trigger && s.reach <= 1.0f) {
            d.inZone = true;
            d.byTrigger = true;
            if (pressAt_ != 0) {
                d.why = Why::Act;  // pressing it already
                return d;
            }
            Why block = Why::Act;
            if (b.notPlay) block = Why::NotPlay;
            else if (b.riding) block = Why::Riding;
            else if (b.busy) block = Why::Busy;
            else if (b.fist) block = Why::Fist;
            else if (b.tooFast) block = Why::TooFast;
            if (block != Why::Act) {
                d.why = block;
                d.event = Event::Refused;
                return d;
            }
            if (lastAct_ != 0 &&
                static_cast<float>(now - lastAct_) < tune::kTriggerCooldown * 1000.0f) {
                d.byTrigger = false;  // not used: the press waits (the registry's latch)
                d.why = Why::Cooldown;
                return d;
            }
            return Do(r, s, now, taken_ == s.target && tries_ > 0, &d);
        }
        if (d.gate.state == GateState::Shut) {
            Reset();
            d.why = Why::Shut;
            return d;
        }
        d.inZone = s.reach <= d.gate.scale;
        if (!d.inZone) {
            Reset();
            d.why = Why::OutOfZone;
            return d;
        }
        if (!r.autoOn) {
            Reset();
            d.why = Why::Manual;
            return d;
        }
        const bool knowsFacing = std::isfinite(s.facingCos);
        const float cone = std::cos(r.facing * 3.14159265f / 180.0f);
        const bool facingIt = knowsFacing && r.facing > 0.0f && s.facingCos >= cone;
        // The cone as a must (the prompts): only with no standing-facing rule.
        if (r.facing > 0.0f && r.face < 0.0f && knowsFacing && !facingIt) {
            Reset();
            d.why = Why::Away;
            return d;
        }
        // Faster than the kind's `slow` (a run past it): neither the walk at it nor standing at it
        // counts, and no retry; the dwell starts again once he is at a walk.
        const float pace = std::isfinite(s.speed) ? s.speed : std::fabs(s.approach);
        const bool hurried = r.slow > 0.0f && s.moved && pace > r.slow;
        const bool moving = !hurried && s.moved && s.approach >= d.gate.speed;
        const bool pushing = !hurried && r.stick && s.stick >= kStickMoves;
        const bool jumping = !hurried && r.jump && s.moved && std::fabs(s.rise) >= kJumpSpeed &&
                             s.approach >= -kJumpAway;
        const bool standing =
            !hurried && r.face >= 0.0f && facingIt && d.gate.state == GateState::Easy;
        movingSince_ = moving || pushing || jumping ? (movingSince_ ? movingSince_ : Stamp(now)) : 0;
        facingSince_ = standing ? (facingSince_ ? facingSince_ : Stamp(now)) : 0;
        const bool movedLongEnough =
            movingSince_ != 0 && static_cast<float>(now - movingSince_) >= r.dwell * 1000.0f;
        const float faceFor = r.face > r.dwell ? r.face : r.dwell;
        const bool facedLongEnough =
            facingSince_ != 0 && static_cast<float>(now - facingSince_) >= faceFor * 1000.0f;
        d.approaching = movedLongEnough || facedLongEnough;
        const bool retry = taken_ == s.target && tries_ > 0;
        if (retry && tries_ >= r.tries) {
            d.why = Why::Taken;
            if (!spentSaid_ && Cool(r, now)) {
                spentSaid_ = true;
                if (d.event == Event::None) d.event = Event::Spent;
            }
            return d;
        }
        if (!d.approaching && (!retry || hurried)) {
            d.why = hurried ? Why::Hurried : movingSince_ || facingSince_ ? Why::Dwell : Why::Still;
            return d;
        }
        if (!Cool(r, now)) {
            d.why = Why::Cooldown;
            return d;
        }
        if (others) {
            d.why = Why::Other;
            return d;
        }
        Why block = Why::Act;
        if (b.notPlay) block = Why::NotPlay;
        else if (b.riding) block = Why::Riding;
        else if (b.fight) block = Why::Fight;
        else if (b.busy) block = Why::Busy;
        else if (b.fist) block = Why::Fist;
        else if (b.tooFast) block = Why::TooFast;
        if (block != Why::Act) {
            d.why = block;
            if (d.event == Event::None) d.event = Event::Refused;
            return d;
        }
        d.why = Why::Act;
        if (d.event != Event::None && d.event != Event::GateMove) return d;  // one event an update
        return Do(r, s, now, retry, &d);
    }

    bool holding() const { return pressAt_ != 0; }
    uintptr_t taken() const { return taken_; }

private:
    // Acting on it now: once per approach (probe), or the call or the button.
    Decision& Do(const Rules& r, const Sample& s, uint64_t now, bool retry, Decision* d) {
        taken_ = s.target;
        lastAct_ = Stamp(now);
        spentSaid_ = false;
        d->target = s.target;
        d->why = Why::Act;
        if (r.probe) {
            d->event = Event::Would;
            tries_ = r.tries;  // once per approach
            spentSaid_ = true;
            d->tries = tries_;
            return *d;
        }
        d->event = retry ? Event::Retry : Event::Act;
        tries_ = retry ? tries_ + 1 : 1;
        d->tries = tries_;
        d->call = CallThisTry(r, tries_);
        if (!d->call) {
            pressAt_ = Stamp(now);
            holdMs_ = HoldMs(r, s);
            d->holdMs = holdMs_;
            d->hold = true;
        }
        return *d;
    }
    static uint64_t Stamp(uint64_t now) { return now == 0 ? 1 : now; }
    bool Cool(const Rules& r, uint64_t now) const {
        return lastAct_ == 0 || static_cast<float>(now - lastAct_) >= r.cooldown * 1000.0f;
    }
    void Reset() {
        movingSince_ = 0;
        facingSince_ = 0;
    }

    uint64_t oppositeAt_ = 0;
    GateState gateWas_ = GateState::Easy;
    uintptr_t taken_ = 0;
    int tries_ = 0;
    uint64_t awaySince_ = 0;
    uint64_t lastAct_ = 0;
    uint64_t pressAt_ = 0;
    uint32_t holdMs_ = 0;
    uint64_t movingSince_ = 0;
    uint64_t facingSince_ = 0;
    bool spentSaid_ = false;
};

// --- The right trigger -----------------------------------------------------------------------------

// A press of the trigger: squeezed past kTriggerPress after being under kTriggerLetGo.
class TriggerEdge {
public:
    bool Update(float value) {
        if (!std::isfinite(value)) value = 0.0f;
        const bool was = down_;
        if (!down_ && value >= tune::kTriggerPress) down_ = true;
        else if (down_ && value < tune::kTriggerLetGo) down_ = false;
        return down_ && !was;
    }
    bool down() const { return down_; }

private:
    bool down_ = false;
};

// The player's own right trigger, as read before the mod's gates (HeadTracking.cpp), and whether
// that hand is a fist (its grip squeezed too: the punch's, never an interaction).
struct TriggerIn {
    float value = 0.0f;
    bool fist = false;
};

// The kind the right trigger would do now: the ones on with the trigger, their target there and in
// its full zone; the game's own prompt (reach 0) first, then the nearest, then kKinds' order. -1 none.
inline int TriggerKind(const Config& c, const Sample samples[kKindCount]) {
    int best = -1;
    for (int i = 0; i < kKindCount; ++i) {
        const Rules& r = c.rules[i];
        const Sample& s = samples[i];
        if (!r.on || !r.trigger || !s.present || s.done || !(s.reach <= 1.0f)) continue;
        if (best < 0 || s.reach < samples[best].reach) best = i;
    }
    return best;
}

// --- The registry: every kind's machine, one act at a time ----------------------------------------

struct Frame {
    Sample sample[kKindCount];
    Blockers blockers[kKindCount];  // each kind's own (the horse's tooFast, the prompts' fight)
};

struct Result {
    int inRange = -1;      // the kind the right trigger would do now (-1: none: it is the game's)
    bool pressed = false;  // a new press of the right trigger this update
    int by = -1;           // the kind the press went to this update (acted or refused)
    bool took = false;     // the trigger is the interaction's now: keep it off the game's pad
};

class Registry {
public:
    // Walking in only (no right trigger).
    void Update(const Config& c, const Frame& f, uint64_t now, Decision out[kKindCount]) {
        Update(c, f, now, out, TriggerIn{});
    }

    // Each kind in kKinds' order; a kind holding its button, or acting this update, holds the
    // later ones (and, while it holds, the earlier ones) off. The right trigger's press goes to
    // the kind in range (TriggerKind); with none in range it is the game's at once.
    Result Update(const Config& c, const Frame& f, uint64_t now, Decision out[kKindCount],
                  const TriggerIn& t) {
        Result res;
        res.inRange = TriggerKind(c, f.sample);
        const bool edge = edge_.Update(t.value);
        res.pressed = edge && !t.fist;
        if (res.pressed) latchUntil_ = res.inRange >= 0 ? now + tune::kTriggerLatchMs : 0;
        if (!edge_.down()) taking_ = false;
        if (latchUntil_ != 0 && (now > latchUntil_ || res.inRange < 0)) latchUntil_ = 0;
        int holder = -1;
        for (int i = 0; i < kKindCount; ++i) {
            if (machines_[i].holding()) holder = holder < 0 ? i : holder;
        }
        for (int i = 0; i < kKindCount; ++i) {
            const bool others = holder >= 0 && holder != i;
            const bool pressed = latchUntil_ != 0 && i == res.inRange && !others;
            out[i] = machines_[i].Update(c.rules[i], f.sample[i], f.blockers[i], now, others,
                                         pressed);
            const bool acted = out[i].event == Event::Act || out[i].event == Event::Retry;
            if (pressed && out[i].byTrigger) {
                latchUntil_ = 0;
                res.by = i;
                taking_ = taking_ || acted;
            }
            if (holder < 0 && acted) holder = i;
        }
        res.took = taking_ || latchUntil_ != 0;
        return res;
    }
    Machine& operator[](Kind k) { return machines_[static_cast<int>(k)]; }

private:
    Machine machines_[kKindCount];
    TriggerEdge edge_;
    uint64_t latchUntil_ = 0;
    bool taking_ = false;
};

}  // namespace tsv::interaction
