#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <string>
#include <vector>

// The pure part of the game's own sounds for the mod (GameSound.cpp, docs/GAME-SOUND.md):
// the settings in mushin_sound.txt and the sound probe's window around the game's slow motion
// (sound_probe.txt). Tested in tests/game_sound_selftest.cpp. No game memory here.
namespace tsv::gamesound {

// The game's audio state for its slow motion after a perfect parry or a perfect dodge
// [static, high confidence; docs/GAME-SOUND.md]: +0x6B00DC pushes Wwise state group
// 0xEA23CE0F = state 0x52379F18, priority 0x50, on the game's state stack, right after it adds
// the slow motion's time dilation; +0x6AFEA7 pops it when the slow motion ends.
inline constexpr uint32_t kParryStateGroup = 0xEA23CE0Fu;
inline constexpr uint32_t kParryState = 0x52379F18u;
inline constexpr uint32_t kParryStatePriority = 0x50;
// The game's global sound object, the one its own 2D events use (+0x5B6040).
inline constexpr uint64_t kGlobalObject = 4;
// Wwise's "None" state (FNV-1 of "none").
inline constexpr uint32_t kStateNone = 0x2CA33BDBu;
inline constexpr int kMaxRtpcs = 4;
inline constexpr int kMaxStates = 4;

// Wwise's ID of a name: FNV-1 32 of the lower-case name.
inline uint32_t WwiseId(const char* name) {
    uint32_t h = 2166136261u;
    for (const char* p = name; *p; ++p) {
        char c = *p;
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        h *= 16777619u;
        h ^= static_cast<uint8_t>(c);
    }
    return h;
}

struct Rtpc {
    uint32_t id = 0;
    float value = 0.0f;
};

struct State {
    uint32_t group = 0;
    uint32_t state = 0;
    uint32_t priority = kParryStatePriority;
};

// mushin_sound.txt. Without the file: the parry's audio state only (no event, no RTPC).
struct Settings {
    bool enabled = true;
    uint32_t startEvent = 0;  // posted when the focus starts (0: none)
    uint32_t endEvent = 0;    // posted when it ends (0: none)
    uint64_t object = kGlobalObject;
    int rtpcCount = 0;
    Rtpc rtpcs[kMaxRtpcs]{};  // set at the start (global), reset at the end
    int stateCount = 1;
    State states[kMaxStates]{{kParryStateGroup, kParryState, kParryStatePriority}};
    uint32_t maxMs = 15000;   // a start never ended is ended after this
    int errors = 0;           // lines not understood
};

namespace detail {

inline std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}

inline std::vector<std::string> Words(const std::string& line) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
        size_t j = i;
        while (j < line.size() && line[j] != ' ' && line[j] != '\t') ++j;
        if (j > i) out.push_back(line.substr(i, j - i));
        i = j;
    }
    return out;
}

// An ID: decimal, 0x-hex, or a Wwise name in quotes-free form prefixed by '@' (its FNV-1).
inline bool ParseId(const std::string& w, uint64_t* out) {
    if (w.empty()) return false;
    if (w[0] == '@' && w.size() > 1) {
        *out = WwiseId(w.c_str() + 1);
        return true;
    }
    char* end = nullptr;
    const bool hex = w.size() > 2 && w[0] == '0' && (w[1] == 'x' || w[1] == 'X');
    const unsigned long long v = std::strtoull(w.c_str(), &end, hex ? 16 : 10);
    if (!end || *end != '\0') return false;
    *out = v;
    return true;
}

inline bool ParseId32(const std::string& w, uint32_t* out) {
    uint64_t v = 0;
    if (!ParseId(w, &v) || v > 0xFFFFFFFFull) return false;
    *out = static_cast<uint32_t>(v);
    return true;
}

inline bool ParseFloat(const std::string& w, float* out) {
    char* end = nullptr;
    const float v = std::strtof(w.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(v)) return false;
    *out = v;
    return true;
}

}  // namespace detail

// The file's text. One setting a line, '#' starts a comment:
//   start <id>                      an event posted when the focus starts
//   end <id>                        an event posted when it ends
//   rtpc <id> <value>               a global RTPC set at the start, reset at the end (up to 4)
//   state <group> <state> [prio]    a state pushed on the game's stack for the focus (up to 4).
//                                   The first `state` line replaces the default (the parry's).
//   nostate                         no state at all (not even the parry's)
//   object <id>                     the game object for the events (4: the game's global one)
//   max_ms <ms>                     ends a start never ended after this (default 15000)
//   off                             nothing at all
// An <id> is decimal, 0x-hex, or @name (Wwise's ID of the name).
inline Settings ParseSettings(const std::string& text) {
    Settings s;
    bool sawState = false;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        line = detail::Trim(line);
        if (line.empty()) {
            if (nl == text.size()) break;
            continue;
        }
        const auto w = detail::Words(line);
        const std::string& key = w[0];
        bool ok = false;
        if (key == "off" && w.size() == 1) {
            s.enabled = false;
            ok = true;
        } else if (key == "on" && w.size() == 1) {
            s.enabled = true;
            ok = true;
        } else if (key == "start" && w.size() == 2) {
            ok = detail::ParseId32(w[1], &s.startEvent);
        } else if (key == "end" && w.size() == 2) {
            ok = detail::ParseId32(w[1], &s.endEvent);
        } else if (key == "object" && w.size() == 2) {
            ok = detail::ParseId(w[1], &s.object);
        } else if (key == "max_ms" && w.size() == 2) {
            uint32_t ms = 0;
            ok = detail::ParseId32(w[1], &ms) && ms >= 100;
            if (ok) s.maxMs = ms;
        } else if (key == "rtpc" && w.size() == 3 && s.rtpcCount < kMaxRtpcs) {
            Rtpc r;
            ok = detail::ParseId32(w[1], &r.id) && detail::ParseFloat(w[2], &r.value) && r.id;
            if (ok) s.rtpcs[s.rtpcCount++] = r;
        } else if (key == "nostate" && w.size() == 1) {
            sawState = true;
            s.stateCount = 0;
            ok = true;
        } else if (key == "state" && (w.size() == 3 || w.size() == 4)) {
            State st;
            ok = detail::ParseId32(w[1], &st.group) && detail::ParseId32(w[2], &st.state) &&
                 st.group && st.state;
            if (ok && w.size() == 4) ok = detail::ParseId32(w[3], &st.priority);
            if (ok) {
                if (!sawState) {
                    sawState = true;
                    s.stateCount = 0;
                }
                if (s.stateCount < kMaxStates) {
                    s.states[s.stateCount++] = st;
                } else {
                    ok = false;
                }
            }
        }
        if (!ok) ++s.errors;
        if (nl == text.size()) break;
    }
    return s;
}

// --- The sound probe's window (sound_probe.txt) -----------------------------------------------

enum class CallKind : uint8_t { Event, EventName, Rtpc, State, Switch, Action, Push, Pop };

inline const char* KindName(CallKind k) {
    switch (k) {
        case CallKind::Event: return "event";
        case CallKind::EventName: return "event-by-name";
        case CallKind::Rtpc: return "rtpc";
        case CallKind::State: return "state";
        case CallKind::Switch: return "switch";
        case CallKind::Action: return "action";
        case CallKind::Push: return "push-state";
        case CallKind::Pop: return "pop-state";
    }
    return "?";
}

// One call into Wwise (or into the game's state stack) as the probe saw it.
struct Call {
    uint64_t ms = 0;        // GetTickCount64
    CallKind kind = CallKind::Event;
    uint32_t id = 0;        // event, RTPC, state group, switch group; the handle for Pop
    uint32_t value = 0;     // state, switch; the action type; the state for Push
    uint32_t extra = 0;     // the priority for Push
    float number = 0.0f;    // the RTPC's value
    uint64_t object = 0;    // the game object (events, RTPCs, switches, actions)
    uint32_t ret = 0;       // the caller (module offset), 0 if not known
    uint32_t up = 0;        // its caller when the first one is a wrapper, 0 if not known
};

inline constexpr float kDropBelow = 0.5f;
inline constexpr uint64_t kHalfWindowMs = 500;

// Finds the moment the game's time scale drops below 0.5 (from 0.5 or more). A pause (0 or
// less) or an unreadable scale changes nothing.
class DropDetector {
public:
    // Returns true when the scale has just dropped below kDropBelow.
    bool Update(float scale) {
        if (!std::isfinite(scale) || scale <= 0.0f) return false;
        const bool slow = scale < kDropBelow;
        const bool dropped = slow && fast_;
        fast_ = !slow;
        return dropped;
    }

private:
    bool fast_ = true;
};

// Whether `ms` is within half a second of the drop at `dropMs`.
inline bool InWindow(uint64_t ms, uint64_t dropMs, uint64_t half = kHalfWindowMs) {
    return ms + half >= dropMs && ms <= dropMs + half;
}

// What happened around one drop, for the summary line.
struct Summary {
    std::vector<uint32_t> events;            // distinct, in order of first sight
    std::vector<Rtpc> rtpcs;                 // each RTPC's last value in the window
    std::vector<State> states;               // each (group, state) set, in order (priority 0)
    std::vector<State> pushes;               // the game's stack pushes (group, state, priority)
    int calls = 0;                           // calls in the window
};

// The calls within half a second of `dropMs`. Global RTPCs and per-object ones are not told
// apart here (the line says the object).
template <typename Calls>
Summary Summarize(const Calls& calls, uint64_t dropMs, uint64_t half = kHalfWindowMs) {
    Summary s;
    for (const Call& c : calls) {
        if (!InWindow(c.ms, dropMs, half)) continue;
        ++s.calls;
        switch (c.kind) {
            case CallKind::Event:
            case CallKind::EventName:
                if (std::find(s.events.begin(), s.events.end(), c.id) == s.events.end()) {
                    s.events.push_back(c.id);
                }
                break;
            case CallKind::Rtpc: {
                auto it = std::find_if(s.rtpcs.begin(), s.rtpcs.end(),
                                       [&](const Rtpc& r) { return r.id == c.id; });
                if (it == s.rtpcs.end()) {
                    s.rtpcs.push_back({c.id, c.number});
                } else {
                    it->value = c.number;
                }
                break;
            }
            case CallKind::State:
                s.states.push_back({c.id, c.value, 0});
                break;
            case CallKind::Push:
                s.pushes.push_back({c.id, c.value, c.extra});
                break;
            default:
                break;
        }
    }
    return s;
}

// The probe's memory of recent calls: keeps the last `keepMs` and at most `cap` calls.
class CallLog {
public:
    explicit CallLog(size_t cap = 16384, uint64_t keepMs = 2000) : cap_(cap), keepMs_(keepMs) {}

    void Add(const Call& c) {
        calls_.push_back(c);
        Trim(c.ms);
    }

    void Trim(uint64_t now) {
        size_t drop = 0;
        while (drop < calls_.size() && calls_[drop].ms + keepMs_ < now) ++drop;
        if (calls_.size() - drop > cap_) drop = calls_.size() - cap_;
        if (drop) calls_.erase(calls_.begin(), calls_.begin() + static_cast<ptrdiff_t>(drop));
    }

    const std::deque<Call>& calls() const { return calls_; }

private:
    size_t cap_;
    uint64_t keepMs_;
    std::deque<Call> calls_;  // a deque: the old end is dropped at every call
};

// The drops waiting for their half second after: each is reported once `now` is past it.
class PendingDrops {
public:
    void Add(uint64_t dropMs) { pending_.push_back(dropMs); }

    // The drops ready to report at `now` (their window is closed); removed from the list.
    std::vector<uint64_t> Ready(uint64_t now, uint64_t half = kHalfWindowMs) {
        std::vector<uint64_t> out;
        auto it = pending_.begin();
        while (it != pending_.end()) {
            if (now > *it + half) {
                out.push_back(*it);
                it = pending_.erase(it);
            } else {
                ++it;
            }
        }
        return out;
    }

    size_t size() const { return pending_.size(); }

private:
    std::vector<uint64_t> pending_;
};

// --- The focus's own life (GameSound.cpp) ---------------------------------------------------

// What the game thread must do now for the focus sound, from what was asked.
enum class Step { None, Start, End };

class Focus {
public:
    // Any thread: the asks. A second start while active restarts nothing.
    void AskStart(uint64_t now) {
        wantActive_ = true;
        askedMs_ = now;
    }
    void AskEnd() { wantActive_ = false; }

    // The game thread: what to do now. `maxMs`: a start never ended is ended after it.
    Step Next(uint64_t now, uint32_t maxMs) {
        if (wantActive_ && active_ && now - startedMs_ > maxMs) {
            wantActive_ = false;
            timedOut_ = true;
        }
        if (wantActive_ && !active_) {
            active_ = true;
            startedMs_ = now;
            timedOut_ = false;
            return Step::Start;
        }
        if (!wantActive_ && active_) {
            active_ = false;
            return Step::End;
        }
        return Step::None;
    }

    bool active() const { return active_; }
    bool timedOut() const { return timedOut_; }
    uint64_t askedMs() const { return askedMs_; }

private:
    bool wantActive_ = false;
    bool active_ = false;
    bool timedOut_ = false;
    uint64_t startedMs_ = 0;
    uint64_t askedMs_ = 0;
};

}  // namespace tsv::gamesound
