#pragma once

// Doing the game's world interactions for Jin when he walks, runs or jumps into them (the owner,
// 2026-12-08: "the other right-trigger events, getting through a fence, getting through a little
// trapdoor, need to be the same kind of system. Decouple ... we can use it for more things that we
// don't know we need yet"). Research and design: docs/AUTO-INTERACT.md. No game or XR code here
// (tests/auto_interact_selftest.cpp).
//
// Three parts, each replaceable on its own:
//
//   the registry   one entry per kind of interaction (kKinds): its key in auto_interact.txt, its
//                  default rules and its action. A new kind is one entry in Kind and kKinds, a
//                  detector that fills its Sample, and nothing else here.
//   the detectors  (not here) what each kind sees each update: is there a target, how far into
//                  its zone Jin is (`reach`, 1 at the zone's edge), how fast he goes at it, whether
//                  he faces it, and the opposite action (a dismount). The horse's is CameraProbe's
//                  MeasureAutoMount (AutoMount.h's geometry); the prompts' (squeeze, crawl, door)
//                  is the game's CURRENT CInteract (HandInteractGame.cpp, AutoTraverse.h Classify).
//   the gate       Machine: the same rules for every kind. Zone, approach (speed toward it, a
//                  jump, the stick, or standing in it facing it for a while), dwell, the gate after
//                  the opposite action (shut, then a smaller, harder zone easing to the full one),
//                  cooldown, tries, re-arming once he has left, and the blockers (menus, weapons,
//                  fights, riding, the fist stance, the target moving too fast).
//
// The action is a description (Action: a pad button held for `holdMs`, or a direct game call);
// HeadTracking.cpp performs it. Today every kind presses a pad button; a kind whose `via` is Call
// runs the call registered for it instead (the prompts' `call`: the game's SetState(interact, 2)),
// so moving a kind off the emulated pad later is a change of its entry, not of this machine.
//
// auto_interact.txt (optional; every kind's defaults without it), one statement per line, case
// does not matter, `#` starts a comment:
//   off | on | probe                   all kinds (probe: decide and log, act on nothing)
//   <kind> off | on | probe            one kind: horse, squeeze, crawl, door
//   <kind> radius <cm>                 the zone (horse: to either side of the saddle; prompts:
//                                      only when the prompt's place is known)
//   <kind> speed <cm/s>                toward it (horse) or along his facing (prompts)
//   <kind> facing <deg>                the cone he must face it within (0: any way)
//   <kind> face <s> | face off         standing in the zone facing it this long counts too
//   <kind> dwell <s>                   the approach held this long first
//   <kind> shut <s>  ease <s>          after the opposite action (a dismount): nothing for
//                                      `shut`, then the zone grows back over `ease`
//   <kind> cooldown <s>  rearm <s>  tries <n>
//   <kind> button Y|RT|A|B|X  |  <kind> pad | call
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

namespace tsv::autointeract {

inline constexpr const char* kName = "auto interact";

// --- The registry ---------------------------------------------------------------------------------

enum class Kind : uint8_t { Horse, Squeeze, Crawl, Door, Count };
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
    float radius = 100.0f;    // cm: the zone (reach 1 at its edge); 0: the detector's own zone
    float speed = 40.0f;      // cm/s at it that counts as approaching
    bool stick = false;       // the move stick pushed (kStickMoves) counts as approaching
    bool jump = false;        // a jump or a fall that is not away from it counts too
    float facing = 0.0f;      // degrees: he must face it within this (0: any way)
    float face = -1.0f;       // s standing in the zone facing it that counts too (<0: never)
    float dwell = 0.0f;       // s the approach must hold first
    float shut = 0.0f;        // s after the opposite action with nothing
    float ease = 0.0f;        // s from the hard zone to the full one after that
    float hardScale = 1.0f;   // of the zone, when the gate opens
    float hardSpeed = 0.0f;   // cm/s needed then (eases to `speed`)
    float cooldown = 1.0f;    // s between two actions of this kind
    float rearm = 0.0f;       // s away from the target before it is acted on again
    int tries = 1;            // actions on one approach while the target is still there
    Button button = Button::Y;
    Via via = Via::Pad;
    uint32_t holdMs = 150;    // how long the pad button is held

    bool operator==(const Rules& o) const {
        return on == o.on && probe == o.probe && radius == o.radius && speed == o.speed &&
               stick == o.stick && jump == o.jump && facing == o.facing && face == o.face &&
               dwell == o.dwell && shut == o.shut && ease == o.ease &&
               hardScale == o.hardScale && hardSpeed == o.hardSpeed &&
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
    Rules defaults;
};

namespace detail {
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
// `radius` and `facing` only apply when the prompt's place is known.
inline constexpr Rules PromptRules(bool on) {
    Rules r;
    r.on = on;
    r.radius = 300.0f;
    r.speed = 40.0f;      // cm/s along his facing
    r.stick = true;       // pushing into it while the gap stops him
    r.facing = 60.0f;
    r.dwell = 0.2f;
    r.cooldown = 3.0f;
    r.rearm = 1.0f;       // the game's prompt flickers off for 0.25 s at times
    r.tries = 1;
    r.button = Button::Y; // the game's interact (bout 232)
    r.holdMs = 150;
    return r;
}
}  // namespace detail

// The kinds, in the order they are decided: the first that acts on an update holds the others off.
inline constexpr KindInfo kKinds[kKindCount] = {
    {Kind::Horse, "horse", "horse mount", "dismount", detail::HorseRules()},
    {Kind::Squeeze, "squeeze", "squeeze-through", nullptr, detail::PromptRules(true)},
    {Kind::Crawl, "crawl", "crawlspace", nullptr, detail::PromptRules(true)},
    // Off: the push of an open hand opens doors (HandInteract.h); `door on` walks through them.
    {Kind::Door, "door", "door", nullptr, detail::PromptRules(false)},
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

// --- The switch file ------------------------------------------------------------------------------

struct Config {
    Rules rules[kKindCount];
    Config() {
        for (int i = 0; i < kKindCount; ++i) rules[i] = kKinds[i].defaults;
    }
    Rules& operator[](Kind k) { return rules[static_cast<int>(k)]; }
    const Rules& operator[](Kind k) const { return rules[static_cast<int>(k)]; }
    bool operator==(const Config& o) const {
        for (int i = 0; i < kKindCount; ++i) {
            if (rules[i] != o.rules[i]) return false;
        }
        return true;
    }
    bool operator!=(const Config& o) const { return !(*this == o); }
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
// One kind's words after its key. Numbers out of range keep the value before.
inline void KindWords(std::istringstream& in, Rules* r) {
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
        } else if (w == "radius") number(0.0f, 1000.0f, &r->radius);
        else if (w == "speed") number(0.0f, 500.0f, &r->speed);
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
            detail::KindWords(in, &c[kind]);
        } else if (first == "off" || first == "on" || first == "probe") {
            for (Rules& r : c.rules) {
                if (first == "off") r.on = false;
                else if (first == "probe") r.on = r.probe = true;
                else r.on = true;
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
    std::snprintf(out, size,
                  "%s: %s; zone %.0f cm, %.0f cm/s%s%s, facing it %s, standing facing it %s, "
                  "dwell %.2f s; %s %.1f s then %.0f%% and %.0f cm/s easing over %.1f s; "
                  "cooldown %.1f s, rearm %.1f s, %d tr%s; %s",
                  info.name, r.probe ? "PROBE (logs only)" : "ON", r.radius, r.speed,
                  r.stick ? " or the stick" : "", r.jump ? " or a jump" : "", cone, face, r.dwell,
                  info.opposite ? info.opposite : "after the opposite", r.shut,
                  r.hardScale * 100.0f, r.hardSpeed, r.ease, r.cooldown, r.rearm, r.tries,
                  r.tries == 1 ? "y" : "ies",
                  r.via == Via::Call ? "the game's call" : ButtonName(r.button));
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

struct Sample {
    bool present = false;     // a target of this kind is there (his horse; the prompt)
    uintptr_t target = 0;     // which (the horse; the CInteract), for once per approach
    float reach = INFINITY;   // how far into the FULL zone: 1 at its edge (0: the game's zone)
    bool moved = false;       // `approach` and `rise` are known
    float approach = 0.0f;    // cm/s at it
    float rise = 0.0f;        // cm/s up (negative: falling)
    float stick = 0.0f;       // the move stick, 0 to 1
    float facingCos = NAN;    // cos of the angle between his facing and the way to it
    bool done = false;        // the action happened (he is in the saddle): no more tries
    bool opposite = false;    // the opposite action happened this update (he got off)
};

struct Blockers {
    bool notPlay = false;   // a menu, a cutscene, out of gameplay
    bool busy = false;      // the sword out, the bow up, a gadget in hand: the button is theirs
    bool fight = false;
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
    Cooldown,
    Taken,      // acted on this approach already: leave it first
    Other,      // another kind acts now
    NotPlay,
    Busy,
    Fight,
    Riding,
    Fist,
    TooFast,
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
        case Why::Cooldown: return "just acted";
        case Why::Taken: return "acted on this approach already";
        case Why::Other: return "another kind acts";
        case Why::NotPlay: return "a menu or a cutscene";
        case Why::Busy: return "a weapon or gadget has the button";
        case Why::Fight: return "a fight is on";
        case Why::Riding: return "riding";
        case Why::Fist: return "the fist stance";
        case Why::TooFast: return "it moves too fast";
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
    uintptr_t target = 0;
    Gate gate;
    float off = -1.0f;        // s since the opposite action, -1 none
    bool inZone = false;
    bool approaching = false; // moving at it enough, a jump, the stick, or facing it long enough
    int tries = 0;
};

// --- The machine: one per kind --------------------------------------------------------------------

class Machine {
public:
    // `others` true: another kind is acting now (the registry's lock).
    Decision Update(const Rules& r, const Sample& s, const Blockers& b, uint64_t now,
                    bool others = false) {
        Decision d;
        // A press in progress runs out whatever happens next.
        if (pressAt_ != 0) {
            if (now - pressAt_ < r.holdMs) {
                d.hold = true;
            } else {
                pressAt_ = 0;
                d.event = Event::Release;
            }
            d.target = taken_;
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
        const bool knowsFacing = std::isfinite(s.facingCos);
        const float cone = std::cos(r.facing * 3.14159265f / 180.0f);
        const bool facingIt = knowsFacing && r.facing > 0.0f && s.facingCos >= cone;
        // The cone as a must (the prompts): only with no standing-facing rule.
        if (r.facing > 0.0f && r.face < 0.0f && knowsFacing && !facingIt) {
            Reset();
            d.why = Why::Away;
            return d;
        }
        const bool moving = s.moved && s.approach >= d.gate.speed;
        const bool pushing = r.stick && s.stick >= kStickMoves;
        const bool jumping = r.jump && s.moved && std::fabs(s.rise) >= kJumpSpeed &&
                             s.approach >= -kJumpAway;
        const bool standing = r.face >= 0.0f && facingIt && d.gate.state == GateState::Easy;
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
        if (!retry && !d.approaching) {
            d.why = movingSince_ || facingSince_ ? Why::Dwell : Why::Still;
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
        taken_ = s.target;
        lastAct_ = Stamp(now);
        spentSaid_ = false;
        d.target = s.target;
        if (r.probe) {
            d.event = Event::Would;
            tries_ = r.tries;  // once per approach
            spentSaid_ = true;
            d.tries = tries_;
            return d;
        }
        d.event = retry ? Event::Retry : Event::Act;
        ++tries_;
        d.tries = tries_;
        if (r.via == Via::Pad) {
            pressAt_ = Stamp(now);
            d.hold = true;
        }
        return d;
    }

    bool holding() const { return pressAt_ != 0; }
    uintptr_t taken() const { return taken_; }

private:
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
    uint64_t movingSince_ = 0;
    uint64_t facingSince_ = 0;
    bool spentSaid_ = false;
};

// --- The registry: every kind's machine, one act at a time ----------------------------------------

struct Frame {
    Sample sample[kKindCount];
    Blockers blockers[kKindCount];  // each kind's own (the horse's tooFast, the prompts' fight)
};

class Registry {
public:
    // Each kind in kKinds' order; a kind holding its button, or acting this update, holds the
    // later ones (and, while it holds, the earlier ones) off.
    void Update(const Config& c, const Frame& f, uint64_t now, Decision out[kKindCount]) {
        int holder = -1;
        for (int i = 0; i < kKindCount; ++i) {
            if (machines_[i].holding()) holder = holder < 0 ? i : holder;
        }
        for (int i = 0; i < kKindCount; ++i) {
            const bool others = holder >= 0 && holder != i;
            out[i] = machines_[i].Update(c.rules[i], f.sample[i], f.blockers[i], now, others);
            if (holder < 0 && (out[i].event == Event::Act || out[i].event == Event::Retry)) {
                holder = i;
            }
        }
    }
    Machine& operator[](Kind k) { return machines_[static_cast<int>(k)]; }

private:
    Machine machines_[kKindCount];
};

}  // namespace tsv::autointeract
