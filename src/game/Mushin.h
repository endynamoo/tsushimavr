#pragma once

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

// Mushin (無心, "no-mind": the samurai's calm, clear focus in combat), Jin's first ability
// (docs/MUSHIN.md, the owner's design of 2026-12-04). Pure logic, no game code, tested in
// tests/mushin_selftest.cpp; Mushin.cpp ties it to the game.
//
// > "This is the first ability. Name it from the lore, something a samurai would do,
// > signifying focus and slowed-down time. Whenever your hand is at your scabbard and you push
// > the hilt up with the left stick, you get a few seconds of focus."
// > "Make it the dash strike that we use. And make it always hit. Make it strong."
//
// The kick: the left grip on the scabbard, the sword in it, and L3 or a firm push up of the
// left stick (KickEdge, the same as the standoff's kick: one code path). The hilt comes up
// (NativeDraw's thumb push), and the world slows to `slow` for `time` real seconds, through the
// game's clock: one slot, the focus slot, that the standoff's kick shares (SlotOwner). The
// player's hands and view stay real time. Outside a standoff it spends `resolve` of the game's
// Resolve (Jin +0x43A4) when that can be read, none while infinite_resolve.txt is on, and waits
// `cooldown` before the next.
//
// The strike: the first draw-cut in the focus (the drawn blade, the right hand fast) is the
// Mushin strike: Jin dashes to the nearest enemy in front (PickDashTarget) as the game's move
// (realhit, GameMove.h Kind::Mushin, the finisher's hand-over: X aimed at him, the pull), and
// it always lands, ignores his guard and does `damage` times the weapon's (PlanStrike).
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
inline constexpr uint64_t kCooldownDefaultMs = 8000;
inline constexpr uint64_t kCooldownMostMs = 120000;
inline constexpr float kDamageDefault = 6.0f;  // times the weapon's: a basic enemy dies
inline constexpr float kDamageLeast = 1.0f;
inline constexpr float kDamageMost = 100.0f;
inline constexpr uint64_t kToggleDebounceMs = 400;  // a toggle's kick, then not again so soon
inline constexpr float kResolveDefault = 1.0f;  // the game's unit
inline constexpr float kResolveMost = 10.0f;
// Jin + this is his Resolve, a float in the game's units (InfiniteResolve.h kResolveAt,
// docs/RE-NOTES.md "Jin's Resolve"; static, build v1053.9.1110.1020). Used only when the
// game's code there matched at the start (infiniteresolve::PlaceKnown), unless mushin.txt
// gives "resolve at" itself.
inline constexpr uint32_t kResolveAtDefault = 0x43A4;
inline constexpr float kReachDefault = 800.0f;  // cm: the dash goes this far
inline constexpr float kReachLeast = 100.0f;
inline constexpr float kReachMost = 2000.0f;
// Jin at his own speed in the focus (docs/MUSHIN.md "Jin at real speed"): the share of the
// world's slowdown he escapes, 1 (normal real speed, the owner's choice) to 0 (slowed with it).
inline constexpr float kJinShareDefault = 1.0f;
inline constexpr float kJinMostFactor = 20.0f;  // the least `slow` (0.05) escaped in full
// The effects (docs/MUSHIN.md "The effects"): the wind burst's strength at the start (0: none),
// and the lightning's chance on every `lightning every`-th dash strike.
inline constexpr float kWindDefault = 1.0f;
inline constexpr float kLightningDefault = 0.33f;
inline constexpr int kLightningEveryDefault = 3;
inline constexpr int kLightningEveryMost = 20;

struct Settings {
    bool on = false;          // mushin.txt is there
    // A toggle (the owner, 2026-12-06): the kick turns it on, the next kick turns it off; no
    // timer, no cap and no end after the strike. `timer` in mushin.txt brings the timed focus back.
    bool toggle = true;
    float slow = kSlowDefault;
    uint64_t timeMs = kTimeDefaultMs;
    uint64_t cooldownMs = kCooldownDefaultMs;
    float damage = kDamageDefault;
    float resolve = kResolveDefault;  // spent outside standoffs, when Resolve can be read
    uint32_t resolveAt = kResolveAtDefault;  // Jin + this is Resolve (a float)
    bool resolveAtGiven = false;      // "resolve at <hex>" in the file (not the game's checked place)
    bool resolveInt = false;          // "resolve int": it is an int32 there
    bool resolveProbe = false;        // "resolve probe": log what a heal (D-pad down) changes
    float reach = kReachDefault;
    bool dash = true;                 // "nodash": the strike is the player's own hit, no dash
    uint64_t tag = 0;                 // "tag <hex>": one more tag on the strike's hit (dismember)
    float jin = kJinShareDefault;     // "jin <0..1>": how much of the slowdown Jin escapes
    float wind = kWindDefault;        // "wind <0..1>": the burst at the start (0: none)
    float lightning = kLightningDefault;          // "lightning <0..1>": the chance
    int lightningEvery = kLightningEveryDefault;  // "lightning every <n>": on every n-th dash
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
// "tag 7024FE720265" (hex). A number out of range leaves the default.
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    s.on = exists;
    constexpr int kMostWords = 40;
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
        } else if (w == "jin" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v <= 1.0) s.jin = static_cast<float>(v);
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
        } else if (w == "tag" && next) {
            uint64_t tag = 0;
            if (Hex(words[i + 1], &tag)) s.tag = tag;
            ++i;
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
// Never longer than this (real ms), whatever happens.
inline constexpr uint64_t kCapMs = 65000;
// The draw-cut: the drawn blade in the right hand, the wrist this fast (cm/s), as the
// standoff's draw-cut (StandoffInput.h Hold).
inline constexpr float kStrikeHand = 300.0f;

enum class End : uint8_t { None, Timer, StrikeOver, Sheathed, Cutscene, Menu, Death, Off, Standoff, Cap, Kicked };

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
        case End::Standoff: return "a standoff (its kick is the focus there)";
        case End::Cap: return "the cap";
        case End::Kicked: return "kicked off (the toggle)";
    }
    return "?";
}

enum class Refuse : uint8_t { None, Cooldown, Resolve, Locked };

inline const char* RefuseName(Refuse r) {
    switch (r) {
        case Refuse::None: return "none";
        case Refuse::Cooldown: return "still cooling down";
        case Refuse::Resolve: return "not enough Resolve";
        case Refuse::Locked: return "locked until Jin's first standoff";
    }
    return "?";
}

struct FocusInput {
    uint64_t now = 0;          // real ms
    bool on = false;           // mushin.txt
    bool scabbard = false;     // the left grip holds the scabbard
    bool stored = false;       // the sword is in the scabbard
    bool held = false;         // the sword is drawn, in the right hand
    float handSpeed = 0.0f;    // the right wrist, cm/s (large when it is not tracked)
    bool click = false;        // L3 down
    float stickUp = 0.0f;      // the left stick's push up
    bool cutscene = false;     // a scripted camera or a movie
    bool menu = false;         // the pause menu or the title
    bool dead = false;         // Jin has no health
    bool standoff = false;     // the game's standoff runs (its kick is the focus there)
    bool resolveKnown = false; // Resolve can be read
    // The owner: on a new game, not before the first mission's flashback teaches the standoff.
    // Locked only after the intro battle is seen and before any standoff (CameraProbe.cpp).
    bool unlocked = true;
    float resolve = 0.0f;      // what Jin has
    bool struck = false;       // the strike was handed to the game this image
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
};

class Focus {
public:
    FocusOutput Update(const FocusInput& in, const Settings& s) {
        FocusOutput out;
        const Kicked kick = edge_.Update(in.click, mushin::kStickKick ? in.stickUp : 0.0f);
        if (active_) {
            drawnSeen_ = drawnSeen_ || in.held;
            if (in.struck && !struckAt_) {
                struckAt_ = in.now;
            }
            End end = End::None;
            if (!in.on) end = End::Off;
            else if (in.dead) end = End::Death;
            else if (in.cutscene) end = End::Cutscene;
            else if (in.menu) end = End::Menu;
            else if (in.standoff) end = End::Standoff;
            else if (drawnSeen_ && in.stored) end = End::Sheathed;  // the owner, bout 210: sheathing ends it
            else if (s.toggle && kick.kicked && in.now - startAt_ >= kToggleDebounceMs) end = End::Kicked;
            else if (!s.toggle && struckAt_ && in.now - struckAt_ >= kAfterStrikeMs) end = End::StrikeOver;
            else if (!s.toggle && !struckAt_ && in.now - startAt_ >= s.timeMs) end = End::Timer;
            else if (!s.toggle && in.now - startAt_ >= kCapMs) end = End::Cap;
            // The chain (the owner, bout 210): toggled on, the strike re-arms once it is over, so
            // the next draw-cut dashes to the next enemy.
            if (end == End::None && s.toggle && struckAt_ && in.now - struckAt_ >= kAfterStrikeMs) {
                struckAt_ = 0;
                out.rearmed = true;
            }
            if (end != End::None) {
                active_ = false;
                out.ended = end;
                cooldownUntil_ = in.now + (s.toggle ? kToggleDebounceMs : s.cooldownMs);
            } else if (!struckAt_ && in.held && in.handSpeed >= kStrikeHand &&
                       in.handSpeed < 1.0e8f) {
                out.drawCut = true;
            }
        } else if (kick.kicked && in.on && (in.scabbard || (s.toggle && in.held)) && !in.standoff &&
                   !in.dead && !in.cutscene && !in.menu) {
            if (!in.unlocked) {
                out.refused = Refuse::Locked;
            } else if (in.now < cooldownUntil_) {
                out.refused = Refuse::Cooldown;
                out.cooldownLeft = cooldownUntil_ - in.now;
            } else if (in.resolveKnown && s.resolve > 0.0f && in.resolve < s.resolve) {
                out.refused = Refuse::Resolve;
            } else {
                active_ = true;
                drawnSeen_ = false;
                struckAt_ = 0;
                startAt_ = in.now;
                out.started = true;
                out.byStick = kick.byStick;
                out.spend = in.resolveKnown ? s.resolve : 0.0f;
            }
        }
        out.scale = active_ ? s.slow : 1.0f;
        return out;
    }

    bool active() const { return active_; }
    // The strike may still come: the focus runs and nothing was handed to the game yet.
    bool strikeArmed() const { return active_ && !struckAt_; }
    uint64_t startedAt() const { return startAt_; }
    // A kick now would be Mushin's (the left stick click is not the test marker then).
    bool kickWouldCount(const FocusInput& in) const {
        // The sword in the scabbard or drawn (the owner, bout 160: Mushin in a fight).
        // The left hand on the scabbard, the katana drawn or not (bout 164: L3 alone fired it
        // by mistake; L3 is also the test mark).
        return in.on && in.scabbard && !active_ && !in.standoff;
    }

private:
    KickEdge edge_;
    bool active_ = false;
    bool drawnSeen_ = false;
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
        case Owner::Standoff: return "the standoff";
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

// A real hit's damage in Mushin (not the strike): `damage` times, for every hit in the focus.
inline float FocusAmount(float amount, bool mushinActive, float damage) {
    return mushinActive ? amount * damage : amount;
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
