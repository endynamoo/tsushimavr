#pragma once

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "game/VrMenu.h"

// Hand signs (2026-12-07, build/housekeeping/captures/HAND-SIGN-SPELLS-RESEARCH.md): the
// "seal stance" and its signs. Both names are the mod's own.
//
// The seal stance: the prayer clap (game/VrMenu.h's gesture: both grips and both triggers, the
// controllers together and side by side in front of the chest) with nothing in either hand,
// held 0.3 s. Then each controller's turn is taken as its baseline; the stance lasts while
// both grips are held (the triggers may relax).
//
// A sign: each hand tipped about its own X axis (OpenXR's grip pose: +X is the palm's normal,
// so with the palms together both point to the player's right, and a turn about X keeps the
// palms pressed together while the fingers sweep forward or back). Per hand:
//   d = q0^-1 q (the turn since the baseline, in the hand's frame); twist = 2 atan2(d.x, d.w),
//   swing = 2 acos(sqrt(d.w^2 + d.x^2)) (the part off the axis); angle = -twist, so +90 is
//   the fingertips tipped forward, away from the chest (to be confirmed by probe P1).
// Each hand's angle is binned to 45-degree steps (-4..+4, +-4 the same bin, 180) when it is
// within `tolerance` of the step; between steps the last bin is kept (no flicker). A hand
// turned more than `purity` off the axis is unclear: nothing is accepted. The sign is the pair
// (left bin, right bin); (0, 0) is neutral.
//
// Accepting: a sign held `hold` s (not neutral) is accepted; the same sign counts again only
// after the hands left it (neutral or another sign). A sign passed on the way to the next one
// (one hand going on the same way, no neutral between) is replaced by it, so tipping slowly
// through 45 to 90 is one sign. Up to kMaxSigns signs make a chain; `timeout` s with no new one
// clears it (a fizzle). A chain that is a spell and that no longer spell starts with casts at
// once (auto-cast, unless "noautocast"); otherwise it casts when both triggers are let go with
// an exact match, and fizzles if it matches nothing. A cast ends the stance.
//
// Cancel: either grip let go, the hands more than kApartCancel apart (or untracked) for
// kApartS, a weapon taken or anything else that makes the hands busy (VrMenu's Busy, the tanto
// or any weapon, riding, down, a cutscene, a menu), `idle` s with no sign.
//
// After the stance ends (a cast, a cancel), every grip and trigger stays kept from the game
// until all four are let go, and the fists stay muted kMuteAfterS after that.
//
// Spells come from hand_signs.txt (the game folder; the feature is off without it):
//   spell <id> <sign> [<sign> ...]   a sign: L<deg>, R<deg> or both (L-45R+90); steps of 45
//   hold <s>  tolerance <deg>  timeout <s>  purity <deg>  idle <s>
//   noautocast                       only cast on the triggers' release
//   probe                            log both hands' angles while in the stance (P1)
//   off                              the same as no file
// With no valid spell line the built-in table is used: ghost_host = R+90.
//
// Pure: tested in tests/hand_signs_selftest.cpp; xr/HeadTracking.cpp runs it on the XR thread.
namespace tsv::handsigns {

inline constexpr int kMaxSigns = 6;
inline constexpr float kStep = 45.0f;
inline constexpr float kApartCancel = 0.20f;  // m between the controllers
inline constexpr float kApartS = 0.30f;       // that long
inline constexpr float kMuteAfterS = 0.30f;   // the fists stay muted after the stance
inline constexpr float kDegrees = 57.2957795f;

// The built-in table, when hand_signs.txt names no spell.
inline constexpr const char* kDefaultTable = "spell ghost_host R+90\n";

// --- A sign -------------------------------------------------------------------------------

// Each hand's bin: -3..4 (45-degree steps; 4 is 180, -4 is written as 4).
struct Sign {
    int l = 0;
    int r = 0;
    bool Neutral() const { return l == 0 && r == 0; }
    bool operator==(const Sign& o) const { return l == o.l && r == o.r; }
    bool operator!=(const Sign& o) const { return !(*this == o); }
};

inline int NormalBin(int bin) {
    bin %= 8;
    if (bin <= -4) bin += 8;
    if (bin > 4) bin -= 8;
    return bin;  // -3..4
}

// "L-45R+90", "R+90", "L+180"; neutral is "0".
inline std::string SignText(const Sign& s) {
    std::string text;
    auto add = [&](char hand, int bin) {
        if (bin == 0) return;
        const int deg = bin * 45;
        text += hand;
        text += deg > 0 ? "+" : "-";
        text += std::to_string(deg > 0 ? deg : -deg);
    };
    add('L', s.l);
    add('R', s.r);
    return text.empty() ? "0" : text;
}

// One sign's text: L and/or R, each with a whole number of degrees, a step of 45 in -180..180
// (+ optional). A hand not named is upright. False if it is not a sign, or both upright.
inline bool ParseSign(const std::string& text, Sign* out) {
    Sign s;
    bool seen[2] = {false, false};
    size_t i = 0;
    if (text.empty()) return false;
    while (i < text.size()) {
        const char hand = text[i];
        const int side = hand == 'L' || hand == 'l' ? 0 : hand == 'R' || hand == 'r' ? 1 : -1;
        if (side < 0 || seen[side]) return false;
        seen[side] = true;
        ++i;
        int sign = 1;
        if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
            sign = text[i] == '-' ? -1 : 1;
            ++i;
        }
        if (i >= text.size() || text[i] < '0' || text[i] > '9') return false;
        int deg = 0;
        while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
            deg = deg * 10 + (text[i] - '0');
            if (deg > 360) return false;
            ++i;
        }
        if (deg % 45 != 0 || deg > 180) return false;
        const int bin = NormalBin(sign * deg / 45);
        (side == 0 ? s.l : s.r) = bin;
    }
    if (s.Neutral()) return false;
    *out = s;
    return true;
}

// --- The spell table ----------------------------------------------------------------------

struct Spell {
    std::string id;
    std::vector<Sign> signs;
};

struct Config {
    bool on = false;
    std::vector<Spell> spells;
    bool builtIn = true;      // the built-in table (no spell line in the file)
    float hold = 0.25f;       // s
    float tolerance = 15.0f;  // degrees round each step
    float timeout = 2.0f;     // s between signs
    float purity = 35.0f;     // degrees off the axis
    float idle = 8.0f;        // s in the stance with no sign
    bool autocast = true;
    bool probe = false;
    int badLines = 0;         // lines not understood (the log says the first)
    std::string firstBad;
};

inline std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (a < b && space(s[a])) ++a;
    while (b > a && space(s[b - 1])) --b;
    return s.substr(a, b - a);
}

inline std::vector<std::string> Words(const std::string& line) {
    std::vector<std::string> words;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
        const size_t start = i;
        while (i < line.size() && line[i] != ' ' && line[i] != '\t') ++i;
        if (i > start) words.push_back(line.substr(start, i - start));
    }
    return words;
}

inline bool Number(const std::string& word, float lo, float hi, float* out) {
    char* end = nullptr;
    const float v = std::strtof(word.c_str(), &end);
    if (end == word.c_str() || *end != '\0' || !(v >= lo) || !(v <= hi)) return false;
    *out = v;
    return true;
}

inline bool SameSigns(const std::vector<Sign>& a, const std::vector<Sign>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

// Reads one line of the table into `config`. False if it was not understood.
inline bool ParseLine(const std::string& raw, Config* config, bool* off) {
    std::string line = raw;
    const size_t hash = line.find('#');
    if (hash != std::string::npos) line.resize(hash);
    const std::vector<std::string> w = Words(Trim(line));
    if (w.empty()) return true;
    const std::string& key = w[0];
    if (key == "spell") {
        if (w.size() < 3 || w.size() > 2 + static_cast<size_t>(kMaxSigns)) return false;
        Spell spell;
        spell.id = w[1];
        for (size_t i = 2; i < w.size(); ++i) {
            Sign s;
            if (!ParseSign(w[i], &s)) return false;
            spell.signs.push_back(s);
        }
        for (const Spell& other : config->spells) {
            if (other.id == spell.id || SameSigns(other.signs, spell.signs)) return false;
        }
        config->spells.push_back(spell);
        return true;
    }
    if (key == "noautocast" && w.size() == 1) {
        config->autocast = false;
        return true;
    }
    if (key == "probe" && w.size() == 1) {
        config->probe = true;
        return true;
    }
    if (key == "off" && w.size() == 1) {
        *off = true;
        return true;
    }
    if (w.size() != 2) return false;
    if (key == "hold") return Number(w[1], 0.05f, 2.0f, &config->hold);
    if (key == "tolerance") return Number(w[1], 5.0f, 22.0f, &config->tolerance);
    if (key == "timeout") return Number(w[1], 0.5f, 10.0f, &config->timeout);
    if (key == "purity") return Number(w[1], 5.0f, 90.0f, &config->purity);
    if (key == "idle") return Number(w[1], 1.0f, 60.0f, &config->idle);
    return false;
}

// hand_signs.txt: `exists` whether the file is there, `text` its words.
inline Config Parse(bool exists, const std::string& text) {
    Config config;
    bool off = false;
    for (size_t at = 0; at < text.size();) {
        const std::string line = vrmenu::NextLine(text, &at);
        if (!ParseLine(line, &config, &off)) {
            if (config.badLines++ == 0) config.firstBad = Trim(line);
        }
    }
    config.builtIn = config.spells.empty();
    if (config.builtIn) {
        bool unused = false;
        Config table;
        ParseLine(kDefaultTable, &table, &unused);
        config.spells = table.spells;
    }
    config.on = exists && !off;
    return config;
}

// The spell `signs` is, or -1.
inline int SpellOf(const Config& config, const std::vector<Sign>& signs) {
    for (size_t i = 0; i < config.spells.size(); ++i) {
        if (SameSigns(config.spells[i].signs, signs)) return static_cast<int>(i);
    }
    return -1;
}

// Some spell starts with `signs` and is longer.
inline bool LongerStarts(const Config& config, const std::vector<Sign>& signs) {
    for (const Spell& spell : config.spells) {
        if (spell.signs.size() <= signs.size()) continue;
        bool same = true;
        for (size_t i = 0; i < signs.size() && same; ++i) same = spell.signs[i] == signs[i];
        if (same) return true;
    }
    return false;
}

// --- The angles ---------------------------------------------------------------------------

// Quaternions as x, y, z, w (OpenXR's order).
inline void Multiply(const float a[4], const float b[4], float out[4]) {
    const float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    const float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    const float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    const float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    out[0] = x;
    out[1] = y;
    out[2] = z;
    out[3] = w;
}

inline bool Normalized(const float q[4], float out[4]) {
    const float n = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
    if (!(n > 0.25f) || !(n < 4.0f)) return false;
    const float s = 1.0f / std::sqrt(n);
    for (int i = 0; i < 4; ++i) out[i] = q[i] * s;
    return true;
}

// One hand's sign angle (degrees, -180..180: +90 the fingertips tipped forward) and its swing
// off the X axis (degrees, 0..180), from the baseline `q0` to `q`. False if either is no turn.
inline bool Angle(const float q0[4], const float q[4], float* angle, float* swing) {
    float a[4], b[4];
    if (!Normalized(q0, a) || !Normalized(q, b)) return false;
    const float inverse[4] = {-a[0], -a[1], -a[2], a[3]};
    float d[4];
    Multiply(inverse, b, d);
    if (d[3] < 0.0f) {  // the same turn: keep w >= 0 so the twist is within -180..180
        for (int i = 0; i < 4; ++i) d[i] = -d[i];
    }
    float twist = 2.0f * std::atan2(d[0], d[3]) * kDegrees;  // -180..180
    if (twist <= -180.0f) twist += 360.0f;
    const float onAxis = std::sqrt(d[3] * d[3] + d[0] * d[0]);
    *swing = 2.0f * std::acos(std::fmin(1.0f, onAxis)) * kDegrees;
    *angle = twist == 0.0f ? 0.0f : -twist;
    if (*angle <= -180.0f) *angle += 360.0f;
    return true;
}

// The bin of `angle` with hysteresis: within `tolerance` of a step that step, else `last`.
inline int Quantize(float angle, int last, float tolerance) {
    if (!std::isfinite(angle)) return last;
    const float steps = angle / kStep;
    const int nearest = static_cast<int>(std::lround(steps));
    const float off = std::fabs(angle - kStep * static_cast<float>(nearest));
    if (off <= tolerance) return NormalBin(nearest);
    return last;
}

// --- The recognizer -----------------------------------------------------------------------

// What keeps the stance from starting, or ends it.
struct Busy {
    vrmenu::Busy hands;     // the menu's: sword, bow, gadget, reins, standoff, skip
    bool weapon = false;    // the tanto or any weapon in a hand
    bool riding = false;
    bool down = false;      // dead or downed
    bool cutscene = false;
    bool menu = false;      // the game's menu or the VR menu
};

enum class Cancel { None, Grip, Apart, Busy, Idle, Off };

inline const char* CancelName(Cancel why) {
    switch (why) {
        case Cancel::Grip: return "a grip let go";
        case Cancel::Apart: return "hands apart";
        case Cancel::Busy: return "hands busy";
        case Cancel::Idle: return "no sign for too long";
        case Cancel::Off: return "turned off or out of play";
        default: return "";
    }
}

enum class Fizzle { None, Timeout, NoMatch, TooLong };

inline const char* FizzleName(Fizzle why) {
    switch (why) {
        case Fizzle::Timeout: return "no next sign in time";
        case Fizzle::NoMatch: return "no spell is these signs";
        case Fizzle::TooLong: return "too many signs";
        default: return "";
    }
}

// The reason a busy state ends or refuses the stance, for the log.
inline const char* BusyName(const Busy& b) {
    if (b.hands.sword) return "sword in hand";
    if (b.weapon) return "a weapon in hand";
    if (b.hands.bow) return "bow up";
    if (b.hands.gadget) return "gadget in hand";
    if (b.hands.reins) return "on the reins";
    if (b.hands.standoff) return "standoff";
    if (b.hands.skip) return "cutscene skip";
    if (b.riding) return "riding";
    if (b.down) return "down";
    if (b.cutscene) return "cutscene";
    if (b.menu) return "menu";
    return "";
}

inline bool AnyBusy(const Busy& b) {
    return b.hands.sword || b.hands.bow || b.hands.gadget || b.hands.reins || b.hands.standoff ||
           b.hands.skip || b.weapon || b.riding || b.down || b.cutscene || b.menu;
}

struct Input {
    float dt = 0.0f;
    bool inPlay = false;          // the headset shows the game from Jin's eyes
    vrmenu::Hands hands;          // grips, triggers, the controllers (raw) and the head
    bool turnValid[2] = {false, false};
    float turn[2][4] = {{0, 0, 0, 1}, {0, 0, 0, 1}};  // each controller's raw orientation
    Busy busy;
};

struct HandState {
    float angle = 0.0f;  // degrees, + forward
    float swing = 0.0f;  // degrees off the axis
    int bin = 0;
    bool clear = false;  // swing within purity
};

enum class State { Idle, Building, Stance, After };

struct Output {
    bool entered = false;
    int accepted = 0;         // the chain's length when a sign was accepted now, else 0
    bool replaced = false;    // it replaced the sign passed on the way to it
    int acceptHand = -1;      // the hand that moved: 0 left, 1 right, 2 both
    Sign sign;                // the sign accepted
    int cast = -1;            // the spell cast now (Config::spells), else -1
    Fizzle fizzled = Fizzle::None;
    Cancel cancelled = Cancel::None;
    const char* busyWhy = "";  // Cancel::Busy: what
    bool stance = false;      // in the seal stance now
    // The game gets no grips and no triggers (the clap forming or held, the stance, or after
    // it until all four are let go).
    bool blockHands = false;
    bool muteFists = false;   // the stance, its forming, and kMuteAfterS after
    HandState hand[2];
    float relative = 0.0f;    // right angle minus left
    int chain = 0;            // signs in the chain now
};

// The hands' shape as the clap's, but without the buttons: together, side by side, at the
// chest. Used to keep the presses from the game from the first one.
inline bool TogetherAtChest(const vrmenu::Hands& h) {
    vrmenu::Hands pressed = h;
    pressed.grip[0] = pressed.grip[1] = pressed.trigger[0] = pressed.trigger[1] = 1.0f;
    return vrmenu::Shape(pressed) == vrmenu::Why::Clap;
}

inline float Apart(const vrmenu::Hands& h) {
    float gap[3];
    for (int i = 0; i < 3; ++i) gap[i] = h.at[1][i] - h.at[0][i];
    return std::sqrt(vrmenu::Dot3(gap, gap));
}

class Recognizer {
public:
    void SetConfig(const Config& config) { config_ = config; }
    const Config& config() const { return config_; }
    State state() const { return state_; }
    const std::vector<Sign>& chain() const { return chain_; }

    Output Update(const Input& in) {
        Output out;
        float dt = in.dt;
        if (!(dt > 0.0f)) dt = 0.0f;
        if (dt > 0.1f) dt = 0.1f;  // a hitch is not a hold
        const bool any = vrmenu::AnyPressed(in.hands);
        const bool allowed = config_.on && in.inPlay;
        const bool busy = AnyBusy(in.busy);

        if (state_ == State::Stance) {
            Stance(in, dt, allowed, busy, &out);
        } else if (state_ == State::After) {
            if (!any) {
                state_ = State::Idle;
                muteLeft_ = kMuteAfterS;
            }
        }
        if (state_ == State::Idle || state_ == State::Building) {
            const bool forming = allowed && !busy && any && TogetherAtChest(in.hands) &&
                                 in.hands.valid[0] && in.hands.valid[1];
            const bool clap = allowed && !busy &&
                              vrmenu::Check(in.hands, in.busy.hands) == vrmenu::Why::Clap &&
                              in.turnValid[0] && in.turnValid[1];
            if (clap) {
                held_ += dt;
                state_ = State::Building;
                if (held_ >= vrmenu::kHoldS) Enter(in, &out);
            } else {
                held_ = 0.0f;
                state_ = forming ? State::Building : State::Idle;
            }
        }
        if (state_ != State::Idle) muteLeft_ = kMuteAfterS;
        else if (muteLeft_ > 0.0f) muteLeft_ = std::fmax(0.0f, muteLeft_ - dt);
        out.stance = state_ == State::Stance;
        out.blockHands = state_ != State::Idle;
        out.muteFists = state_ != State::Idle || muteLeft_ > 0.0f;
        out.hand[0] = hand_[0];
        out.hand[1] = hand_[1];
        out.relative = hand_[1].angle - hand_[0].angle;
        out.chain = static_cast<int>(chain_.size());
        return out;
    }

    // Ends everything at once (the feature turned off).
    void Reset() {
        state_ = State::Idle;
        held_ = 0.0f;
        chain_.clear();
        muteLeft_ = 0.0f;
        hand_[0] = hand_[1] = HandState();
    }

private:
    void Enter(const Input& in, Output* out) {
        state_ = State::Stance;
        held_ = 0.0f;
        for (int side = 0; side < 2; ++side) {
            Normalized(in.turn[side], base_[side]);
            hand_[side] = HandState();
            hand_[side].clear = true;
        }
        chain_.clear();
        stable_ = Sign();
        stableFor_ = 0.0f;
        armed_ = false;  // neutral is never accepted anyway
        sinceSign_ = 0.0f;
        sinceAccept_ = 0.0f;
        apartFor_ = 0.0f;
        lastAccepted_ = Sign();
        neutralSince_ = true;
        triggersWere_ = true;
        out->entered = true;
    }

    void End(Output* out) {
        state_ = State::After;
        chain_.clear();
        (void)out;
    }

    void Stance(const Input& in, float dt, bool allowed, bool busy, Output* out) {
        // Cancels first.
        if (!allowed) {
            out->cancelled = Cancel::Off;
            End(out);
            return;
        }
        if (in.hands.grip[0] < vrmenu::kRelease || in.hands.grip[1] < vrmenu::kRelease) {
            out->cancelled = Cancel::Grip;
            End(out);
            return;
        }
        if (busy) {
            out->cancelled = Cancel::Busy;
            out->busyWhy = BusyName(in.busy);
            End(out);
            return;
        }
        const bool tracked = in.hands.valid[0] && in.hands.valid[1] && in.turnValid[0] &&
                             in.turnValid[1];
        if (!tracked || !(Apart(in.hands) <= kApartCancel)) {
            apartFor_ += dt;
            if (apartFor_ >= kApartS) {
                out->cancelled = Cancel::Apart;
                End(out);
                return;
            }
        } else {
            apartFor_ = 0.0f;
        }
        sinceSign_ += dt;
        if (sinceSign_ >= config_.idle) {
            out->cancelled = Cancel::Idle;
            End(out);
            return;
        }

        // The angles.
        bool clear = tracked;
        for (int side = 0; side < 2 && tracked; ++side) {
            HandState& h = hand_[side];
            float angle = 0.0f, swing = 0.0f;
            if (!Angle(base_[side], in.turn[side], &angle, &swing)) {
                clear = false;
                continue;
            }
            h.angle = angle;
            h.swing = swing;
            h.clear = swing <= config_.purity;
            if (h.clear) h.bin = Quantize(angle, h.bin, config_.tolerance);
            clear = clear && h.clear;
        }
        const Sign now{hand_[0].bin, hand_[1].bin};

        // The chain's timeout.
        if (!chain_.empty()) {
            sinceAccept_ += dt;
            if (sinceAccept_ >= config_.timeout) {
                out->fizzled = Fizzle::Timeout;
                chain_.clear();
            }
        }

        // Holding a sign.
        if (clear) {
            if (now != stable_) {
                stable_ = now;
                stableFor_ = 0.0f;
                if (now != lastAccepted_) armed_ = true;
                if (now.Neutral()) neutralSince_ = true;
            } else {
                stableFor_ += dt;
            }
            if (!now.Neutral()) sinceSign_ = 0.0f;
            if (armed_ && !now.Neutral() && stableFor_ >= config_.hold) Accept(now, out);
        } else {
            stableFor_ = 0.0f;
        }

        // The triggers let go: a cast on an exact match, else a fizzle.
        const bool triggers = in.hands.trigger[0] >= vrmenu::kPress ||
                              in.hands.trigger[1] >= vrmenu::kPress;
        const bool released = in.hands.trigger[0] < vrmenu::kRelease &&
                              in.hands.trigger[1] < vrmenu::kRelease;
        if (triggersWere_ && released && state_ == State::Stance && !chain_.empty()) {
            const int spell = SpellOf(config_, chain_);
            if (spell >= 0) {
                out->cast = spell;
                End(out);
                return;
            }
            out->fizzled = Fizzle::NoMatch;
            chain_.clear();
        }
        if (triggers) triggersWere_ = true;
        else if (released) triggersWere_ = false;
    }

    void Accept(const Sign& sign, Output* out) {
        armed_ = false;
        sinceSign_ = 0.0f;
        sinceAccept_ = 0.0f;
        // The hand that moved, from the last sign (or neutral).
        const Sign from = neutralSince_ ? Sign() : lastAccepted_;
        const bool movedL = sign.l != from.l, movedR = sign.r != from.r;
        out->acceptHand = movedL && movedR ? 2 : movedL ? 0 : 1;
        // Passed on the way: one hand went on the same way from the last sign, no neutral
        // between; the last sign is replaced.
        bool replace = false;
        if (!neutralSince_ && !chain_.empty() && chain_.back() == lastAccepted_) {
            auto further = [](int a, int b) {  // b is a went on the same way
                return a != 0 && b != 0 && (a > 0) == (b > 0) && std::abs(b) > std::abs(a) &&
                       std::abs(b) <= 4;
            };
            const Sign& last = lastAccepted_;
            replace = (last.r == sign.r && further(last.l, sign.l)) ||
                      (last.l == sign.l && further(last.r, sign.r));
        }
        lastAccepted_ = sign;
        neutralSince_ = false;
        if (replace) {
            chain_.back() = sign;
            out->replaced = true;
        } else {
            if (static_cast<int>(chain_.size()) >= kMaxSigns) {
                out->fizzled = Fizzle::TooLong;
                chain_.clear();
            }
            chain_.push_back(sign);
        }
        out->accepted = static_cast<int>(chain_.size());
        out->sign = sign;
        if (config_.autocast) {
            const int spell = SpellOf(config_, chain_);
            if (spell >= 0 && !LongerStarts(config_, chain_)) {
                out->cast = spell;
                End(out);
            }
        }
    }

    Config config_;
    State state_ = State::Idle;
    float held_ = 0.0f;
    float base_[2][4] = {{0, 0, 0, 1}, {0, 0, 0, 1}};
    HandState hand_[2];
    std::vector<Sign> chain_;
    Sign stable_;
    float stableFor_ = 0.0f;
    bool armed_ = false;
    Sign lastAccepted_;
    bool neutralSince_ = true;
    float sinceSign_ = 0.0f;
    float sinceAccept_ = 0.0f;
    float apartFor_ = 0.0f;
    bool triggersWere_ = false;
    float muteLeft_ = 0.0f;
};

}  // namespace tsv::handsigns
