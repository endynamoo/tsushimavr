#pragma once

// The sword on a roof's ridge (ridge_draw.txt). Pure logic: no game or Windows code here
// (ridge_draw_selftest). The game side is RidgeDrawGame.cpp; the sword's own state machine
// (NativeDraw.h Input keepOut / holdOnRefusal, Output modHold) does the holding.
//
// The owner, 2026-12-18: "The state on the tip top of roofs that looks like tight roping auto
// sheathes weapons and doesn't let me pull them out we need to fix that bug."
//
// What the log says [tsushimavr.log 2026-12-18]: the sword was in the hand (09:26:36.543 "draw:
// in the hand"); as the game's thatch climb began, on the way up to the ridge (09:26:44.352
// "climb: START, the game has his body (thatch"), the game moved the katana's thing back onto the
// scabbard's joint ("gadget probe: thing 3DC8FF16400 type 7 changed: joint 592"); the mod lost
// sight of it ("draw: not known") and found it STORED at 09:26:44.619: the game put it away for
// its climb. On the ridge every draw
// was refused: 09:26:50.480, 09:26:53.723, 09:26:56.098 and 09:28:01.553 "the game did NOT draw
// it after 1 press(es) in ~813 ms (on foot)". A normal draw has the game's evaluator say yes to
// the katana's LB plan within 35 ms (09:26:35.929 "block probe: Jin's LB pressed and held (reason
// 60) on his type-7 thing ...: the game said yes, plan starts 4F37F6D4DB0EE035"); on the ridge no
// such line came.
//
// What the game does [static RE, build v1053.9.1110.1020, 2026-12-18; GUESSED where marked]:
//   - Its movement modes (the reflection name table at +0x82CD50): Normal 0x1, Crawl 0x2,
//     Mounted 0x4, Jump 0x8, ParkourLadder 0x10, ParkourBarStand 0x20, ParkourSlackline 0x40,
//     ParkourOther 0x80, Swim 0x100, ForcedAnim 0x200, Other 0x400. The ridge, a beam and a rope
//     are the slackline (its traversal kinds at +0x82E5F0: Slackline 0x4, BarStand 0x400 ...).
//   - The hero's weapon update (+0x900E10) puts a drawn katana away AT ONCE when Jin's state keys
//     (person +0x1678, merged list +0x30, asked by +0x692400 HasKey(person, key)) hold
//     0x711675E5039B1A39 (+0x90128F, +0x9013A1): it asks the katana's put-away ability
//     0x180B5B9D04643F64 with reason 117 (+0x90143A), before its 15 s idle timer (+0x9013BF,
//     NativeDraw.h kTimerOffset). The same key, with 0x9DDC823E7BF3C58C and 0x075E1415, is the
//     enemies' "do not attack him" list (+0x181DBF0, read at +0xAF4073, +0xCC753E, +0xCC7E4B)
//     and blocks the quick-fire wheel (+0x6ADBE7). So it is the game's "no weapons here" key.
//   - GUESSED, not seen yet: that the slackline (the ridge) is what sets that key on Jin, and
//     that the katana's draw plan is refused for it too. The probe below logs Jin's keys as they
//     change, with the controller mode, so the next headset test says.
//
// What the mod does, three layers, each logged:
//   1. answer: while the player has the katana in a hand, or is drawing it by hand, the game's
//      HasKey asks for Jin and 0x711675E5039B1A39 are answered "no" (RidgeDrawGame.cpp hooks
//      +0x692400). Its weapon update then keeps the sword drawn on the ridge, and the draw may be
//      taken. Only Jin, only that key, only on foot and never in a cutscene.
//   2. hold: if the game still will not have it drawn there (the key is really on him), the mod
//      holds the sword itself: drawn by hand it comes out of the scabbard into the hand anyway
//      (NativeDraw.h modHold), the katana's thing kept on the hand's joint 637 (RaiseKatana);
//      put away by the game, it stays in the hand; lost for a moment by the hop (not known, the
//      grip still held), it comes back to the hand. Leaving the ridge, the game is asked to draw
//      (one press, then every kHandBackMs) and takes it over; put away by hand, it ends.
//   3. any_refusal (off unless the word is there): the same hold after the game refused a hand
//      draw anywhere on foot (not in a cutscene, a menu, the saddle, a climb or with the bow).
//
// ridge_draw.txt (on without it; words on any line):
//   off                the whole fix off: the game's rules as before
//   answer on|off      layer 1 (default on)
//   hold on|off        layer 2 (default on)
//   any_refusal on|off layer 3 (default off)
//   probe on|off       Jin's state keys logged as they change (default on)

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace tsv::ridgedraw {

// The game's "no weapons here" key, and the two that go with it in the enemies' list.
inline constexpr uint64_t kNoWeaponKey = 0x711675E5039B1A39ull;
inline constexpr uint64_t kNoAttackKey = 0x9DDC823E7BF3C58Cull;
inline constexpr uint64_t kThirdKey = 0x00000000075E1415ull;

// A sword lost for a moment (the hop onto the ridge made it not known) is still wanted out for
// this long, with the grip still held (as NativeDraw.h SwordDraw kRestoreMs).
inline constexpr uint64_t kRestoreMs = 4000;
// The key must read the same this many images in a row before the mod believes a change (its
// list is rebuilt by the game's thread while the pose job reads it).
inline constexpr int kSteadyReads = 2;

struct Settings {
    bool on = true;
    bool answer = true;
    bool hold = true;
    bool anyRefusal = false;
    bool probe = true;
};

namespace detail {
inline bool Word(const std::string& text, size_t at, const char* word) {
    const size_t n = std::strlen(word);
    if (text.compare(at, n, word) != 0) return false;
    const bool startOk = at == 0 || text[at - 1] == ' ' || text[at - 1] == '\t' ||
                         text[at - 1] == '\n' || text[at - 1] == '\r';
    const size_t end = at + n;
    const bool endOk = end >= text.size() || text[end] == ' ' || text[end] == '\t' ||
                       text[end] == '\n' || text[end] == '\r';
    return startOk && endOk;
}
// The value after `name` on its line ("on"/"off"); `fallback` without it.
inline bool Flag(const std::string& text, const char* name, bool fallback) {
    for (size_t at = text.find(name); at != std::string::npos; at = text.find(name, at + 1)) {
        if (!Word(text, at, name)) continue;
        size_t v = at + std::strlen(name);
        while (v < text.size() && (text[v] == ' ' || text[v] == '\t')) ++v;
        if (Word(text, v, "on")) return true;
        if (Word(text, v, "off")) return false;
        if (Word(text, v, "1")) return true;
        if (Word(text, v, "0")) return false;
    }
    return fallback;
}
// A line that is just `off` (or starts with it), not a flag's value.
inline bool LineOff(const std::string& text) {
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        size_t a = start;
        while (a < end && (text[a] == ' ' || text[a] == '\t')) ++a;
        if (Word(text, a, "off")) return true;
        start = end + 1;
    }
    return false;
}
}  // namespace detail

// `exists`: the file is there. On without it.
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    if (!exists) return s;
    s.on = !detail::LineOff(text);
    s.answer = detail::Flag(text, "answer", true);
    s.hold = detail::Flag(text, "hold", true);
    s.anyRefusal = detail::Flag(text, "any_refusal", false);
    s.probe = detail::Flag(text, "probe", true);
    return s;
}

inline void Describe(const Settings& s, char* out, size_t size) {
    if (!s.on) {
        std::snprintf(out, size, "off (ridge_draw.txt `off`: the game's rules on a ridge, as before)");
        return;
    }
    std::snprintf(out, size,
                  "ON: answer %s (the game's no-weapon key asked of Jin answered no while the "
                  "katana is in a hand or drawn by hand), hold %s (the mod holds the sword where "
                  "the game will not), any_refusal %s, probe %s",
                  s.answer ? "on" : "off", s.hold ? "on" : "off", s.anyRefusal ? "on" : "off",
                  s.probe ? "on" : "off");
}

// Where the sword may be the player's whatever the game says.
struct Where {
    bool onFoot = false;     // not riding, not swimming as far as the mod knows
    bool cutscene = false;   // a cutscene, a load or the game's menu
    bool climbing = false;   // the game has his body (NativeClimb.h)
    bool down = false;       // downed or dead
    bool bowBusy = false;    // the bow is up (NativeDraw.h Input::busy)
    bool standoff = false;
    bool tagged = false;     // the game's no-weapon key is on Jin now (read, not the hook's answer)
};

inline bool Allowed(const Where& w) {
    return w.onFoot && !w.cutscene && !w.down && !w.bowBusy && !w.standoff;
}

// NativeDraw.h Input::keepOut: the game's no-weapon key is on him here, so the mod holds the
// sword rather than lose it (climbing excluded: the game has his arms then).
inline bool KeepOut(const Settings& s, const Where& w) {
    return s.on && s.hold && Allowed(w) && !w.climbing && w.tagged;
}

// NativeDraw.h Input::holdOnRefusal: a hand draw the game refused becomes the mod's hold.
inline bool HoldOnRefusal(const Settings& s, const Where& w) {
    return s.on && s.hold && Allowed(w) && !w.climbing && (w.tagged || s.anyRefusal);
}

// The hook's answer (layer 1): true to tell the game Jin does NOT have `key`.
//   `jin`: the asked person is Jin. `wanted`: the katana is in a hand, being drawn by hand, or
//   was held when the mod lost sight of it for a moment (see Want).
inline bool AnswerNo(const Settings& s, bool jin, uint64_t key, bool wanted, bool allowed) {
    return s.on && s.answer && jin && key == kNoWeaponKey && wanted && allowed;
}

// Whether the player wants the sword out, for the hook. `held`: the katana is in a hand (NativeDraw
// Held, Sliding or Dropped, or the mod's hold). `drawing`: a hand draw is under way. `lostAt`: when
// a held sword was last lost from sight (0 never), and `gripHeld` the right grip still down.
inline bool Want(bool held, bool drawing, uint64_t now, uint64_t lostAt, bool gripHeld) {
    if (held || drawing) return true;
    return lostAt != 0 && now >= lostAt && now - lostAt <= kRestoreMs && gripHeld;
}

// A reading that flips only once it read the same kSteadyReads times in a row.
class Steady {
public:
    // Returns true when the steady value changed in this call.
    bool Update(bool value) {
        if (value == value_) {
            run_ = 0;
            return false;
        }
        if (++run_ < kSteadyReads) return false;
        value_ = value;
        run_ = 0;
        return true;
    }
    bool value() const { return value_; }

private:
    bool value_ = false;
    int run_ = 0;
};

// One stay on the ridge (in the game's no-weapon state), for its lines.
struct Stay {
    uint64_t since = 0;
    int asked = 0;       // hand draws started there
    int gameDrew = 0;    // the game drew it
    int modHeld = 0;     // the mod held it (the game would not)
    int refused = 0;     // neither: back in the scabbard
    int kept = 0;        // the game put it away there and the mod kept it in the hand
    int restored = 0;    // lost for a moment there, back in the hand
    uint64_t answers = 0;  // the hook's "no" answers while there
};

class Tracker {
public:
    enum class Event { None, Enter, Leave };
    // `tagged` steady (Steady). Returns the change in this image.
    Event Update(uint64_t now, bool tagged) {
        if (tagged && !in_) {
            in_ = true;
            stay_ = Stay{};
            stay_.since = now;
            return Event::Enter;
        }
        if (!tagged && in_) {
            in_ = false;
            last_ = stay_;
            lastMs_ = now >= stay_.since ? now - stay_.since : 0;
            return Event::Leave;
        }
        return Event::None;
    }
    bool in() const { return in_; }
    Stay& stay() { return stay_; }
    const Stay& last() const { return last_; }
    uint64_t lastMs() const { return lastMs_; }

private:
    bool in_ = false;
    Stay stay_;
    Stay last_;
    uint64_t lastMs_ = 0;
};

// The keys of the game's list, as text for a line: up to `most`, hex, comma separated, the three
// above named.
inline void KeysText(const uint64_t* keys, int count, int most, char* out, size_t size) {
    size_t at = 0;
    out[0] = 0;
    for (int i = 0; i < count && i < most && at + 24 < size; ++i) {
        const char* name = keys[i] == kNoWeaponKey   ? " (no weapons)"
                           : keys[i] == kNoAttackKey ? " (no attacks)"
                           : keys[i] == kThirdKey    ? " (with them)"
                                                     : "";
        const int n = std::snprintf(out + at, size - at, "%s%016llX%s", i ? ", " : "",
                                    static_cast<unsigned long long>(keys[i]), name);
        if (n < 0) break;
        at += static_cast<size_t>(n);
        if (at >= size) {
            at = size - 1;
            break;
        }
    }
    if (count > most && at + 8 < size) {
        std::snprintf(out + at, size - at, ", +%d", count - most);
    }
}

// FNV-1a over the keys: a change of the list, cheaply.
inline uint64_t KeysHash(const uint64_t* keys, int count) {
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < count; ++i) {
        uint64_t k = keys[i];
        for (int b = 0; b < 8; ++b) {
            h ^= (k & 0xFF);
            h *= 1099511628211ull;
            k >>= 8;
        }
    }
    return h ^ static_cast<uint64_t>(count);
}

inline bool HasKey(const uint64_t* keys, int count, uint64_t key) {
    for (int i = 0; i < count; ++i) {
        if (keys[i] == key) return true;
    }
    return false;
}

}  // namespace tsv::ridgedraw
