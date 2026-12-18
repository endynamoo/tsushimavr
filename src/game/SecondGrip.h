#pragma once

// The second hand on a two-handed grip stays on the handle as the first one does
// (second_grip.txt). No game or Windows code here, so it can be tested on its own
// (two_hand_selftest, hilt_anchor_selftest). HiltAnchor.h LeftHold (the katana in the right hand,
// the left as its second) and TwoHand.h TwoHand (every other pair, poles too) both use it.
//
// The owner, 2026-12-18: "We need to improve two handing so the 2nd grip stays on the hilt as
// good as the first grip."
//
// Why the second hand let go (the live log of 2026-12-18 09:00 and bout 378's): 14 of the 20
// let-gos of the katana's left hand were its 40 cm limit (the player's left wrist from its place
// on the hilt AS SHOWN), in swings: 09:00:14.367 54.2 cm in a 2833 cm/s heavy swing, 09:00:40.742
// 43.1 cm just after the blade-in-body pushed the shown blade 12 cm, 13:25:18.018 41.3 cm... The
// place is on the shown sword, which only the RIGHT hand turns, about 15 cm down the handle from
// it: a turn of the right wrist swings that place round, and two controllers are never held as
// one (up to 42 cm apart in a swing, both grips held). 4 were the grip's: up for an image or a few
// (13:25:49.205 down again 0.20 s later, 13:29:55.097 0.15 s later), and one image was enough.
// One was the death's (13:26:24.113), the main hand's own let-go.
//
// The first hand lets go only when its grip goes up, never by a distance or for a hand that was
// lost (NativeDraw.h, State::Held). The second hand now does the same:
//   - its grip: down while the pad says so or its analog value is `release` or more (a press is
//     0.5, the pad's), and let go only after it has been up for `debounce` s;
//   - pulled clearly apart: the PLAYER's two hands (never the shown handle, so no swing, blade
//     correction, shield stop or arm wobble counts) more than `apart` cm apart for `apart_for` s;
//     under `apart` - kApartBack starts that time again;
//   - the game's arms (a pair, a parry's counter, a climb): held through them, at most
//     `game_arms` s;
//   - a hand that was lost: held, as the first is;
//   - the main hand's (the weapon left it, went in, a force pull): at once, as before (the caller's).
//
// second_grip.txt (not shipped: no file is these numbers); its words are live, any line:
//   old              the rule before 2026-12-18 (40 cm from its place on the shown handle, the
//                    grip up for one image, the game's arms or a lost hand: let go at once)
//   apart <cm>       the hands this far apart let go (80: twice the old 40)
//   apart_for <s>    for this long (0.12)
//   release <0..1>   the grip's value under which it is up (0.3)
//   debounce <s>     and for how long before it lets go (0.25)
//   game_arms <s>    the longest it is held while the game has the arms (2)

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace tsv::secondgrip {

inline constexpr float kOldLetGo = 40.0f;   // cm from its place: the old rule (LeftHold, TwoHand)
inline constexpr float kApartBack = 10.0f;  // cm under `apart` that starts its time again

struct Config {
    bool old = false;
    float apart = 80.0f;
    float apartFor = 0.12f;
    float release = 0.3f;
    float debounce = 0.25f;
    float gameArms = 2.0f;
};

inline bool Same(const Config& a, const Config& b) {
    return a.old == b.old && a.apart == b.apart && a.apartFor == b.apartFor && a.release == b.release &&
           a.debounce == b.debounce && a.gameArms == b.gameArms;
}

// The words of second_grip.txt (any line, any order; an unknown word or a number out of its range
// is left out, its default kept).
inline Config Parse(const std::string& text) {
    Config c;
    std::vector<std::string> words;
    {
        std::istringstream in(text);
        std::string w;
        while (in >> w) words.push_back(w);
    }
    for (size_t i = 0; i < words.size(); ++i) {
        const std::string& w = words[i];
        const auto number = [&](float lo, float hi, float* out) {
            if (i + 1 >= words.size()) return;
            char* end = nullptr;
            const float v = std::strtof(words[i + 1].c_str(), &end);
            if (end && *end == '\0' && end != words[i + 1].c_str() && std::isfinite(v) && v >= lo &&
                v <= hi) {
                *out = v;
                ++i;
            }
        };
        if (w == "old") c.old = true;
        else if (w == "apart") number(20.0f, 300.0f, &c.apart);
        else if (w == "apart_for") number(0.0f, 2.0f, &c.apartFor);
        else if (w == "release") number(0.0f, 0.5f, &c.release);
        else if (w == "debounce") number(0.0f, 2.0f, &c.debounce);
        else if (w == "game_arms") number(0.0f, 30.0f, &c.gameArms);
    }
    return c;
}

// Why a second hand let go. Main: the main hand's (the caller's own words say which).
enum class Cause : uint8_t { None, Grip, Apart, GameArms, OldGrip, OldAway, OldLost, Main, Count };

inline const char* CauseName(Cause c) {
    switch (c) {
        case Cause::None: return "none";
        case Cause::Grip: return "its grip let go";
        case Cause::Apart: return "the hands pulled apart";
        case Cause::GameArms: return "the game had the arms too long";
        case Cause::OldGrip: return "its grip went up (the old rule)";
        case Cause::OldAway: return "the hand left its place on the shown handle (the old rule)";
        case Cause::OldLost: return "the hand was lost (the old rule)";
        case Cause::Main: return "the main hand's";
        case Cause::Count: break;
    }
    return "?";
}

// The unit of a cause's deciding number, for the log.
inline const char* CauseUnit(Cause c) {
    switch (c) {
        case Cause::Grip:
        case Cause::GameArms: return "s";
        case Cause::Apart:
        case Cause::OldAway: return "cm";
        default: return "";
    }
}

// What the second hands did, for the log every 10 s.
struct Tally {
    int taken = 0;                                     // holds that began
    int let[static_cast<int>(Cause::Count)] = {};      // let-gos by cause
    float letMost[static_cast<int>(Cause::Count)] = {};  // and the most of each one's number
    float held = 0.0f;       // s held in all
    int dips = 0;            // the grip up and down again before `debounce`: kept
    float mostDip = 0.0f;    // s
    int pastOld = 0;         // times past the old 40 cm from its place, kept
    float mostAway = 0.0f;   // cm from its place, the most
    int gameSpells = 0;      // the game's arms came and went, kept
    float mostGame = 0.0f;   // s
    float mostApart = 0.0f;  // cm between the player's hands, the most while held
    bool Any() const {
        if (taken > 0 || held > 0.0f) return true;
        for (int n : let) {
            if (n > 0) return true;
        }
        return false;
    }
    int Lets() const {
        int n = 0;
        for (int k : let) n += k;
        return n;
    }
};

// One line for the log: "held 6.2 s, 3 taken, ...". `limit` the `apart` in use.
inline std::string Describe(const Tally& t, const Config& c) {
    char text[640];
    int at = std::snprintf(text, sizeof(text), "held %.1f s, %d taken, %d let go", t.held, t.taken, t.Lets());
    bool first = true;
    for (int k = 1; k < static_cast<int>(Cause::Count) && at > 0 && at < static_cast<int>(sizeof(text)); ++k) {
        if (t.let[k] == 0) continue;
        const Cause cause = static_cast<Cause>(k);
        at += std::snprintf(text + at, sizeof(text) - at, "%s%s %d", first ? " (" : ", ", CauseName(cause), t.let[k]);
        if (CauseUnit(cause)[0] != '\0' && at < static_cast<int>(sizeof(text))) {
            at += std::snprintf(text + at, sizeof(text) - at, " up to %.2f %s", t.letMost[k], CauseUnit(cause));
        }
        first = false;
    }
    if (!first && at < static_cast<int>(sizeof(text))) at += std::snprintf(text + at, sizeof(text) - at, ")");
    if (at > 0 && at < static_cast<int>(sizeof(text))) {
        std::snprintf(text + at, sizeof(text) - at,
                      "; kept through %d grip dip(s) up to %.2f s, %d time(s) past the old %.0f cm from its "
                      "place (up to %.0f cm), %d spell(s) of the game's arms up to %.1f s; the hands up to "
                      "%.0f cm apart (the limit %.0f cm for %.2f s)%s",
                      t.dips, t.mostDip, t.pastOld, kOldLetGo, t.mostAway, t.gameSpells, t.mostGame, t.mostApart,
                      c.apart, c.apartFor, c.old ? "; the OLD rule (second_grip.txt old)" : "");
    }
    return text;
}

// One image of a held second hand.
struct Input {
    float dt = 0.0f;
    bool grip = false;       // its grip, as the pad has it (xr::GripHeld)
    float value = -1.0f;     // the grip's analog value; under 0: not known
    float apart = NAN;       // cm between the player's two hands (NAN: not known)
    float away = NAN;        // cm from its place on the shown handle (the old rule, and the tally)
    bool known = true;       // the hand is tracked and placed this image
    bool gameArms = false;   // the game has the arms now
};

// Whether the held second hand stays. Start() at each take; Update() each image it holds.
class Keep {
public:
    void Start() { *this = Keep(); }

    Cause Update(const Input& in, const Config& c, Tally* tally = nullptr) {
        const float dt = std::isfinite(in.dt) && in.dt > 0.0f ? in.dt : 0.0f;
        Cause cause = Cause::None;
        number_ = 0.0f;
        if (c.old) {
            if (!in.grip) {
                cause = Cause::OldGrip;
            } else if (in.gameArms) {
                cause = Cause::GameArms;
            } else if (!in.known) {
                cause = Cause::OldLost;
            } else if (in.away > kOldLetGo) {  // false for NAN
                cause = Cause::OldAway;
                number_ = in.away;
            }
        } else {
            cause = New(in, c, dt, tally);
        }
        if (tally) {
            tally->held += dt;
            if (std::isfinite(in.away)) tally->mostAway = std::fmax(tally->mostAway, in.away);
            if (std::isfinite(in.apart)) tally->mostApart = std::fmax(tally->mostApart, in.apart);
            if (cause != Cause::None) Note(cause, number_, tally);
        }
        return cause;
    }

    // The deciding number of the last let-go (s or cm: CauseUnit).
    float number() const { return number_; }
    float up() const { return up_; }  // s the grip has been up

    // A let-go of `cause` with its number, into the tally (the caller's own Main ones too).
    static void Note(Cause cause, float number, Tally* tally) {
        if (!tally) return;
        const int k = static_cast<int>(cause);
        if (k <= 0 || k >= static_cast<int>(Cause::Count)) return;
        ++tally->let[k];
        if (std::isfinite(number)) tally->letMost[k] = std::fmax(tally->letMost[k], number);
    }

private:
    Cause New(const Input& in, const Config& c, float dt, Tally* tally) {
        // The grip: down by the pad or by its value (hysteresis: a press is 0.5, it is up under
        // `release`), and up for `debounce` before it counts.
        const bool down = in.grip || in.value >= c.release;  // false for NAN
        if (down) {
            if (up_ > 0.0f && tally) {
                ++tally->dips;
                tally->mostDip = std::fmax(tally->mostDip, up_);
            }
            up_ = 0.0f;
        } else {
            up_ += dt;
            if (up_ >= c.debounce) {
                number_ = up_;
                return Cause::Grip;
            }
        }
        // Pulled apart: the player's hands, for `apart_for`.
        if (std::isfinite(in.apart)) {
            if (in.apart > c.apart) {
                apartTime_ += dt;
                if (apartTime_ >= c.apartFor) {
                    number_ = in.apart;
                    return Cause::Apart;
                }
            } else if (in.apart < c.apart - kApartBack) {
                apartTime_ = 0.0f;
            }
        }
        // Past the old limit and kept (the tally only).
        const bool over = in.away > kOldLetGo;
        if (over && !overOld_ && tally) ++tally->pastOld;
        overOld_ = over;
        // The game's arms: held through them, for a while.
        if (in.gameArms) {
            game_ += dt;
            if (game_ > c.gameArms) {
                number_ = game_;
                return Cause::GameArms;
            }
        } else {
            if (game_ > 0.0f && tally) {
                ++tally->gameSpells;
                tally->mostGame = std::fmax(tally->mostGame, game_);
            }
            game_ = 0.0f;
        }
        return Cause::None;
    }

    float up_ = 0.0f;
    float apartTime_ = 0.0f;
    float game_ = 0.0f;
    bool overOld_ = false;
    float number_ = 0.0f;
};

}  // namespace tsv::secondgrip
