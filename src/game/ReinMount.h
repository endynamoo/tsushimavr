#pragma once

// Getting on and off the horse with the reins (the owner, bouts 106 to 108: "You should have
// to grab it manually with LG/RG and this will replace the interact button for the horse").
// No game or XR code here, so it is tested on its own (tests/rein_mount_selftest.cpp);
// CameraProbe.cpp measures how far each controller is from the reins of Jin's horse while he
// is on foot (FootDistance), and HeadTracking.cpp (TakeReins) feeds this and presses the
// game's button.
//
//   on foot   a grip pressed within `reach` of the reins of his horse (the one he rode last),
//             with that hand empty, the sword put away and the bow down (Y is the heavy
//             attack then), and nearer the reins than the hilt, the scabbard or a gadget,
//             presses the game's mount button (Y, its interact) once. The grip is the
//             reins' from then on: it reaches nothing else, and when he is in the saddle with
//             it still held, it holds the reins (Reins.h, Input::carry) without a new press.
//             Bout 134 (the owner: "I can't do anything to get on there wherever I try to
//             grab. Maybe we should have a highlight to show where to grab"): the bar between
//             the rein ends at the front of the saddle is lit near the hands (MountGlow), the
//             reach is 35 cm, and while the grip is held and he is still on foot the press is
//             tried again every kCooldownMs, kTries times in all.
//   riding    only with `letgo` in rein_mount.txt (off since bout 134: "if I let go of it the
//             reins should just drop and the horse shouldn't move, so I can grab my sword"):
//             once a hand has held the reins on this ride, no hand on them for `letGo`
//             seconds presses the game's dismount button (Y) once. A hand that holds the
//             sword, the bow or a gadget is riding on purpose, not letting go: the time does
//             not run while one does, and after it the player has `afterWeapon` seconds to
//             take the reins again. A ride that never held the reins (he got on with Y, or
//             the game put him there) is never ended here.
//
// One press each time (kPressMs long), and none within kCooldownMs of the last, so that a
// mount that is still under way is not pressed off again. The dismount is pressed once per
// letting go: taking the reins again arms it again.
//
// rein_mount.txt (all optional, in any order of kind): up to two button names, the mount's
// and then the dismount's (Y, B, A or X; Y and Y by default), the word `letgo` (letting go of
// the reins gets him off), then up to three numbers: <let go s> <reach on foot cm> <after a
// weapon s>. no_rein_mount.txt turns this off (the
// reins still work in the saddle, and Y still mounts as in the game).

#include <cmath>
#include <cstdint>

namespace tsv::reinmount {

// RT: the owner, bout 167: "only right trigger mounts the horse".
enum class Button : uint8_t { Y, B, A, X, RT };

inline const char* ButtonName(Button b) {
    switch (b) {
        case Button::Y: return "Y";
        case Button::B: return "B";
        case Button::A: return "A";
        case Button::X: return "X";
        case Button::RT: return "RT";
    }
    return "?";
}

inline constexpr uint64_t kPressMs = 250;
inline constexpr uint64_t kCooldownMs = 1500;
inline constexpr int kTries = 3;  // mount presses while the grip is held on foot

// The highlight on the reins at the saddle, on foot, from the nearest hand's distance to them
// (cm, -1 not known): bright within the reach, faint within kSeen, else none.
inline constexpr float kSeen = 150.0f;
inline float MountGlow(float nearest, float reach) {
    if (!(nearest >= 0.0f) || !std::isfinite(nearest)) {
        return 0.0f;
    }
    return nearest <= reach ? 1.0f : nearest <= kSeen ? 0.35f : 0.0f;
}

struct Config {
    bool on = true;
    Button mount = Button::RT;  // the game's mount (bout 167; Y never mounted)
    Button dismount = Button::Y;
    bool letGoDismount = false;  // `letgo`: no hand on the reins for `letGo` s gets him off
    float letGo = 1.0f;        // s with no hand on the reins: off the horse
    float reach = 35.0f;       // cm from the reins on foot: the grip takes them (25)
    float afterWeapon = 3.0f;  // s to take them again after the sword, the bow or a gadget
};

inline bool Same(const Config& a, const Config& b) {
    return a.on == b.on && a.mount == b.mount && a.dismount == b.dismount &&
           a.letGo == b.letGo && a.reach == b.reach && a.afterWeapon == b.afterWeapon &&
           a.letGoDismount == b.letGoDismount;
}

// rein_mount.txt's text (or null). Words that are not a button or a number, and numbers
// out of range, are skipped.
inline Config Parse(bool on, const char* text) {
    Config c;
    c.on = on;
    int buttons = 0, numbers = 0;
    const char* at = text;
    while (at && *at) {
        while (*at == ' ' || *at == ',' || *at == '\t' || *at == '\r' || *at == '\n') {
            ++at;
        }
        if (!*at) {
            break;
        }
        char word[16] = {};
        int length = 0;
        while (*at && *at != ' ' && *at != ',' && *at != '\t' && *at != '\r' && *at != '\n') {
            if (length < 15) {
                word[length] = *at;
            }
            ++length;
            ++at;
        }
        if (length == 2 && (word[0] == 'R' || word[0] == 'r') && (word[1] == 'T' || word[1] == 't')) {
            if (buttons == 0) {
                c.mount = c.dismount = Button::RT;
            } else if (buttons == 1) {
                c.dismount = Button::RT;
            }
            ++buttons;
            continue;
        }
        if (length == 1) {
            const char l = word[0] >= 'a' && word[0] <= 'z'
                               ? static_cast<char>(word[0] - 'a' + 'A')
                               : word[0];
            Button b;
            bool named = true;
            switch (l) {
                case 'Y': b = Button::Y; break;
                case 'B': b = Button::B; break;
                case 'A': b = Button::A; break;
                case 'X': b = Button::X; break;
                default: named = false; b = Button::Y; break;
            }
            if (named) {
                if (buttons == 0) {
                    c.mount = c.dismount = b;  // one name: both
                } else if (buttons == 1) {
                    c.dismount = b;
                }
                ++buttons;
                continue;
            }
        }
        if (length >= 16) {
            continue;
        }
        {
            char lower[16] = {};
            for (int i = 0; i < length; ++i) {
                const char ch = word[i];
                lower[i] = ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;
            }
            const char* letgo = "letgo";
            bool same = length == 5;
            for (int i = 0; same && i < 5; ++i) {
                same = lower[i] == letgo[i];
            }
            if (same) {
                c.letGoDismount = true;
                continue;
            }
        }
        // A number: digits, one point, no sign.
        float value = 0.0f, scale = 0.0f;
        bool ok = length > 0;
        for (int i = 0; i < length && ok; ++i) {
            const char ch = word[i];
            if (ch >= '0' && ch <= '9') {
                if (scale == 0.0f) {
                    value = value * 10.0f + static_cast<float>(ch - '0');
                } else {
                    value += scale * static_cast<float>(ch - '0');
                    scale *= 0.1f;
                }
            } else if (ch == '.' && scale == 0.0f) {
                scale = 0.1f;
            } else {
                ok = false;
            }
        }
        if (!ok) {
            continue;
        }
        switch (numbers++) {
            case 0:
                if (value >= 0.2f && value <= 10.0f) {
                    c.letGo = value;
                }
                break;
            case 1:
                if (value >= 5.0f && value <= 60.0f) {
                    c.reach = value;
                }
                break;
            case 2:
                if (value >= 0.0f && value <= 20.0f) {
                    c.afterWeapon = value;
                }
                break;
            default: break;
        }
    }
    return c;
}

// cm from `grip` (Jin's model space) to the reins between the two ends `ends` (the world),
// with Jin's root `root` (row-vector, rows forward, left, up, then its place). -1 when the
// ends are not a pair of reins (25.1 cm apart, NativeHorse's joints 10 and 11) or anything
// is not finite.
inline float FootDistance(const float ends[2][3], const float root[16], const float grip[3]) {
    float model[2][3];
    for (int side = 0; side < 2; ++side) {
        const float d[3] = {ends[side][0] - root[12], ends[side][1] - root[13],
                            ends[side][2] - root[14]};
        for (int r = 0; r < 3; ++r) {
            model[side][r] = d[0] * root[r * 4] + d[1] * root[r * 4 + 1] + d[2] * root[r * 4 + 2];
        }
    }
    const float bar[3] = {model[1][0] - model[0][0], model[1][1] - model[0][1],
                          model[1][2] - model[0][2]};
    const float apart = std::sqrt(bar[0] * bar[0] + bar[1] * bar[1] + bar[2] * bar[2]);
    if (!std::isfinite(apart) || !(std::fabs(apart - 25.1f) < 3.0f)) {
        return -1.0f;
    }
    const float v[3] = {grip[0] - model[0][0], grip[1] - model[0][1], grip[2] - model[0][2]};
    float t = (v[0] * bar[0] + v[1] * bar[1] + v[2] * bar[2]) / (apart * apart);
    t = std::fmax(0.0f, std::fmin(1.0f, t));
    const float e[3] = {v[0] - bar[0] * t, v[1] - bar[1] * t, v[2] - bar[2] * t};
    const float d = std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
    return std::isfinite(d) ? d : -1.0f;
}

struct Input {
    uint64_t now = 0;       // ms
    int riding = -1;        // 1 in the saddle, 0 on foot, -1 not known (nothing is done)
    bool grip[2] = {};      // the player's grips
    bool busy[2] = {};      // the hand holds the sword (or its scabbard), the bow or a gadget
    // On foot: the sword is drawn or the bow is up. Then Y is the game's heavy attack, not its
    // interact, so nothing is pressed (Refused).
    bool weaponOut = false;
    float foot[2] = {-1.0f, -1.0f};    // on foot: cm from the reins of his horse, -1 unknown
    float other[2] = {-1.0f, -1.0f};   // cm from the hilt (right) or the scabbard (left)
    float gadget[2] = {-1.0f, -1.0f};  // cm from the nearest gadget that hand takes
    bool reinsHeld = false;  // a hand holds the reins now (Reins.h)
};

enum class Event {
    None,
    Mount,        // a grip took the reins on foot: the mount button
    Retry,        // still on foot with the grip held: the mount button again
    Refused,      // a grip pressed at the reins on foot, but the hand holds something
    Elsewhere,    // a grip pressed at the reins on foot, but nearer something else
    Carried,      // in the saddle with that grip still held: it holds the reins
    Armed,        // the reins held on this ride: letting go of them dismounts
    Dismount,     // no hand on them for long enough: the dismount button
};

inline const char* EventName(Event e) {
    switch (e) {
        case Event::None: return "none";
        case Event::Mount: return "mount";
        case Event::Retry: return "retry";
        case Event::Refused: return "refused";
        case Event::Elsewhere: return "elsewhere";
        case Event::Carried: return "carried";
        case Event::Armed: return "armed";
        case Event::Dismount: return "dismount";
    }
    return "?";
}

struct Output {
    Event event = Event::None;
    int side = -1;           // the grip of a Mount, Refused, Elsewhere or Carried
    bool press = false;      // hold `button` down now
    Button button = Button::Y;
    bool swallow[2] = {};    // the grip is the reins': nothing else sees it
    bool carry[2] = {};      // in the saddle: that grip holds the reins without a new press
    float free = 0.0f;       // s with no hand on the reins while riding (and armed)
    int tries = 0;           // mount presses for the grip that took the reins on foot
};

class Mount {
public:
    Output Update(const Config& c, const Input& in) {
        Output out;
        if (!c.on) {
            *this = Mount();
            return out;
        }
        for (int side = 0; side < 2; ++side) {
            const bool press = in.grip[side] && !gripWas_[side];
            gripWas_[side] = in.grip[side];
            if (!in.grip[side]) {
                grabbed_[side] = false;
            }
            if (in.riding == 0 && press && !grabbed_[side]) {
                const float d = in.foot[side];
                if (d >= 0.0f && d <= c.reach) {
                    const float other = in.other[side], gadget = in.gadget[side];
                    if (in.busy[side] || in.weaponOut) {
                        out.event = Event::Refused;
                        out.side = side;
                    } else if ((other >= 0.0f && other < d) || (gadget >= 0.0f && gadget < d)) {
                        out.event = Event::Elsewhere;
                        out.side = side;
                    } else {
                        grabbed_[side] = true;
                        tries_ = 0;
                        if (Ready(in.now)) {
                            Press(c.mount, in.now);
                            tries_ = 1;
                        }
                        out.event = Event::Mount;
                        out.side = side;
                    }
                }
            }
            out.swallow[side] = grabbed_[side];
        }
        // Still on foot with the grip held: the game may have missed the press.
        for (int side = 0; side < 2; ++side) {
            const float d = in.foot[side];
            if (in.riding == 0 && grabbed_[side] && in.grip[side] && tries_ < kTries &&
                d >= 0.0f && d <= 2.0f * c.reach &&
                out.event == Event::None && Ready(in.now) && !in.weaponOut) {
                Press(c.mount, in.now);
                ++tries_;
                out.event = Event::Retry;
                out.side = side;
            }
        }
        if (in.riding == 1) {
            tries_ = 0;
        }
        out.tries = tries_;
        // The ride: when it starts, what it held, and how long nothing has held the reins.
        if (in.riding == 1) {
            if (riding_ != 1) {
                armed_ = false;
                sent_ = false;
                since_ = in.now;
                grace_ = c.letGo;
            }
            for (int side = 0; side < 2; ++side) {
                out.carry[side] = grabbed_[side] && in.grip[side];
                if (out.carry[side] && !carried_[side]) {
                    out.event = Event::Carried;
                    out.side = side;
                }
                carried_[side] = out.carry[side];
            }
            const bool weapon = in.busy[0] || in.busy[1];
            if (in.reinsHeld) {
                if (!armed_ && out.event == Event::None) {
                    out.event = Event::Armed;
                }
                armed_ = true;
                sent_ = false;
                since_ = in.now;
                grace_ = c.letGo;
            } else if (weapon) {
                since_ = in.now;
                grace_ = std::fmax(c.letGo, c.afterWeapon);
            } else if (armed_ && !sent_ && c.letGoDismount) {
                out.free = static_cast<float>(in.now - since_) / 1000.0f;
                if (out.free >= grace_ && Ready(in.now)) {
                    sent_ = true;
                    Press(c.dismount, in.now);
                    out.event = Event::Dismount;
                }
            }
        } else {
            carried_[0] = carried_[1] = false;
            if (in.riding == 0) {
                armed_ = false;
                sent_ = false;
            }
        }
        if (in.riding != -1) {
            riding_ = in.riding;
        }
        out.press = pressAt_ != 0 && in.now - pressAt_ < kPressMs;
        out.button = button_;
        return out;
    }

    bool armed() const { return armed_; }

private:
    bool Ready(uint64_t now) const { return pressAt_ == 0 || now - pressAt_ >= kCooldownMs; }

    void Press(Button b, uint64_t now) {
        button_ = b;
        pressAt_ = now == 0 ? 1 : now;
    }

    bool gripWas_[2] = {};
    bool grabbed_[2] = {};   // the grip took the reins on foot, and is still held
    bool carried_[2] = {};
    int riding_ = -1;
    bool armed_ = false;     // the reins were held on this ride
    bool sent_ = false;      // the dismount was pressed for this letting go
    uint64_t since_ = 0;     // ms: when the reins (or a weapon) were last held
    float grace_ = 1.0f;     // s allowed from then
    uint64_t pressAt_ = 0;   // ms of the last press, 0 none
    int tries_ = 0;          // mount presses for this grab
    Button button_ = Button::Y;
};

}  // namespace tsv::reinmount
